/**
 * @file lcd_st7789.c
 * @brief ST7789 240x284 LCD / SPI2 / DMA 驱动。
 * @author xemowo (xemowo@qq.com)
 * @version 0.1.1
 * @date 2026-12-10
 *
 * @copyright Copyright (c) 2026
 */

/********************************** (C) COPYRIGHT *******************************
* File Name          : lcd_st7789.c
* Description        : ST7789 SPI LCD driver for CH32V407RET.
*
* SPI2 主机模式，Mode 0，8bit，MSB first。
* PCLK1 = 200MHz，16 分频 -> SCK = 12.5MHz。
* 如需提速，把 SPI_BaudRatePrescaler_16 改成 _8（25MHz）或 _4（50MHz）。
*******************************************************************************/
#include "lcd_st7789.h"
#include "font8x16.h"

#define LCD_CS_LOW()    GPIO_ResetBits(LCD_CS_PORT, LCD_CS_PIN)
#define LCD_CS_HIGH()   GPIO_SetBits(LCD_CS_PORT, LCD_CS_PIN)
#define LCD_DC_LOW()    GPIO_ResetBits(LCD_DC_PORT, LCD_DC_PIN)
#define LCD_DC_HIGH()   GPIO_SetBits(LCD_DC_PORT, LCD_DC_PIN)
#define LCD_RST_LOW()   GPIO_ResetBits(LCD_RST_PORT, LCD_RST_PIN)
#define LCD_RST_HIGH()  GPIO_SetBits(LCD_RST_PORT, LCD_RST_PIN)
#define LCD_BL_LOW()    GPIO_ResetBits(LCD_BL_PORT, LCD_BL_PIN)
#define LCD_BL_HIGH()   GPIO_SetBits(LCD_BL_PORT, LCD_BL_PIN)

/*********************************************************************
 * @fn      lcd_spi_tx
 *
 * @brief   发送一个字节（直接操作寄存器，避免 SPL 函数调用开销）。
 *
 * @param   data - 待发送字节
 *
 * @return  none
 */
static inline void lcd_spi_tx(uint8_t data)
{
    while((LCD_SPI->STATR & SPI_I2S_FLAG_TXE) == RESET)
    {
    }
    LCD_SPI->DATAR = data;
}

/*********************************************************************
 * @fn      lcd_spi_tx16
 *
 * @brief   发送一个 16bit 像素（SPI 需处于 16bit 数据模式）。
 *
 * @param   data - RGB565 像素
 *
 * @return  none
 */
static inline void lcd_spi_tx16(uint16_t data)
{
    while((LCD_SPI->STATR & SPI_I2S_FLAG_TXE) == RESET)
    {
    }
    LCD_SPI->DATAR = data;
}

/*********************************************************************
 * @fn      lcd_spi_wait_idle
 *
 * @brief   等待最后一个字节完全移出移位寄存器。
 *
 * @return  none
 */
static inline void lcd_spi_wait_idle(void)
{
    while((LCD_SPI->STATR & SPI_I2S_FLAG_BSY) != 0)
    {
    }
}

/*********************************************************************
 * @fn      lcd_pixel_mode
 *
 * @brief   像素传输前切到 16bit 数据宽度，结束后切回 8bit。
 *
 * @param   on - 1 切到 16bit，0 切回 8bit
 *
 * @return  none
 */
static void lcd_pixel_mode(uint8_t on)
{
    static uint8_t is_16bit = 0;

    if(is_16bit == on)
    {
        return;
    }

    lcd_spi_wait_idle();
    /* DFF 只在 SPI 关闭时修改，避免传输中切数据宽度 */
    SPI_Cmd(LCD_SPI, DISABLE);
    SPI_DataSizeConfig(LCD_SPI, on ? SPI_DataSize_16b : SPI_DataSize_8b);
    SPI_Cmd(LCD_SPI, ENABLE);
    is_16bit = on;
}

/*********************************************************************
 * @fn      lcd_cmd_data
 *
 * @brief   发送命令（可选带参数），整段 CS 保持低。
 *
 * @param   cmd - 命令字
 * @param   buf - 参数缓冲区，可为 NULL
 * @param   len - 参数长度
 *
 * @return  none
 */
