/**
 * @file lv_port_disp.c
 * @brief LVGL 显示端口（SPI2 DMA 双缓冲）。
 * @author xemowo (xemowo@qq.com)
 * @version 0.1.1
 * @date 2026-12-10
 *
 * @copyright Copyright (c) 2026
 */

/********************************** (C) COPYRIGHT *******************************
* File Name          : lv_port_disp.c
* Description        : LVGL 9.4 display port for the ST7789 240x284 SPI LCD.
*
* 双缓冲 + SPI2 TX DMA（DMA1_Channel5）：
*   - LVGL 渲染下一块到另一个 buffer 时，DMA 正在发送上一块
*   - DMA 完成中断里恢复 8bit/CS 并调用 lv_display_flush_ready()
* 每个 buffer 240x40 像素（19.2KB），两块共 38.4KB。
*******************************************************************************/
#include "lvgl.h"
#include "lcd_st7789.h"
#include "lv_port_disp.h"
#include "debug.h"

#define LV_DISP_BUF_LINES   40

static uint8_t disp_buf1[LCD_W * LV_DISP_BUF_LINES * 2];
static uint8_t disp_buf2[LCD_W * LV_DISP_BUF_LINES * 2];
static lv_display_t *disp;

/*********************************************************************
 * @fn      lv_port_disp_flush_done
 *
 * @brief   DMA 发送完成回调（中断上下文），通知 LVGL 该 buffer 已释放。
 *
 * @return  none
 */
static void lv_port_disp_flush_done(void)
{
    lv_display_flush_ready(disp);
}

/*********************************************************************
 * @fn      lv_port_disp_flush
 *
 * @brief   LVGL 刷新回调：启动 DMA 发送一块 RGB565 区域，立即返回。
 *
 * @param   drv     - 显示设备
 * @param   area    - 刷新区域
 * @param   px_map  - RGB565 像素数据
 *
 * @return  none
 */
static void lv_port_disp_flush(lv_display_t *drv, const lv_area_t *area, uint8_t *px_map)
{
    static uint8_t first_flush = 1;
    uint16_t w = (uint16_t)(area->x2 - area->x1 + 1);
    uint16_t h = (uint16_t)(area->y2 - area->y1 + 1);

    if(first_flush)
    {
        first_flush = 0;
        printf("FLUSH %d,%d %d,%d\r\n", (int)area->x1, (int)area->y1,
               (int)area->x2, (int)area->y2);
    }

    LCD_DrawImageAsync((uint16_t)area->x1, (uint16_t)area->y1, w, h,
                       (const uint16_t *)px_map, lv_port_disp_flush_done);
}

/*********************************************************************
 * @fn      lv_port_disp_init
 *
 * @brief   创建并注册 LVGL 9 显示设备（双缓冲，局部刷新）。
 *
 * @return  none
 */
void lv_port_disp_init(void)
{
    disp = lv_display_create(LCD_W, LCD_H);
    lv_display_set_flush_cb(disp, lv_port_disp_flush);
    lv_display_set_buffers(disp, disp_buf1, disp_buf2, sizeof(disp_buf1),
                           LV_DISPLAY_RENDER_MODE_PARTIAL);
}
