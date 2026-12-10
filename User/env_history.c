/**
 * @file env_history.c
 * @brief 温湿度历史记录与曲线页（坐标系、双 Y 轴、实时统计）。
 * @author xemowo (xemowo@qq.com)
 * @version 0.1.1
 * @date 2026-12-10
 *
 * @copyright Copyright (c) 2026
 */

/*
 *@Note
 * 历史缓冲放在内部 SRAM：90 点，每 20 秒一个点，约 30 分钟。
 * 曲线页不创建新任务，EnvHistory_Tick 在 UI 任务里调用。
 * 温度使用左轴 0..40℃，湿度使用右轴 0..100%。
 */

#include "env_history.h"
#include "lvgl.h"
#include "rtc_clock.h"
#include "debug.h"

extern const lv_font_t cn_font_12;
extern const lv_font_t cn_font_16;
extern const lv_font_t ui_font_sensor;

#define ENV_POINTS           90U
#define ENV_INTERVAL_MS      20000U

#define ENV_PLOT_X           30
#define ENV_PLOT_Y           30
#define ENV_PLOT_W           150
#define ENV_PLOT_H           96

#define COL_BG               0x05080bU
#define COL_CARD             0x11161dU
#define COL_CARD_BOTTOM      0x0c1218U
#define COL_LINE             0x26333fU
#define COL_GRID             0x202b36U
#define COL_TEXT             0xf2f5f8U
#define COL_MUTED            0x8a97a6U
#define COL_FAINT            0x667586U
#define COL_TEMP             0xffb454U
#define COL_RH               0x00b0ffU
#define COL_ACCENT           0x86efacU

typedef struct
{
    int16_t  temp_x10;
    uint16_t rh_x10;
    uint32_t time_sec;
} env_sample_t;

static env_sample_t env_buf[ENV_POINTS];
static uint8_t  env_head;
static uint8_t  env_count;

static int16_t  env_latest_temp;
static uint16_t env_latest_rh;
static uint8_t  env_latest_valid;
static uint32_t env_last_sample_ms;
static uint32_t env_ui_last_ms;

static lv_obj_t *env_scr;
static lv_obj_t *env_temp_value;
static lv_obj_t *env_rh_value;
static lv_obj_t *env_temp_range;
static lv_obj_t *env_rh_range;
static lv_obj_t *env_temp_line;
static lv_obj_t *env_rh_line;
static lv_obj_t *env_temp_dot;
static lv_obj_t *env_rh_dot;
static lv_obj_t *env_x_label[3];

static lv_point_precise_t env_temp_pts[ENV_POINTS];
static lv_point_precise_t env_rh_pts[ENV_POINTS];

/*********************************************************************
 * @fn      env_label
 *
 * @brief   创建曲线页标签。
 */
static lv_obj_t *env_label(lv_obj_t *parent, const char *text,
                           const lv_font_t *font, uint32_t color,
                           int32_t x, int32_t y, int32_t w,
                           lv_text_align_t align)
{
    lv_obj_t *l = lv_label_create(parent);

    lv_label_set_text(l, text);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    lv_obj_set_pos(l, x, y);
    lv_obj_set_width(l, w);
    lv_obj_set_style_text_align(l, align, 0);
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_CLIP);

    return l;
}

/*********************************************************************
 * @fn      env_card
 *
 * @brief   创建曲线页卡片。
 */
