/**
 * @file ir_service.h
 * @brief 红外服务任务接口。
 * @author xemowo (xemowo@qq.com)
 * @version 0.1.1
 * @date 2026-12-10
 *
 * @copyright Copyright (c) 2026
 */

/********************************** (C) COPYRIGHT *******************************
* File Name          : ir_service.h
* Description        : HXD039B2 IR task: learning / matching / sending.
*******************************************************************************/
#ifndef __IR_SERVICE_H
#define __IR_SERVICE_H

#include <stdint.h>

void     IR_ServiceInit(void);                 /* 建队列/互斥锁/任务，并读回已保存码 */
void     IR_RequestLearnStart(void);
void     IR_RequestLearnStop(void);
void     IR_RequestSendLearned(void);
void     IR_RequestSendRaw(const uint8_t *data, uint8_t len);
void     IR_RequestMatchStart(void);
void     IR_RequestMatchStop(void);

uint8_t  IR_HasLearnedCode(void);
uint16_t IR_GetLearnedCode(uint8_t *buf, uint16_t maxlen);

#endif /* __IR_SERVICE_H */
