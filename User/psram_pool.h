/**
 * @file psram_pool.h
 * @brief CH32V467RET 内置 4MB PSRAM 初始化与自检接口。
 * @author xemowo (xemowo@qq.com)
 * @version 0.1.1
 * @date 2026-12-10
 *
 * @copyright Copyright (c) 2026
 */

#ifndef __PSRAM_POOL_H
#define __PSRAM_POOL_H

#include <stdint.h>

uint8_t PSRAM_InitAndTest(void);

#endif /* __PSRAM_POOL_H */