static void lcd_cmd_data(uint8_t cmd, const uint8_t *buf, uint32_t len)
{
    lcd_pixel_mode(0);              /* 命令/参数一律 8bit */
    LCD_CS_LOW();
    LCD_DC_LOW();
    lcd_spi_tx(cmd);
    lcd_spi_wait_idle();            /* 确保命令字节已移出后再切 DC */

    if(len)
    {
        LCD_DC_HIGH();
        while(len--)
        {
            lcd_spi_tx(*buf++);
        }
        lcd_spi_wait_idle();
    }
    LCD_CS_HIGH();
}

/*********************************************************************
 * @fn      lcd_gpio_init
 *
 * @brief   LCD 相关 GPIO 初始化。
 *
 * @return  none
 */
static void lcd_gpio_init(void)
{
    GPIO_InitTypeDef gpio = {0};

    RCC_PB2PeriphClockCmd(RCC_PB2Periph_GPIOB | RCC_PB2Periph_GPIOD, ENABLE);

    /* CS / DC / RST / BL 推挽输出 */
    gpio.GPIO_Speed = GPIO_Speed_High;
    gpio.GPIO_Mode  = GPIO_Mode_Out_PP;

    gpio.GPIO_Pin = LCD_CS_PIN;
    GPIO_Init(LCD_CS_PORT, &gpio);

    gpio.GPIO_Pin = LCD_DC_PIN;
    GPIO_Init(LCD_DC_PORT, &gpio);

    gpio.GPIO_Pin = LCD_RST_PIN;
    GPIO_Init(LCD_RST_PORT, &gpio);

    gpio.GPIO_Pin = LCD_BL_PIN;
    GPIO_Init(LCD_BL_PORT, &gpio);

    /* PB13(SCK) / PB15(MOSI) 复用推挽 */
    gpio.GPIO_Pin  = GPIO_Pin_13 | GPIO_Pin_15;
    gpio.GPIO_Mode = GPIO_Mode_AF_PP;
    GPIO_Init(GPIOB, &gpio);

    /* 默认电平：CS/DC/RST 高，背光先关 */
    LCD_CS_HIGH();
    LCD_DC_HIGH();
    LCD_RST_HIGH();
    LCD_BL_LOW();
}

/*********************************************************************
 * @fn      lcd_spi_init
 *
 * @brief   SPI2 主机初始化（Mode 0, 8bit）。
 *
 * @return  none
 */
static void lcd_spi_init(void)
{
    SPI_InitTypeDef spi = {0};

    RCC_PB1PeriphClockCmd(RCC_PB1Periph_SPI2, ENABLE);

    spi.SPI_Direction         = SPI_Direction_2Lines_FullDuplex;
    spi.SPI_Mode              = SPI_Mode_Master;
    spi.SPI_DataSize          = SPI_DataSize_8b;
    spi.SPI_CPOL              = SPI_CPOL_Low;
    spi.SPI_CPHA              = SPI_CPHA_1Edge;
    spi.SPI_NSS               = SPI_NSS_Soft;
    spi.SPI_BaudRatePrescaler = LCD_SPI_BAUD_PRESCALER;     /* 默认 200MHz / 8 = 25MHz */
    spi.SPI_FirstBit          = SPI_FirstBit_MSB;
    spi.SPI_CRCPolynomial     = 7;
    SPI_Init(LCD_SPI, &spi);

    SPI_NSSInternalSoftwareConfig(LCD_SPI, SPI_NSSInternalSoft_Set);
    SPI_Cmd(LCD_SPI, ENABLE);
}

/* 异步刷新回调（由 DMA 传输完成中断调用） */
static void (*lcd_async_done_cb)(void);

/*********************************************************************
 * @fn      lcd_dma_init
 *
 * @brief   DMA1_Channel5 -> SPI2->DATAR，16bit，传输完成中断。
 *          SPI2_TX 的 DMA 请求固定映射到 DMA1_Channel5。
 *
 * @return  none
 */
