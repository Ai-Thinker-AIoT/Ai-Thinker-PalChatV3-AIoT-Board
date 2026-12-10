/**
 * @file game_mole.c
 * @brief 打地鼠小游戏：8 颗 WS2812 当地鼠，8 个按键当锤子。
 * @author xemowo (xemowo@qq.com)
 * @version 0.1.1
 * @date 2026-12-10
 *
 * @copyright Copyright (c) 2026
 */

/*
 *@Note
 * 屏幕只负责得分、剩余时间、连击、历史最高、关卡和操作提示；
 * 地鼠是当前点亮的那一颗 RGB 灯，锤子是对应的那个按键。
 * 该模块不创建新任务，Mole_Tick/Mole_KeyPress 都在 UI 任务里调用。
 * 历史最高分保存在 BKP_DR7，BKP_DR8 存魔数；上次玩的关卡保存在
 * BKP_DR9，BKP_DR10 存魔数。
 */

#include "game_mole.h"
#include "ch32v4x7.h"
#include "lvgl.h"
#include "key.h"
#include "led_service.h"
#include "settings_menu.h"
#include "app_tasks.h"
#include "ui_game_icons.h"
#include "debug.h"

extern const lv_font_t ui_font_24;
extern const lv_font_t ui_font_score_40;
extern const lv_font_t cn_font_12;
extern const lv_font_t cn_font_16;

#define MOLE_OFF              0U
#define MOLE_READY            1U
#define MOLE_RUN              2U
#define MOLE_OVER             3U

#define MOLE_GAME_SEC         10U
#define MOLE_LED_LEVEL        16U
#define MOLE_NO_KEY           0xFFU
#define MOLE_TV_KEY           7U      /* SW6 / 电视键 */

#define MOLE_BKP_BEST_MAGIC   0x4D00U
#define MOLE_BKP_LEVEL_MAGIC  0x4D01U

#define COL_BG                0x070b10U
#define COL_CARD              0x111a21U
#define COL_CARD_TOP          0x17251fU
#define COL_CARD_BOTTOM       0x0d141bU
#define COL_LINE              0x26333fU
#define COL_LINE_GREEN        0x2a4a3aU
#define COL_TEXT              0xf4f8fbU
#define COL_MUTED             0x8a97a6U
#define COL_ACCENT            0x86efacU
#define COL_ACCENT_HI         0xb9ffd0U
#define COL_AMBER             0xffb454U
#define COL_RED               0xff5d73U
#define COL_BLUE              0x9fc7ffU
#define COL_DARK              0x08110cU

typedef struct
{
    uint16_t stay_ms;
    uint16_t gap_ms;
} mole_level_cfg_t;

static const mole_level_cfg_t mole_levels[MOLE_LEVEL_MAX] =
{
    { 900U, 450U },
    { 760U, 360U },
    { 640U, 300U },
    { 520U, 240U },
    { 420U, 180U },
};

static lv_obj_t *mole_scr;
static lv_obj_t *mole_mascot;
static lv_obj_t *mole_eye_l;
static lv_obj_t *mole_eye_r;
static lv_obj_t *mole_eye_x_l;
static lv_obj_t *mole_eye_x_r;
static lv_obj_t *mole_title;
static lv_obj_t *mole_level_badge;
static lv_obj_t *mole_level_label;
static lv_obj_t *mole_level_bar[MOLE_LEVEL_MAX];
static lv_obj_t *mole_hero;
static lv_obj_t *mole_score_row;
static lv_obj_t *mole_score_label;
static lv_obj_t *mole_score_suffix;
static lv_obj_t *mole_combo_box;
static lv_obj_t *mole_combo_label;
static lv_obj_t *mole_timer_arc;
static lv_obj_t *mole_time_box;
static lv_obj_t *mole_time_label;
static lv_obj_t *mole_time_suffix;
static lv_obj_t *mole_best_card;
static lv_obj_t *mole_best_label;
static lv_obj_t *mole_hits_label;
static lv_obj_t *mole_new_tag;
static lv_obj_t *mole_hint_box;
static lv_obj_t *mole_hint_tv;
static lv_obj_t *mole_hint_hammer;
static lv_obj_t *mole_hint_text;

static uint8_t  mole_state;
static uint8_t  mole_selected_level;
static uint8_t  mole_last_level;
static uint8_t  mole_key;
static uint8_t  mole_last_key;
static uint16_t mole_combo;
static uint32_t mole_score;
static uint32_t mole_best;
static uint32_t mole_best_saved;
static uint32_t mole_hits;
static uint32_t mole_rng;
static uint32_t mole_start_ms;
static uint32_t mole_end_ms;
static uint32_t mole_spawn_ms;
static uint32_t mole_until_ms;
static uint32_t mole_time_shown;
static uint32_t mole_arc_shown;
static uint8_t  mole_time_color;
static uint32_t mole_hero_flash_ms;
static uint8_t  mole_new_best;

/*********************************************************************
 * @fn      mole_rand
 *
 * @brief   xorshift32 伪随机数，用于挑选下一只地鼠。
 *
 * @return  32 位随机数
 */
static uint32_t mole_rand(void)
{
    mole_rng ^= mole_rng << 13;
    mole_rng ^= mole_rng >> 17;
    mole_rng ^= mole_rng << 5;
    return mole_rng;
}

