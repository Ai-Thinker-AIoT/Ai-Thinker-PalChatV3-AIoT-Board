/**
 * @file lv_port.h
 * @brief LVGL tick 源接口。
 * @author xemowo (xemowo@qq.com)
 * @version 0.1.1
 * @date 2026-12-10
 *
 * @copyright Copyright (c) 2026
 */

/********************************** (C) COPYRIGHT *******************************
* File Name          : lv_port.h
* Description        : LVGL tick source (TIM6 1ms interrupt).
*******************************************************************************/
#ifndef __LV_PORT_H
#define __LV_PORT_H

#include <stdint.h>

void lv_port_tick_init(void);
uint32_t lv_port_tick_get_ms(void);

#endif /* __LV_PORT_H */
