/**
 * @file buzzer.c
 * @brief 蜂鸣器驱动（PB9 / TIM4_CH4 硬件 PWM）。
 * @author xemowo (xemowo@qq.com)
 * @version 0.1.1
 * @date 2026-12-10
 *
 * @copyright Copyright (c) 2026
 */

/********************************** (C) COPYRIGHT *******************************
* File Name          : buzzer.c
* Description        : Buzzer driver (PB9 -> U5 -> BEEP -> R2 -> Q2 SS8050).
*
* PB9 默认复用为 TIM4_CH4，用 TIM4 硬件 PWM 输出方波；
* 静音时 CCR4=0，输出低，Q2 关断。LVGL tick 已挪到 TIM6。
*******************************************************************************/
#include "buzzer.h"
#include "debug.h"
#include "FreeRTOS.h"
#include "task.h"

#define BUZZ_PORT      GPIOB
#define BUZZ_PIN       GPIO_Pin_9
#define BUZZ_TIM       TIM4
#define BUZZ_TIM_CLK   RCC_PB1Periph_TIM4

/* 提示音总开关：关闭后所有 BUZZ_Tone/上电旋律都静音 */
static volatile uint8_t s_buzz_enabled = 1U;

/*********************************************************************
 * @fn      BUZZ_Init
 *
 * @brief   PB9 配成 TIM4_CH4 AF 输出，TIM4 1MHz 计数，PWM 初始 0% 占空比。
 */
void BUZZ_Init(void)
{
    GPIO_InitTypeDef gpio = {0};
    TIM_TimeBaseInitTypeDef tb = {0};
    TIM_OCInitTypeDef oc = {0};

    RCC_PB1PeriphClockCmd(BUZZ_TIM_CLK, ENABLE);
    RCC_PB2PeriphClockCmd(RCC_PB2Periph_GPIOB, ENABLE);

    gpio.GPIO_Pin   = BUZZ_PIN;
    gpio.GPIO_Mode  = GPIO_Mode_AF_PP;
    gpio.GPIO_Speed = GPIO_Speed_High;
    GPIO_Init(BUZZ_PORT, &gpio);

    tb.TIM_Prescaler         = (uint16_t)(SystemCoreClock / 1000000U - 1U);
    tb.TIM_Period            = 999;     /* 默认 1kHz，占空比 0 */
    tb.TIM_CounterMode       = TIM_CounterMode_Up;
    tb.TIM_ClockDivision     = TIM_CKD_DIV1;
    tb.TIM_RepetitionCounter = 0;
    TIM_TimeBaseInit(BUZZ_TIM, &tb);

    TIM_OCStructInit(&oc);
    oc.TIM_OCMode      = TIM_OCMode_PWM1;
    oc.TIM_OutputState = TIM_OutputState_Enable;
    oc.TIM_Pulse       = 0;             /* 0% -> 低电平 */
    oc.TIM_OCPolarity  = TIM_OCPolarity_High;
    TIM_OC4Init(BUZZ_TIM, &oc);
    TIM_OC4PreloadConfig(BUZZ_TIM, TIM_OCPreload_Disable);
    TIM_ARRPreloadConfig(BUZZ_TIM, DISABLE);

    TIM_SetCounter(BUZZ_TIM, 0);
    TIM_Cmd(BUZZ_TIM, ENABLE);
}

/*********************************************************************
 * @fn      BUZZ_Tone
 *
 * @brief   硬件 PWM 响 ms 毫秒。频率由 TIM4 ARR 决定，任务用 vTaskDelay 睡眠。
 *
 * @param   freq_hz - 频率（>=100Hz）
 *          ms      - 持续时间
 */
void BUZZ_Tone(uint16_t freq_hz, uint16_t ms)
{
    uint32_t arr;

    if(!s_buzz_enabled || (freq_hz < 100U))
    {
        return;
    }

    arr = 1000000UL / freq_hz;
    if(arr < 2U)
    {
        arr = 2U;
    }
    if(arr > 65536U)
    {
        arr = 65536U;
    }

    TIM_SetAutoreload(BUZZ_TIM, (uint16_t)(arr - 1U));
    TIM_SetCompare4(BUZZ_TIM, (uint16_t)(arr / 2U));
    TIM_SetCounter(BUZZ_TIM, 0);

    if(ms != 0U)
    {
        vTaskDelay(pdMS_TO_TICKS(ms));
    }

    TIM_SetCompare4(BUZZ_TIM, 0);       /* 0% -> 低电平，停响 */
}

void BUZZ_Beep(uint16_t ms)
{
    BUZZ_Tone(2700U, ms);
}

/*********************************************************************
 * @fn      BUZZ_StartupMelody
 *
 * @brief   上电提示音：四声上行短音（4-5-6-7），硬件 PWM。
 */
void BUZZ_StartupMelody(void)
{
    static const uint16_t notes[4] = { 1568U, 1760U, 1976U, 2093U };
    uint8_t i;

    if(!s_buzz_enabled)
    {
        return;
    }

    for(i = 0; i < 4U; i++)
    {
        BUZZ_Tone(notes[i], 60U);
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}

/*********************************************************************
 * @fn      BUZZ_SetEnabled
 *
 * @brief   打开/关闭提示音总开关；关闭时立即把占空比清零。
 *
 * @param   on - 1=开启，0=静音
 */
void BUZZ_SetEnabled(uint8_t on)
{
    s_buzz_enabled = on ? 1U : 0U;

    if(!s_buzz_enabled)
    {
        TIM_SetCompare4(BUZZ_TIM, 0U);
    }
}

/*********************************************************************
 * @fn      BUZZ_IsEnabled
 *
 * @brief   查询提示音总开关。
 *
 * @return  1=开启，0=静音
 */
uint8_t BUZZ_IsEnabled(void)
{
    return s_buzz_enabled;
}
