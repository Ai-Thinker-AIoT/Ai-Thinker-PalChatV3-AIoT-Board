/**
 * @file ui_dash.c
 * @brief V3 仪表盘 UI。
 * @author xemowo (xemowo@qq.com)
 * @version 0.1.1
 * @date 2026-12-10
 *
 * @copyright Copyright (c) 2026
 */

/********************************** (C) COPYRIGHT *******************************
* File Name          : ui_dash.c
* Description        : V3 extension board dashboard UI (LVGL 9.4).
*
* 主界面：RTC 时间/日期 + 温湿度 + CH32|M64 状态 + 8 设备图标
* 按键反馈：蒙版 + 160x160 卡片，图标 + "设备·开/关"
*******************************************************************************/
#include "lvgl.h"
#include "ui_dash.h"
#include "ui_icons.h"

#define COL_BG          0x000000U
#define COL_CARD        0x11161dU
#define COL_CELL        0x0f141bU
#define COL_LINE        0xffffffU
#define COL_DIV         0x4b5563U
#define COL_TEXT        0xf2f5f8U
#define COL_MUTED       0x8a97a6U
#define COL_INACTIVE    0x6b7280U
#define COL_ACTIVE      0x86efacU
#define COL_DARK        0x0a0e14U
#define COL_GREEN       0x4ade80U
#define COL_RED         0xef4444U

extern const lv_font_t ui_font_date;
extern const lv_font_t ui_font_sensor;
extern const lv_font_t ui_font_ir;
extern const lv_font_t ui_font_24;
extern const lv_font_t ui_font_32;
extern const lv_font_t ui_font_seg;

/* 屏幕格子顺序固定：灯、风扇、窗帘、门锁、电视、扫地机、插座、马桶 */
static const char *const dev_names[8] =
{
    "灯", "风扇", "窗帘", "门锁", "电视", "扫地机", "插座", "马桶"
};

static const lv_image_dsc_t *const dev_icon_32[8] =
{
    &ui_icon_light_32, &ui_icon_fan_32, &ui_icon_curtain_32, &ui_icon_lock_32,
    &ui_icon_tv_32, &ui_icon_vacuum_32, &ui_icon_socket_32, &ui_icon_toilet_32
};

static const lv_image_dsc_t *const dev_icon_80[8] =
{
    &ui_icon_light_80, &ui_icon_fan_80, &ui_icon_curtain_80, &ui_icon_lock_80,
    &ui_icon_tv_80, &ui_icon_vacuum_80, &ui_icon_socket_80, &ui_icon_toilet_80
};


/* 屏幕格子索引（也是设备索引） -> LED 编号（0=LED1..7=LED8） */
static const uint8_t dev_led[8] = { 0, 1, 2, 3, 4, 5, 6, 7 };

/* 图标点亮时的格子底色（与 LED 颜色一致） */
static const uint32_t led_colors[8] =
{
    0xff1744U, 0xff9100U, 0xffea00U, 0x00e676U,
    0x00b0ffU, 0xff2d95U, 0xd500f9U, 0xffffffU
};

/* 亮色底（橙/黄/绿/青/白）上图标反色为深色 */
static const uint8_t icon_dark_on_active[8] = { 0, 1, 1, 1, 1, 0, 0, 1 };

/* 反馈图标区用该设备颜色做背景；亮色底改用深色前景 */
static const uint8_t popup_dark_fg[8] = { 0, 1, 1, 1, 1, 0, 0, 1 };

static const char *const weekday_names[7] =
{
    "周一", "周二", "周三", "周四", "周五", "周六", "周日"
};

static lv_obj_t *time_row;
static lv_obj_t *time_hour_label;
static lv_obj_t *time_colon_label;
static lv_obj_t *time_minute_label;
static uint8_t   time_colon_on = 1U;
static uint32_t  time_colon_ms;
static lv_obj_t *date_label;
static lv_obj_t *sensor_label;
static lv_obj_t *ir_code_label;

static lv_obj_t *seg_high;
static lv_obj_t *seg_left_label;
static lv_obj_t *seg_right_label;

static lv_obj_t *cells[8];
static lv_obj_t *icons[8];

static lv_obj_t *popup_mask;
static lv_obj_t *popup_card;
static lv_obj_t *popup_icon_bg;
static lv_obj_t *popup_img;
static lv_obj_t *popup_row;
static lv_obj_t *popup_name;
static lv_obj_t *popup_dot;
static lv_obj_t *popup_state;

