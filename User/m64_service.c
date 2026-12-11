/**
 * @file m64_service.c
 * @brief M64 AI 模组串口协议（UART-MCP，USART3 PB10/PB11，115200 8N1）。
 * @author xemowo (xemowo@qq.com)
 * @version 0.1.0
 * @date 2026-12-11
 *
 * @copyright Copyright (c) 2026
 */

/********************************** (C) COPYRIGHT *******************************
* File Name          : m64_service.c
* Description        : Ai-M64 UART-MCP bridge.
*
* 接线：PB10(USART3_TX) -> M64 RX，PB11(USART3_RX) <- M64 TX，115200 8N1。
* 协议：M64 下发 mcp_set/mcp_check，CH32 回复
*       mcp-responsive {"role":"MCU","msgType":"status","data":"true|false"}
* 每条指令以 \r\n 结尾。
*******************************************************************************/
#include "m64_service.h"
#include "ch32v4x7.h"
#include "app_control.h"
#include "debug.h"

#include <stdio.h>
#include <string.h>

#define M64_USART            USART3
#define M64_BAUD             115200U
#define M64_RX_RING          512U
#define M64_RX_MASK          (M64_RX_RING - 1U)
#define M64_LINE_MAX         256U

/* USART3 RX 环形缓冲：ISR 写 head，app 任务读 tail */
static volatile uint8_t  s_rx_ring[M64_RX_RING];
static volatile uint16_t s_rx_head;
static volatile uint16_t s_rx_tail;

static char     s_line[M64_LINE_MAX];
static uint16_t s_line_len;
static uint8_t  s_line_drop;    /* 单行过长，丢弃到下一个换行 */

/*********************************************************************
 * @fn      m64_rx_push
 *
 * @brief   把 ISR 收到的一个字节放入环形缓冲；满了丢新字节。
 *
 * @param   b - 字节
 */
static void m64_rx_push(uint8_t b)
{
    uint16_t next = (uint16_t)((s_rx_head + 1U) & M64_RX_MASK);

    if(next != s_rx_tail)
    {
        s_rx_ring[s_rx_head] = b;
        s_rx_head = next;
    }
}

/*********************************************************************
 * @fn      m64_write
 *
 * @brief   阻塞发送一段字节（带超时保护），仅由 app 任务/初始化调用。
 *
 * @param   buf - 数据
 * @param   len - 长度
 */
static void m64_write(const char *buf, uint16_t len)
{
    uint32_t guard;
    uint16_t i;

    if(buf == NULL)
    {
        return;
    }

    for(i = 0; i < len; i++)
    {
        guard = 400000U;
        while((USART_GetFlagStatus(M64_USART, USART_FLAG_TXE) == RESET) && (--guard != 0U))
        {
        }
        if(guard == 0U)
        {
            return;
        }
        USART_SendData(M64_USART, (uint8_t)buf[i]);
    }

    guard = 400000U;
    while((USART_GetFlagStatus(M64_USART, USART_FLAG_TC) == RESET) && (--guard != 0U))
    {
    }
}

/*********************************************************************
 * @fn      m64_send_status
 *
 * @brief   回复 mcp-responsive，ok=1 回 "true"，否则回 "false"。
 *
 * @param   ok - 执行结果
 */
static void m64_send_status(uint8_t ok)
{
    static const char ok_line[] =
        "mcp-responsive {\"role\":\"MCU\",\"msgType\":\"status\",\"data\":\"true\"}\r\n";
    static const char fail_line[] =
        "mcp-responsive {\"role\":\"MCU\",\"msgType\":\"status\",\"data\":\"false\"}\r\n";

    if(ok)
    {
        m64_write(ok_line, (uint16_t)(sizeof(ok_line) - 1U));
    }
    else
    {
        m64_write(fail_line, (uint16_t)(sizeof(fail_line) - 1U));
    }

    printf("M64 TX %s\r\n", ok ? "true" : "false");
}

