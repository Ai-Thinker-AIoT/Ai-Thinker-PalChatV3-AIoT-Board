/**
 * @file app_tasks.c
 * @brief 应用任务与 UI 事件队列（蜂鸣器/按键/SHT30/维护任务）。
 * @author xemowo (xemowo@qq.com)
 * @version 0.1.1
 * @date 2026-12-10
 *
 * @copyright Copyright (c) 2026
 */

/********************************** (C) COPYRIGHT *******************************
* File Name          : app_tasks.c
* Description        : Beeper / SHT30 / housekeeping tasks and the UI event queue.
*******************************************************************************/
#include "app_tasks.h"
#include "debug.h"
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "buzzer.h"
#include "sht30.h"
#include "key.h"
#include "rtc_clock.h"
#include "sys_info.h"

#define KEY_SCAN_MS       2U
#define KEY_DEBOUNCE_CNT  3U

static QueueHandle_t q_ui;
static QueueHandle_t q_beep;

typedef struct
{
    uint16_t freq;
    uint16_t ms;
    uint8_t  melody;
} beep_msg_t;

/*********************************************************************
 * @fn      UI_Post / UI_Receive
 *
 * @brief   UI 事件队列（其他任务 -> UI 任务，不直接碰 LVGL）。
 */
void UI_Post(uint8_t type, int32_t a, int32_t b, int32_t c)
{
    ui_evt_t e;

    if(q_ui == NULL)
    {
        return;
    }

    e.type = type;
    e.a = a;
    e.b = b;
    e.c = c;
    (void)xQueueSend(q_ui, &e, 0);
}

uint8_t UI_Receive(ui_evt_t *evt)
{
    if((q_ui == NULL) || (evt == NULL))
    {
        return 0;
    }
    return (xQueueReceive(q_ui, evt, 0) == pdPASS) ? 1U : 0U;
}

/*********************************************************************
 * @fn      Beep_Request / Beep_Melody
 *
 * @brief   蜂鸣器任务请求（不阻塞调用者）。
 */
void Beep_Request(uint16_t freq, uint16_t ms)
{
    beep_msg_t m;

    if(q_beep == NULL)
    {
        return;
    }

    m.freq = freq;
    m.ms = ms;
    m.melody = 0;
    (void)xQueueSend(q_beep, &m, 0);
}

void Beep_Melody(void)
{
    beep_msg_t m;

    if(q_beep == NULL)
    {
        return;
    }

    m.freq = 0;
    m.ms = 0;
    m.melody = 1;
    (void)xQueueSend(q_beep, &m, 0);
}

/*********************************************************************
 * @fn      beep_task
 *
 * @brief   蜂鸣器任务：从队列取请求并驱动 PB9。
 */
static void beep_task(void *arg)
{
    beep_msg_t m;

    (void)arg;

    for(;;)
    {
        if(xQueueReceive(q_beep, &m, portMAX_DELAY) == pdPASS)
        {
            if(m.melody)
            {
                BUZZ_StartupMelody();
            }
            else
            {
                BUZZ_Tone(m.freq, m.ms);
            }
        }
    }
}

/*********************************************************************
 * @fn      key_task
 *
 * @brief   5ms 扫描 8 键，去抖后把 changed/stable 位图发 UI 队列。
 */
static void key_task(void *arg)
{
    uint8_t raw, last_raw = 0, stable = 0, debounce = 0;

    (void)arg;

    for(;;)
    {
        raw = KEY_ReadRaw();

        if(raw == last_raw)
        {
            if(debounce < KEY_DEBOUNCE_CNT)
            {
                debounce++;
            }
        }
        else
        {
            last_raw = raw;
            debounce = 0;
        }

        if((debounce >= KEY_DEBOUNCE_CNT) && (raw != stable))
        {
            uint8_t changed = (uint8_t)(raw ^ stable);

            stable = raw;
            UI_Post(UI_EVT_KEY, (int32_t)changed, (int32_t)stable, 0);
        }

        vTaskDelay(pdMS_TO_TICKS(KEY_SCAN_MS));
    }
}

/*********************************************************************
 * @fn      sensor_task
 *
 * @brief   每 2 秒读一次 SHT30，结果发 UI 队列。
 */
static void sensor_task(void *arg)
{
    int16_t  temp;
    uint16_t rh;

    (void)arg;

    for(;;)
    {
        if(SHT30_Read(&temp, &rh) == 0)
        {
            UI_Post(UI_EVT_SENSOR, temp, (int32_t)rh, 0);
        }

        vTaskDelay(pdMS_TO_TICKS(2000));
    }
}

/*********************************************************************
 * @fn      house_task
 *
 * @brief   200ms 周期：CH/M64 状态；1 秒：RTC；1 秒：刷新电压/温度缓存。
 */
static void house_task(void *arg)
{
    rtc_datetime_t dt;
    uint8_t  last_mode = 0xFF;
    uint32_t cnt = 0;

    (void)arg;

    for(;;)
    {
        uint8_t mode = GPIO_ReadInputDataBit(GPIOA, GPIO_Pin_8) ? 1U : 0U;

        if(mode != last_mode)
        {
            last_mode = mode;
            UI_Post(UI_EVT_MODE, mode, 0, 0);
        }

        if((cnt % 5U) == 0U)
        {
            RTC_ClockGet(&dt);
            UI_Post(UI_EVT_TIME,
                    dt.hour,
                    dt.minute,
                    (int32_t)dt.weekday |
                    ((int32_t)dt.month << 8) |
                    ((int32_t)dt.day << 16) |
                    ((int32_t)dt.second << 24));

            SysInfo_UpdateCache();
        }

        cnt++;
        vTaskDelay(pdMS_TO_TICKS(200));
    }
}

/*********************************************************************
 * @fn      AppTasks_Init
 *
 * @brief   创建 UI 事件队列、蜂鸣器/传感器/维护任务。
 */
void AppTasks_Init(void)
{
    q_ui   = xQueueCreate(32, sizeof(ui_evt_t));
    q_beep = xQueueCreate(8, sizeof(beep_msg_t));

    if((q_ui == NULL) || (q_beep == NULL))
    {
        printf("QUEUE CREATE FAIL\r\n");
        while(1)
        {
        }
    }

    if((xTaskCreate(beep_task,   "beep",   256, NULL, 6, NULL) != pdPASS) ||
       (xTaskCreate(key_task,    "key",    256, NULL, 6, NULL) != pdPASS) ||
       (xTaskCreate(sensor_task, "sensor", 256, NULL, 2, NULL) != pdPASS) ||
       (xTaskCreate(house_task,  "house",  384, NULL, 1, NULL) != pdPASS))
    {
        printf("SERVICE TASK CREATE FAIL\r\n");
    }
}