static uint32_t popup_start_ms;
static uint8_t  popup_visible;
static uint8_t  popup_idx;

/*********************************************************************
 * @fn      make_box
 *
 * @brief   创建圆角矩形对象。
 *
 * @param   parent, x, y, w, h - 位置尺寸
 * @param   bg, border, radius - 颜色与圆角
 *
 * @return  对象
 */
static lv_obj_t *make_box(lv_obj_t *parent, int32_t x, int32_t y,
                          int32_t w, int32_t h,
                          uint32_t bg, uint32_t border, int32_t radius)
{
    lv_obj_t *o = lv_obj_create(parent);

    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_bg_color(o, lv_color_hex(bg), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(o, border ? 2 : 0, 0);
    lv_obj_set_style_border_color(o, lv_color_hex(border ? border : COL_LINE), 0);
    lv_obj_set_style_radius(o, radius, 0);
    lv_obj_set_style_pad_all(o, 0, 0);
    lv_obj_set_style_shadow_width(o, 0, 0);
    lv_obj_set_flag(o, LV_OBJ_FLAG_SCROLLABLE, false);

    return o;
}

/*********************************************************************
 * @fn      make_label
 *
 * @brief   创建标签。
 *
 * @param   parent, text, font, color, x, y
 *
 * @return  标签对象
 */
static lv_obj_t *make_label(lv_obj_t *parent, const char *text,
                            const lv_font_t *font, uint32_t color,
                            int32_t x, int32_t y)
{
    lv_obj_t *l = lv_label_create(parent);

    lv_label_set_text(l, text);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    lv_obj_set_pos(l, x, y);

    return l;
}

/*********************************************************************
 * @fn      set_icon_color
 *
 * @brief   设置图标染色。
 *
 * @param   img   - 图像对象
 * @param   color - 颜色
 *
 * @return  none
 */
static void set_icon_color(lv_obj_t *img, uint32_t color)
{
    lv_obj_set_style_image_recolor(img, lv_color_hex(color), 0);
    lv_obj_set_style_image_recolor_opa(img, LV_OPA_COVER, 0);
}

/*********************************************************************
 * @fn      UI_DashInit
 *
 * @brief   创建仪表盘主界面与按键反馈层。
 *
 * @return  none
 */
void UI_DashInit(void)
{
    lv_obj_t *scr = lv_screen_active();
    lv_obj_t *top;
    lv_obj_t *seg;
    lv_obj_t *line;
    lv_obj_t *row;
    int i;

    lv_obj_set_style_bg_color(scr, lv_color_hex(COL_BG), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(scr, 0, 0);

    /* ---------- 顶部卡片：时间 / 温湿度 ---------- */
    top = make_box(scr, 10, 16, 220, 80, COL_CARD, COL_LINE, 14);

    /* 时间拆成小时 / 冒号 / 分钟三个标签，冒号只切透明度，数字不会跟着动 */
    time_row = lv_obj_create(top);
    lv_obj_remove_style_all(time_row);
    lv_obj_set_pos(time_row, 12, 12);
    lv_obj_set_size(time_row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(time_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(time_row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(time_row, 0, 0);
    lv_obj_set_style_pad_column(time_row, 0, 0);
    lv_obj_set_flag(time_row, LV_OBJ_FLAG_SCROLLABLE, false);

    time_hour_label = lv_label_create(time_row);
    lv_label_set_text(time_hour_label, "12");
    lv_obj_set_style_text_font(time_hour_label, &ui_font_24, 0);
    lv_obj_set_style_text_color(time_hour_label, lv_color_hex(COL_TEXT), 0);

    time_colon_label = lv_label_create(time_row);
    lv_label_set_text(time_colon_label, ":");
    lv_obj_set_style_text_font(time_colon_label, &ui_font_24, 0);
    lv_obj_set_style_text_color(time_colon_label, lv_color_hex(COL_TEXT), 0);
    lv_obj_set_width(time_colon_label, lv_font_get_glyph_width(&ui_font_24, ':', 0));
    lv_obj_set_style_text_align(time_colon_label, LV_TEXT_ALIGN_CENTER, 0);
    /* 冒号字形在 24px 字体里比数字中心低约 2px，向上微调 */
    lv_obj_set_style_translate_y(time_colon_label, -2, 0);

    time_minute_label = lv_label_create(time_row);
    lv_label_set_text(time_minute_label, "48");
    lv_obj_set_style_text_font(time_minute_label, &ui_font_24, 0);
    lv_obj_set_style_text_color(time_minute_label, lv_color_hex(COL_TEXT), 0);

    line = make_box(top, 12, 43, 198, 1, COL_DIV, 0, 0);
    LV_UNUSED(line);

    date_label = make_label(top, "周三 12/09", &ui_font_date, COL_TEXT, 12, 46);

    sensor_label = make_label(top, "24.5°C 56.2%", &ui_font_sensor, COL_TEXT, 90, 18);
    lv_obj_set_width(sensor_label, 120);
    lv_obj_set_style_text_align(sensor_label, LV_TEXT_ALIGN_RIGHT, 0);
    lv_label_set_long_mode(sensor_label, LV_LABEL_LONG_MODE_CLIP);

    ir_code_label = make_label(top, "未学习", &ui_font_ir, COL_TEXT, 112, 46);
    lv_obj_set_width(ir_code_label, 98);
    lv_obj_set_style_text_align(ir_code_label, LV_TEXT_ALIGN_RIGHT, 0);
    lv_label_set_long_mode(ir_code_label, LV_LABEL_LONG_MODE_CLIP);

    /* ---------- CH32 | M64 状态框 ---------- */
    seg = make_box(scr, 10, 108, 220, 42, COL_CARD, COL_LINE, 21);

    /* 绿色滑块：填满半个分段框 */
    seg_high = make_box(seg, 0, 0, 108, 38, COL_ACTIVE, 0, 19);

    {
        lv_obj_t *half = make_box(seg, 0, 0, 108, 38, COL_CARD, 0, 0);
        lv_obj_set_style_bg_opa(half, LV_OPA_TRANSP, 0);
        seg_left_label = make_label(half, "CH32", &ui_font_seg, COL_DARK, 0, 0);
        lv_obj_center(seg_left_label);
    }

    {
        lv_obj_t *half = make_box(seg, 108, 0, 108, 38, COL_CARD, 0, 0);
        lv_obj_set_style_bg_opa(half, LV_OPA_TRANSP, 0);
        seg_right_label = make_label(half, "M64", &ui_font_seg, COL_INACTIVE, 0, 0);
        lv_obj_center(seg_right_label);
    }

    /* ---------- 8 个设备图标 ---------- */
    for(i = 0; i < 8; i++)
    {
        int32_t x = 11 + (i % 4) * 56;
        int32_t y = 162 + (i / 4) * 56;

        cells[i] = make_box(scr, x, y, 50, 50, COL_CELL, COL_LINE, 12);

        icons[i] = lv_image_create(cells[i]);
        lv_image_set_src(icons[i], dev_icon_32[i]);
        lv_obj_set_size(icons[i], 32, 32);
        lv_obj_center(icons[i]);
        set_icon_color(icons[i], COL_TEXT);
    }

    /* ---------- 按键反馈层（默认隐藏） ---------- */
    popup_mask = make_box(scr, 0, 0, 240, 284, 0x000000U, 0, 0);
    lv_obj_set_style_bg_opa(popup_mask, LV_OPA_50, 0);
    lv_obj_add_flag(popup_mask, LV_OBJ_FLAG_HIDDEN);

    {
        popup_card = make_box(popup_mask, 40, 62, 160, 160, COL_CARD, COL_LINE, 16);

        popup_icon_bg = make_box(popup_card, 32, 14, 96, 96, COL_CARD, 0, 20);

        popup_img = lv_image_create(popup_icon_bg);
        lv_image_set_src(popup_img, dev_icon_80[7]);
        lv_obj_set_size(popup_img, 80, 80);
        lv_obj_center(popup_img);
        set_icon_color(popup_img, COL_TEXT);

        popup_row = make_box(popup_card, 0, 112, 160, 40, COL_CARD, 0, 0);
        lv_obj_set_style_bg_opa(popup_row, LV_OPA_TRANSP, 0);
        row = popup_row;
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
        lv_obj_set_style_flex_main_place(row, LV_FLEX_ALIGN_CENTER, 0);
        lv_obj_set_style_flex_cross_place(row, LV_FLEX_ALIGN_CENTER, 0);
        lv_obj_set_style_pad_column(row, 4, 0);

        popup_name  = make_label(row, "灯", &ui_font_32, COL_TEXT, 0, 0);
        popup_dot   = make_label(row, "·", &ui_font_32, COL_TEXT, 0, 0);
        popup_state = make_label(row, "开", &ui_font_32, COL_TEXT, 0, 0);
    }

    popup_visible = 0;
    popup_start_ms = 0;
}

/*********************************************************************
 * @fn      UI_DashSetTime
 *
 * @brief   更新时间/日期标签。
 *
 * @param   hour, minute, weekday, month, day
 *
 * @return  none
 */
void UI_DashSetTime(uint8_t hour, uint8_t minute, uint8_t second,
                    uint8_t weekday, uint8_t month, uint8_t day)
{
    char buf[24];

    (void)second;       /* 冒号闪烁改由 UI_DashTick 每 500ms 驱动 */

    lv_snprintf(buf, sizeof(buf), "%02u", hour);
    if(lv_strcmp(lv_label_get_text(time_hour_label), buf) != 0)
    {
        lv_label_set_text(time_hour_label, buf);
    }

    lv_snprintf(buf, sizeof(buf), "%02u", minute);
    if(lv_strcmp(lv_label_get_text(time_minute_label), buf) != 0)
    {
        lv_label_set_text(time_minute_label, buf);
    }

    lv_snprintf(buf, sizeof(buf), "%s %02u/%02u", weekday_names[weekday % 7], month, day);
    if(lv_strcmp(lv_label_get_text(date_label), buf) != 0)
    {
        lv_label_set_text(date_label, buf);
    }
}

/*********************************************************************
 * @fn      UI_DashSetSensor
 *
 * @brief   更新温湿度标签。
 *
 * @param   temp_x10, rh_x10
 *
 * @return  none
 */
void UI_DashSetSensor(int16_t temp_x10, uint16_t rh_x10)
{
    char buf[32];
    int16_t t_abs = (temp_x10 < 0) ? (int16_t)(-temp_x10) : temp_x10;

    lv_snprintf(buf, sizeof(buf), "%s%d.%d°C  %d.%d%%",
                (temp_x10 < 0) ? "-" : "",
                (int)(t_abs / 10), (int)(t_abs % 10),
                (int)(rh_x10 / 10), (int)(rh_x10 % 10));
    lv_label_set_text(sensor_label, buf);
}

/*********************************************************************
 * @fn      UI_DashSetIRCode
 *
 * @brief   更新底部红外学习码栏（显示前 6 字节）。
 *
 * @param   data - 学习码，NULL/0 表示未学习
 * @param   len  - 长度
 *
 * @return  none
 */
void UI_DashSetIRCode(const uint8_t *data, uint16_t len)
{
    char buf[80];
    int n;
    uint16_t i;

    if(data == NULL || len == 0)
    {
        lv_label_set_text(ir_code_label, "未学习");
        return;
    }

    n = lv_snprintf(buf, sizeof(buf), "");
    for(i = 0; i < 5 && i < len; i++)
    {
        n += lv_snprintf(buf + n, sizeof(buf) - n, "%02X ", data[i]);
    }
    lv_label_set_text(ir_code_label, buf);
}

/*********************************************************************
 * @fn      UI_DashSetMode
 *
 * @brief   设置 CH32/M64 当前状态（浅绿色高亮）。
 *
 * @param   m64_active - 0=CH32, 1=M64
 *
 * @return  none
 */
void UI_DashSetMode(uint8_t m64_active)
{
    lv_anim_t a;
    int32_t target = m64_active ? 108 : 0;

    lv_anim_delete(seg_high, (lv_anim_exec_xcb_t)lv_obj_set_x);
    lv_anim_init(&a);
    lv_anim_set_var(&a, seg_high);
    lv_anim_set_exec_cb(&a, (lv_anim_exec_xcb_t)lv_obj_set_x);
    lv_anim_set_values(&a, lv_obj_get_x(seg_high), target);
    lv_anim_set_duration(&a, 220);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_start(&a);

    if(m64_active)
    {
        lv_obj_set_style_text_color(seg_left_label, lv_color_hex(COL_INACTIVE), 0);
        lv_obj_set_style_text_color(seg_right_label, lv_color_hex(COL_DARK), 0);
    }
    else
    {
        lv_obj_set_style_text_color(seg_left_label, lv_color_hex(COL_DARK), 0);
        lv_obj_set_style_text_color(seg_right_label, lv_color_hex(COL_INACTIVE), 0);
    }
}

/*********************************************************************
 * @fn      UI_DashSetDevice
 *
 * @brief   更新某个设备图标的状态（底色 = LED 颜色）。
 *
 * @param   idx - 0..7
 * @param   on  - 1=点亮
 *
 * @return  none
 */
void UI_DashSetDevice(uint8_t idx, uint8_t on)
{
    uint32_t fg = COL_TEXT;
    uint8_t led;

    if(idx > 7)
    {
        return;
    }

    led = dev_led[idx];
    lv_obj_set_style_bg_color(cells[idx],
                              lv_color_hex(on ? led_colors[led] : COL_CELL), 0);

    if(on && icon_dark_on_active[led])
    {
        fg = COL_DARK;
    }
    set_icon_color(icons[idx], fg);
}

/*********************************************************************
 * @fn      popup_cell_x / popup_cell_y
 *
 * @brief   设备图标格在屏幕上的坐标（反馈动画的起点/终点）。
 *
 * @return  坐标
 */
static int32_t popup_cell_x(uint8_t idx)
{
    return 11 + (int32_t)(idx % 4) * 56;
}

static int32_t popup_cell_y(uint8_t idx)
{
    return 162 + (int32_t)(idx / 4) * 56;
}

/*********************************************************************
 * @fn      popup_open_exec
 *
 * @brief   从被按下的图标格展开到屏幕中央的卡片。
 *
 * @param   var - 卡片对象
 * @param   v   - 0..100
 *
 * @return  none
 */
static void popup_set_opa(lv_opa_t opa)
{
    lv_obj_set_style_opa(popup_card, opa, 0);
    lv_obj_set_style_opa(popup_icon_bg, opa, 0);
    lv_obj_set_style_opa(popup_img, opa, 0);
    lv_obj_set_style_opa(popup_row, opa, 0);
    lv_obj_set_style_opa(popup_name, opa, 0);
    lv_obj_set_style_opa(popup_dot, opa, 0);
    lv_obj_set_style_opa(popup_state, opa, 0);
}

static void popup_open_exec(void *var, int32_t v)
{
    lv_obj_t *card = (lv_obj_t *)var;
    int32_t sx = popup_cell_x(popup_idx);
    int32_t sy = popup_cell_y(popup_idx);
    int32_t w = 50 + (110 * v) / 100;
    int32_t x = sx + ((40 - sx) * v) / 100;
    int32_t y = sy + ((62 - sy) * v) / 100;

    lv_obj_set_size(card, w, w);
    lv_obj_set_pos(card, x, y);
    lv_obj_set_style_bg_opa(popup_mask, (lv_opa_t)((127 * v) / 100), 0);
}

/*********************************************************************
 * @fn      popup_close_exec
 *
 * @brief   卡片缩回被按下的图标格。
 *
 * @param   var - 卡片对象
 * @param   v   - 0..100
 *
 * @return  none
 */
static void popup_close_exec(void *var, int32_t v)
{
    lv_obj_t *card = (lv_obj_t *)var;
    int32_t ex = popup_cell_x(popup_idx);
    int32_t ey = popup_cell_y(popup_idx);
    int32_t w = 160 - (110 * v) / 100;
    int32_t x = 40 + ((ex - 40) * v) / 100;
    int32_t y = 62 + ((ey - 62) * v) / 100;

    lv_obj_set_size(card, w, w);
    lv_obj_set_pos(card, x, y);
    lv_obj_set_style_bg_opa(popup_mask, (lv_opa_t)(127 - (127 * v) / 100), 0);
    popup_set_opa((lv_opa_t)(255 - (255 * v) / 100));
}

/*********************************************************************
 * @fn      popup_close_done
 *
 * @brief   缩回动画结束：隐藏蒙版并复位卡片。
 *
 * @param   a - 动画
 *
 * @return  none
 */
static void popup_close_done(lv_anim_t *a)
{
    LV_UNUSED(a);
    lv_obj_add_flag(popup_mask, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_size(popup_card, 160, 160);
    lv_obj_set_pos(popup_card, 40, 62);
}

/*********************************************************************
 * @fn      UI_DashShowFeedback
 *
 * @brief   显示按键反馈卡片（带展开动画，2 秒后由 UI_DashTick 隐藏）。
 *
 * @param   idx - 设备索引
 * @param   on  - 1=开, 0=关
 *
 * @return  none
 */
void UI_DashShowFeedback(uint8_t idx, uint8_t on)
{
    lv_anim_t a;

    if(idx > 7)
    {
        return;
    }

    uint8_t led = dev_led[idx];
    uint32_t fg = popup_dark_fg[led] ? COL_DARK : COL_TEXT;

    lv_anim_delete(popup_card, popup_open_exec);
    lv_anim_delete(popup_card, popup_close_exec);

    popup_idx = idx;

    lv_obj_set_style_bg_color(popup_card, lv_color_hex(COL_CARD), 0);
    lv_obj_set_style_bg_color(popup_icon_bg, lv_color_hex(led_colors[led]), 0);
    lv_image_set_src(popup_img, dev_icon_80[idx]);
    set_icon_color(popup_img, fg);
    lv_label_set_text(popup_name, dev_names[idx]);
    lv_obj_set_style_text_color(popup_name, lv_color_hex(COL_TEXT), 0);
    lv_obj_set_style_text_color(popup_dot, lv_color_hex(COL_TEXT), 0);
    lv_label_set_text(popup_state, on ? "开" : "关");
    lv_obj_set_style_text_color(popup_state,
                                lv_color_hex(on ? COL_GREEN : COL_RED), 0);

    popup_set_opa(LV_OPA_COVER);
    lv_obj_set_size(popup_card, 50, 50);
    lv_obj_set_pos(popup_card, popup_cell_x(idx), popup_cell_y(idx));
    lv_obj_set_style_bg_opa(popup_mask, LV_OPA_TRANSP, 0);
    lv_obj_remove_flag(popup_mask, LV_OBJ_FLAG_HIDDEN);

    lv_anim_init(&a);
    lv_anim_set_var(&a, popup_card);
    lv_anim_set_exec_cb(&a, popup_open_exec);
    lv_anim_set_values(&a, 0, 100);
    lv_anim_set_duration(&a, 220);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_start(&a);

    popup_start_ms = lv_tick_get();
    popup_visible  = 1;
}

/*********************************************************************
 * @fn      UI_DashHideFeedback
 *
 * @brief   隐藏按键反馈卡片。
 *
 * @return  none
 */
void UI_DashHideFeedback(void)
{
    lv_anim_delete(popup_card, popup_open_exec);
    lv_anim_delete(popup_card, popup_close_exec);
    lv_obj_add_flag(popup_mask, LV_OBJ_FLAG_HIDDEN);
    popup_visible = 0;
}

/*********************************************************************
 * @fn      UI_DashTick
 *
 * @brief   反馈卡片 2 秒超时处理。
 *
 * @return  none
 */
void UI_DashTick(void)
{
    uint32_t now = lv_tick_get();

    /* 冒号每 500ms 切换一次透明度，数字位置不动 */
    if(time_colon_ms == 0U)
    {
        time_colon_ms = now;
    }
    else if((uint32_t)(now - time_colon_ms) >= 500U)
    {
        time_colon_ms = now;
        time_colon_on ^= 1U;
        lv_obj_set_style_opa(time_colon_label,
                             time_colon_on ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    }

    if(popup_visible && (uint32_t)(lv_tick_get() - popup_start_ms) >= 2000U)
    {
        lv_anim_t a;

        popup_visible = 0;
        lv_anim_delete(popup_card, popup_open_exec);
        lv_anim_delete(popup_card, popup_close_exec);

        lv_anim_init(&a);
        lv_anim_set_var(&a, popup_card);
        lv_anim_set_exec_cb(&a, popup_close_exec);
        lv_anim_set_values(&a, 0, 100);
        lv_anim_set_duration(&a, 180);
        lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
        lv_anim_set_completed_cb(&a, popup_close_done);
        lv_anim_start(&a);
    }
}

/*********************************************************************
 * @fn      UI_DashFeedbackActive
 *
 * @brief   反馈卡片是否显示中。
 *
 * @return  1=显示中
 */
uint8_t UI_DashFeedbackActive(void)
{
    return popup_visible;
}