static void lcd_dma_init(void)
{
    DMA_InitTypeDef dma = {0};

    RCC_HBPeriphClockCmd(RCC_HBPeriph_DMA1, ENABLE);

    dma.DMA_PeripheralBaseAddr = (uint32_t)&(LCD_SPI->DATAR);
    dma.DMA_MemoryBaseAddr     = 0;                     /* 每次传输前重设 */
    dma.DMA_DIR                = DMA_DIR_PeripheralDST;
    dma.DMA_BufferSize         = 1;
    dma.DMA_PeripheralInc      = DMA_PeripheralInc_Disable;
    dma.DMA_MemoryInc          = DMA_MemoryInc_Enable;
    dma.DMA_PeripheralDataSize = DMA_PeripheralDataSize_HalfWord;
    dma.DMA_MemoryDataSize     = DMA_MemoryDataSize_HalfWord;
    dma.DMA_Mode               = DMA_Mode_Normal;
    dma.DMA_Priority           = DMA_Priority_High;
    dma.DMA_M2M                = DMA_M2M_Disable;
    DMA_Init(DMA1_Channel5, &dma);

    DMA_ITConfig(DMA1_Channel5, DMA_IT_TC, ENABLE);
    NVIC_SetPriority(DMA1_Channel5_IRQn, 1);
    NVIC_EnableIRQ(DMA1_Channel5_IRQn);

    SPI_I2S_DMACmd(LCD_SPI, SPI_I2S_DMAReq_Tx, ENABLE);
}

/*********************************************************************
 * @fn      DMA1_Channel5_IRQHandler
 *
 * @brief   SPI2 TX DMA 完成：等最后一个字节移出，恢复 8bit，拉高 CS，
 *          再通知调用者（LVGL flush_ready）。
 *
 * @return  none
 */
void __attribute__((interrupt("WCH-Interrupt-fast"))) DMA1_Channel5_IRQHandler(void)
{
    if(DMA_GetITStatus(DMA1_IT_TC5) != RESET)
    {
        DMA_ClearITPendingBit(DMA1_IT_TC5);
        DMA_Cmd(DMA1_Channel5, DISABLE);

        lcd_spi_wait_idle();
        lcd_pixel_mode(0);
        LCD_CS_HIGH();

        if(lcd_async_done_cb)
        {
            void (*cb)(void) = lcd_async_done_cb;
            lcd_async_done_cb = 0;
            cb();
        }
    }
}

/*********************************************************************
 * @fn      lcd_panel_init
 *
 * @brief   ST7789 面板初始化序列（1.83" 240x284 IPS）。
 *
 * @return  none
 */
static void lcd_panel_init(void)
{
    static const uint8_t b2[]  = {0x0C, 0x0C, 0x00, 0x33, 0x33};  /* PORCTRL */
    static const uint8_t b7[]  = {0x35};                           /* GCTRL */
    static const uint8_t bb[]  = {0x19};                           /* VCOMS */
    static const uint8_t c0[]  = {0x2C};                           /* LCMCTRL */
    static const uint8_t c2[]  = {0x01};                           /* VDVVRHEN */
    static const uint8_t c3[]  = {0x12};                           /* VRHS */
    static const uint8_t c4[]  = {0x20};                           /* VDVS */
    static const uint8_t c6[]  = {0x0F};                           /* FRCTRL2 */
    static const uint8_t d0[]  = {0xA4, 0xA1};                     /* PWCTRL1 */
    static const uint8_t e0[]  = {0xD0, 0x04, 0x0D, 0x11, 0x13, 0x2B, 0x3F,
                                  0x54, 0x4C, 0x18, 0x0D, 0x0B, 0x1F, 0x23};
    static const uint8_t e1[]  = {0xD0, 0x04, 0x0C, 0x11, 0x13, 0x2C, 0x3F,
                                  0x44, 0x51, 0x2F, 0x1F, 0x1F, 0x20, 0x23};
    static const uint8_t colmod = 0x55;                            /* RGB565 */
    static const uint8_t madctl = 0x00;                            /* 竖屏 */

    /* 硬件复位 */
    LCD_RST_HIGH();
    Delay_Ms(10);
    LCD_RST_LOW();
    Delay_Ms(10);
    LCD_RST_HIGH();
    Delay_Ms(120);

    lcd_cmd_data(0x01, 0, 0);                                      /* SWRESET */
    Delay_Ms(120);
    lcd_cmd_data(0x11, 0, 0);                                      /* SLPOUT */
    Delay_Ms(120);

    lcd_cmd_data(0xB2, b2, sizeof(b2));
    lcd_cmd_data(0xB7, b7, sizeof(b7));
    lcd_cmd_data(0xBB, bb, sizeof(bb));
    lcd_cmd_data(0xC0, c0, sizeof(c0));
    lcd_cmd_data(0xC2, c2, sizeof(c2));
    lcd_cmd_data(0xC3, c3, sizeof(c3));
    lcd_cmd_data(0xC4, c4, sizeof(c4));
    lcd_cmd_data(0xC6, c6, sizeof(c6));
    lcd_cmd_data(0xD0, d0, sizeof(d0));
    lcd_cmd_data(0xE0, e0, sizeof(e0));
    lcd_cmd_data(0xE1, e1, sizeof(e1));

    lcd_cmd_data(0x3A, &colmod, 1);                                /* COLMOD */
    lcd_cmd_data(0x36, &madctl, 1);                                /* MADCTL */
    lcd_cmd_data(0x21, 0, 0);                                      /* INVON */
    lcd_cmd_data(0x13, 0, 0);                                      /* NORON */
    lcd_cmd_data(0x29, 0, 0);                                      /* DISPON */
    Delay_Ms(20);
}

