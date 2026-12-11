/**
 * @file buzzer.h
 * @brief 蜂鸣器驱动接口。
 * @author xemowo (xemowo@qq.com)
 * @version 0.1.1
 * @date 2026-12-10
 *
 * @copyright Copyright (c) 2026
 */

/********************************** (C) COPYRIGHT *******************************
* File Name          : buzzer.h
* Description        : Buzzer driver (PB9, via Q2 low-side switch).
*******************************************************************************/
#ifndef __BUZZER_H
#define __BUZZER_H

#include <stdint.h>

void BUZZ_Init(void);
void BUZZ_Beep(uint16_t ms);
void BUZZ_Tone(uint16_t freq_hz, uint16_t ms);
void BUZZ_StartupMelody(void);
void BUZZ_SetEnabled(uint8_t on);
uint8_t BUZZ_IsEnabled(void);

#endif /* __BUZZER_H */
