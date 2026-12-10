/**
 * @file sht30.h
 * @brief SHT30 温湿度传感器驱动接口。
 * @author xemowo (xemowo@qq.com)
 * @version 0.1.1
 * @date 2026-12-10
 *
 * @copyright Copyright (c) 2026
 */

/********************************** (C) COPYRIGHT *******************************
* File Name          : sht30.h
* Description        : SHT30 / GXHT30C temperature & humidity sensor driver.
*
* 接线（嘉立创EDA "AiPi-PalChatV3-Iot扩展板"）：
*   SCL -> PB6
*   SDA -> PB7
*   经 U7 模拟开关（CH/M64 拨动开关选 CH 侧），地址 0x44（ADDR 接地）。
*   总线上有 4.7k 上拉（R1/R8）。
*******************************************************************************/
#ifndef __SHT30_H
#define __SHT30_H

#include "ch32v4x7.h"

#define SHT30_I2C_ADDR      0x44

void SHT30_Init(void);

/* 读取温湿度，成功返回 0。
 * temp_x10: 温度 x10，单位 0.1℃（如 253 = 25.3℃）
 * rh_x10:   湿度 x10，单位 0.1%RH（如 567 = 56.7%RH）
 */
uint8_t SHT30_Read(int16_t *temp_x10, uint16_t *rh_x10);

#endif /* __SHT30_H */