/* 背光 PWM：TIM3_CH3 (PB0)，200MHz / 20 = 10MHz，10MHz / 500 = 20kHz */
#define LCD_BL_PWM_PSC      19
#define LCD_BL_PWM_ARR      499

/*********************************************************************
 * @fn      lcd_backlight_pwm_init
 *
 * @brief   PB0 配置为 TIM3_CH3 PWM 输出，初始占空比 0%。
 *
 * @return  none
 */
static void lcd_backlight_pwm_init(void)
{
    GPIO_InitTypeDef gpio = {0};
    TIM_TimeBaseInitTypeDef tb = {0};
    TIM_OCInitTypeDef oc = {0};

    RCC_PB1PeriphClockCmd(RCC_PB1Periph_TIM3, ENABLE);
    RCC_PB2PeriphClockCmd(RCC_PB2Periph_GPIOB, ENABLE);

    gpio.GPIO_Pin   = LCD_BL_PIN;
    gpio.GPIO_Mode  = GPIO_Mode_AF_PP;
    gpio.GPIO_Speed = GPIO_Speed_High;
    GPIO_Init(LCD_BL_PORT, &gpio);

    tb.TIM_Prescaler         = LCD_BL_PWM_PSC;
    tb.TIM_Period            = LCD_BL_PWM_ARR;
    tb.TIM_CounterMode       = TIM_CounterMode_Up;
    tb.TIM_ClockDivision     = TIM_CKD_DIV1;
    tb.TIM_RepetitionCounter = 0;
    TIM_TimeBaseInit(TIM3, &tb);

    TIM_OCStructInit(&oc);
    oc.TIM_OCMode      = TIM_OCMode_PWM1;
    oc.TIM_OutputState = TIM_OutputState_Enable;
    oc.TIM_Pulse       = 0;
    oc.TIM_OCPolarity  = TIM_OCPolarity_High;
    TIM_OC3Init(TIM3, &oc);

    TIM_OC3PreloadConfig(TIM3, TIM_OCPreload_Enable);
    TIM_ARRPreloadConfig(TIM3, ENABLE);
    TIM_Cmd(TIM3, ENABLE);
}

/*********************************************************************
 * @fn      LCD_Init
 *
 * @brief   LCD 初始化（GPIO + SPI2 + 面板 + 背光 PWM）。调用前需先 Delay_Init()。
 *
 * @return  none
 */
void LCD_Init(void)
{
    lcd_gpio_init();
    lcd_spi_init();
    lcd_dma_init();
    lcd_panel_init();
    lcd_backlight_pwm_init();
}

/*********************************************************************
 * @fn      LCD_BacklightSet
 *
 * @brief   设置背光亮度（PWM 占空比）。
 *
 * @param   percent - 0..100，超过 100 按 100 处理
 *
 * @return  none
 */
void LCD_BacklightSet(uint8_t percent)
{
    uint32_t pulse;

    if(percent > 100)
    {
        percent = 100;
    }
    pulse = (uint32_t)percent * (LCD_BL_PWM_ARR + 1) / 100;
    TIM_SetCompare3(TIM3, (uint16_t)pulse);
}

/*********************************************************************
 * @fn      LCD_Backlight
 *
 * @brief   背光开关（全亮 / 全灭）。
 *
 * @param   on - 0 关闭，非 0 打开
 *
 * @return  none
 */
void LCD_Backlight(uint8_t on)
{
    LCD_BacklightSet(on ? 100 : 0);
}

/*********************************************************************
 * @fn      LCD_SetWindow
 *
 * @brief   设置绘制窗口。调用后 CS 保持低、DC 为高，
 *          调用方随后发送像素数据并自行拉高 CS。
 *
 * @param   x0, y0 - 左上角坐标
 * @param   x1, y1 - 右下角坐标
 *
 * @return  none
 */
