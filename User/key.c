/**
 * @file key.c
 * @brief 8 键 GPIO 扫描驱动。
 * @author xemowo (xemowo@qq.com)
 * @version 0.1.1
 * @date 2026-12-10
 *
 * @copyright Copyright (c) 2026
 */

/********************************** (C) COPYRIGHT *******************************
* File Name          : key.c
* Description        : 8-key scanner for the PalChatV3 IoT extension board.
*
* 按键网络（嘉立创EDA 网表）：
*   SB1/SW2 -> PC10    SB2/SW3 -> PC11    SB3/SW4 -> PC12    SB4/SW5 -> PD2
*   SB5/SW6 -> PB3     SB6/SW7 -> PB4     SB7/SW8 -> PB5     SB8/SW9 -> PB8
* 每根线上有 100nF 对地电容和 ESD 管，按下拉低。
*******************************************************************************/
#include "key.h"

typedef struct
{
    GPIO_TypeDef *port;
    uint16_t      pin;
} key_pin_t;

/* 索引与 LED 编号一一对应：SW2->LED1 ... SW6->LED8 */
static const key_pin_t key_pins[KEY_NUM] =
{
    {GPIOC, GPIO_Pin_10},   /* SW2 -> LED1 */
    {GPIOC, GPIO_Pin_11},   /* SW3 -> LED2 */
    {GPIOC, GPIO_Pin_12},   /* SW4 -> LED3 */
    {GPIOD, GPIO_Pin_2},    /* SW5 -> LED4 */
    {GPIOB, GPIO_Pin_8},    /* SW9 -> LED5 */
    {GPIOB, GPIO_Pin_5},    /* SW8 -> LED6 */
    {GPIOB, GPIO_Pin_4},    /* SW7 -> LED7 */
    {GPIOB, GPIO_Pin_3},    /* SW6 -> LED8 */
};

static const char *key_names[KEY_NUM] =
{
    "SW2", "SW3", "SW4", "SW5", "SW9", "SW8", "SW7", "SW6"
};

/* 按键索引 -> 屏幕设备索引：灯、风扇、窗帘、门锁、电视、扫地机、插座、马桶 */
static const uint8_t key_dev_map[KEY_NUM] =
{
    0, 1, 2, 3, 7, 6, 5, 4
};

/*********************************************************************
 * @fn      KEY_Init
 *
 * @brief   8 个按键引脚配置为上拉输入。
 *
 * @return  none
 */
void KEY_Init(void)
{
    GPIO_InitTypeDef gpio = {0};
    uint8_t i;

    RCC_PB2PeriphClockCmd(RCC_PB2Periph_GPIOB | RCC_PB2Periph_GPIOC | RCC_PB2Periph_GPIOD, ENABLE);

    gpio.GPIO_Mode  = GPIO_Mode_IPU;
    gpio.GPIO_Speed = GPIO_Speed_High;

    for(i = 0; i < KEY_NUM; i++)
    {
        gpio.GPIO_Pin = key_pins[i].pin;
        GPIO_Init(key_pins[i].port, &gpio);
    }
}

/*********************************************************************
 * @fn      KEY_ReadRaw
 *
 * @brief   读取 8 个按键的原始状态。
 *
 * @return  位掩码，bit n = 1 表示索引 n 按下
 */
uint8_t KEY_ReadRaw(void)
{
    uint8_t mask = 0;
    uint8_t i;

    for(i = 0; i < KEY_NUM; i++)
    {
        if(GPIO_ReadInputDataBit(key_pins[i].port, key_pins[i].pin) == Bit_RESET)
        {
            mask |= (uint8_t)(1 << i);
        }
    }
    return mask;
}

/*********************************************************************
 * @fn      KEY_Name
 *
 * @brief   返回按键丝印名。
 *
 * @param   index - 0..KEY_NUM-1
 *
 * @return  名称字符串
 */
const char *KEY_Name(uint8_t index)
{
    if(index >= KEY_NUM)
    {
        return "?";
    }
    return key_names[index];
}

/*********************************************************************
 * @fn      KEY_DeviceOfKey
 *
 * @brief   按键索引映射到屏幕设备索引（与主界面图标、WS2812 一致）。
 *
 * @param   index - 0..KEY_NUM-1
 *
 * @return  屏幕设备索引 0..7，参数越界时返回 0
 */
uint8_t KEY_DeviceOfKey(uint8_t index)
{
    if(index >= KEY_NUM)
    {
        return 0;
    }
    return key_dev_map[index];
}
