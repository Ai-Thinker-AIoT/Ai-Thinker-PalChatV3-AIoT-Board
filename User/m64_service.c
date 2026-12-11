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
#include "settings_menu.h"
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
static uint8_t  s_last_notified_mode = 0xFF;    /* 上次发给 M64 的 mcp-mode 值 */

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
 * @fn      m64_json_string
 *
 * @brief   取 JSON 字符串值到缓冲（去引号），允许冒号两侧有空格。
 *
 * @param   line - JSON 文本
 *          key  - 带双引号的键
 *          out  - 输出缓冲
 *          size - 缓冲长度
 *
 * @return  1=解析成功，0=没有该键或格式不对
 */
static uint8_t m64_json_string(const char *line, const char *key, char *out, uint16_t size)
{
    const char *p = m64_json_value(line, key);
    uint16_t n = 0;

    if((p == NULL) || (out == NULL) || (size == 0U) || (*p != '"'))
    {
        return 0;
    }

    p++;
    while((*p != '\0') && (*p != '"'))
    {
        if(n < (size - 1U))
        {
            out[n] = *p;
            n++;
        }
        p++;
    }
    out[n] = '\0';

    return (*p == '"') ? 1U : 0U;
}

/*********************************************************************
 * @fn      m64_json_uint
 *
 * @brief   取 JSON 非负整数值。
 *
 * @param   line - JSON 文本
 *          key  - 带双引号的键
 *          out  - 输出数值
 *
 * @return  1=解析成功，0=没有该键或不是数字
 */
static uint8_t m64_json_uint(const char *line, const char *key, uint16_t *out)
{
    const char *p = m64_json_value(line, key);
    const char *start;
    uint32_t v = 0;

    if((p == NULL) || (out == NULL))
    {
        return 0;
    }

    start = p;
    while((*p >= '0') && (*p <= '9'))
    {
        v = (v * 10U) + (uint32_t)(*p - '0');
        if(v > 0xFFFFU)
        {
            v = 0xFFFFU;
        }
        p++;
    }

    if(p == start)
    {
        return 0;
    }

    *out = (uint16_t)v;
    return 1;
}

/*********************************************************************
 * @fn      m64_tool_to_dev
 *
 * @brief   M64 工具名 -> 屏幕设备索引。
 *
 * @param   tool - 工具名
 *
 * @return  0..7；未知工具返回 -1
 */
static int8_t m64_tool_to_dev(const char *tool)
{
    static const char *const names[8] =
    {
        "light", "fan", "curtain", "door_lock",
        "tv", "robot_vacuum", "socket", "toilet"
    };
    uint8_t i;

    for(i = 0U; i < 8U; i++)
    {
        if(strcmp(tool, names[i]) == 0)
        {
            return (int8_t)i;
        }
    }

    return -1;
}

/*********************************************************************
 * @fn      m64_action_to_state
 *
 * @brief   动作名 -> 开关状态。
 *
 * @param   action - on/off/open/close/start/stop/seat_open/seat_close
 *          on     - 输出 1=开，0=关
 *
 * @return  1=认识该动作，0=不支持
 */
static uint8_t m64_action_to_state(const char *action, uint8_t *on)
{
    if((strcmp(action, "on") == 0) || (strcmp(action, "open") == 0) ||
       (strcmp(action, "start") == 0) || (strcmp(action, "seat_open") == 0))
    {
        *on = 1U;
        return 1;
    }

    if((strcmp(action, "off") == 0) || (strcmp(action, "close") == 0) ||
       (strcmp(action, "stop") == 0) || (strcmp(action, "seat_close") == 0))
    {
        *on = 0U;
        return 1;
    }

    return 0;
}

/*********************************************************************
 * @fn      m64_cmd_id_to_state
 *
 * @brief   7014 命令 ID -> 设备与开关状态（只映射本板 8 个设备）。
 *
 * @param   cmd_id - 7014 命令 ID
 *          dev    - 输出设备索引
 *          on     - 输出 1=开，0=关
 *
 * @return  1=已映射，0=不是本板设备命令
 */
