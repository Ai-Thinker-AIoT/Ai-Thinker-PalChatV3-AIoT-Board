/**
 * @file app_tasks.h
 * @brief 应用任务与 UI 事件队列接口。
 * @author xemowo (xemowo@qq.com)
 * @version 0.1.1
 * @date 2026-12-10
 *
 * @copyright Copyright (c) 2026
 */

/********************************** (C) COPYRIGHT *******************************
* File Name          : app_tasks.h
* Description        : UI event queue + beeper/sensor/housekeeping tasks.
*******************************************************************************/
#ifndef __APP_TASKS_H
#define __APP_TASKS_H

#include <stdint.h>

typedef enum
{
    UI_EVT_SENSOR = 1,      /* a=temp_x10, b=rh_x10 */
    UI_EVT_TIME,            /* a=hour, b=minute, c=weekday|month<<8|day<<16 */
    UI_EVT_MODE,            /* a=0 CH32 / 1 M64 */
    UI_EVT_IR_LEARN,        /* a=0 learning, 1 done, 2 timeout */
    UI_EVT_IR_SEND,         /* a=1 ok */
    UI_EVT_IR_MATCH,        /* a=status, b=match index */
    UI_EVT_KEY,             /* a=changed bits, b=stable bits */
} ui_evt_type_t;

typedef struct
{
    uint8_t type;
    int32_t a;
    int32_t b;
    int32_t c;
} ui_evt_t;

void    AppTasks_Init(void);
void    UI_Post(uint8_t type, int32_t a, int32_t b, int32_t c);
uint8_t UI_Receive(ui_evt_t *evt);

void    Beep_Request(uint16_t freq, uint16_t ms);
void    Beep_Melody(void);

#endif /* __APP_TASKS_H */