/*********************************************************************
 * @fn      mole_label
 *
 * @brief   创建带固定宽度的文本标签。
 *
 * @param[in] parent 父对象
 * @param[in] text   文字
 * @param[in] font   字体
 * @param[in] color  颜色
 * @param[in] x      横坐标
 * @param[in] y      纵坐标
 * @param[in] w      宽度
 * @param[in] align  对齐方式
 *
 * @return  标签对象
 */
static lv_obj_t *mole_label(lv_obj_t *parent, const char *text,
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
 * @fn      mole_label_auto
 *
 * @brief   创建宽度自适应的文本标签（用于 flex 提示行）。
 *
 * @param[in] parent 父对象
 * @param[in] text   文字
 * @param[in] font   字体
 * @param[in] color  颜色
 *
 * @return  标签对象
 */
static lv_obj_t *mole_label_auto(lv_obj_t *parent, const char *text,
                                 const lv_font_t *font, uint32_t color)
{
    lv_obj_t *l = lv_label_create(parent);

    lv_label_set_text(l, text);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);

    return l;
}

/*********************************************************************
 * @fn      mole_box
 *
 * @brief   创建通用圆角/圆形块。
 *
 * @param[in] parent     父对象
 * @param[in] x          横坐标
 * @param[in] y          纵坐标
 * @param[in] w          宽度
 * @param[in] h          高度
 * @param[in] bg         背景色
 * @param[in] opa        背景透明度
 * @param[in] radius     圆角
 * @param[in] border     边框颜色
 * @param[in] border_w   边框宽度
 *
 * @return  对象
 */
static lv_obj_t *mole_box(lv_obj_t *parent, int32_t x, int32_t y,
                          int32_t w, int32_t h, uint32_t bg, lv_opa_t opa,
                          int32_t radius, uint32_t border, int32_t border_w)
{
    lv_obj_t *o = lv_obj_create(parent);

    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_bg_color(o, lv_color_hex(bg), 0);
    lv_obj_set_style_bg_opa(o, opa, 0);
    lv_obj_set_style_radius(o, radius, 0);
    lv_obj_set_style_border_width(o, border_w, 0);
    lv_obj_set_style_border_color(o, lv_color_hex(border), 0);
    lv_obj_set_style_pad_all(o, 0, 0);
    lv_obj_set_flag(o, LV_OBJ_FLAG_SCROLLABLE, false);

    return o;
}

/*********************************************************************
 * @fn      mole_image
 *
 * @brief   创建可染色的小图标。
 *
 * @param[in] parent 父对象
 * @param[in] src    A8 图像
 * @param[in] color  染色
 *
 * @return  图像对象
 */
static lv_obj_t *mole_image(lv_obj_t *parent, const lv_image_dsc_t *src,
                            uint32_t color)
{
    lv_obj_t *img = lv_image_create(parent);

    lv_image_set_src(img, src);
    lv_obj_set_style_image_recolor(img, lv_color_hex(color), 0);
    lv_obj_set_style_image_recolor_opa(img, LV_OPA_COVER, 0);

    return img;
}

/*********************************************************************
 * @fn      mole_anim_y
 *
 * @brief   设置对象 y 坐标的动画回调。
 */
static void mole_anim_y(void *var, int32_t v)
{
    lv_obj_set_y((lv_obj_t *)var, v);
}

/*********************************************************************
 * @fn      mole_score_anim_end
 *
 * @brief   分数弹跳动画结束/删除时恢复基线。
 */
static void mole_score_anim_end(lv_anim_t *a)
{
    lv_obj_set_y((lv_obj_t *)a->var, 18);
}

/*********************************************************************
 * @fn      mole_score_bump
 *
 * @brief   命中时让分数行向上弹一下。
 */
static void mole_score_bump(void)
{
    lv_anim_t a;

    lv_anim_delete(mole_score_row, mole_anim_y);
    lv_obj_set_y(mole_score_row, 18);

    lv_anim_init(&a);
    lv_anim_set_var(&a, mole_score_row);
    lv_anim_set_values(&a, 18, 15);
    lv_anim_set_time(&a, 70);
    lv_anim_set_playback_time(&a, 70);
    lv_anim_set_exec_cb(&a, mole_anim_y);
    lv_anim_set_deleted_cb(&a, mole_score_anim_end);
    lv_anim_start(&a);
}

/*********************************************************************
 * @fn      mole_gain_exec
 *
 * @brief   飘分动画：向上移动并淡出。
 */
static void mole_gain_exec(void *var, int32_t v)
{
    lv_obj_t *l = (lv_obj_t *)var;

    lv_obj_set_y(l, 54 - (v * 18) / 100);
    lv_obj_set_style_opa(l, (lv_opa_t)(255 - (v * 255) / 100), 0);
}

/*********************************************************************
 * @fn      mole_gain_end
 *
 * @brief   飘分动画结束后删除标签。
 */
static void mole_gain_end(lv_anim_t *a)
{
    lv_obj_delete((lv_obj_t *)a->var);
}

/*********************************************************************
 * @fn      mole_float_gain
 *
 * @brief   在得分卡上方创建 +N 飘字。
 *
 * @param[in] gain 本次得分
 */
