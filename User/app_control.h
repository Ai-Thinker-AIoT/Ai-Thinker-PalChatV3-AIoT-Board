/**
 * @file app_control.h
 * @brief 设备开关统一入口（按键、M64 串口共用）。
 * @author xemowo (xemowo@qq.com)
 * @version 0.1.0
 * @date 2026-12-11
 *
 * @copyright Copyright (c) 2026
 */

#ifndef __APP_CONTROL_H
#define __APP_CONTROL_H

#include <stdint.h>

void App_SetDevice(uint8_t dev, uint8_t on);
void App_ReportDevice(uint8_t dev, uint8_t on);
uint8_t App_GetDevice(uint8_t dev);
uint8_t App_GetDeviceMask(void);

#endif /* __APP_CONTROL_H */
