/**
 * @file led_service.h
 * @brief WS2812 LED 服务接口。
 * @author xemowo (xemowo@qq.com)
 * @version 0.1.1
 * @date 2026-12-10
 *
 * @copyright Copyright (c) 2026
 */

/********************************** (C) COPYRIGHT *******************************
* File Name          : led_service.h
* Description        : WS2812 LED task (8 device LEDs, brightness).
*******************************************************************************/
#ifndef __LED_SERVICE_H
#define __LED_SERVICE_H

#include <stdint.h>

void LED_ServiceInit(void);
void LED_SetDevice(uint8_t dev, uint8_t on);
void LED_SetLevel(uint8_t level);
void LED_AllOff(void);

#endif /* __LED_SERVICE_H */