static uint8_t m64_cmd_id_to_state(uint16_t cmd_id, uint8_t *dev, uint8_t *on)
{
    switch(cmd_id)
    {
        case 2U:  *dev = 0U; *on = 1U; return 1;   /* light on */
        case 3U:  *dev = 0U; *on = 0U; return 1;   /* light off */
        case 10U: *dev = 1U; *on = 1U; return 1;   /* fan on */
        case 11U: *dev = 1U; *on = 0U; return 1;   /* fan off */
        case 16U: *dev = 2U; *on = 1U; return 1;   /* curtain open */
        case 17U: *dev = 2U; *on = 0U; return 1;   /* curtain close */
        case 18U: *dev = 3U; *on = 1U; return 1;   /* door_lock open */
        case 19U: *dev = 3U; *on = 0U; return 1;   /* door_lock close */
        case 20U: *dev = 4U; *on = 1U; return 1;   /* tv on */
        case 21U: *dev = 4U; *on = 0U; return 1;   /* tv off */
        case 22U: *dev = 5U; *on = 1U; return 1;   /* robot_vacuum start */
        case 23U: *dev = 5U; *on = 0U; return 1;   /* robot_vacuum stop */
        case 24U: *dev = 6U; *on = 1U; return 1;   /* socket on */
        case 25U: *dev = 6U; *on = 0U; return 1;   /* socket off */
        case 34U: *dev = 7U; *on = 1U; return 1;   /* toilet seat_open */
        case 35U: *dev = 7U; *on = 0U; return 1;   /* toilet seat_close */
        default:
            return 0;
    }
}

/*********************************************************************
 * @fn      m64_handle_line
 *
 * @brief   处理一行完整 JSON：mcp_set/mcp_check -> 控制对应设备并回复。
 */