/*********************************************************************
 * @fn      m64_json_value
 *
 * @brief   在 JSON 行里找 "key" 对应的值起点，允许冒号两侧有空格。
 *
 * @param   line - JSON 文本
 *          key  - 带双引号的键，如 "\"tools\""
 *
 * @return  值的首字符指针；找不到返回 NULL
 */
static const char *m64_json_value(const char *line, const char *key)
{
    const char *p = line;
    size_t klen = strlen(key);

    while((p = strstr(p, key)) != NULL)
    {
        const char *q = p + klen;

        while((*q == ' ') || (*q == '\t'))
        {
            q++;
        }

        if(*q == ':')
        {
            q++;
            while((*q == ' ') || (*q == '\t'))
            {
                q++;
            }
            return q;
        }

        p = q;
    }

    return NULL;
}

/*********************************************************************
 * @fn      m64_json_is
 *
 * @brief   判断 "key" 的值是否以指定字符串开头（用于字符串/布尔值）。
 *
 * @param   line  - JSON 文本
 *          key   - 带双引号的键
 *          value - 期望值，如 "\"light\"" 或 "true"
 *
 * @return  1=匹配，0=不匹配
 */
static uint8_t m64_json_is(const char *line, const char *key, const char *value)
{
    const char *p = m64_json_value(line, key);
    size_t n = strlen(value);

    if(p == NULL)
    {
        return 0;
    }

    return (strncmp(p, value, n) == 0) ? 1U : 0U;
}

/*********************************************************************
 * @fn      m64_handle_line
 *
 * @brief   处理一行完整 JSON：mcp_set/mcp_check -> 控制灯并回复。
 */
static void m64_handle_line(void)
{
    uint8_t is_set;
    uint8_t is_check;
    uint8_t parsed = 0;
    uint8_t on = 0;

    is_set   = m64_json_is(s_line, "\"msgType\"", "\"mcp_set\"");
    is_check = m64_json_is(s_line, "\"msgType\"", "\"mcp_check\"");

    if(!is_set && !is_check)
    {
        /* mcp-mode 应答等状态行只打印，避免 MCP Text 字幕刷屏 */
        if(m64_json_is(s_line, "\"msgType\"", "\"mcp-mode\""))
        {
            printf("M64 RX %s\r\n", s_line);
        }
        return;
    }

    printf("M64 RX %s\r\n", s_line);

    /* 当前只实现 light 工具；未知工具按失败回复，避免 AI 端等到 5 秒超时 */
    if(!m64_json_is(s_line, "\"tools\"", "\"light\""))
    {
        m64_send_status(0);
        return;
    }

    /* 查询指令：直接回当前灯状态 */
    if(is_check)
    {
        m64_send_status(App_GetDevice(0));
        return;
    }

    if(m64_json_is(s_line, "\"cmd\"", "\"on\""))
    {
        on = 1U;
        parsed = 1U;
    }
    else if(m64_json_is(s_line, "\"cmd\"", "\"off\""))
    {
        on = 0U;
        parsed = 1U;
    }
    else if(m64_json_is(s_line, "\"enabled\"", "true"))
    {
        on = 1U;
        parsed = 1U;
    }
    else if(m64_json_is(s_line, "\"enabled\"", "false"))
    {
        on = 0U;
        parsed = 1U;
    }

    if(!parsed)
    {
        m64_send_status(0);
        return;
    }

    App_SetDevice(0U, on);      /* 灯 RGB + 屏幕反馈动画 + 蜂鸣 */
    m64_send_status(1);
}

/*********************************************************************
 * @fn      USART3_IRQHandler
 *
 * @brief   USART3 RX 中断：只收字节进环形缓冲，解析放在 app 任务。
 */
void __attribute__((interrupt("WCH-Interrupt-fast"))) USART3_IRQHandler(void)
{
    if(USART_GetITStatus(M64_USART, USART_IT_RXNE) != RESET)
    {
        m64_rx_push((uint8_t)USART_ReceiveData(M64_USART));
    }

    if(USART_GetFlagStatus(M64_USART, USART_FLAG_ORE) != RESET)
    {
        (void)USART_ReceiveData(M64_USART);
    }
}