static void mole_float_gain(uint32_t gain)
{
    lv_obj_t *l;
    lv_anim_t a;
    char buf[12];

    lv_snprintf(buf, sizeof(buf), "+%u", (unsigned)gain);
    l = mole_label_auto(mole_scr, buf, &cn_font_16, COL_ACCENT_HI);
    lv_obj_set_pos(l, (int32_t)(88U + (mole_rand() % 20U)), 54);

    lv_anim_init(&a);
    lv_anim_set_var(&a, l);
    lv_anim_set_values(&a, 0, 100);
    lv_anim_set_time(&a, 650);
    lv_anim_set_exec_cb(&a, mole_gain_exec);
    lv_anim_set_deleted_cb(&a, mole_gain_end);
    lv_anim_start(&a);
}

/*********************************************************************
 * @fn      mole_set_mascot_over
 *
 * @brief   切换地鼠头像的正常/结算表情。
 *
 * @param[in] over 1=结算 X 眼，0=正常
 */
static void mole_set_mascot_over(uint8_t over)
{
    if(over)
    {
        lv_anim_delete(mole_mascot, mole_anim_y);
        lv_obj_set_y(mole_mascot, 16);
        lv_obj_add_flag(mole_eye_l, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(mole_eye_r, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(mole_eye_x_l, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(mole_eye_x_r, LV_OBJ_FLAG_HIDDEN);
    }
    else
    {
        lv_anim_t a;

        lv_obj_remove_flag(mole_eye_l, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(mole_eye_r, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(mole_eye_x_l, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(mole_eye_x_r, LV_OBJ_FLAG_HIDDEN);

        lv_anim_delete(mole_mascot, mole_anim_y);
        lv_anim_init(&a);
        lv_anim_set_var(&a, mole_mascot);
        lv_anim_set_values(&a, 16, 18);
        lv_anim_set_time(&a, 1600);
        lv_anim_set_playback_time(&a, 1600);
        lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
        lv_anim_set_exec_cb(&a, mole_anim_y);
        lv_anim_start(&a);
    }
}

/*********************************************************************
 * @fn      mole_light
 *
 * @brief   点亮/熄灭某按键对应的地鼠灯。
 */
static void mole_light(uint8_t key, uint8_t on)
{
    LED_SetDevice(KEY_DeviceOfKey(key), on);
}

/*********************************************************************
 * @fn      mole_save_best
 *
 * @brief   最高分写入 BKP_DR7，并在 DR8 写魔数。
 */
static void mole_save_best(void)
{
    if(mole_best == mole_best_saved)
    {
        return;
    }

    mole_best_saved = mole_best;
    BKP_WriteBackupRegister(BKP_DR7,
                            (uint16_t)((mole_best > 0xFFFFU) ? 0xFFFFU : mole_best));
    BKP_WriteBackupRegister(BKP_DR8, MOLE_BKP_BEST_MAGIC);
}

/*********************************************************************
 * @fn      mole_save_last_level
 *
 * @brief   上次玩的关卡写入 BKP_DR9，并在 DR10 写魔数。
 */
static void mole_save_last_level(void)
{
    BKP_WriteBackupRegister(BKP_DR9, mole_last_level);
    BKP_WriteBackupRegister(BKP_DR10, MOLE_BKP_LEVEL_MAGIC);
}

/*********************************************************************
 * @fn      mole_create_mascot
 *
 * @brief   用圆形/椭圆块拼一个地鼠头像。
 */
static void mole_create_mascot(void)
{
    lv_obj_t *o;

    mole_mascot = mole_box(mole_scr, 10, 16, 30, 30, COL_BG, LV_OPA_TRANSP,
                          0, COL_BG, 0);

    /* 耳朵 */
    mole_box(mole_mascot, 1, 4, 8, 8, 0x6e452dU, LV_OPA_COVER,
             LV_RADIUS_CIRCLE, 0x6e452dU, 0);
    mole_box(mole_mascot, 21, 4, 8, 8, 0x6e452dU, LV_OPA_COVER,
             LV_RADIUS_CIRCLE, 0x6e452dU, 0);

    /* 头、口鼻 */
    mole_box(mole_mascot, 3, 3, 24, 24, 0xa9714bU, LV_OPA_COVER,
             LV_RADIUS_CIRCLE, 0xa9714bU, 0);
    mole_box(mole_mascot, 6, 14, 18, 11, 0xe8b98cU, LV_OPA_COVER,
             LV_RADIUS_CIRCLE, 0xe8b98cU, 0);

    /* 眼睛：正常圆眼 + 结算 X 眼 */
    mole_eye_l = mole_box(mole_mascot, 8, 9, 4, 4, 0x1a1410U, LV_OPA_COVER,
                          LV_RADIUS_CIRCLE, 0x1a1410U, 0);
    mole_eye_r = mole_box(mole_mascot, 18, 9, 4, 4, 0x1a1410U, LV_OPA_COVER,
                          LV_RADIUS_CIRCLE, 0x1a1410U, 0);
    mole_eye_x_l = mole_label(mole_mascot, "x", &cn_font_12, 0x1a1410U,
                              5, 5, 12, LV_TEXT_ALIGN_CENTER);
    mole_eye_x_r = mole_label(mole_mascot, "x", &cn_font_12, 0x1a1410U,
                              15, 5, 12, LV_TEXT_ALIGN_CENTER);
    lv_obj_add_flag(mole_eye_x_l, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(mole_eye_x_r, LV_OBJ_FLAG_HIDDEN);

    /* 鼻子 */
    o = mole_box(mole_mascot, 12, 17, 6, 4, 0xff8fa3U, LV_OPA_COVER,
                 LV_RADIUS_CIRCLE, 0xff8fa3U, 0);
    (void)o;
}

/*********************************************************************
 * @fn      mole_create_screen
 *
 * @brief   创建整个打地鼠界面（首次进入时调用）。
 */
static void mole_create_screen(void)
{
    lv_obj_t *card;
    lv_obj_t *hint_sub;
    uint8_t i;

    if(mole_scr != NULL)
    {
        return;
    }

    mole_scr = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(mole_scr, lv_color_hex(COL_BG), 0);
    lv_obj_set_style_bg_grad_color(mole_scr, lv_color_hex(0x040608U), 0);
    lv_obj_set_style_bg_grad_dir(mole_scr, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_bg_opa(mole_scr, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(mole_scr, 0, 0);
    lv_obj_set_flag(mole_scr, LV_OBJ_FLAG_SCROLLABLE, false);

    /* 背景：光晕、地洞、点阵 */
    mole_box(mole_scr, -52, -60, 160, 160, 0x173b2aU, LV_OPA_20,
             LV_RADIUS_CIRCLE, 0x173b2aU, 0);
    mole_box(mole_scr, 160, 196, 140, 140, 0x4a3214U, LV_OPA_20,
             LV_RADIUS_CIRCLE, 0x4a3214U, 0);
    mole_box(mole_scr, -40, 238, 170, 170, 0x0b1513U, LV_OPA_COVER,
             LV_RADIUS_CIRCLE, 0x0b1513U, 0);
    mole_box(mole_scr, 110, 246, 160, 160, 0x0a1218U, LV_OPA_COVER,
             LV_RADIUS_CIRCLE, 0x0a1218U, 0);

    /* 顶部：地鼠头像、标题、关卡徽章 */
    mole_create_mascot();
    mole_title = mole_label(mole_scr, "打地鼠", &cn_font_16, COL_TEXT,
                            46, 18, 104, LV_TEXT_ALIGN_LEFT);

    mole_level_badge = mole_box(mole_scr, 166, 16, 64, 20, 0x0a0f14U,
                                LV_OPA_70, LV_RADIUS_CIRCLE,
                                COL_LINE_GREEN, 1);
    mole_level_label = mole_label(mole_level_badge, "第1关", &cn_font_12,
                                  COL_TEXT, 5, 3, 38, LV_TEXT_ALIGN_LEFT);
    for(i = 0; i < MOLE_LEVEL_MAX; i++)
    {
        int32_t bh = (int32_t)(4U + i);

        mole_level_bar[i] = mole_box(mole_level_badge,
                                     (int32_t)(46U + i * 3U),
                                     (int32_t)(15U - bh),
                                     2, bh, 0x33414dU, LV_OPA_COVER, 1,
                                     0x33414dU, 0);
    }

    /* 得分卡 */
    mole_hero = mole_box(mole_scr, 10, 48, 220, 106, COL_CARD_TOP,
                         LV_OPA_COVER, 16, COL_LINE_GREEN, 2);
    lv_obj_set_style_bg_grad_color(mole_hero, lv_color_hex(COL_CARD_BOTTOM), 0);
    lv_obj_set_style_bg_grad_dir(mole_hero, LV_GRAD_DIR_VER, 0);

    mole_label(mole_hero, "得分", &cn_font_12, COL_MUTED,
               14, 8, 70, LV_TEXT_ALIGN_LEFT);

    mole_score_row = mole_box(mole_hero, 14, 18, 130, 48, COL_BG,
                              LV_OPA_TRANSP, 0, COL_BG, 0);
    lv_obj_set_flex_flow(mole_score_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(mole_score_row, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
    lv_obj_set_style_pad_column(mole_score_row, 3, 0);
    mole_score_label = mole_label_auto(mole_score_row, "0",
                                       &ui_font_score_40, COL_TEXT);
    mole_score_suffix = mole_label_auto(mole_score_row, "分",
                                        &cn_font_12, COL_MUTED);

    mole_timer_arc = lv_arc_create(mole_hero);
    lv_obj_set_pos(mole_timer_arc, 146, 16);
    lv_obj_set_size(mole_timer_arc, 64, 64);
    lv_obj_set_style_bg_opa(mole_timer_arc, LV_OPA_TRANSP, 0);
    lv_obj_set_style_arc_width(mole_timer_arc, 5, LV_PART_MAIN);
    lv_obj_set_style_arc_color(mole_timer_arc, lv_color_hex(COL_LINE),
                               LV_PART_MAIN);
    lv_obj_set_style_arc_width(mole_timer_arc, 5, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(mole_timer_arc, lv_color_hex(COL_ACCENT),
                               LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(mole_timer_arc, true, LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(mole_timer_arc, LV_OPA_TRANSP, LV_PART_KNOB);
    lv_obj_set_style_pad_all(mole_timer_arc, 0, LV_PART_KNOB);
    lv_obj_set_style_border_width(mole_timer_arc, 0, LV_PART_KNOB);
    lv_obj_remove_flag(mole_timer_arc, LV_OBJ_FLAG_CLICKABLE);
    lv_arc_set_rotation(mole_timer_arc, 270);
    lv_arc_set_bg_angles(mole_timer_arc, 0, 360);
    lv_arc_set_range(mole_timer_arc, 0, (int32_t)(MOLE_GAME_SEC * 10U));
    lv_arc_set_value(mole_timer_arc, (int32_t)(MOLE_GAME_SEC * 10U));

    mole_time_box = mole_box(mole_hero, 146, 30, 64, 32, COL_BG,
                             LV_OPA_TRANSP, 0, COL_BG, 0);
    lv_obj_set_flex_flow(mole_time_box, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(mole_time_box, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(mole_time_box, 1, 0);
    mole_time_label = mole_label_auto(mole_time_box, "10",
                                      &ui_font_24, COL_TEXT);
    mole_time_suffix = mole_label_auto(mole_time_box, "s",
                                       &cn_font_12, COL_MUTED);
    lv_obj_set_style_translate_y(mole_time_suffix, 5, 0);

    mole_combo_box = mole_box(mole_hero, 14, 80, 76, 18, COL_BG,
                              LV_OPA_TRANSP, LV_RADIUS_CIRCLE, 0x33414dU, 1);
    mole_combo_label = mole_label(mole_combo_box, "连击 x0", &cn_font_12,
                                  COL_MUTED, 8, 2, 62, LV_TEXT_ALIGN_LEFT);

    /* 历史最高 / 命中 */
    mole_best_card = mole_box(mole_scr, 10, 164, 104, 42, COL_CARD,
                              LV_OPA_COVER, 12, COL_LINE, 2);
    mole_label(mole_best_card, "历史最高", &cn_font_12, COL_MUTED,
               8, 4, 80, LV_TEXT_ALIGN_LEFT);
    mole_best_label = mole_label(mole_best_card, "0", &cn_font_16, COL_TEXT,
                                 8, 18, 84, LV_TEXT_ALIGN_LEFT);
    mole_new_tag = mole_label(mole_best_card, "NEW", &cn_font_12, COL_AMBER,
                              72, 4, 24, LV_TEXT_ALIGN_RIGHT);
    lv_obj_add_flag(mole_new_tag, LV_OBJ_FLAG_HIDDEN);

    card = mole_box(mole_scr, 126, 164, 104, 42, COL_CARD,
                    LV_OPA_COVER, 12, COL_LINE, 2);
    mole_label(card, "命中", &cn_font_12, COL_MUTED,
               8, 4, 60, LV_TEXT_ALIGN_LEFT);
    mole_hits_label = mole_label(card, "0", &cn_font_16, COL_TEXT,
                                 8, 18, 84, LV_TEXT_ALIGN_LEFT);

    /* 操作提示 */
    mole_hint_box = mole_box(mole_scr, 20, 214, 200, 30, 0x08110dU,
                             LV_OPA_80, LV_RADIUS_CIRCLE, COL_LINE_GREEN, 1);
    lv_obj_set_flex_flow(mole_hint_box, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(mole_hint_box, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(mole_hint_box, 6, 0);
    mole_hint_tv = mole_image(mole_hint_box, &ui_icon_tv_16, COL_BLUE);
    mole_hint_hammer = mole_image(mole_hint_box, &ui_icon_hammer_16, 0xc7d3dfU);
    lv_obj_add_flag(mole_hint_hammer, LV_OBJ_FLAG_HIDDEN);
    mole_hint_text = mole_label_auto(mole_hint_box, "按电视开始",
                                     &cn_font_12, COL_TEXT);

    hint_sub = mole_box(mole_scr, 0, 245, 240, 18, COL_BG, LV_OPA_TRANSP,
                        0, COL_BG, 0);
    lv_obj_set_flex_flow(hint_sub, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(hint_sub, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(hint_sub, 4, 0);
    mole_image(hint_sub, &ui_icon_light_16, COL_MUTED);
    mole_label_auto(hint_sub, "长按灯返回", &cn_font_12, COL_MUTED);

}

/*********************************************************************
 * @fn      mole_update_title
 *
 * @brief   刷新标题与结算配色。
 */
static void mole_update_title(void)
{
    if(mole_state == MOLE_OVER)
    {
        lv_label_set_text(mole_title, "时间到");
        lv_obj_set_style_text_color(mole_title, lv_color_hex(COL_AMBER), 0);
    }
    else
    {
        lv_label_set_text(mole_title, "打地鼠");
        lv_obj_set_style_text_color(mole_title, lv_color_hex(COL_TEXT), 0);
    }
}

/*********************************************************************
 * @fn      mole_update_level
 *
 * @brief   刷新关卡徽章与速度条。
 */
static void mole_update_level(void)
{
    char buf[16];
    uint8_t i;

    lv_snprintf(buf, sizeof(buf), "第%u关", (unsigned)mole_selected_level);
    lv_label_set_text(mole_level_label, buf);

    for(i = 0; i < MOLE_LEVEL_MAX; i++)
    {
        lv_obj_set_style_bg_color(mole_level_bar[i],
                                  lv_color_hex((i < mole_selected_level)
                                               ? COL_ACCENT : 0x33414dU), 0);
    }
}

/*********************************************************************
 * @fn      mole_update_score
 *
 * @brief   刷新得分与命中数。
 */
static void mole_update_score(void)
{
    lv_label_set_text_fmt(mole_score_label, "%u", (unsigned)mole_score);
    lv_label_set_text_fmt(mole_hits_label, "%u", (unsigned)mole_hits);
}

/*********************************************************************
 * @fn      mole_update_best
 *
 * @brief   刷新历史最高与 NEW 标记。
 */
static void mole_update_best(void)
{
    uint8_t show_new = (mole_state == MOLE_OVER) && mole_new_best;

    lv_label_set_text_fmt(mole_best_label, "%u", (unsigned)mole_best);

    if(show_new)
    {
        lv_obj_remove_flag(mole_new_tag, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_style_border_color(mole_best_card,
                                      lv_color_hex(COL_AMBER), 0);
    }
    else
    {
        lv_obj_add_flag(mole_new_tag, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_style_border_color(mole_best_card,
                                      lv_color_hex(COL_LINE), 0);
    }
}

/*********************************************************************
 * @fn      mole_update_combo
 *
 * @brief   刷新连击胶囊；结算时显示“本局结束”。
 */
static void mole_update_combo(void)
{
    char buf[20];

    if(mole_state == MOLE_OVER)
    {
        lv_label_set_text(mole_combo_label, "本局结束");
        lv_obj_set_style_text_color(mole_combo_label, lv_color_hex(COL_MUTED), 0);
        lv_obj_set_style_border_color(mole_combo_box, lv_color_hex(0x33414dU), 0);
        lv_obj_set_style_bg_opa(mole_combo_box, LV_OPA_TRANSP, 0);
        return;
    }

    lv_snprintf(buf, sizeof(buf), "连击 x%u", (unsigned)mole_combo);
    lv_label_set_text(mole_combo_label, buf);

    if((mole_state == MOLE_RUN) && (mole_combo > 0U))
    {
        lv_obj_set_style_text_color(mole_combo_label, lv_color_hex(COL_AMBER), 0);
        lv_obj_set_style_border_color(mole_combo_box, lv_color_hex(COL_AMBER), 0);
        lv_obj_set_style_bg_color(mole_combo_box, lv_color_hex(COL_AMBER), 0);
        lv_obj_set_style_bg_opa(mole_combo_box, LV_OPA_20, 0);
    }
    else
    {
        lv_obj_set_style_text_color(mole_combo_label, lv_color_hex(COL_MUTED), 0);
        lv_obj_set_style_border_color(mole_combo_box, lv_color_hex(0x33414dU), 0);
        lv_obj_set_style_bg_opa(mole_combo_box, LV_OPA_TRANSP, 0);
    }
}

/*********************************************************************
 * @fn      mole_update_hint
 *
 * @brief   刷新底部操作提示的图标、文字和颜色。
 */
static void mole_update_hint(void)
{
    if(mole_state == MOLE_READY)
    {
        lv_obj_remove_flag(mole_hint_tv, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(mole_hint_hammer, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text(mole_hint_text, "按电视开始");
        lv_obj_set_style_border_color(mole_hint_box,
                                      lv_color_hex(COL_LINE_GREEN), 0);
    }
    else if(mole_state == MOLE_RUN)
    {
        lv_obj_add_flag(mole_hint_tv, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(mole_hint_hammer, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text(mole_hint_text, "按亮灯旁的按键");
        lv_obj_set_style_border_color(mole_hint_box,
                                      lv_color_hex(COL_LINE_GREEN), 0);
    }
    else
    {
        lv_obj_remove_flag(mole_hint_tv, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(mole_hint_hammer, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text(mole_hint_text, "按电视再来一局");
        lv_obj_set_style_border_color(mole_hint_box,
                                      lv_color_hex(COL_AMBER), 0);
    }

    lv_obj_update_layout(mole_hint_box);
}

/*********************************************************************
 * @fn      mole_update_time
 *
 * @brief   刷新倒计时数字、圆环和颜色。
 */
static void mole_update_time(void)
{
    uint32_t rem;
    uint32_t sec;
    uint32_t tenths;
    uint8_t  color;
    uint32_t now;

    if(mole_state == MOLE_READY)
    {
        rem = MOLE_GAME_SEC * 1000U;
    }
    else if(mole_state == MOLE_RUN)
    {
        now = lv_tick_get();
        rem = ((int32_t)(mole_end_ms - now) > 0) ? (mole_end_ms - now) : 0U;
    }
    else
    {
        rem = 0U;
    }

    sec = (rem + 999U) / 1000U;
    tenths = (rem + 99U) / 100U;

    if(sec != mole_time_shown)
    {
        mole_time_shown = sec;
        lv_label_set_text_fmt(mole_time_label, "%u", (unsigned)sec);
    }

    if(tenths != mole_arc_shown)
    {
        mole_arc_shown = tenths;
        lv_arc_set_value(mole_timer_arc, (int32_t)tenths);
    }

    if(sec <= (MOLE_GAME_SEC / 3U))
    {
        color = 2U;
    }
    else if(sec <= ((MOLE_GAME_SEC * 2U) / 3U))
    {
        color = 1U;
    }
    else
    {
        color = 0U;
    }

    if(color != mole_time_color)
    {
        uint32_t c = (color == 0U) ? COL_ACCENT : ((color == 1U) ? COL_AMBER : COL_RED);

        mole_time_color = color;
        lv_obj_set_style_arc_color(mole_timer_arc, lv_color_hex(c),
                                   LV_PART_INDICATOR);
        lv_obj_set_style_text_color(mole_time_label, lv_color_hex(c), 0);
    }
}

/*********************************************************************
 * @fn      mole_update_all
 *
 * @brief   刷新所有静态/数值显示。
 */
static void mole_update_all(void)
{
    mole_update_title();
    mole_update_level();
    mole_update_score();
    mole_update_best();
    mole_update_combo();
    mole_update_hint();
    mole_update_time();
}

/*********************************************************************
 * @fn      mole_reset_values
 *
 * @brief   清零一局内的分数/连击/命中/时间。
 */
static void mole_reset_values(void)
{
    mole_score = 0U;
    mole_combo = 0;
    mole_hits = 0U;
    mole_new_best = 0U;
    mole_time_shown = 0xFFFFFFFFU;
    mole_arc_shown = 0xFFFFFFFFU;
    mole_time_color = 0xFFU;
    mole_hero_flash_ms = 0U;
    mole_key = MOLE_NO_KEY;
}

/*********************************************************************
 * @fn      mole_start_round
 *
 * @brief   电视键开始一局：10 秒倒计时、按关卡速度出地鼠。
 */
static void mole_start_round(void)
{
    uint32_t now;

    now = lv_tick_get();
    mole_reset_values();
    mole_state = MOLE_RUN;
    mole_last_level = mole_selected_level;
    mole_save_last_level();
    mole_start_ms = now;
    mole_end_ms = now + MOLE_GAME_SEC * 1000U;
    mole_spawn_ms = now + 600U;
    mole_until_ms = now;
    mole_last_key = MOLE_NO_KEY;
    mole_rng = now | 1U;

    lv_obj_set_style_border_color(mole_hero, lv_color_hex(COL_LINE_GREEN), 0);
    lv_obj_set_style_border_color(mole_best_card, lv_color_hex(COL_LINE), 0);
    mole_set_mascot_over(0);

    LED_AllOff();
    LED_SetLevel(MOLE_LED_LEVEL);

    mole_update_all();
    Beep_Request(2000U, 60U);
    printf("MOLE START L%u\r\n", (unsigned)mole_selected_level);
}

/*********************************************************************
 * @fn      mole_finish
 *
 * @brief   10 秒到：收灯、记录最高分、显示结算。
 */
static void mole_finish(void)
{
    if(mole_key != MOLE_NO_KEY)
    {
        mole_light(mole_key, 0);
        mole_key = MOLE_NO_KEY;
    }

    mole_state = MOLE_OVER;
    mole_hero_flash_ms = 0U;

    if(mole_score > mole_best)
    {
        mole_best = mole_score;
        mole_new_best = 1U;
    }
    mole_save_best();

    lv_obj_set_style_border_color(mole_hero, lv_color_hex(COL_AMBER), 0);
    mole_set_mascot_over(1);
    LED_AllOff();

    mole_update_all();
    Beep_Request(1200U, 100U);
    Beep_Request(800U, 150U);
    printf("MOLE OVER score=%u best=%u\r\n",
           (unsigned)mole_score, (unsigned)mole_best);
}

/*********************************************************************
 * @fn      mole_hit
 *
 * @brief   命中：加分、连击、飘字、闪边，并安排下一只。
 */
static void mole_hit(uint32_t now)
{
    uint32_t gain = 10U + (uint32_t)mole_combo * 2U;

    mole_score += gain;
    mole_combo++;
    mole_hits++;

    if(mole_score > mole_best)
    {
        mole_best = mole_score;
        mole_save_best();
    }

    mole_light(mole_key, 0);
    mole_key = MOLE_NO_KEY;
    mole_spawn_ms = now + mole_levels[mole_selected_level - 1U].gap_ms;

    lv_obj_set_style_border_color(mole_hero, lv_color_hex(COL_ACCENT), 0);
    mole_hero_flash_ms = now + 180U;

    mole_update_score();
    mole_update_best();
    mole_update_combo();
    mole_float_gain(gain);
    mole_score_bump();
    Beep_Request(3000U, 40U);
}

/*********************************************************************
 * @fn      mole_miss
 *
 * @brief   敲错：清空连击，低音提示。
 */
static void mole_miss(void)
{
    mole_combo = 0;
    mole_update_combo();
    Beep_Request(800U, 50U);
}

/*********************************************************************
 * @fn      mole_spawn
 *
 * @brief   随机点亮下一只地鼠。
 */
static void mole_spawn(uint32_t now)
{
    uint8_t key;

    key = (uint8_t)(mole_rand() % 8U);
    if(key == mole_last_key)
    {
        key = (uint8_t)((key + 1U + (mole_rand() % 7U)) % 8U);
    }

    mole_last_key = key;
    mole_key = key;
    mole_until_ms = now + mole_levels[mole_selected_level - 1U].stay_ms;
    mole_light(key, 1);
}

/*********************************************************************
 * @fn      Mole_EnterReady
 *
 * @brief   进入游戏待开始画面（由设置菜单调用）。
 *
 * @param[in] level 1..5
 */
void Mole_EnterReady(uint8_t level)
{
    if(level < MOLE_LEVEL_MIN || level > MOLE_LEVEL_MAX)
    {
        level = mole_last_level;
    }

    mole_create_screen();
    mole_selected_level = level;
    mole_last_level = level;
    mole_save_last_level();
    mole_state = MOLE_READY;
    mole_reset_values();

    lv_obj_set_style_border_color(mole_hero, lv_color_hex(COL_LINE_GREEN), 0);
    lv_obj_set_style_border_color(mole_best_card, lv_color_hex(COL_LINE), 0);
    mole_set_mascot_over(0);

    LED_AllOff();
    LED_SetLevel(MOLE_LED_LEVEL);

    mole_update_all();
    lv_screen_load(mole_scr);

    {
        lv_mem_monitor_t mon;

        lv_mem_monitor(&mon);
        printf("MOLE UI free=%u frag=%u%%\r\n",
               (unsigned)mon.free_size, (unsigned)mon.frag_pct);
    }
    printf("MOLE READY L%u\r\n", (unsigned)mole_selected_level);
}

/*********************************************************************
 * @fn      Mole_Stop
 *
 * @brief   退出游戏：收灯、恢复亮度、保存最高分。
 */
void Mole_Stop(void)
{
    if(mole_state == MOLE_OFF)
    {
        return;
    }

    if(mole_key != MOLE_NO_KEY)
    {
        mole_light(mole_key, 0);
        mole_key = MOLE_NO_KEY;
    }

    if(mole_score > mole_best)
    {
        mole_best = mole_score;
    }
    mole_save_best();

    mole_state = MOLE_OFF;
    lv_anim_delete(mole_mascot, mole_anim_y);
    LED_AllOff();
    LED_SetLevel(g_rgb_level);
    printf("MOLE STOP score=%u best=%u\r\n",
           (unsigned)mole_score, (unsigned)mole_best);
}

/*********************************************************************
 * @fn      Mole_Active
 *
 * @brief   游戏是否占用界面。
 *
 * @return  1=待开始/运行/结算 0=未进入
 */
uint8_t Mole_Active(void)
{
    return (mole_state != MOLE_OFF) ? 1U : 0U;
}

/*********************************************************************
 * @fn      Mole_KeyPress
 *
 * @brief   按键按下沿：待开始/结算只认电视键，运行中 8 键都是锤子。
 *
 * @param[in] key 按键索引 0..7
 */
void Mole_KeyPress(uint8_t key)
{
    uint32_t now;

    if(key >= KEY_NUM)
    {
        return;
    }

    if(mole_state == MOLE_READY)
    {
        if(key == MOLE_TV_KEY)
        {
            mole_start_round();
        }
        return;
    }

    if(mole_state == MOLE_OVER)
    {
        if(key == MOLE_TV_KEY)
        {
            mole_start_round();
        }
        return;
    }

    if(mole_state != MOLE_RUN)
    {
        return;
    }

    now = lv_tick_get();

    if((mole_key != MOLE_NO_KEY) && (key == mole_key))
    {
        mole_hit(now);
    }
    else
    {
        mole_miss();
    }
}

/*********************************************************************
 * @fn      Mole_Tick
 *
 * @brief   游戏主循环：倒计时、地鼠超时/出洞、闪边恢复。
 */
void Mole_Tick(void)
{
    uint32_t now;

    if(mole_state != MOLE_RUN)
    {
        return;
    }

    now = lv_tick_get();

    if((int32_t)(now - mole_end_ms) >= 0)
    {
        mole_finish();
        return;
    }

    mole_update_time();

    if((mole_hero_flash_ms != 0U) &&
       ((int32_t)(now - mole_hero_flash_ms) >= 0))
    {
        mole_hero_flash_ms = 0U;
        lv_obj_set_style_border_color(mole_hero,
                                      lv_color_hex(COL_LINE_GREEN), 0);
    }

    if((mole_key != MOLE_NO_KEY) &&
       ((int32_t)(now - mole_until_ms) >= 0))
    {
        mole_light(mole_key, 0);
        mole_key = MOLE_NO_KEY;
        mole_combo = 0;
        mole_spawn_ms = now + mole_levels[mole_selected_level - 1U].gap_ms;
        mole_update_combo();
        Beep_Request(800U, 50U);
    }

    if((mole_key == MOLE_NO_KEY) &&
       ((int32_t)(now - mole_spawn_ms) >= 0))
    {
        mole_spawn(now);
    }
}

/*********************************************************************
 * @fn      Mole_Init
 *
 * @brief   读回历史最高分和上次关卡（BKP）。
 */
void Mole_Init(void)
{
    uint16_t v;

    RCC_PB1PeriphClockCmd(RCC_PB1Periph_PWR | RCC_PB1Periph_BKP, ENABLE);
    PWR_BackupAccessCmd(ENABLE);

    if(BKP_ReadBackupRegister(BKP_DR8) == MOLE_BKP_BEST_MAGIC)
    {
        mole_best = BKP_ReadBackupRegister(BKP_DR7);
    }
    else
    {
        mole_best = 0U;
    }
    mole_best_saved = mole_best;

    if(BKP_ReadBackupRegister(BKP_DR10) == MOLE_BKP_LEVEL_MAGIC)
    {
        v = BKP_ReadBackupRegister(BKP_DR9);
        if((v >= MOLE_LEVEL_MIN) && (v <= MOLE_LEVEL_MAX))
        {
            mole_last_level = (uint8_t)v;
        }
        else
        {
            mole_last_level = 1U;
        }
    }
    else
    {
        mole_last_level = 1U;
    }

    mole_selected_level = mole_last_level;
    mole_state = MOLE_OFF;
    mole_key = MOLE_NO_KEY;
    printf("MOLE INIT best=%u level=%u\r\n",
           (unsigned)mole_best, (unsigned)mole_last_level);
}

/*********************************************************************
 * @fn      Mole_GetBest
 *
 * @brief   返回历史最高分。
 *
 * @return  最高分
 */
uint32_t Mole_GetBest(void)
{
    return mole_best;
}

/*********************************************************************
 * @fn      Mole_GetLastLevel
 *
 * @brief   返回上次玩到的关卡（默认选关）。
 *
 * @return  1..5
 */
uint8_t Mole_GetLastLevel(void)
{
    return mole_last_level;
}