void LCD_SetWindow(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1)
{
    uint8_t buf[4];

    lcd_pixel_mode(0);              /* 窗口命令一律 8bit */
    LCD_CS_LOW();

    LCD_DC_LOW();
    lcd_spi_tx(0x2A);                       /* CASET */
    lcd_spi_wait_idle();
    LCD_DC_HIGH();
    buf[0] = (uint8_t)(x0 >> 8);
    buf[1] = (uint8_t)(x0 & 0xFF);
    buf[2] = (uint8_t)(x1 >> 8);
    buf[3] = (uint8_t)(x1 & 0xFF);
    lcd_spi_tx(buf[0]);
    lcd_spi_tx(buf[1]);
    lcd_spi_tx(buf[2]);
    lcd_spi_tx(buf[3]);
    lcd_spi_wait_idle();

    LCD_DC_LOW();
    lcd_spi_tx(0x2B);                       /* RASET */
    lcd_spi_wait_idle();
    LCD_DC_HIGH();
    buf[0] = (uint8_t)(y0 >> 8);
    buf[1] = (uint8_t)(y0 & 0xFF);
    buf[2] = (uint8_t)(y1 >> 8);
    buf[3] = (uint8_t)(y1 & 0xFF);
    lcd_spi_tx(buf[0]);
    lcd_spi_tx(buf[1]);
    lcd_spi_tx(buf[2]);
    lcd_spi_tx(buf[3]);
    lcd_spi_wait_idle();

    LCD_DC_LOW();
    lcd_spi_tx(0x2C);                       /* RAMWR */
    lcd_spi_wait_idle();
    LCD_DC_HIGH();
}

/*********************************************************************
 * @fn      LCD_FillRect
 *
 * @brief   填充矩形。
 *
 * @param   x, y, w, h - 位置与尺寸
 * @param   color      - RGB565 颜色
 *
 * @return  none
 */
void LCD_FillRect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color)
{
    uint32_t count;

    if((w == 0) || (h == 0) || (x >= LCD_W) || (y >= LCD_H))
    {
        return;
    }
    if((uint32_t)x + w > LCD_W)
    {
        w = (uint16_t)(LCD_W - x);
    }
    if((uint32_t)y + h > LCD_H)
    {
        h = (uint16_t)(LCD_H - y);
    }

    LCD_SetWindow(x, y, (uint16_t)(x + w - 1), (uint16_t)(y + h - 1));

    lcd_pixel_mode(1);              /* 像素按 16bit 发送，循环次数减半 */
    count = (uint32_t)w * h;
    while(count--)
    {
        lcd_spi_tx16(color);
    }
    lcd_spi_wait_idle();
    lcd_pixel_mode(0);
    LCD_CS_HIGH();
}

/*********************************************************************
 * @fn      LCD_Fill
 *
 * @brief   全屏填充。
 *
 * @param   color - RGB565 颜色
 *
 * @return  none
 */
void LCD_Fill(uint16_t color)
{
    LCD_FillRect(0, 0, LCD_W, LCD_H, color);
}

/*********************************************************************
 * @fn      LCD_DrawPixel
 *
 * @brief   画一个像素。
 *
 * @param   x, y  - 坐标
 * @param   color - RGB565 颜色
 *
 * @return  none
 */
void LCD_DrawPixel(uint16_t x, uint16_t y, uint16_t color)
{
    if((x >= LCD_W) || (y >= LCD_H))
    {
        return;
    }

    LCD_SetWindow(x, y, x, y);
    lcd_pixel_mode(1);
    lcd_spi_tx16(color);
    lcd_spi_wait_idle();
    lcd_pixel_mode(0);
    LCD_CS_HIGH();
}

/*********************************************************************
 * @fn      LCD_DrawImage
 *
 * @brief   绘制 RGB565 图片。
 *
 * @param   x, y, w, h - 位置与尺寸
 * @param   img        - RGB565 像素数组，按行存放
 *
 * @return  none
 */
void LCD_DrawImage(uint16_t x, uint16_t y, uint16_t w, uint16_t h, const uint16_t *img)
{
    uint32_t count;

    if((img == 0) || (w == 0) || (h == 0) || (x >= LCD_W) || (y >= LCD_H))
    {
        return;
    }
    if(((uint32_t)x + w > LCD_W) || ((uint32_t)y + h > LCD_H))
    {
        return;
    }

    LCD_SetWindow(x, y, (uint16_t)(x + w - 1), (uint16_t)(y + h - 1));

    lcd_pixel_mode(1);
    count = (uint32_t)w * h;
    while(count--)
    {
        lcd_spi_tx16(*img++);
    }
    lcd_spi_wait_idle();
    lcd_pixel_mode(0);
    LCD_CS_HIGH();
}

