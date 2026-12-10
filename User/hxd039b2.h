/**
 * @file hxd039b2.h
 * @brief HXD039B2 红外收发模块驱动接口。
 * @author xemowo (xemowo@qq.com)
 * @version 0.1.1
 * @date 2026-12-10
 *
 * @copyright Copyright (c) 2026
 */

/********************************** (C) COPYRIGHT *******************************
* File Name          : hxd039b2.h
* Description        : HXD039B2 voice/IR module UART driver.
*
* 接线（嘉立创EDA "AiPi-PalChatV3-Iot扩展板"）：
*   PA2 -> HXD039B2 RX
*   PA3 <- HXD039B2 TX
*   PA1 <- HXD039B2 BUSY/DP（红外学习时有效，低电平）
*   经 U2 模拟开关，必须把"芯片切换"拨到 CH 侧。
* UART: 57600 8N1。
*
* 空调发码：30 06 + 2字节码库索引 + 1字节命令（80关机/81开机...）
*******************************************************************************/
#ifndef __HXD039B2_H
#define __HXD039B2_H

#include "ch32v4x7.h"

#define HXD_LEARN_DATA_LEN  230

uint8_t HXD_Init(void);
uint8_t HXD_Ping(void);
uint8_t HXD_SendBytes(const uint8_t *buf, uint8_t len);  /* 1=成功 0=超时 */
void HXD_AC_Send(uint16_t code_index, uint8_t cmd);
void HXD_LearnStart(void);
uint8_t HXD_LearnStatus(void);      /* 0=等待 1=成功 2=超时 */
uint8_t HXD_LearnDataGet(uint16_t index);  /* 读第 index 个学习字节 */
uint8_t HXD_LearnSend(void);        /* 发送学习到的码，成功返回 1 */
void HXD_LearnStop(void);
void HXD_MatchStart(void);
uint8_t HXD_MatchStatus(void);      /* 0=等待 1=成功 2=失败 3=超时 */
uint16_t HXD_MatchIndex(void);
void HXD_MatchStop(void);
uint8_t HXD_IsBusy(void);

#endif /* __HXD039B2_H */
