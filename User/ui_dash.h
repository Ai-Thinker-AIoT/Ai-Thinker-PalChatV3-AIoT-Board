/**
 * @file ui_dash.h
 * @brief V3 仪表盘 UI 接口。
 * @author xemowo (xemowo@qq.com)
 * @version 0.1.1
 * @date 2026-12-10
 *
 * @copyright Copyright (c) 2026
 */

/********************************** (C) COPYRIGHT *******************************
* File Name          : ui_dash.h
* Description        : V3 extension board dashboard UI (LVGL 9.4).
*******************************************************************************/
#ifndef __UI_DASH_H
#define __UI_DASH_H

#include <stdint.h>

void UI_DashInit(void);
void UI_DashSetTime(uint8_t hour, uint8_t minute, uint8_t second,
                    uint8_t weekday, uint8_t month, uint8_t day);
void UI_DashSetSensor(int16_t temp_x10, uint16_t rh_x10);
void UI_DashSetIRCode(const uint8_t *data, uint16_t len);
void UI_DashSetMode(uint8_t m64_active);
void UI_DashSetDevice(uint8_t idx, uint8_t on);
void UI_DashShowFeedback(uint8_t idx, uint8_t on);
void UI_DashHideFeedback(void);
void UI_DashTick(void);
uint8_t UI_DashFeedbackActive(void);

#endif /* __UI_DASH_H */
