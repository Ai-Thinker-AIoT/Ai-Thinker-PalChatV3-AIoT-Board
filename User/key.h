/**
 * @file key.h
 * @brief 8 键 GPIO 扫描驱动接口。
 * @author xemowo (xemowo@qq.com)
 * @version 0.1.1
 * @date 2026-12-10
 *
 * @copyright Copyright (c) 2026
 */

/********************************** (C) COPYRIGHT *******************************
* File Name          : key.h
* Description        : 8-key scanner for the PalChatV3 IoT extension board.
*
* 按键与 LED 对应关系（用户指定）：
*   索引 0: SW2 -> LED1   PC10
*   索引 1: SW3 -> LED2   PC11
*   索引 2: SW4 -> LED3   PC12
*   索引 3: SW5 -> LED4   PD2
*   索引 4: SW9 -> LED5   PB8
*   索引 5: SW8 -> LED6   PB5
*   索引 6: SW7 -> LED7   PB4
*   索引 7: SW6 -> LED8   PB3
* 按键另一端接 GND，按下为低电平，使用内部上拉。
*******************************************************************************/
#ifndef __KEY_H
#define __KEY_H

#include "ch32v4x7.h"

#define KEY_NUM     8

void KEY_Init(void);
uint8_t KEY_ReadRaw(void);
const char *KEY_Name(uint8_t index);
uint8_t KEY_DeviceOfKey(uint8_t index);

#endif /* __KEY_H */
