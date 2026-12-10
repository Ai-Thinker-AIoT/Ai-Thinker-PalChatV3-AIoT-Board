/**
 * @file ir_store.c
 * @brief 红外学习码 Flash 存储。
 * @author xemowo (xemowo@qq.com)
 * @version 0.1.1
 * @date 2026-12-10
 *
 * @copyright Copyright (c) 2026
 */

/********************************** (C) COPYRIGHT *******************************
* File Name          : ir_store.c
* Description        : Persist learned IR code in the last 4K flash sector.
*
* Flash 布局：Link.ld 把 FLASH 限制在 508K（512K 零等待 Flash 的最后一页
* 留给红外码），存储地址 0x0807F000；掉电/复位后自动读回。
*******************************************************************************/
#include "ir_store.h"
#include "ch32v4x7_flash.h"
#include <string.h>

#define IR_STORE_ADDR   (0x08000000UL + 0x7F000UL)  /* 512K Flash 的最后一个 4K 页 */
#define IR_MAGIC        0x49524C31UL                /* 学习码标记 */
#define IR_MAX_LEN      230U
#define IR_PAGE_SIZE    0x1000U             /* 4K 页 */
#define IR_BUF_WORDS    64U                 /* 256B：FLASH_ROM_WRITE 的最小页 */

/*********************************************************************
 * @fn      ir_checksum
 *
 * @brief   学习码简单校验和。
 */
static FLASH_Status ir_last_status = FLASH_COMPLETE;

static uint16_t ir_checksum(const uint8_t *buf, uint16_t len)
{
    uint16_t sum = 0;
    uint16_t i;

    for(i = 0; i < len; i++)
    {
        sum = (uint16_t)(sum + buf[i]);
    }
    return sum;
}

/*********************************************************************
 * @fn      IR_StoreLoad
 *
 * @brief   从 Flash 读回学习码；成功返回 1。
 */
uint8_t IR_StoreLoad(uint8_t *buf, uint16_t *len)
{
    const uint32_t *hdr = (const uint32_t *)IR_STORE_ADDR;
    const uint8_t  *data = (const uint8_t *)(IR_STORE_ADDR + 8U);
    uint32_t magic = hdr[0];
    uint32_t info  = hdr[1];
    uint16_t n = (uint16_t)(info & 0xFFFFU);
    uint16_t cs = (uint16_t)(info >> 16);

    if(magic != IR_MAGIC || n == 0U || n > IR_MAX_LEN)
    {
        return 0;
    }
    if(ir_checksum(data, n) != cs)
    {
        return 0;
    }

    memcpy(buf, data, n);
    *len = n;
    return 1;
}

/*********************************************************************
 * @fn      IR_StoreSave
 *
 * @brief   把学习码写入 Flash（先擦 4K 扇区）；成功返回 1。
 */
uint8_t IR_StoreSave(const uint8_t *buf, uint16_t len)
{
    uint32_t words[IR_BUF_WORDS];
    FLASH_Status st;
    uint16_t cs;
    uint32_t mstatus;

    if(buf == NULL || len == 0U || len > IR_MAX_LEN)
    {
        return 0;
    }

    memset(words, 0xFF, sizeof(words));
    words[0] = IR_MAGIC;
    cs = ir_checksum(buf, len);
    words[1] = (uint32_t)len | ((uint32_t)cs << 16);
    memcpy(&words[2], buf, len);

    /* 保存当前 mstatus，只关 MIE，结束后恢复原状态（不要无条件开中断） */
    __asm volatile("csrr %0, mstatus" : "=r"(mstatus) :: "memory");
    __asm volatile("csrw mstatus, %0" :: "r"(0x1800u) : "memory");

    /* V4x7 双模式 Flash：用 ROM_ERASE/ROM_WRITE，老 FPEC 页接口不可靠 */
    st = FLASH_ROM_ERASE(IR_STORE_ADDR, IR_PAGE_SIZE);
    if(st == FLASH_COMPLETE)
    {
        st = FLASH_ROM_WRITE(IR_STORE_ADDR, words, (uint32_t)sizeof(words));
    }

    /* 读回校验：擦写状态可能返回 COMPLETE 但实际没写进去 */
    if(st == FLASH_COMPLETE)
    {
        const uint32_t *hdr  = (const uint32_t *)IR_STORE_ADDR;
        const uint8_t  *data = (const uint8_t *)(IR_STORE_ADDR + 8U);
        uint16_t n  = (uint16_t)(hdr[1] & 0xFFFFU);
        uint16_t vcs = (uint16_t)(hdr[1] >> 16);

        if((hdr[0] != IR_MAGIC) || (n != len) || (ir_checksum(data, n) != vcs))
        {
            st = (FLASH_Status)0xFC;   /* 自定义：读回校验失败 */
        }
    }

    ir_last_status = st;

    __asm volatile("csrw mstatus, %0" :: "r"(mstatus) : "memory");
    __asm volatile("fence.i" ::: "memory");

    return (st == FLASH_COMPLETE) ? 1U : 0U;
}

uint8_t IR_StoreLastStatus(void)
{
    return (uint8_t)ir_last_status;
}

