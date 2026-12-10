/**
 * @file lv_port.c
 * @brief LVGL tick 源（TIM6 1ms 中断）。
 * @author xemowo (xemowo@qq.com)
 * @version 0.1.1
 * @date 2026-12-10
 *
 * @copyright Copyright (c) 2026
 */

/********************************** (C) COPYRIGHT *******************************
* File Name          : lv_port.c
* Description        : LVGL tick source using TIM6 1ms interrupt (TIM4 freed for buzzer PWM).
*******************************************************************************/
#include "lv_port.h"
#include "ch32v4x7.h"

static volatile uint32_t lv_tick_ms;

/*********************************************************************
 * @fn      lv_port_tick_init
 *
 * @brief   TIM6 配置为 1kHz 更新中断，作为 LVGL 毫秒 tick。
 *
 * @return  none
 */
void lv_port_tick_init(void)
{
    TIM_TimeBaseInitTypeDef tb = {0};

    RCC_PB1PeriphClockCmd(RCC_PB1Periph_TIM6, ENABLE);

    tb.TIM_Prescaler         = 199;     /* 200MHz / 200 = 1MHz */
    tb.TIM_Period            = 999;     /* 1MHz / 1000 = 1kHz */
    tb.TIM_CounterMode       = TIM_CounterMode_Up;
    tb.TIM_ClockDivision     = TIM_CKD_DIV1;
    tb.TIM_RepetitionCounter = 0;
    TIM_TimeBaseInit(TIM6, &tb);

    TIM_ClearFlag(TIM6, TIM_FLAG_Update);
    TIM_ITConfig(TIM6, TIM_IT_Update, ENABLE);

    NVIC_SetPriority(TIM6_IRQn, 1);
    NVIC_EnableIRQ(TIM6_IRQn);

    lv_tick_ms = 0;
    TIM_Cmd(TIM6, ENABLE);
}

/*********************************************************************
 * @fn      TIM6_IRQHandler
 *
 * @brief   TIM6 更新中断：毫秒计数。
 *
 * @return  none
 */
void __attribute__((interrupt("WCH-Interrupt-fast"))) TIM6_IRQHandler(void)
{
    if(TIM_GetITStatus(TIM6, TIM_IT_Update) != RESET)
    {
        TIM_ClearITPendingBit(TIM6, TIM_IT_Update);
        lv_tick_ms++;
    }
}

/*********************************************************************
 * @fn      lv_port_tick_get_ms
 *
 * @brief   返回上电以来的毫秒数（LVGL 自定义 tick 源）。
 *
 * @return  毫秒数
 */
uint32_t lv_port_tick_get_ms(void)
{
    return lv_tick_ms;
}
