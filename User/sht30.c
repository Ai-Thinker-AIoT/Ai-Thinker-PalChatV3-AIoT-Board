/**
 * @file sht30.c
 * @brief SHT30/GXHT30C 温湿度传感器驱动（软 I2C）。
 * @author xemowo (xemowo@qq.com)
 * @version 0.1.1
 * @date 2026-12-10
 *
 * @copyright Copyright (c) 2026
 */

/********************************** (C) COPYRIGHT *******************************
* File Name          : sht30.c
* Description        : SHT30 / GXHT30C driver, software I2C on PB6/PB7.
*
* 命令 0x2400：单次测量、高重复性、无时钟拉伸。
* 读数 6 字节：T_MSB T_LSB CRC H_MSB H_LSB CRC（CRC-8, poly 0x31, init 0xFF）。
*******************************************************************************/
#include "sht30.h"
#include "debug.h"

#define SCL_H()     GPIO_SetBits(GPIOB, GPIO_Pin_6)
#define SCL_L()     GPIO_ResetBits(GPIOB, GPIO_Pin_6)
#define SDA_H()     GPIO_SetBits(GPIOB, GPIO_Pin_7)
#define SDA_L()     GPIO_ResetBits(GPIOB, GPIO_Pin_7)
#define SDA_READ()  GPIO_ReadInputDataBit(GPIOB, GPIO_Pin_7)

/*********************************************************************
 * @fn      i2c_delay
 *
 * @brief   软 I2C 半周期延时（200MHz 下约 1~2us，SCL 约 250~400kHz）。
 *
 * @return  none
 */
static void i2c_delay(void)
{
    volatile uint32_t i = 60;

    while(i--)
    {
    }
}

/*********************************************************************
 * @fn      i2c_start
 *
 * @brief   I2C 起始条件。
 *
 * @return  none
 */
static void i2c_start(void)
{
    SDA_H();
    SCL_H();
    i2c_delay();
    SDA_L();
    i2c_delay();
    SCL_L();
    i2c_delay();
}

/*********************************************************************
 * @fn      i2c_stop
 *
 * @brief   I2C 停止条件。
 *
 * @return  none
 */
static void i2c_stop(void)
{
    SDA_L();
    i2c_delay();
    SCL_H();
    i2c_delay();
    SDA_H();
    i2c_delay();
}

/*********************************************************************
 * @fn      i2c_write_byte
 *
 * @brief   写一字节并读 ACK。
 *
 * @param   data - 待写字节
 *
 * @return  0 = 收到 ACK，1 = NACK
 */
static uint8_t i2c_write_byte(uint8_t data)
{
    uint8_t i;
    uint8_t nack;

    for(i = 0; i < 8; i++)
    {
        if(data & 0x80)
        {
            SDA_H();
        }
        else
        {
            SDA_L();
        }
        i2c_delay();
        SCL_H();
        i2c_delay();
        SCL_L();
        i2c_delay();
        data <<= 1;
    }

    /* 第 9 个时钟读 ACK */
    SDA_H();
    i2c_delay();
    SCL_H();
    i2c_delay();
    nack = SDA_READ();
    SCL_L();
    i2c_delay();

    return nack;
}

/*********************************************************************
 * @fn      i2c_read_byte
 *
 * @brief   读一字节并发送 ACK/NACK。
 *
 * @param   ack - 1 = 发 ACK，0 = 发 NACK
 *
 * @return  读到的字节
 */
static uint8_t i2c_read_byte(uint8_t ack)
{
    uint8_t i;
    uint8_t data = 0;

    SDA_H();
    for(i = 0; i < 8; i++)
    {
        data <<= 1;
        i2c_delay();
        SCL_H();
        i2c_delay();
        if(SDA_READ())
        {
            data |= 1;
        }
        SCL_L();
        i2c_delay();
    }

    if(ack)
    {
        SDA_L();
    }
    else
    {
        SDA_H();
    }
    i2c_delay();
    SCL_H();
    i2c_delay();
    SCL_L();
    i2c_delay();
    SDA_H();

    return data;
}

