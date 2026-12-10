/**
 * @file hxd039b2.c
 * @brief HXD039B2 红外收发模块 UART 驱动。
 * @author xemowo (xemowo@qq.com)
 * @version 0.1.1
 * @date 2026-12-10
 *
 * @copyright Copyright (c) 2026
 */

/********************************** (C) COPYRIGHT *******************************
* File Name          : hxd039b2.c
* Description        : HXD039B2 voice/IR module UART driver (57600 8N1).
*******************************************************************************/
#include "hxd039b2.h"
#include "debug.h"

/*********************************************************************
 * @fn      HXD_Init
 *
 * @brief   USART2(PA2=TX, PA3=RX) 57600 8N1；PA1 配置为 BUSY 输入。
 *
 * @return  1 = 串口自检通过，0 = 失败
 */
uint8_t HXD_Init(void)
{
    GPIO_InitTypeDef gpio = {0};
    USART_InitTypeDef usart = {0};

    RCC_PB1PeriphClockCmd(RCC_PB1Periph_USART2, ENABLE);
    RCC_PB2PeriphClockCmd(RCC_PB2Periph_GPIOA, ENABLE);

    /* PA2: USART2_TX -> HXD RX */
    gpio.GPIO_Pin   = GPIO_Pin_2;
    gpio.GPIO_Mode  = GPIO_Mode_AF_PP;
    gpio.GPIO_Speed = GPIO_Speed_High;
    GPIO_Init(GPIOA, &gpio);

    /* PA3: USART2_RX <- HXD TX */
    gpio.GPIO_Pin  = GPIO_Pin_3;
    gpio.GPIO_Mode = GPIO_Mode_IN_FLOATING;
    GPIO_Init(GPIOA, &gpio);

    /* PA1: HXD BUSY/DP（低电平=正在学习/忙，外部 R16 10k 上拉） */
    gpio.GPIO_Pin  = GPIO_Pin_1;
    gpio.GPIO_Mode = GPIO_Mode_IPU;
    GPIO_Init(GPIOA, &gpio);

    usart.USART_BaudRate            = 57600;
    usart.USART_WordLength          = USART_WordLength_8b;
    usart.USART_StopBits            = USART_StopBits_1;
    usart.USART_Parity              = USART_Parity_No;
    usart.USART_Mode                = USART_Mode_Tx | USART_Mode_Rx;
    usart.USART_HardwareFlowControl = USART_HardwareFlowControl_None;
    USART_Init(USART2, &usart);

    USART_Cmd(USART2, ENABLE);

    /* 学习接收用 RXNE 中断，平时关闭 */
    USART_ITConfig(USART2, USART_IT_RXNE, DISABLE);
    NVIC_SetPriority(USART2_IRQn, 2);
    NVIC_EnableIRQ(USART2_IRQn);

    Delay_Ms(10);

    return HXD_Ping();
}

/*********************************************************************
 * @fn      HXD_Ping
 *
 * @brief   串口自检：发送 30 AA 55 07（设 57600），应回 AA 55 07 00。
 *
 * @return  1 = 收到正确应答，0 = 超时/不匹配
 */
uint8_t HXD_Ping(void)
{
    static const uint8_t cmd[4]    = {0x30, 0xAA, 0x55, 0x07};
    static const uint8_t expect[4] = {0xAA, 0x55, 0x07, 0x00};
    uint8_t  idx = 0;
    uint32_t timeout = 2000000;

    /* 清掉可能残留的 RX 数据 */
    while(USART_GetFlagStatus(USART2, USART_FLAG_RXNE) != RESET)
    {
        (void)USART_ReceiveData(USART2);
    }

    if(!HXD_SendBytes(cmd, sizeof(cmd)))
    {
        return 0;
    }

    while(timeout--)
    {
        if(USART_GetFlagStatus(USART2, USART_FLAG_RXNE) != RESET)
        {
            uint8_t b = (uint8_t)USART_ReceiveData(USART2);

            if(b == expect[idx])
            {
                idx++;
                if(idx >= 4)
                {
                    return 1;
                }
            }
            else
            {
                idx = (b == expect[0]) ? 1 : 0;
            }
        }
    }

    return 0;
}

/*********************************************************************
 * @fn      HXD_SendBytes
 *
 * @brief   阻塞发送一串字节。
 *
 * @param   buf - 数据
 * @param   len - 长度
 *
 * @return  none
 */
uint8_t HXD_SendBytes(const uint8_t *buf, uint8_t len)
{
    uint32_t guard;

    if(buf == NULL)
    {
        return 0;
    }

    while(len--)
    {
        guard = 200000U;
        while((USART_GetFlagStatus(USART2, USART_FLAG_TXE) == RESET) && (--guard != 0U))
        {
        }
        if(guard == 0U)
        {
            return 0;
        }
        USART_SendData(USART2, *buf++);
    }

    guard = 200000U;
    while((USART_GetFlagStatus(USART2, USART_FLAG_TC) == RESET) && (--guard != 0U))
    {
    }

    return (guard != 0U) ? 1U : 0U;
}

