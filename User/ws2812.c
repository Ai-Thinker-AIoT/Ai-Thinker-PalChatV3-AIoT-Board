/**
 * @file ws2812.c
 * @brief WS2812B ARGB+DMA 驱动。
 * @author xemowo (xemowo@qq.com)
 * @version 0.1.1
 * @date 2026-12-10
 *
 * @copyright Copyright (c) 2026
 */

/********************************** (C) COPYRIGHT *******************************
* File Name          : ws2812.c
* Description        : WS2812B-2020 driver using CH32V4x7 ARGB + DMA.
*
* 采用 WCH EVT ARGB 例程的连续刷新方案：
*   ARGB 每帧发送完产生 FRH 中断，中断里重装 DMA 计数并重启，
*   灯链约每 0.4ms 刷新一次，主循环只改颜色缓冲区即可。
* 颜色顺序 R-G-B（WS2812B-2020 特性）。
*******************************************************************************/
#include "ws2812.h"

/* 缓冲区：每颗灯 3 字节，WS2812B 链要求 G、R、B 顺序 */
static uint8_t ws_buf[WS2812_NUM * 3];

/* 纯整数计时换算：参数单位 0.01us（如 0.9us -> 90），
 * 避免在 WS2812 初始化里使用浮点（FPU 状态未就绪时会触发异常）。 */
#define ARGB_US1002TICK(us100)  ((uint32_t)((SystemCoreClock / 1000000U) * (us100) / 100U))

/*********************************************************************
 * @fn      ws2812_gpio_init
 *
 * @brief   PA15 配置为 ARGB 复用推挽输出。
 *
 * @return  none
 */
static void ws2812_gpio_init(void)
{
    GPIO_InitTypeDef gpio = {0};

    RCC_PB2PeriphClockCmd(RCC_PB2Periph_GPIOA | RCC_PB2Periph_AFIO, ENABLE);

    gpio.GPIO_Pin   = GPIO_Pin_15;
    gpio.GPIO_Mode  = GPIO_Mode_AF_PP;
    gpio.GPIO_Speed = GPIO_Speed_High;
    GPIO_Init(GPIOA, &gpio);
}

/*********************************************************************
 * @fn      ws2812_dma_init
 *
 * @brief   DMA1_Channel10 -> ARGB->DATAR，缓冲 24 字节。
 *
 * @return  none
 */
static void ws2812_dma_init(void)
{
    DMA_InitTypeDef dma = {0};

    RCC_HBPeriphClockCmd(RCC_HBPeriph_DMA1, ENABLE);

    dma.DMA_PeripheralBaseAddr = (uint32_t)&(ARGB->DATAR);
    dma.DMA_MemoryBaseAddr     = (uint32_t)ws_buf;
    dma.DMA_DIR                = DMA_DIR_PeripheralDST;
    dma.DMA_BufferSize         = sizeof(ws_buf);
    dma.DMA_PeripheralInc      = DMA_PeripheralInc_Disable;
    dma.DMA_MemoryInc          = DMA_MemoryInc_Enable;
    dma.DMA_PeripheralDataSize = DMA_PeripheralDataSize_Byte;
    dma.DMA_MemoryDataSize     = DMA_MemoryDataSize_Byte;
    dma.DMA_Mode               = DMA_Mode_Normal;
    dma.DMA_Priority           = DMA_Priority_High;
    dma.DMA_M2M                = DMA_M2M_Disable;
    DMA_Init(DMA1_Channel10, &dma);
    DMA_Cmd(DMA1_Channel10, ENABLE);
}

/*********************************************************************
 * @fn      WS2812_Init
 *
 * @brief   初始化 ARGB + DMA，启动连续刷新（8 颗全灭）。
 *
 * @return  none
 */
void WS2812_Init(void)
{
    ARGB_InitTypeDef cfg = {0};

    ws2812_gpio_init();
    RCC_HBPeriphClockCmd(RCC_HBPeriph_ARGB, ENABLE);

    cfg.ARGB_Length     = sizeof(ws_buf) - 1;      /* 帧长度 = 字节数 - 1 */
    cfg.ARGB_T1H        = ARGB_US1002TICK(90);      /* 逻辑 1 高电平 0.9us */
    cfg.ARGB_T0H        = ARGB_US1002TICK(30);      /* 逻辑 0 高电平 0.3us */
    cfg.ARGB_DataPeriod = ARGB_US1002TICK(145);     /* 单 bit 周期 1.45us */
    cfg.ARGB_RSTPeriod  = ARGB_US1002TICK(30000);   /* 复位低电平 300us */
    /* 连续刷新：每帧"复位 + 数据"，帧首复位锁存上一帧；帧间隔 <0.5ms，看不到延迟 */
    cfg.ARGB_Mode       = ARGB_Mode_SendRSTFirst;
    cfg.ARGB_Endian     = ARGB_Endian_MSB;
    ARGB_Init(&cfg);

    ws2812_dma_init();

    ARGB_ITConfig(ARGB_IT_FRH, ENABLE);
    NVIC_EnableIRQ(ARGB_IRQn);

    ARGB_DMACmd(ENABLE);
    ARGB_Cmd(ENABLE);
}

/*********************************************************************
 * @fn      ARGB_IRQHandler
 *
 * @brief   帧发送完成中断：重装 DMA 计数并重启，形成连续刷新。
 *
 * @return  none
 */
void __attribute__((interrupt("WCH-Interrupt-fast"))) ARGB_IRQHandler(void)
{
    if(ARGB_GetITStatus(ARGB_IT_FRH) != RESET)
    {
        ARGB_ClearITPendingBit(ARGB_IT_FRH);
        DMA_Cmd(DMA1_Channel10, DISABLE);
        DMA_SetCurrDataCounter(DMA1_Channel10, sizeof(ws_buf));
        DMA_Cmd(DMA1_Channel10, ENABLE);
    }
}

/*********************************************************************
 * @fn      WS2812_SetPixel
 *
 * @brief   设置一颗灯的颜色（写缓冲区，下一帧自动生效）。
 *
 * @param   index - 0..WS2812_NUM-1，对应 LED1..LED8
 * @param   r, g, b - 颜色分量
 *
 * @return  none
 */
void WS2812_SetPixel(uint8_t index, uint8_t r, uint8_t g, uint8_t b)
{
    if(index >= WS2812_NUM)
    {
        return;
    }

    ws_buf[index * 3]     = g;
    ws_buf[index * 3 + 1] = r;
    ws_buf[index * 3 + 2] = b;
}

/*********************************************************************
 * @fn      WS2812_SetAll
 *
 * @brief   设置全部灯为同一颜色。
 *
 * @param   r, g, b - 颜色分量
 *
 * @return  none
 */
void WS2812_SetAll(uint8_t r, uint8_t g, uint8_t b)
{
    uint8_t i;

    for(i = 0; i < WS2812_NUM; i++)
    {
        WS2812_SetPixel(i, r, g, b);
    }
}

/*********************************************************************
 * @fn      WS2812_Clear
 *
 * @brief   缓冲区清零（全灭，下一帧自动生效）。
 *
 * @return  none
 */
void WS2812_Clear(void)
{
    uint8_t i;

    for(i = 0; i < sizeof(ws_buf); i++)
    {
        ws_buf[i] = 0;
    }
}

/*********************************************************************
 * @fn      WS2812_Show
 *
 * @brief   DMA 连续刷新模式下无需手动发送，保留空函数兼容调用。
 *
 * @return  none
 */
void WS2812_Show(void)
{
}
