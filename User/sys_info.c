/**
 * @file sys_info.c
 * @brief 芯片电压/温度/ID/UID/RTOS 信息。
 * @author xemowo (xemowo@qq.com)
 * @version 0.1.1
 * @date 2026-12-10
 *
 * @copyright Copyright (c) 2026
 */

/********************************** (C) COPYRIGHT *******************************
* File Name          : sys_info.c
* Description        : Chip voltage / die temperature / ID / UID / RTOS info.
*
* 电压/温度用 ADC1 内部通道：
*   ADC_Channel_Vrefint     (17) 内部约 1.2V 基准 -> 反推 VDDA
*   ADC_Channel_TempSensor  (16) 内部温度传感器，出厂校准在 0x1FFFF7D8
*******************************************************************************/
#include "sys_info.h"
#include "debug.h"
#include "FreeRTOS.h"
#include "task.h"

#define ESIG_BASE       0x1FFFF7E0UL
#define VREFINT_MV      1200UL

static uint8_t      adc_ready;
static const char  *reset_cause = "未知";
static volatile uint32_t cache_vdd_mv;
static volatile int32_t  cache_temp_c;

/*********************************************************************
 * @fn      adc_read
 *
 * @brief   单次读取一个 ADC 通道（轮询，12 位右对齐）。
 */
static uint16_t adc_read(uint8_t ch)
{
    uint16_t v;
    uint32_t guard = 200000UL;

    ADC_RegularChannelConfig(ADC1, ch, 1, ADC_SampleTime_CyclesMode7);
    ADC_SoftwareStartConvCmd(ADC1, ENABLE);

    while((ADC_GetFlagStatus(ADC1, ADC_FLAG_EOC) == RESET) && (--guard != 0U))
    {
    }
    if(guard == 0U)
    {
        return 0;
    }

    v = ADC_GetConversionValue(ADC1);
    ADC_ClearFlag(ADC1, ADC_FLAG_EOC);
    return v;
}

/*********************************************************************
 * @fn      adc_init
 *
 * @brief   ADC1 + 内部 Vrefint/温度传感器初始化。
 */
static void adc_init(void)
{
    ADC_InitTypeDef adc = {0};

    RCC_PB2PeriphClockCmd(RCC_PB2Periph_ADC1, ENABLE);
    RCC_ADCCLKSourceConfig(RCC_ADCCLKSource_HCLK);
    RCC_ADCCLKConfig(RCC_PCLK2_Div8);       /* 200MHz / 8 = 25MHz */

    adc.ADC_Mode             = ADC_Mode_Independent;
    adc.ADC_ScanConvMode     = DISABLE;
    adc.ADC_ContinuousConvMode = DISABLE;
    adc.ADC_ExternalTrigConv = ADC_ExternalTrigConv_None;
    adc.ADC_DataAlign        = ADC_DataAlign_Right;
    adc.ADC_NbrOfChannel     = 1;
    ADC_Init(ADC1, &adc);

    ADC_Cmd(ADC1, ENABLE);
    ADC_TempSensorVrefintCmd(ENABLE);

    {
        uint32_t guard = 200000UL;

        ADC_ResetCalibration(ADC1);
        while((ADC_GetResetCalibrationStatus(ADC1) == SET) && (--guard != 0U))
        {
        }

        guard = 200000UL;
        ADC_StartCalibration(ADC1);
        while((ADC_GetCalibrationStatus(ADC1) == SET) && (--guard != 0U))
        {
        }

        if(guard == 0U)
        {
            return;         /* 校准超时：不置 adc_ready，页面显示 0 */
        }
    }

    adc_ready = 1;
}

/*********************************************************************
 * @fn      SysInfo_Init
 *
 * @brief   捕获复位原因并初始化 ADC。main() 里 UART 初始化后尽早调用。
 */
