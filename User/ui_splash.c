/**
 * @file ui_splash.c
 * @brief 上电 Logo 与加载动画。
 * @author xemowo (xemowo@qq.com)
 * @version 0.1.1
 * @date 2026-12-10
 *
 * @copyright Copyright (c) 2026
 */

/********************************** (C) COPYRIGHT *******************************
* File Name          : ui_splash.c
* Description        : Boot splash screen: logo + 2 s loading bar, then main UI.
*******************************************************************************/
#include "lvgl.h"
#include "ui_splash.h"
#include "ui_logo.h"

#define SPLASH_MS       2000U

static lv_obj_t *splash_scr;
static lv_obj_t *splash_bar;
static lv_obj_t *main_scr;
static uint8_t   splash_active;

/*********************************************************************
 * @fn      splash_bar_anim_cb
 *
 * @brief   加载条数值动画。
 *
 * @param   var - bar 对象
 * @param   v   - 0..100
 *
 * @return  none
 */
static void splash_bar_anim_cb(void *var, int32_t v)
{
    lv_bar_set_value((lv_obj_t *)var, v, LV_ANIM_OFF);
}

/*********************************************************************
 * @fn      splash_done_cb
 *
 * @brief   2 秒到：停止动画，切回主界面并销毁启动页。
 *
 * @param   t - 定时器
 *
 * @return  none
 */
static void splash_done_cb(lv_timer_t *t)
{
    lv_timer_delete(t);

    if(splash_bar)
    {
        lv_anim_delete(splash_bar, splash_bar_anim_cb);
        splash_bar = NULL;
    }

    splash_active = 0;
    lv_screen_load(main_scr);

    if(splash_scr)
    {
        lv_obj_delete(splash_scr);
        splash_scr = NULL;
    }
}

/*********************************************************************
 * @fn      UI_SplashStart
 *
 * @brief   创建并显示启动页（黑底 + logo + 2 秒加载条）。
 *
 * @return  none
 */
void UI_SplashStart(void)
{
    lv_obj_t *logo;
    lv_anim_t a;
    lv_timer_t *timer;

    main_scr = lv_screen_active();

    splash_scr = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(splash_scr, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(splash_scr, LV_OPA_COVER, 0);
    lv_obj_set_flag(splash_scr, LV_OBJ_FLAG_SCROLLABLE, false);

    logo = lv_image_create(splash_scr);
    lv_image_set_src(logo, &ui_logo);
    lv_obj_set_pos(logo, 20, 90);

    splash_bar = lv_bar_create(splash_scr);
    lv_obj_set_pos(splash_bar, 50, 188);
    lv_obj_set_size(splash_bar, 140, 6);
    lv_bar_set_range(splash_bar, 0, 100);
    lv_bar_set_value(splash_bar, 0, LV_ANIM_OFF);

    lv_obj_set_style_bg_color(splash_bar, lv_color_hex(0x26313f), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(splash_bar, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(splash_bar, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(splash_bar, 3, LV_PART_MAIN);
    lv_obj_set_style_pad_all(splash_bar, 0, LV_PART_MAIN);

    lv_obj_set_style_bg_color(splash_bar, lv_color_hex(0x2196f3), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(splash_bar, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_radius(splash_bar, 3, LV_PART_INDICATOR);

    lv_anim_init(&a);
    lv_anim_set_var(&a, splash_bar);
    lv_anim_set_exec_cb(&a, splash_bar_anim_cb);
    lv_anim_set_values(&a, 0, 100);
    lv_anim_set_duration(&a, SPLASH_MS);
    lv_anim_set_path_cb(&a, lv_anim_path_linear);
    lv_anim_start(&a);

    lv_screen_load(splash_scr);

    timer = lv_timer_create(splash_done_cb, SPLASH_MS, NULL);
    LV_UNUSED(timer);

    splash_active = 1;
}

/*********************************************************************
 * @fn      UI_SplashActive
 *
 * @brief   启动页是否仍在显示。
 *
 * @return  1 = 显示中
 */
uint8_t UI_SplashActive(void)
{
    return splash_active;
}