static void m64_handle_line(void)
{
    uint8_t is_set;
    uint8_t is_check;
    uint8_t has_tool;
    uint8_t has_action;
    uint8_t has_id;
    uint8_t has_enabled = 0U;
    uint8_t enabled = 0U;
    uint8_t mapped = 0U;
    uint8_t dev = 0U;
    uint8_t on = 0U;
    uint16_t cmd_id = 0U;
    int8_t dev_by_tool;
    char tool[20];
    char action[20];

    /* M64 本地控制灯后主动上报；CH32 无法从 WS2812 数据线反读灯状态 */
    if(m64_json_is(s_line, "\"msgType\"", "\"light_status\""))
    {
        char val[8];

        printf("M64 RX %s\r\n", s_line);

        if(m64_json_string(s_line, "\"data\"", val, sizeof(val)))
        {
            if(strcmp(val, "on") == 0)
            {
                App_ReportDevice(0U, 1U);
            }
            else if(strcmp(val, "off") == 0)
            {
                App_ReportDevice(0U, 0U);
            }
        }
        return;
    }

    /* M64 本地控制任意设备后的状态上报 */
    if(m64_json_is(s_line, "\"msgType\"", "\"device_status\""))
    {
        char tool[20];
        char val[8];
        int8_t dev;

        printf("M64 RX %s\r\n", s_line);

        if(m64_json_string(s_line, "\"tools\"", tool, sizeof(tool)) &&
           ((dev = m64_tool_to_dev(tool)) >= 0) &&
           m64_json_string(s_line, "\"data\"", val, sizeof(val)))
        {
            if(strcmp(val, "on") == 0)
            {
                App_ReportDevice((uint8_t)dev, 1U);
            }
            else if(strcmp(val, "off") == 0)
            {
                App_ReportDevice((uint8_t)dev, 0U);
            }
        }
        return;
    }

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

    has_tool = m64_json_string(s_line, "\"tools\"", tool, sizeof(tool));
    has_action = m64_json_string(s_line, "\"cmd\"", action, sizeof(action));
    has_id = m64_json_uint(s_line, "\"cmd_id\"", &cmd_id);

    if(m64_json_is(s_line, "\"enabled\"", "true"))
    {
        has_enabled = 1U;
        enabled = 1U;
    }
    else if(m64_json_is(s_line, "\"enabled\"", "false"))
    {
        has_enabled = 1U;
        enabled = 0U;
    }

    if(!has_tool || (dev_by_tool = m64_tool_to_dev(tool)) < 0)
    {
        /* 未知工具按失败回复，避免 AI 端等到 5 秒超时 */
        m64_send_status(0);
        return;
    }

    /* 查询指令：直接回当前设备状态 */
    if(is_check)
    {
        m64_send_status(App_GetDevice((uint8_t)dev_by_tool));
        return;
    }

    /* 优先按 cmd_id 映射；在线命令 cmd_id=0 时退回 tool/action */
    if(has_id && m64_cmd_id_to_state(cmd_id, &dev, &on))
    {
        if(dev != (uint8_t)dev_by_tool)
        {
            m64_send_status(0);      /* 工具名和命令 ID 不一致 */
            return;
        }
        mapped = 1U;
    }
    else if(has_action && m64_action_to_state(action, &on))
    {
        dev = (uint8_t)dev_by_tool;
        mapped = 1U;
    }
    else if(has_enabled)
    {
        dev = (uint8_t)dev_by_tool;
        on = enabled;
        mapped = 1U;
    }

    if(!mapped)
    {
        m64_send_status(0);
        return;
    }

    App_SetDevice(dev, on);      /* RGB + 屏幕反馈动画 + 蜂鸣 */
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

    /* 上电先按 PA8 同步一次：高电平=M64，低电平=CH32 */
    M64_NotifyMode(GPIO_ReadInputDataBit(GPIOA, GPIO_Pin_8) ? 1U : 0U);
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

    if(mode == s_last_notified_mode)
    {
        return;     /* 上电已发过；同一模式不重复发 */
    }

    n = snprintf(buf, sizeof(buf), "mcp-mode %u\r\n", (unsigned)mode);
    if(n > 0)
    {
        m64_write(buf, (uint16_t)n);
    }

    /* 切到 M64 时把 CH32 当前的 8 个开关和 RGB 亮度同步过去 */
    if(mode == 0U)
    {
        char led[24];
        int m = snprintf(led, sizeof(led), "led-state %02X %u\r\n",
                         (unsigned)App_GetDeviceMask(),
                         (unsigned)g_rgb_level);

        if(m > 0)
        {
            m64_write(led, (uint16_t)m);
        }
    }
    else
    {
        /* 切到 CH32：SHT30 回到 CH32 侧，清掉 M64 的旧缓存 */
        m64_write("sht30-clear\r\n", 13U);
    }

    s_last_notified_mode = mode;

    printf("M64 MODE %u (%s)\r\n", (unsigned)mode, (m64_mode != 0U) ? "M64" : "CH32");
}

/*********************************************************************
 * @fn      M64_SyncLedState
 *
 * @brief   重新同步 8 设备掩码和 RGB 亮度；用于上电 Menu_Init 读完 BKP 后补发。
 */
void M64_SyncLedState(void)
{
    char led[24];
    int n;

    /* PA8 高电平才是 M64 模式；CH32 模式不需要同步 */
    if(GPIO_ReadInputDataBit(GPIOA, GPIO_Pin_8) == Bit_RESET)
    {
        return;
    }

    n = snprintf(led, sizeof(led), "led-state %02X %u\r\n",
                 (unsigned)App_GetDeviceMask(),
                 (unsigned)g_rgb_level);
    if(n > 0)
    {
        m64_write(led, (uint16_t)n);
    }

    printf("M64 LED %02X L%u\r\n",
           (unsigned)App_GetDeviceMask(), (unsigned)g_rgb_level);
}

/*********************************************************************
 * @fn      M64_ReportSensor
 *
 * @brief   把 CH32 最新温湿度发给 M64，供在线语音查询使用。
 *
 * @param   temp_x10 - 温度 ×10
 *          rh_x10   - 湿度 ×10
 */
void M64_ReportSensor(int16_t temp_x10, uint16_t rh_x10)
{
    char buf[24];
    int n;

    n = snprintf(buf, sizeof(buf), "sht30 %d %u\r\n",
                 (int)temp_x10, (unsigned)rh_x10);
    if(n > 0)
    {
        m64_write(buf, (uint16_t)n);
    }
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