/*********************************************************************
 * @fn      sht30_crc8
 *
 * @brief   SHT3x CRC-8（poly 0x31, init 0xFF）。
 *
 * @param   data - 数据
 * @param   len  - 长度
 *
 * @return  CRC 值
 */
static uint8_t sht30_crc8(const uint8_t *data, uint8_t len)
{
    uint8_t crc = 0xFF;
    uint8_t i, bit;

    for(i = 0; i < len; i++)
    {
        crc ^= data[i];
        for(bit = 0; bit < 8; bit++)
        {
            if(crc & 0x80)
            {
                crc = (uint8_t)((crc << 1) ^ 0x31);
            }
            else
            {
                crc <<= 1;
            }
        }
    }
    return crc;
}

/*********************************************************************
 * @fn      SHT30_Init
 *
 * @brief   PB6/PB7 配置为开漏输出，并给传感器发软复位。
 *
 * @return  none
 */
void SHT30_Init(void)
{
    GPIO_InitTypeDef gpio = {0};

    RCC_PB2PeriphClockCmd(RCC_PB2Periph_GPIOB, ENABLE);

    gpio.GPIO_Pin   = GPIO_Pin_6 | GPIO_Pin_7;
    gpio.GPIO_Mode  = GPIO_Mode_Out_OD;
    gpio.GPIO_Speed = GPIO_Speed_High;
    GPIO_Init(GPIOB, &gpio);

    SCL_H();
    SDA_H();

    /* 软复位 0x30A2 */
    i2c_start();
    i2c_write_byte((uint8_t)(SHT30_I2C_ADDR << 1));
    i2c_write_byte(0x30);
    i2c_write_byte(0xA2);
    i2c_stop();
    Delay_Ms(20);
}

/*********************************************************************
 * @fn      SHT30_Read
 *
 * @brief   单次测量并读取温湿度。
 *
 * @param   temp_x10 - 温度 x10（0.1℃）
 * @param   rh_x10   - 湿度 x10（0.1%RH）
 *
 * @return  0 成功，非 0 为错误码
 */
uint8_t SHT30_Read(int16_t *temp_x10, uint16_t *rh_x10)
{
    uint8_t buf[6];
    uint8_t i;
    uint16_t t_raw, rh_raw;

    if((temp_x10 == 0) || (rh_x10 == 0))
    {
        return 0xFF;
    }

    /* 发送单次测量命令 0x2400 */
    i2c_start();
    if(i2c_write_byte((uint8_t)(SHT30_I2C_ADDR << 1)) != 0)
    {
        i2c_stop();
        return 1;
    }
    if(i2c_write_byte(0x24) != 0)
    {
        i2c_stop();
        return 2;
    }
    if(i2c_write_byte(0x00) != 0)
    {
        i2c_stop();
        return 3;
    }
    i2c_stop();

    Delay_Ms(20);       /* 高重复性测量最长 15ms */

    /* 读 6 字节 */
    i2c_start();
    if(i2c_write_byte((uint8_t)((SHT30_I2C_ADDR << 1) | 0x01)) != 0)
    {
        i2c_stop();
        return 4;
    }
    for(i = 0; i < 6; i++)
    {
        buf[i] = i2c_read_byte((uint8_t)(i < 5));
    }
    i2c_stop();

    if(sht30_crc8(&buf[0], 2) != buf[2])
    {
        return 5;
    }
    if(sht30_crc8(&buf[3], 2) != buf[5])
    {
        return 6;
    }

    t_raw  = ((uint16_t)buf[0] << 8) | buf[1];
    rh_raw = ((uint16_t)buf[3] << 8) | buf[4];

    /* T = -45 + 175 * raw / 65535，RH = 100 * raw / 65535 */
    *temp_x10 = (int16_t)(-450 + (int32_t)1750 * (int32_t)t_raw / 65535);
    *rh_x10   = (uint16_t)((uint32_t)1000 * (uint32_t)rh_raw / 65535);

    return 0;
}
