/**
 * @file led_service.c
 * @brief WS2812 LED 服务任务。
 * @author xemowo (xemowo@qq.com)
 * @version 0.1.1
 * @date 2026-12-10
 *
 * @copyright Copyright (c) 2026
 */

/********************************** (C) COPYRIGHT *******************************
* File Name          : led_service.c
* Description        : WS2812 LED task. UI only posts device/brightness changes;
*                      this task writes the ARGB DMA buffer.
*******************************************************************************/
#include "led_service.h"
#include "debug.h"
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "ws2812.h"

#define LED_COUNT 8

enum
{
    LED_CMD_DEVICE = 1,
    LED_CMD_LEVEL,
    LED_CMD_ALL_OFF,
};

typedef struct
{
    uint8_t type;
    uint8_t dev;
    uint8_t on;
    uint8_t level;
} led_msg_t;

/* 每颗灯的颜色（RGB，最大 8，实际再乘亮度等级 /8），索引 0..7 对应 LED1..LED8 */
static const uint8_t led_rgb[LED_COUNT][3] =
{
    {  8,   0,   0},    /* LED1 - 红   #ff1744 */
    {  8,   2,   0},    /* LED2 - 橙   #ff9100 */
    {  8,   6,   0},    /* LED3 - 黄   #ffea00 */
    {  0,   8,   2},    /* LED4 - 绿   #00e676 */
    {  0,   3,   8},    /* LED5 - 青   #00b0ff */
    {  8,   0,   2},    /* LED6 - 品红 #ff2d95 */
    {  5,   0,   8},    /* LED7 - 紫   #d500f9 */
    {  8,   8,   8},    /* LED8 - 白   #ffffff */
};

/* 逻辑 LED 序号 -> WS2812 链上像素序号（LED5/8、LED6/7 硬件顺序相反） */
static const uint8_t led_pixel_map[LED_COUNT] = { 0, 1, 2, 3, 7, 6, 5, 4 };

static QueueHandle_t led_q;
static uint8_t led_on[LED_COUNT];
static uint8_t led_level = 8;

static void led_apply(uint8_t dev)
{
    uint8_t r = 0, g = 0, b = 0;

    if(led_on[dev])
    {
        r = (uint8_t)(((uint16_t)led_rgb[dev][0] * led_level) / 8U);
        g = (uint8_t)(((uint16_t)led_rgb[dev][1] * led_level) / 8U);
        b = (uint8_t)(((uint16_t)led_rgb[dev][2] * led_level) / 8U);
    }

    WS2812_SetPixel(led_pixel_map[dev], r, g, b);
}

static void led_task(void *arg)
{
    led_msg_t m;
    uint8_t i;

    (void)arg;

    for(i = 0; i < LED_COUNT; i++)
    {
        led_on[i] = 0;
        led_apply(i);
    }

    for(;;)
    {
        if(xQueueReceive(led_q, &m, portMAX_DELAY) == pdPASS)
        {
            switch(m.type)
            {
                case LED_CMD_DEVICE:
                    if(m.dev < LED_COUNT)
                    {
                        led_on[m.dev] = m.on ? 1U : 0U;
                        led_apply(m.dev);
                    }
                    break;

                case LED_CMD_LEVEL:
                    led_level = m.level;
                    for(i = 0; i < LED_COUNT; i++)
                    {
                        led_apply(i);
                    }
                    break;

                case LED_CMD_ALL_OFF:
                    for(i = 0; i < LED_COUNT; i++)
                    {
                        led_on[i] = 0;
                        led_apply(i);
                    }
                    break;

                default:
                    break;
            }
        }
    }
}

void LED_ServiceInit(void)
{
    led_q = xQueueCreate(16, sizeof(led_msg_t));
    if(led_q == NULL)
    {
        printf("LED QUEUE CREATE FAIL\r\n");
        while(1)
        {
        }
    }

    if(xTaskCreate(led_task, "led", 256, NULL, 2, NULL) != pdPASS)
    {
        printf("LED TASK CREATE FAIL\r\n");
    }
}

void LED_SetDevice(uint8_t dev, uint8_t on)
{
    led_msg_t m;

    if((dev >= LED_COUNT) || (led_q == NULL))
    {
        return;
    }

    m.type = LED_CMD_DEVICE;
    m.dev  = dev;
    m.on   = on ? 1U : 0U;
    m.level = 0;
    (void)xQueueSend(led_q, &m, 0);
}

void LED_SetLevel(uint8_t level)
{
    led_msg_t m;

    if(led_q == NULL)
    {
        return;
    }

    m.type  = LED_CMD_LEVEL;
    m.dev   = 0;
    m.on    = 0;
    m.level = level;
    (void)xQueueSend(led_q, &m, 0);
}

void LED_AllOff(void)
{
    led_msg_t m;

    if(led_q == NULL)
    {
        return;
    }

    m.type  = LED_CMD_ALL_OFF;
    m.dev   = 0;
    m.on    = 0;
    m.level = 0;
    (void)xQueueSend(led_q, &m, 0);
}