/*********************************************************************
 * @fn      HXD_AC_Send
 *
 * @brief   空调发码：30 06 + 2B 码库索引 + 1B 功能命令。
 *
 * @param   code_index - 码库索引（如格力 830 = 0x033E）
 * @param   cmd        - 0x80 关机 / 0x81 开机 / 0xA2 制冷 ...
 *
 * @return  none
 */
void HXD_AC_Send(uint16_t code_index, uint8_t cmd)
{
    uint8_t buf[5];

    buf[0] = 0x30;
    buf[1] = 0x06;
    buf[2] = (uint8_t)(code_index >> 8);
    buf[3] = (uint8_t)(code_index & 0xFF);
    buf[4] = cmd;

    (void)HXD_SendBytes(buf, sizeof(buf));
}

/* 红外学习：成功返回 230 字节，超时返回 88 99 AA */
static volatile uint16_t hxd_learn_count;
static volatile uint8_t  hxd_learn_buf[HXD_LEARN_DATA_LEN];
static volatile uint8_t  hxd_learn_result;     /* 0=等待 1=成功 2=超时 */

/* 一键匹配：成功返回 2 字节索引，失败 FF FF，超时 88 99 AA */
static volatile uint8_t  hxd_rx_mode;          /* 0=off 1=learn 2=match */
static volatile uint8_t  hxd_match_buf[3];
static volatile uint8_t  hxd_match_count;
static volatile uint8_t  hxd_match_result;     /* 0=等待 1=成功 2=失败 3=超时 */
static volatile uint16_t hxd_match_index;

/*********************************************************************
 * @fn      USART2_IRQHandler
 *
 * @brief   USART2 RX 中断：按当前模式接收学习数据或匹配索引。
 *
 * @return  none
 */
void __attribute__((interrupt("WCH-Interrupt-fast"))) USART2_IRQHandler(void)
{
    if(USART_GetITStatus(USART2, USART_IT_RXNE) != RESET)
    {
        uint8_t b = (uint8_t)USART_ReceiveData(USART2);

        if(hxd_rx_mode == 1)
        {
            if(hxd_learn_count < HXD_LEARN_DATA_LEN)
            {
                hxd_learn_buf[hxd_learn_count++] = b;
            }
        }
        else if(hxd_rx_mode == 2)
        {
            if(hxd_match_count < 3)
            {
                hxd_match_buf[hxd_match_count++] = b;
            }
        }
    }
}

/*********************************************************************
 * @fn      HXD_LearnStart
 *
 * @brief   进入红外学习：清空缓冲、开 RX 中断、发 30 20 50。
 *
 * @return  none
 */
void HXD_LearnStart(void)
{
    static const uint8_t cmd[3] = {0x30, 0x20, 0x50};

    USART_ITConfig(USART2, USART_IT_RXNE, DISABLE);
    while(USART_GetFlagStatus(USART2, USART_FLAG_RXNE) != RESET)
    {
        (void)USART_ReceiveData(USART2);
    }

    hxd_learn_count  = 0;
    hxd_learn_result = 0;
    hxd_rx_mode      = 1;

    USART_ITConfig(USART2, USART_IT_RXNE, ENABLE);
    if(!HXD_SendBytes(cmd, sizeof(cmd)))
    {
        USART_ITConfig(USART2, USART_IT_RXNE, DISABLE);
        hxd_rx_mode      = 0;
        hxd_learn_result = 2;       /* 发送失败按超时处理 */
    }
}

/*********************************************************************
 * @fn      HXD_LearnStatus
 *
 * @brief   查询学习状态。
 *
 * @return  0=等待，1=成功（230 字节），2=超时（88 99 AA）
 */
uint8_t HXD_LearnStatus(void)
{
    uint16_t n;

    if(hxd_learn_result)
    {
        return hxd_learn_result;
    }

    n = hxd_learn_count;

    if(n >= HXD_LEARN_DATA_LEN)
    {
        hxd_learn_result = 1;
        USART_ITConfig(USART2, USART_IT_RXNE, DISABLE);
    }
    else if(n >= 3)
    {
        if((hxd_learn_buf[n - 3] == 0x88) &&
           (hxd_learn_buf[n - 2] == 0x99) &&
           (hxd_learn_buf[n - 1] == 0xAA))
        {
            hxd_learn_result = 2;
            USART_ITConfig(USART2, USART_IT_RXNE, DISABLE);
        }
    }

    return hxd_learn_result;
}

/*********************************************************************
 * @fn      HXD_LearnDataGet
 *
 * @brief   读第 index 个学习字节（供菜单十六进制显示）。
 *
 * @param   index - 0..229
 *
 * @return  字节值，越界返回 0
 */