/*********************************************************************
 * @fn      M64_Init
 *
 * @brief   USART3 PB10(TX)/PB11(RX) 115200 8N1，开 RXNE 中断。
 */
void M64_Init(void)
{
    GPIO_InitTypeDef gpio = {0};
    USART_InitTypeDef usart = {0};

    RCC_PB1PeriphClockCmd(RCC_PB1Periph_USART3, ENABLE);
    RCC_PB2PeriphClockCmd(RCC_PB2Periph_GPIOB, ENABLE);

    /* PB10: USART3_TX -> M64 RX */
    gpio.GPIO_Pin   = GPIO_Pin_10;
    gpio.GPIO_Mode  = GPIO_Mode_AF_PP;
    gpio.GPIO_Speed = GPIO_Speed_High;
    GPIO_Init(GPIOB, &gpio);

    /* PB11: USART3_RX <- M64 TX */
    gpio.GPIO_Pin  = GPIO_Pin_11;
    gpio.GPIO_Mode = GPIO_Mode_IN_FLOATING;
    GPIO_Init(GPIOB, &gpio);

    usart.USART_BaudRate            = M64_BAUD;
    usart.USART_WordLength          = USART_WordLength_8b;
    usart.USART_StopBits            = USART_StopBits_1;
    usart.USART_Parity              = USART_Parity_No;
    usart.USART_Mode                = USART_Mode_Tx | USART_Mode_Rx;
    usart.USART_HardwareFlowControl = USART_HardwareFlowControl_None;
    USART_Init(M64_USART, &usart);
    USART_Cmd(M64_USART, ENABLE);

    while(USART_GetFlagStatus(M64_USART, USART_FLAG_RXNE) != RESET)
    {
        (void)USART_ReceiveData(M64_USART);
    }

    s_rx_head = 0;
    s_rx_tail = 0;
    s_line_len = 0;
    s_line_drop = 0;

    USART_ITConfig(M64_USART, USART_IT_RXNE, ENABLE);
    NVIC_SetPriority(USART3_IRQn, 3);
    NVIC_EnableIRQ(USART3_IRQn);
}

/*********************************************************************
 * @fn      M64_NotifyMode
 *
 * @brief   拨动开关切换时发送 mcp-mode：切到 CH32 发 1（MCP 路径），
 *          切到 M64 发 0（M64 本地路径）。
 *
 * @param   m64_mode - 0=CH32 模式，1=M64 模式
 */
void M64_NotifyMode(uint8_t m64_mode)
{
    char buf[20];
    int n;
    uint8_t mode = (m64_mode != 0U) ? 0U : 1U;

    n = snprintf(buf, sizeof(buf), "mcp-mode %u\r\n", (unsigned)mode);
    if(n > 0)
    {
        m64_write(buf, (uint16_t)n);
    }

    printf("M64 MODE %u (%s)\r\n", (unsigned)mode, (m64_mode != 0U) ? "M64" : "CH32");
}

/*********************************************************************
 * @fn      M64_Poll
 *
 * @brief   从 RX 环形缓冲取字节拼行，遇到 \n 交给协议处理（app 任务调用）。
 */
void M64_Poll(void)
{
    while(s_rx_tail != s_rx_head)
    {
        uint8_t b = s_rx_ring[s_rx_tail];

        s_rx_tail = (uint16_t)((s_rx_tail + 1U) & M64_RX_MASK);

        if(b == (uint8_t)'\n')
        {
            while((s_line_len > 0U) && (s_line[s_line_len - 1U] == '\r'))
            {
                s_line_len--;
            }

            if(!s_line_drop && (s_line_len > 0U))
            {
                s_line[s_line_len] = '\0';
                m64_handle_line();
            }

            s_line_len = 0;
            s_line_drop = 0;
        }
        else if(s_line_len < (M64_LINE_MAX - 1U))
        {
            s_line[s_line_len] = (char)b;
            s_line_len++;
        }
        else
        {
            s_line_drop = 1;    /* 超长行丢弃到换行，避免截断后误解析 */
        }
    }
}
