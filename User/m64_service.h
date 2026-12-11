/**
 * @file m64_service.h
 * @brief M64 AI 模组串口协议接口（UART-MCP）。
 * @author xemowo (xemowo@qq.com)
 * @version 0.1.0
 * @date 2026-12-11
 *
 * @copyright Copyright (c) 2026
 */

#ifndef __M64_SERVICE_H
#define __M64_SERVICE_H

#include <stdint.h>

void M64_Init(void);
void M64_Poll(void);
void M64_NotifyMode(uint8_t m64_mode);
void M64_SyncLedState(void);
void M64_ReportSensor(int16_t temp_x10, uint16_t rh_x10);

#endif /* __M64_SERVICE_H */
