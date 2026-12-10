/**
 * @file ir_store.h
 * @brief 红外学习码 Flash 存储接口。
 * @author xemowo (xemowo@qq.com)
 * @version 0.1.1
 * @date 2026-12-10
 *
 * @copyright Copyright (c) 2026
 */

/********************************** (C) COPYRIGHT *******************************
* File Name          : ir_store.h
* Description        : Persist learned IR code in the last 4K flash sector.
*******************************************************************************/
#ifndef __IR_STORE_H
#define __IR_STORE_H

#include <stdint.h>

uint8_t IR_StoreLoad(uint8_t *buf, uint16_t *len);
uint8_t IR_StoreSave(const uint8_t *buf, uint16_t len);
uint8_t IR_StoreLastStatus(void);

#endif /* __IR_STORE_H */