/*********************************************************************
 * @fn      LCD_DrawImageAsync
 *
 * @brief   用 DMA 异步发送一块 RGB565 图像，完成后调用 done_cb。
 *          调用后立即返回；done_cb 在 DMA 完成中断里执行。
 *
 * @param   x, y, w, h - 位置与尺寸
 * @param   img        - RGB565 像素数组
 * @param   done_cb    - 完成回调，可为 NULL
 *
 * @return  none
 */
void LCD_DrawImageAsync(uint16_t x, uint16_t y, uint16_t w, uint16_t h,
                        const uint16_t *img, void (*done_cb)(void))
{
    uint32_t count;

    if((img == 0) || (w == 0) || (h == 0) || (x >= LCD_W) || (y >= LCD_H))
    {
        if(done_cb)
        {
            done_cb();
        }
        return;
    }
    if(((uint32_t)x + w > LCD_W) || ((uint32_t)y + h > LCD_H))
    {
        if(done_cb)
        {
            done_cb();
        }
        return;
    }

    count = (uint32_t)w * h;
    if(count > 0xFFFF)
    {
        /* DMA 单次计数上限 16bit，超大区域退回阻塞发送 */
        LCD_DrawImage(x, y, w, h, img);
        if(done_cb)
        {
            done_cb();
        }
        return;
    }

    LCD_SetWindow(x, y, (uint16_t)(x + w - 1), (uint16_t)(y + h - 1));
    lcd_pixel_mode(1);

    lcd_async_done_cb = done_cb;

    DMA_Cmd(DMA1_Channel5, DISABLE);
    DMA1_Channel5->MADDR = (uint32_t)img;
    DMA_SetCurrDataCounter(DMA1_Channel5, (uint16_t)count);
    DMA_ClearITPendingBit(DMA1_IT_TC5);
    DMA_Cmd(DMA1_Channel5, ENABLE);
}

/*********************************************************************
 * @fn      LCD_DrawChar
 *
 * @brief   绘制一个 8x16 ASCII 字符。
 *
 * @param   x, y  - 左上角坐标
 * @param   ch    - 字符
 * @param   fc    - 前景色
 * @param   bc    - 背景色
 *
 * @return  none
 */
void LCD_DrawChar(uint16_t x, uint16_t y, char ch, uint16_t fc, uint16_t bc)
{
    const uint8_t *glyph;
    uint8_t bits;
    uint16_t line[LCD_FONT_W];
    uint16_t row, col;

    if(((uint32_t)x + LCD_FONT_W > LCD_W) || ((uint32_t)y + LCD_FONT_H > LCD_H))
    {
        return;
    }
    if((ch < LCD_FONT_FIRST) || (ch > LCD_FONT_LAST))
    {
        ch = ' ';
    }
    glyph = lcd_font8x16[(uint8_t)ch - LCD_FONT_FIRST];

    LCD_SetWindow(x, y, (uint16_t)(x + LCD_FONT_W - 1), (uint16_t)(y + LCD_FONT_H - 1));

    lcd_pixel_mode(1);
    for(row = 0; row < LCD_FONT_H; row++)
    {
        bits = glyph[row];
        for(col = 0; col < LCD_FONT_W; col++)
        {
            line[col] = (bits & (0x80 >> col)) ? fc : bc;
        }
        for(col = 0; col < LCD_FONT_W; col++)
        {
            lcd_spi_tx16(line[col]);
        }
    }
    lcd_spi_wait_idle();
    lcd_pixel_mode(0);
    LCD_CS_HIGH();
}

/*********************************************************************
 * @fn      LCD_DrawString
 *
 * @brief   绘制 ASCII 字符串。
 *
 * @param   x, y  - 左上角坐标
 * @param   str   - 字符串
 * @param   fc    - 前景色
 * @param   bc    - 背景色
 *
 * @return  none
 */
void LCD_DrawString(uint16_t x, uint16_t y, const char *str, uint16_t fc, uint16_t bc)
{
    if(str == 0)
    {
        return;
    }

    while(*str)
    {
        if((uint32_t)x + LCD_FONT_W > LCD_W)
        {
            break;
        }
        LCD_DrawChar(x, y, *str++, fc, bc);
        x = (uint16_t)(x + LCD_FONT_W);
    }
}
