/**
 * @file sys_info.h
 * @brief 芯片信息接口。
 * @author xemowo (xemowo@qq.com)
 * @version 0.1.1
 * @date 2026-12-10
 *
 * @copyright Copyright (c) 2026
 */

/********************************** (C) COPYRIGHT *******************************
* File Name          : sys_info.h
* Description        : Chip voltage / die temperature / ID / UID / RTOS info.
*******************************************************************************/
#ifndef __SYS_INFO_H
#define __SYS_INFO_H

#include <stdint.h>

void      SysInfo_Init(void);          /* 读复位原因 + 初始化 ADC，尽量开机早调用 */

uint32_t  SysInfo_VddMv(void);         /* 内部 Vrefint 反推 VDDA，单位 mV */
int32_t   SysInfo_DieTempC(void);      /* 芯片结温，单位 ℃ */
void      SysInfo_UpdateCache(void);   /* 采样一次电压/温度，供系统信息页显示 */
uint32_t  SysInfo_CachedVddMv(void);
int32_t   SysInfo_CachedTempC(void);

const char *SysInfo_ResetCause(void);  /* 上次复位原因（中文） */
uint32_t  SysInfo_ChipId(void);
uint32_t  SysInfo_RevId(void);
uint32_t  SysInfo_DevId(void);
uint16_t  SysInfo_FlashKb(void);
uint32_t  SysInfo_OptionByte(void);
void      SysInfo_Uid(uint32_t uid[3]);

uint32_t  SysInfo_UptimeSec(void);     /* 调度器启动后的秒数 */
uint32_t  SysInfo_FreeHeap(void);      /* FreeRTOS 剩余堆，字节 */
uint32_t  SysInfo_StackFreeBytes(void);/* 当前任务栈历史最小剩余，字节 */
uint32_t  SysInfo_TaskCount(void);
uint32_t  SysInfo_HclkHz(void);

#endif /* __SYS_INFO_H */
