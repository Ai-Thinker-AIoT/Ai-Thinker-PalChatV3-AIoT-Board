/**
 * @file ws2812.h
 * @brief WS2812B 驱动接口。
 * @author xemowo (xemowo@qq.com)
 * @version 0.1.1
 * @date 2026-12-10
 *
 * @copyright Copyright (c) 2026
 */

/********************************** (C) COPYRIGHT *******************************
* File Name          : ws2812.h
* Description        : WS2812B-2020 driver using CH32V4x7 ARGB + DMA.
*
* 硬件连接（嘉立创EDA "AiPi-PalChatV3-Iot扩展板 / 屏幕" 页）：
*   PA15 (ARGB_OUT) -> U4 模拟开关 -> 33R (R24) -> LED1 DIN
*   LED1 -> LED2 -> ... -> LED8（8 颗 WS2812B-2020 串联）
*   注意：U4 由板上"芯片切换"拨动开关选择，必须拨到 CH 侧，PA15 才能驱动灯链。
*
* 颜色顺序：WS2812B-2020 是 R-G-B（不是普通 WS2812 的 G-R-B）。
*******************************************************************************/
#ifndef __WS2812_H
#define __WS2812_H

#include "ch32v4x7.h"

#define WS2812_NUM      8

void WS2812_Init(void);
void WS2812_SetPixel(uint8_t index, uint8_t r, uint8_t g, uint8_t b);
void WS2812_SetAll(uint8_t r, uint8_t g, uint8_t b);
void WS2812_Clear(void);
void WS2812_Show(void);

#endif /* __WS2812_H */