static lv_obj_t *env_card(lv_obj_t *parent, int32_t x, int32_t y,
                          int32_t w, int32_t h, int32_t radius)
{
    lv_obj_t *o = lv_obj_create(parent);

    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_bg_color(o, lv_color_hex(COL_CARD), 0);
    lv_obj_set_style_bg_grad_color(o, lv_color_hex(COL_CARD_BOTTOM), 0);
    lv_obj_set_style_bg_grad_dir(o, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(o, radius, 0);
    lv_obj_set_style_border_width(o, 1, 0);
    lv_obj_set_style_border_color(o, lv_color_hex(COL_LINE), 0);
    lv_obj_set_style_pad_all(o, 0, 0);
    lv_obj_set_flag(o, LV_OBJ_FLAG_SCROLLABLE, false);

    return o;
}

/*********************************************************************
 * @fn      env_box
 *
 * @brief   创建纯色小方块/圆点。
 */
static lv_obj_t *env_box(lv_obj_t *parent, int32_t x, int32_t y,
                         int32_t w, int32_t h, uint32_t color, int32_t radius)
{
    lv_obj_t *o = lv_obj_create(parent);

    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_bg_color(o, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(o, 0, 0);
    lv_obj_set_style_radius(o, radius, 0);
    lv_obj_set_style_pad_all(o, 0, 0);
    lv_obj_set_flag(o, LV_OBJ_FLAG_SCROLLABLE, false);

    return o;
}

/*********************************************************************
 * @fn      env_now_sec
 *
 * @brief   当前 RTC 时间（当天秒数）。
 */
static uint32_t env_now_sec(void)
{
    rtc_datetime_t dt;

    RTC_ClockGet(&dt);
    return (uint32_t)dt.hour * 3600U + (uint32_t)dt.minute * 60U + (uint32_t)dt.second;
}

/*********************************************************************
 * @fn      env_add_sample
 *
 * @brief   向环形历史缓冲追加一个采样点。
 */
static void env_add_sample(int16_t temp_x10, uint16_t rh_x10, uint32_t now_ms)
{
    env_buf[env_head].temp_x10 = temp_x10;
    env_buf[env_head].rh_x10 = rh_x10;
    env_buf[env_head].time_sec = env_now_sec();

    env_head = (uint8_t)((env_head + 1U) % ENV_POINTS);
    if(env_count < ENV_POINTS)
    {
        env_count++;
    }
    env_last_sample_ms = now_ms;
}

/*********************************************************************
 * @fn      EnvHistory_Init
 *
 * @brief   清空历史缓冲（曲线页对象按需创建）。
 */
void EnvHistory_Init(void)
{
    env_head = 0;
    env_count = 0;
    env_latest_valid = 0;
    env_last_sample_ms = 0;
    env_ui_last_ms = 0;
    printf("ENV HISTORY INIT\r\n");
}

/*********************************************************************
 * @fn      EnvHistory_Push
 *
 * @brief   每 2 秒的传感器更新；内部按 20 秒采样一次。
 */
void EnvHistory_Push(int16_t temp_x10, uint16_t rh_x10)
{
    uint32_t now = lv_tick_get();

    env_latest_temp = temp_x10;
    env_latest_rh = rh_x10;
    env_latest_valid = 1;

    if((env_count == 0U) ||
       ((uint32_t)(now - env_last_sample_ms) >= ENV_INTERVAL_MS))
    {
        env_add_sample(temp_x10, rh_x10, now);
    }
}

/*********************************************************************
 * @fn      EnvHistory_ForceSample
 *
 * @brief   手动追加一个采样点（曲线页 SW6 使用）。
 */
void EnvHistory_ForceSample(void)
{
    if(env_latest_valid)
    {
        env_add_sample(env_latest_temp, env_latest_rh, lv_tick_get());
    }
}

/*********************************************************************
 * @fn      env_fmt_temp
 *
 * @brief   格式化温度，例如 25.3°C。
 */
static void env_fmt_temp(char *buf, uint16_t size, int16_t temp_x10)
{
    int32_t v = temp_x10;
    const char *sign = "";

    if(v < 0)
    {
        sign = "-";
        v = -v;
    }

    lv_snprintf(buf, size, "%s%d.%d°C", sign, (int)(v / 10), (int)(v % 10));
}

/*********************************************************************
 * @fn      env_fmt_rh
 *
 * @brief   格式化湿度，例如 48.6%。
 */
static void env_fmt_rh(char *buf, uint16_t size, uint16_t rh_x10)
{
    lv_snprintf(buf, size, "%d.%d%%", (int)(rh_x10 / 10U), (int)(rh_x10 % 10U));
}

/*********************************************************************
 * @fn      env_fmt_temp_range
 *
 * @brief   格式化温度范围，例如 18.2~27.5℃。
 */
static void env_fmt_temp_range(char *buf, uint16_t size,
                               int16_t min_x10, int16_t max_x10)
{
    int32_t a = min_x10;
    int32_t b = max_x10;
    const char *sa = "";
    const char *sb = "";

    if(a < 0)
    {
        sa = "-";
        a = -a;
    }
    if(b < 0)
    {
        sb = "-";
        b = -b;
    }

    lv_snprintf(buf, size, "%s%d.%d~%s%d.%d℃",
                sa, (int)(a / 10), (int)(a % 10),
                sb, (int)(b / 10), (int)(b % 10));
}

/*********************************************************************
 * @fn      env_fmt_rh_range
 *
 * @brief   格式化湿度范围，例如 35.0~61.0%。
 */
static void env_fmt_rh_range(char *buf, uint16_t size,
                             uint16_t min_x10, uint16_t max_x10)
{
    lv_snprintf(buf, size, "%d.%d~%d.%d%%",
                (int)(min_x10 / 10U), (int)(min_x10 % 10U),
                (int)(max_x10 / 10U), (int)(max_x10 % 10U));
}

/*********************************************************************
 * @fn      env_fmt_time
 *
 * @brief   格式化 HH:MM。
 */
static void env_fmt_time(char *buf, uint16_t size, uint32_t sec)
{
    sec %= 86400U;
    lv_snprintf(buf, size, "%02u:%02u",
                (unsigned)(sec / 3600U), (unsigned)((sec / 60U) % 60U));
}

/*********************************************************************
 * @fn      env_create_screen
 *
 * @brief   创建温湿度曲线页。
 */
static void env_create_screen(void)
{
    lv_obj_t *card;
    lv_obj_t *plot;
    lv_obj_t *o;
    int32_t i;
    static const int32_t y_line[5] = { 30, 54, 78, 102, 126 };
    static const int32_t x_line[5] = { 30, 68, 105, 143, 180 };
    static const char *const temp_axis[5] = { "40", "30", "20", "10", "0" };
    static const char *const rh_axis[5] = { "100", "75", "50", "25", "0" };

    if(env_scr != NULL)
    {
        return;
    }

    env_scr = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(env_scr, lv_color_hex(COL_BG), 0);
    lv_obj_set_style_bg_opa(env_scr, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(env_scr, 0, 0);
    lv_obj_set_flag(env_scr, LV_OBJ_FLAG_SCROLLABLE, false);

    /* 标题 */
    env_box(env_scr, 10, 10, 4, 12, COL_ACCENT, 1);
    env_label(env_scr, "温湿度曲线", &cn_font_16, COL_TEXT,
              20, 4, 180, LV_TEXT_ALIGN_LEFT);
    env_label(env_scr, "最近 30 分钟 · 20 秒/点", &cn_font_12, COL_MUTED,
              20, 25, 210, LV_TEXT_ALIGN_LEFT);

    /* 当前值卡片 */
    card = env_card(env_scr, 10, 42, 104, 50, 12);
    env_label(card, "温度", &cn_font_12, COL_MUTED,
              8, 2, 80, LV_TEXT_ALIGN_LEFT);
    env_temp_value = env_label(card, "--.-°C", &ui_font_sensor, COL_TEMP,
                               8, 16, 92, LV_TEXT_ALIGN_LEFT);
    env_temp_range = env_label(card, "--.-~--.-℃", &cn_font_12, COL_FAINT,
                               8, 33, 92, LV_TEXT_ALIGN_LEFT);

    card = env_card(env_scr, 126, 42, 104, 50, 12);
    env_label(card, "湿度", &cn_font_12, COL_MUTED,
              8, 2, 80, LV_TEXT_ALIGN_LEFT);
    env_rh_value = env_label(card, "--.-%", &ui_font_sensor, COL_RH,
                             8, 16, 92, LV_TEXT_ALIGN_LEFT);
    env_rh_range = env_label(card, "--.-~--.-%", &cn_font_12, COL_FAINT,
                             8, 33, 92, LV_TEXT_ALIGN_LEFT);

    /* 图表卡片 */
    card = env_card(env_scr, 10, 98, 220, 150, 14);
    env_label(card, "最近 30 分钟", &cn_font_12, COL_MUTED,
              8, 4, 110, LV_TEXT_ALIGN_LEFT);

    env_box(card, 130, 8, 6, 6, COL_TEMP, LV_RADIUS_CIRCLE);
    env_label(card, "温度", &cn_font_12, COL_MUTED,
              139, 2, 30, LV_TEXT_ALIGN_LEFT);
    env_box(card, 174, 8, 6, 6, COL_RH, LV_RADIUS_CIRCLE);
    env_label(card, "湿度", &cn_font_12, COL_MUTED,
              183, 2, 30, LV_TEXT_ALIGN_LEFT);

    /* 绘图区边框和网格 */
    plot = lv_obj_create(card);
    lv_obj_set_pos(plot, ENV_PLOT_X, ENV_PLOT_Y);
    lv_obj_set_size(plot, ENV_PLOT_W, ENV_PLOT_H);
    lv_obj_set_style_bg_opa(plot, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(plot, 1, 0);
    lv_obj_set_style_border_color(plot, lv_color_hex(COL_LINE), 0);
    lv_obj_set_style_radius(plot, 0, 0);
    lv_obj_set_style_pad_all(plot, 0, 0);
    lv_obj_set_flag(plot, LV_OBJ_FLAG_SCROLLABLE, false);

    for(i = 0; i < 5; i++)
    {
        o = env_box(card, ENV_PLOT_X, y_line[i], ENV_PLOT_W, 1, COL_GRID, 0);
        (void)o;
        o = env_box(card, x_line[i], ENV_PLOT_Y, 1, ENV_PLOT_H, COL_GRID, 0);
        (void)o;
    }

    for(i = 0; i < 5; i++)
    {
        env_label(card, temp_axis[i], &ui_font_sensor, COL_MUTED,
                  2, (int32_t)(y_line[i] - 7), 26, LV_TEXT_ALIGN_RIGHT);
        env_label(card, rh_axis[i], &ui_font_sensor, COL_MUTED,
                  182, (int32_t)(y_line[i] - 7), 34, LV_TEXT_ALIGN_LEFT);
    }

    /* 曲线（先建线，再建最新点） */
    env_temp_line = lv_line_create(card);
    lv_obj_set_pos(env_temp_line, ENV_PLOT_X, ENV_PLOT_Y);
    lv_obj_set_size(env_temp_line, ENV_PLOT_W, ENV_PLOT_H);
    lv_obj_set_style_line_width(env_temp_line, 2, 0);
    lv_obj_set_style_line_rounded(env_temp_line, true, 0);
    lv_obj_set_style_line_color(env_temp_line, lv_color_hex(COL_TEMP), 0);
    lv_obj_add_flag(env_temp_line, LV_OBJ_FLAG_HIDDEN);

    env_rh_line = lv_line_create(card);
    lv_obj_set_pos(env_rh_line, ENV_PLOT_X, ENV_PLOT_Y);
    lv_obj_set_size(env_rh_line, ENV_PLOT_W, ENV_PLOT_H);
    lv_obj_set_style_line_width(env_rh_line, 2, 0);
    lv_obj_set_style_line_rounded(env_rh_line, true, 0);
    lv_obj_set_style_line_color(env_rh_line, lv_color_hex(COL_RH), 0);
    lv_obj_add_flag(env_rh_line, LV_OBJ_FLAG_HIDDEN);

    env_temp_dot = env_box(card, 0, 0, 6, 6, COL_TEMP, LV_RADIUS_CIRCLE);
    env_rh_dot = env_box(card, 0, 0, 6, 6, COL_RH, LV_RADIUS_CIRCLE);
    lv_obj_add_flag(env_temp_dot, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(env_rh_dot, LV_OBJ_FLAG_HIDDEN);

    /* 时间刻度 */
    env_x_label[0] = env_label(card, "--:--", &cn_font_12, COL_FAINT,
                               5, 136, 50, LV_TEXT_ALIGN_CENTER);
    env_x_label[1] = env_label(card, "--:--", &cn_font_12, COL_FAINT,
                               80, 136, 50, LV_TEXT_ALIGN_CENTER);
    env_x_label[2] = env_label(card, "--:--", &cn_font_12, COL_FAINT,
                               155, 136, 50, LV_TEXT_ALIGN_CENTER);

    /* 底部提示 */
    env_label(env_scr, "SW6 采样 · SW2 返回 · 长按灯退出", &cn_font_12, COL_FAINT,
              0, 254, 240, LV_TEXT_ALIGN_CENTER);

    {
        lv_mem_monitor_t mon;

        lv_mem_monitor(&mon);
        printf("ENV UI free=%u frag=%u%%\r\n",
               (unsigned)mon.free_size, (unsigned)mon.frag_pct);
    }
}

/*********************************************************************
 * @fn      env_x_of_index
 *
 * @brief   第 i 个显示点的 x 坐标（0..PLOT_W-1）。
 */
static int32_t env_x_of_index(uint8_t i, uint8_t count)
{
    if(count <= 1U)
    {
        return (count == 0U) ? 0 : (ENV_PLOT_W - 1);
    }
    return (int32_t)((uint32_t)i * (ENV_PLOT_W - 1) / (count - 1U));
}

/*********************************************************************
 * @fn      EnvHistory_Tick
 *
 * @brief   刷新当前值、范围、曲线和时间刻度。
 */
void EnvHistory_Tick(void)
{
    char buf[40];
    char tbuf[20];
    int16_t tmin = 0;
    int16_t tmax = 0;
    uint16_t rmin = 0;
    uint16_t rmax = 0;
    int32_t i;
    uint8_t idx;
    uint32_t now;

    if(env_scr == NULL)
    {
        return;
    }

    now = lv_tick_get();
    if((uint32_t)(now - env_ui_last_ms) < 500U)
    {
        return;
    }
    env_ui_last_ms = now;

    if(env_latest_valid)
    {
        env_fmt_temp(tbuf, sizeof(tbuf), env_latest_temp);
        lv_label_set_text(env_temp_value, tbuf);
        env_fmt_rh(tbuf, sizeof(tbuf), env_latest_rh);
        lv_label_set_text(env_rh_value, tbuf);
    }

    if(env_count == 0U)
    {
        lv_label_set_text(env_temp_range, "--.-~--.-℃");
        lv_label_set_text(env_rh_range, "--.-~--.-%");
        lv_obj_add_flag(env_temp_line, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(env_rh_line, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(env_temp_dot, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(env_rh_dot, LV_OBJ_FLAG_HIDDEN);
        for(i = 0; i < 3; i++)
        {
            lv_label_set_text(env_x_label[i], "--:--");
        }
        return;
    }

    /* 计算范围和曲线点 */
    for(i = 0; i < (int32_t)env_count; i++)
    {
        env_sample_t *s;

        idx = (uint8_t)((env_head + ENV_POINTS - env_count + i) % ENV_POINTS);
        s = &env_buf[idx];

        if(i == 0)
        {
            tmin = s->temp_x10;
            tmax = s->temp_x10;
            rmin = s->rh_x10;
            rmax = s->rh_x10;
        }
        else
        {
            if(s->temp_x10 < tmin) tmin = s->temp_x10;
            if(s->temp_x10 > tmax) tmax = s->temp_x10;
            if(s->rh_x10 < rmin) rmin = s->rh_x10;
            if(s->rh_x10 > rmax) rmax = s->rh_x10;
        }

        env_temp_pts[i].x = env_x_of_index((uint8_t)i, env_count);
        env_rh_pts[i].x = env_temp_pts[i].x;

        {
            int32_t ty = (int32_t)(ENV_PLOT_H - 1) -
                         ((int32_t)s->temp_x10 * (ENV_PLOT_H - 1)) / 400;
            int32_t ry = (int32_t)(ENV_PLOT_H - 1) -
                         ((int32_t)s->rh_x10 * (ENV_PLOT_H - 1)) / 1000;

            if(ty < 0) ty = 0;
            if(ty >= ENV_PLOT_H) ty = ENV_PLOT_H - 1;
            if(ry < 0) ry = 0;
            if(ry >= ENV_PLOT_H) ry = ENV_PLOT_H - 1;

            env_temp_pts[i].y = ty;
            env_rh_pts[i].y = ry;
        }
    }

    env_fmt_temp_range(buf, sizeof(buf), tmin, tmax);
    lv_label_set_text(env_temp_range, buf);
    env_fmt_rh_range(buf, sizeof(buf), rmin, rmax);
    lv_label_set_text(env_rh_range, buf);

    if(env_count >= 2U)
    {
        lv_line_set_points(env_temp_line, env_temp_pts, env_count);
        lv_line_set_points(env_rh_line, env_rh_pts, env_count);
        lv_obj_remove_flag(env_temp_line, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(env_rh_line, LV_OBJ_FLAG_HIDDEN);
    }
    else
    {
        lv_obj_add_flag(env_temp_line, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(env_rh_line, LV_OBJ_FLAG_HIDDEN);
    }

    /* 最新值圆点 */
    {
        int32_t x = env_x_of_index((uint8_t)(env_count - 1U), env_count);
        int32_t ty = env_temp_pts[env_count - 1U].y;
        int32_t ry = env_rh_pts[env_count - 1U].y;

        lv_obj_set_pos(env_temp_dot,
                       (int32_t)(ENV_PLOT_X + x - 3),
                       (int32_t)(ENV_PLOT_Y + ty - 3));
        lv_obj_set_pos(env_rh_dot,
                       (int32_t)(ENV_PLOT_X + x - 3),
                       (int32_t)(ENV_PLOT_Y + ry - 3));
        lv_obj_remove_flag(env_temp_dot, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(env_rh_dot, LV_OBJ_FLAG_HIDDEN);
    }

    /* 时间刻度：首、中、尾 */
    for(i = 0; i < 3; i++)
    {
        uint8_t sample_i;

        if(i == 0)
        {
            sample_i = 0;
        }
        else if(i == 1)
        {
            sample_i = (uint8_t)(env_count / 2U);
        }
        else
        {
            sample_i = (uint8_t)(env_count - 1U);
        }

        idx = (uint8_t)((env_head + ENV_POINTS - env_count + sample_i) % ENV_POINTS);
        env_fmt_time(tbuf, sizeof(tbuf), env_buf[idx].time_sec);
        lv_label_set_text(env_x_label[i], tbuf);
    }
}

/*********************************************************************
 * @fn      EnvHistory_Hide
 *
 * @brief   离开曲线页时删除界面对象，释放 LVGL 池。
 */
void EnvHistory_Hide(void)
{
    if(env_scr != NULL)
    {
        lv_obj_delete(env_scr);
        env_scr = NULL;

        env_temp_value = NULL;
        env_rh_value = NULL;
        env_temp_range = NULL;
        env_rh_range = NULL;
        env_temp_line = NULL;
        env_rh_line = NULL;
        env_temp_dot = NULL;
        env_rh_dot = NULL;
        env_x_label[0] = NULL;
        env_x_label[1] = NULL;
        env_x_label[2] = NULL;
        env_ui_last_ms = 0;
    }
}

/*********************************************************************
 * @fn      EnvHistory_Show
 *
 * @brief   进入温湿度曲线页。
 */
void EnvHistory_Show(void)
{
    env_create_screen();
    env_ui_last_ms = 0;
    EnvHistory_Tick();
    lv_screen_load(env_scr);
    printf("ENV SHOW points=%u\r\n", (unsigned)env_count);
}
