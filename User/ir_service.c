/**
 * @file ir_service.c
 * @brief 红外服务任务：HXD 学习/匹配/发送与学习码持久化。
 * @author xemowo (xemowo@qq.com)
 * @version 0.1.1
 * @date 2026-12-10
 *
 * @copyright Copyright (c) 2026
 */

/********************************** (C) COPYRIGHT *******************************
* File Name          : ir_service.c
* Description        : HXD039B2 IR task. UI only posts commands; the task owns
*                      the module, the learned-code buffer and flash persistence.
*******************************************************************************/
#include "ir_service.h"
#include "app_tasks.h"
#include "debug.h"
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "hxd039b2.h"
#include "ir_store.h"
#include <string.h>

#define IR_CODE_LEN         HXD_LEARN_DATA_LEN   /* 230 */
#define IR_ACTIVE_TIMEOUT   pdMS_TO_TICKS(20000) /* 学习/匹配主控超时 */

enum
{
    IR_CMD_LEARN_START = 1,
    IR_CMD_LEARN_STOP,
    IR_CMD_SEND_LEARNED,
    IR_CMD_SEND_RAW,
    IR_CMD_MATCH_START,
    IR_CMD_MATCH_STOP,
};

typedef struct
{
    uint8_t type;
    uint8_t len;
    uint8_t data[16];
} ir_cmd_t;

static QueueHandle_t ir_q;
static uint8_t           learned_buf[IR_CODE_LEN];
static volatile uint16_t learned_len;
static uint8_t           learn_active;
static uint8_t           match_active;
static TickType_t        learn_start;
static TickType_t        match_start;

static void ir_wait_busy(void)
{
    TickType_t t0 = xTaskGetTickCount();

    while(HXD_IsBusy() && ((xTaskGetTickCount() - t0) < pdMS_TO_TICKS(1000)))
    {
        vTaskDelay(pdMS_TO_TICKS(5));
    }
    vTaskDelay(pdMS_TO_TICKS(70));
}

static void ir_handle_cmd(const ir_cmd_t *cmd)
{
    switch(cmd->type)
    {
        case IR_CMD_LEARN_START:
            ir_wait_busy();         /* 上一条红外发完再进学习 */
            HXD_LearnStop();
            HXD_LearnStart();
            learn_active = 1;
            learn_start  = xTaskGetTickCount();
            UI_Post(UI_EVT_IR_LEARN, 0, 0, 0);      /* 学习中 */
            break;

        case IR_CMD_LEARN_STOP:
            HXD_LearnStop();
            learn_active = 0;
            break;

        case IR_CMD_SEND_LEARNED:
        {
            uint8_t tx[IR_CODE_LEN + 1];
            uint16_t i;
            uint16_t n;

            n = learned_len;
            if(n == IR_CODE_LEN)
            {
                tx[0] = 0x30;
                tx[1] = 0x03;
                for(i = 1; i < IR_CODE_LEN; i++)
                {
                    tx[i + 1] = learned_buf[i];
                }
            }

            if(n == IR_CODE_LEN)
            {
                ir_wait_busy();
                if(HXD_SendBytes(tx, (uint8_t)(IR_CODE_LEN + 1)))
                {
                    UI_Post(UI_EVT_IR_SEND, 1, 0, 0);
                }
                else
                {
                    UI_Post(UI_EVT_IR_SEND, 0, 0, 0);
                }
            }
            else
            {
                UI_Post(UI_EVT_IR_SEND, 0, 0, 0);
            }
            break;
        }

        case IR_CMD_SEND_RAW:
            ir_wait_busy();
            if(HXD_SendBytes(cmd->data, cmd->len))
            {
                UI_Post(UI_EVT_IR_SEND, 1, 0, 0);
            }
            else
            {
                UI_Post(UI_EVT_IR_SEND, 0, 0, 0);
            }
            break;

        case IR_CMD_MATCH_START:
            ir_wait_busy();
            HXD_MatchStop();
            HXD_MatchStart();
            match_active = 1;
            match_start  = xTaskGetTickCount();
            UI_Post(UI_EVT_IR_MATCH, 0, 0, 0);      /* 匹配中 */
            break;

        case IR_CMD_MATCH_STOP:
            HXD_MatchStop();
            match_active = 0;
            break;

        default:
            break;
    }
}