uint8_t HXD_LearnDataGet(uint16_t index)
{
    if(index >= HXD_LEARN_DATA_LEN)
    {
        return 0;
    }
    return hxd_learn_buf[index];
}

/*********************************************************************
 * @fn      HXD_LearnSend
 *
 * @brief   发送学习到的红外码：30 03 + 学习数据的第 1..229 字节。
 *
 * @return  1 = 已发送，0 = 还没有学习数据
 */
uint8_t HXD_LearnSend(void)
{
    uint8_t tx[HXD_LEARN_DATA_LEN + 1];
    uint16_t i;

    if(hxd_learn_result != 1)
    {
        return 0;
    }

    tx[0] = 0x30;
    tx[1] = 0x03;
    for(i = 1; i < HXD_LEARN_DATA_LEN; i++)
    {
        tx[i + 1] = hxd_learn_buf[i];
    }

    return HXD_SendBytes(tx, (uint8_t)(HXD_LEARN_DATA_LEN + 1));
}

/*********************************************************************
 * @fn      HXD_LearnStop
 *
 * @brief   停止学习/清空学习数据。
 *
 * @return  none
 */
void HXD_LearnStop(void)
{
    USART_ITConfig(USART2, USART_IT_RXNE, DISABLE);
    hxd_rx_mode      = 0;
    hxd_learn_count  = 0;
    hxd_learn_result = 0;
}

/*********************************************************************
 * @fn      HXD_MatchStart
 *
 * @brief   空调一键匹配：清空缓冲、开 RX 中断、发 30 70 A0。
 *
 * @return  none
 */
void HXD_MatchStart(void)
{
    static const uint8_t cmd[3] = {0x30, 0x70, 0xA0};

    USART_ITConfig(USART2, USART_IT_RXNE, DISABLE);
    while(USART_GetFlagStatus(USART2, USART_FLAG_RXNE) != RESET)
    {
        (void)USART_ReceiveData(USART2);
    }

    hxd_match_count  = 0;
    hxd_match_result = 0;
    hxd_match_index  = 0xFFFF;
    hxd_rx_mode      = 2;

    USART_ITConfig(USART2, USART_IT_RXNE, ENABLE);
    if(!HXD_SendBytes(cmd, sizeof(cmd)))
    {
        USART_ITConfig(USART2, USART_IT_RXNE, DISABLE);
        hxd_rx_mode      = 0;
        hxd_match_result = 3;       /* 发送失败按超时处理 */
    }
}

/*********************************************************************
 * @fn      HXD_MatchStatus
 *
 * @brief   查询一键匹配状态。
 *
 * @return  0=等待 1=成功 2=失败（FF FF） 3=超时（88 99 AA）
 */
uint8_t HXD_MatchStatus(void)
{
    uint8_t n;

    if(hxd_match_result)
    {
        return hxd_match_result;
    }

    n = hxd_match_count;

    if((n >= 3) &&
       (hxd_match_buf[0] == 0x88) &&
       (hxd_match_buf[1] == 0x99) &&
       (hxd_match_buf[2] == 0xAA))
    {
        hxd_match_result = 3;
        USART_ITConfig(USART2, USART_IT_RXNE, DISABLE);
    }
    else if(n >= 2)
    {
        if((hxd_match_buf[0] == 0xFF) && (hxd_match_buf[1] == 0xFF))
        {
            hxd_match_result = 2;
            USART_ITConfig(USART2, USART_IT_RXNE, DISABLE);
        }
        else if((n >= 3) ||
                !((hxd_match_buf[0] == 0x88) && (hxd_match_buf[1] == 0x99)))
        {
            hxd_match_index = ((uint16_t)hxd_match_buf[0] << 8) | hxd_match_buf[1];
            hxd_match_result = 1;
            USART_ITConfig(USART2, USART_IT_RXNE, DISABLE);
        }
    }

    return hxd_match_result;
}

/*********************************************************************
 * @fn      HXD_MatchIndex
 *
 * @brief   返回匹配到的码库索引。
 *
 * @return  索引；未匹配到返回 0xFFFF
 */
uint16_t HXD_MatchIndex(void)
{
    return hxd_match_index;
}

/*********************************************************************
 * @fn      HXD_MatchStop
 *
 * @brief   停止一键匹配/清空状态。
 *
 * @return  none
 */
void HXD_MatchStop(void)
{
    USART_ITConfig(USART2, USART_IT_RXNE, DISABLE);
    hxd_rx_mode      = 0;
    hxd_match_count  = 0;
    hxd_match_result = 0;
    hxd_match_index  = 0xFFFF;
}

/*********************************************************************
 * @fn      HXD_IsBusy
 *
 * @brief   读 PA1（HXD BUSY/DP）：低电平表示正在红外学习/忙。
 *
 * @return  1 = 忙，0 = 空闲
 */
uint8_t HXD_IsBusy(void)
{
    return (GPIO_ReadInputDataBit(GPIOA, GPIO_Pin_1) == Bit_RESET) ? 1 : 0;
}
