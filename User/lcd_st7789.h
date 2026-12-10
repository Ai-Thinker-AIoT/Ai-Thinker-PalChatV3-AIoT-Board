/**
 * @file lcd_st7789.h
 * @brief ST7789 LCD 驱动接口。
 * @author xemowo (xemowo@qq.com)
 * @version 0.1.1
 * @date 2026-12-10
 *
 * @copyright Copyright (c) 2026
 */

/********************************** (C) COPYRIGHT *******************************
* File Name          : lcd_st7789.h
* Description        : ST7789 SPI LCD driver for CH32V467RET.
*
* 接线（取自嘉立创EDA "AiPi-PalChatV3-Iot扩展板 / 屏幕" 页网表）：
*   SCL  -> PB13 (SPI2_SCK)
*   SDA  -> PB15 (SPI2_MOSI)
*   CS   -> PB12 (GPIO 输出, 低有效)
*   DC   -> PD14 (GPIO 输出, 0=命令 1=数据)
*   RST  -> PD15 (GPIO 输出, 低有效)
*   BL   -> PB0  (GPIO 输出, 高电平点亮, 经 Q3 S8050 低边开关)
*   面板 : 1.83 inch 240x284 IPS (ST7789P 系列初始化)
*******************************************************************************/
#ifndef __LCD_ST7789_H
#define __LCD_ST7789_H

#include "ch32v4x7.h"

/* 面板分辨率（若实际面板不是 240x284，只改这里） */
#define LCD_W           240
#define LCD_H           284

/* SPI2 时钟：PCLK1=200MHz
 *   SPI_BaudRatePrescaler_16 -> 12.5MHz（最保守）
 *   SPI_BaudRatePrescaler_8  -> 25MHz（当前值，50MHz 实测屏不稳）
 *   SPI_BaudRatePrescaler_4  -> 50MHz（花屏/闪烁，已弃用）
 * 注意：改分频后同步改 LCD_SPI_CLOCK_MHZ，界面/UART 显示用。 */
#define LCD_SPI_BAUD_PRESCALER   SPI_BaudRatePrescaler_8
#define LCD_SPI_CLOCK_MHZ        25

/* 引脚定义 */
#define LCD_SPI         SPI2

#define LCD_CS_PORT     GPIOB
#define LCD_CS_PIN      GPIO_Pin_12
#define LCD_DC_PORT     GPIOD
#define LCD_DC_PIN      GPIO_Pin_14
#define LCD_RST_PORT    GPIOD
#define LCD_RST_PIN     GPIO_Pin_15
#define LCD_BL_PORT     GPIOB
#define LCD_BL_PIN      GPIO_Pin_0

/* RGB565 颜色 */
#define LCD_RGB565(r, g, b) ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))
#define LCD_BLACK       0x0000
#define LCD_WHITE       0xFFFF
#define LCD_RED         0xF800
#define LCD_GREEN       0x07E0
#define LCD_BLUE        0x001F
#define LCD_YELLOW      0xFFE0
#define LCD_CYAN        0x07FF
#define LCD_MAGENTA     0xF81F
#define LCD_GRAY        0x8410

/* 注意：调用 LCD_Init 前必须先调用 Delay_Init() */
void LCD_Init(void);
void LCD_Backlight(uint8_t on);              /* 0=灭，非 0=100% */
void LCD_BacklightSet(uint8_t percent);      /* 0..100，TIM3_CH3 PWM 调光 */
void LCD_SetWindow(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1);
void LCD_Fill(uint16_t color);
void LCD_FillRect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color);
void LCD_DrawPixel(uint16_t x, uint16_t y, uint16_t color);
void LCD_DrawImage(uint16_t x, uint16_t y, uint16_t w, uint16_t h, const uint16_t *img);
void LCD_DrawImageAsync(uint16_t x, uint16_t y, uint16_t w, uint16_t h,
                        const uint16_t *img, void (*done_cb)(void));
void LCD_DrawChar(uint16_t x, uint16_t y, char ch, uint16_t fc, uint16_t bc);
void LCD_DrawString(uint16_t x, uint16_t y, const char *str, uint16_t fc, uint16_t bc);

#endif /* __LCD_ST7789_H */