static void ir_poll_learn(void)
{
    uint8_t st = HXD_LearnStatus();

    if(st == 1)
    {
        uint8_t  code[IR_CODE_LEN];
        uint16_t i;
        uint8_t  ok;

        for(i = 0; i < IR_CODE_LEN; i++)
        {
            code[i] = HXD_LearnDataGet(i);
        }

        HXD_LearnStop();
        learn_active = 0;

        memcpy(learned_buf, code, IR_CODE_LEN);
        learned_len = IR_CODE_LEN;

        ok = IR_StoreSave(code, IR_CODE_LEN);
        printf("IR SAVE %s st=%u\r\n", ok ? "OK" : "FAIL",
               (unsigned)IR_StoreLastStatus());

        UI_Post(UI_EVT_IR_LEARN, 1, IR_CODE_LEN, 0);
    }
    else if((st == 2) || ((xTaskGetTickCount() - learn_start) >= IR_ACTIVE_TIMEOUT))
    {
        HXD_LearnStop();
        learn_active = 0;
        UI_Post(UI_EVT_IR_LEARN, 2, 0, 0);
    }
}

static void ir_poll_match(void)
{
    uint8_t st = HXD_MatchStatus();

    if(st == 1)
    {
        uint16_t idx = HXD_MatchIndex();

        HXD_MatchStop();
        match_active = 0;
        UI_Post(UI_EVT_IR_MATCH, 1, (int32_t)idx, 0);
    }
    else if((st == 2) || (st == 3) ||
            ((xTaskGetTickCount() - match_start) >= IR_ACTIVE_TIMEOUT))
    {
        HXD_MatchStop();
        match_active = 0;
        UI_Post(UI_EVT_IR_MATCH, 3, 0, 0);
    }
}

static void ir_task(void *arg)
{
    ir_cmd_t cmd;

    (void)arg;

    for(;;)
    {
        if(xQueueReceive(ir_q, &cmd, pdMS_TO_TICKS(50)) == pdPASS)
        {
            ir_handle_cmd(&cmd);
        }

        if(learn_active)
        {
            ir_poll_learn();
        }

        if(match_active)
        {
            ir_poll_match();
        }
    }
}

void IR_ServiceInit(void)
{
    ir_q = xQueueCreate(8, sizeof(ir_cmd_t));

    if(ir_q == NULL)
    {
        printf("IR QUEUE CREATE FAIL\r\n");
        while(1)
        {
        }
    }

    {
        uint16_t n = 0;

        learned_len = 0;
        if(IR_StoreLoad(learned_buf, &n))
        {
            learned_len = n;
        }
    }

    if(xTaskCreate(ir_task, "ir", 640, NULL, 4, NULL) != pdPASS)
    {
        printf("IR TASK CREATE FAIL\r\n");
    }
}

void IR_RequestLearnStart(void)
{
    ir_cmd_t c = { .type = IR_CMD_LEARN_START };
    (void)xQueueSend(ir_q, &c, 0);
}

void IR_RequestLearnStop(void)
{
    ir_cmd_t c = { .type = IR_CMD_LEARN_STOP };
    (void)xQueueSend(ir_q, &c, 0);
}

void IR_RequestSendLearned(void)
{
    ir_cmd_t c = { .type = IR_CMD_SEND_LEARNED };
    (void)xQueueSend(ir_q, &c, 0);
}

void IR_RequestSendRaw(const uint8_t *data, uint8_t len)
{
    ir_cmd_t c;

    if((data == NULL) || (len == 0U) || (len > sizeof(c.data)))
    {
        return;
    }

    c.type = IR_CMD_SEND_RAW;
    c.len  = len;
    memcpy(c.data, data, len);
    (void)xQueueSend(ir_q, &c, 0);
}

void IR_RequestMatchStart(void)
{
    ir_cmd_t c = { .type = IR_CMD_MATCH_START };
    (void)xQueueSend(ir_q, &c, 0);
}

void IR_RequestMatchStop(void)
{
    ir_cmd_t c = { .type = IR_CMD_MATCH_STOP };
    (void)xQueueSend(ir_q, &c, 0);
}

uint8_t IR_HasLearnedCode(void)
{
    return (learned_len == IR_CODE_LEN) ? 1U : 0U;
}

uint16_t IR_GetLearnedCode(uint8_t *buf, uint16_t maxlen)
{
    uint16_t n;

    if((buf == NULL) || (maxlen == 0U))
    {
        return 0;
    }

    n = learned_len;
    if(n > maxlen)
    {
        n = maxlen;
    }
    memcpy(buf, learned_buf, n);

    return n;
}