void SysInfo_Init(void)
{
    if(RCC_GetFlagStatus(RCC_FLAG_PORRST) != RESET)
    {
        reset_cause = "上电";
    }
    else if(RCC_GetFlagStatus(RCC_FLAG_PINRST) != RESET)
    {
        reset_cause = "引脚";
    }
    else if(RCC_GetFlagStatus(RCC_FLAG_SFTRST) != RESET)
    {
        reset_cause = "软件";
    }
    else if(RCC_GetFlagStatus(RCC_FLAG_IWDGRST) != RESET)
    {
        reset_cause = "看门狗";
    }
    else if(RCC_GetFlagStatus(RCC_FLAG_WWDGRST) != RESET)
    {
        reset_cause = "看门狗";
    }
    else if(RCC_GetFlagStatus(RCC_FLAG_LPWRRST) != RESET)
    {
        reset_cause = "低功耗";
    }
    RCC_ClearFlag();

    adc_init();
    SysInfo_UpdateCache();
}

/*********************************************************************
 * @fn      SysInfo_VddMv
 *
 * @brief   由内部 Vrefint 反推 VDDA：VDD = 1200 * 4095 / ADC_Vrefint。
 *          多次平均，精度约 ±2.5%（Vrefint 1.17~1.23V）。
 */
uint32_t SysInfo_VddMv(void)
{
    uint32_t sum = 0;
    uint16_t raw;
    uint8_t i;

    if(!adc_ready)
    {
        return 0;
    }

    for(i = 0; i < 4U; i++)
    {
        sum += adc_read(ADC_Channel_Vrefint);
    }
    raw = (uint16_t)(sum / 4U);
    if(raw == 0U)
    {
        return 0;
    }

    return (VREFINT_MV * 4095UL + raw / 2UL) / raw;
}

/*********************************************************************
 * @fn      SysInfo_DieTempC
 *
 * @brief   内部温度传感器 -> 芯片结温（℃）。
 */
int32_t SysInfo_DieTempC(void)
{
    uint32_t vdd;
    uint32_t sum = 0;
    uint32_t mv;
    uint8_t i;

    if(!adc_ready)
    {
        return 0;
    }

    vdd = SysInfo_VddMv();

    for(i = 0; i < 4U; i++)
    {
        sum += adc_read(ADC_Channel_TempSensor);
    }
    mv = ((sum / 4U) * vdd) / 4095UL;

    return TempSensor_Volt_To_Temper((s32)mv);
}

void SysInfo_UpdateCache(void)
{
    cache_vdd_mv = SysInfo_VddMv();
    cache_temp_c = SysInfo_DieTempC();
}

uint32_t SysInfo_CachedVddMv(void) { return cache_vdd_mv; }
int32_t  SysInfo_CachedTempC(void) { return cache_temp_c; }

const char *SysInfo_ResetCause(void) { return reset_cause; }
uint32_t SysInfo_ChipId(void)        { return DBGMCU_GetCHIPID(); }
uint32_t SysInfo_RevId(void)         { return DBGMCU_GetREVID(); }
uint32_t SysInfo_DevId(void)         { return DBGMCU_GetDEVID(); }

uint16_t SysInfo_FlashKb(void)
{
    return *(volatile uint16_t *)ESIG_BASE;
}

uint32_t SysInfo_OptionByte(void)
{
    return FLASH_GetUserOptionByte();
}

void SysInfo_Uid(uint32_t uid[3])
{
    uid[0] = *(volatile uint32_t *)(ESIG_BASE + 0x8);
    uid[1] = *(volatile uint32_t *)(ESIG_BASE + 0xC);
    uid[2] = *(volatile uint32_t *)(ESIG_BASE + 0x10);
}

uint32_t SysInfo_UptimeSec(void)
{
    return (uint32_t)(xTaskGetTickCount() / configTICK_RATE_HZ);
}

uint32_t SysInfo_FreeHeap(void)
{
    return (uint32_t)xPortGetFreeHeapSize();
}

uint32_t SysInfo_StackFreeBytes(void)
{
    return (uint32_t)uxTaskGetStackHighWaterMark(NULL) * sizeof(StackType_t);
}

uint32_t SysInfo_TaskCount(void)
{
    return (uint32_t)uxTaskGetNumberOfTasks();
}

uint32_t SysInfo_HclkHz(void)
{
    return SystemCoreClock;
}
