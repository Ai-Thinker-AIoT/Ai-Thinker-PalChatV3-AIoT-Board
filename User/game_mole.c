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
 * 屏幕只负责得分、剩余时间、连击、最高分和操作提示；
 * 地鼠是当前点亮的那一颗 RGB 灯，锤子是对应的那个按键。
 * 该模块不创建新任务，Mole_Tick/Mole_KeyPress 都在 UI 任务里调用。
 * 历史最高分保存在 BKP_DR7，BKP_DR8 存魔数用于判断是否有效。
 */

#include "game_mole.h"
#include "ch32v4x7.h"
#include "lvgl.h"
#include "key.h"
#include "led_service.h"
#include "settings_menu.h"
#include "app_tasks.h"
#include "debug.h"

extern const lv_font_t ui_font_24;
extern const lv_font_t cn_font_16;

#define MOLE_OFF              0U
#define MOLE_RUN              1U
#define MOLE_OVER             2U

#define MOLE_GAME_SEC         30U
#define MOLE_LED_LEVEL        16U
#define MOLE_BKP_MAGIC        0x4D00U
#define MOLE_NO_KEY           0xFFU

#define COL_BG                0x000000U
#define COL_CARD              0x11161dU
#define COL_LINE              0x2a3644U
#define COL_TEXT              0xf2f5f8U
#define COL_MUTED             0x8a97a6U
#define COL_ACTIVE            0x86efacU

static lv_obj_t *mole_scr;
static lv_obj_t *mole_title_label;
static lv_obj_t *mole_score_label;
static lv_obj_t *mole_time_label;
static lv_obj_t *mole_combo_label;
static lv_obj_t *mole_best_label;
static lv_obj_t *mole_hint_label;

static uint8_t  mole_state;
static uint8_t  mole_key;           /* 当前亮着的按键索引，0xFF=没有 */
static uint8_t  mole_last_key;
static uint16_t mole_combo;
static uint32_t mole_score;
static uint32_t mole_best;
static uint32_t mole_best_saved;
static uint32_t mole_rng;
static uint32_t mole_start_ms;
static uint32_t mole_end_ms;
static uint32_t mole_spawn_ms;
static uint32_t mole_until_ms;
static uint32_t mole_time_shown;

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
 * @brief   创建游戏界面的标签。
 *
 * @param[in] parent  父对象
 * @param[in] text    初始文字
 * @param[in] font    字体
 * @param[in] color   文字颜色
 * @param[in] x       横坐标
 * @param[in] y       纵坐标
 * @param[in] w       宽度
 * @param[in] align   对齐方式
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
    return l;
}

/*********************************************************************
 * @fn      mole_card
 *
 * @brief   创建游戏界面的圆角卡片。
 *
 * @param[in] parent  父对象
 * @param[in] x       横坐标
 * @param[in] y       纵坐标
 * @param[in] w       宽度
 * @param[in] h       高度
 *
 * @return  卡片对象
 */
static lv_obj_t *mole_card(lv_obj_t *parent, int32_t x, int32_t y,
                           int32_t w, int32_t h)
{
    lv_obj_t *o = lv_obj_create(parent);

    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_bg_color(o, lv_color_hex(COL_CARD), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(o, 2, 0);
    lv_obj_set_style_border_color(o, lv_color_hex(COL_LINE), 0);
    lv_obj_set_style_radius(o, 14, 0);
    lv_obj_set_style_pad_all(o, 0, 0);
    lv_obj_set_flag(o, LV_OBJ_FLAG_SCROLLABLE, false);
    return o;
}

/*********************************************************************
 * @fn      mole_create_screen
 *
 * @brief   首次进入游戏时创建游戏界面（对象常驻，避免反复分配）。
 */
static void mole_create_screen(void)
{
    lv_obj_t *card;

    if(mole_scr != NULL)
    {
        return;
    }

    mole_scr = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(mole_scr, lv_color_hex(COL_BG), 0);
    lv_obj_set_style_bg_opa(mole_scr, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(mole_scr, 0, 0);
    lv_obj_set_flag(mole_scr, LV_OBJ_FLAG_SCROLLABLE, false);

    mole_title_label = mole_label(mole_scr, "打地鼠", &cn_font_16, COL_TEXT,
                                  0, 6, 240, LV_TEXT_ALIGN_CENTER);

    card = mole_card(mole_scr, 10, 34, 220, 86);
    mole_label(card, "得分", &cn_font_16, COL_MUTED, 12, 8, 80, LV_TEXT_ALIGN_LEFT);
    mole_score_label = mole_label(card, "0", &ui_font_24, COL_ACTIVE,
                                  0, 32, 220, LV_TEXT_ALIGN_CENTER);

    card = mole_card(mole_scr, 10, 130, 220, 78);
    mole_label(card, "时间", &cn_font_16, COL_MUTED, 12, 6, 70, LV_TEXT_ALIGN_LEFT);
    mole_time_label = mole_label(card, "30s", &cn_font_16, COL_TEXT,
                                 120, 6, 88, LV_TEXT_ALIGN_RIGHT);
    mole_label(card, "连击", &cn_font_16, COL_MUTED, 12, 28, 70, LV_TEXT_ALIGN_LEFT);
    mole_combo_label = mole_label(card, "x0", &cn_font_16, COL_TEXT,
                                  120, 28, 88, LV_TEXT_ALIGN_RIGHT);
    mole_label(card, "最高", &cn_font_16, COL_MUTED, 12, 50, 70, LV_TEXT_ALIGN_LEFT);
    mole_best_label = mole_label(card, "0", &cn_font_16, COL_TEXT,
                                 120, 50, 88, LV_TEXT_ALIGN_RIGHT);

    mole_hint_label = mole_label(mole_scr, "按亮的灯对应按钮\n长按SW2退出",
                                 &cn_font_16, COL_MUTED, 0, 218, 240,
                                 LV_TEXT_ALIGN_CENTER);

    {
        lv_mem_monitor_t mon;

        lv_mem_monitor(&mon);
        printf("MOLE UI free=%u frag=%u%%\r\n",
               (unsigned)mon.free_size, (unsigned)mon.frag_pct);
    }
}

/*********************************************************************
 * @fn      mole_refresh
 *
 * @brief   刷新得分、连击、最高分和剩余时间显示。
 */
static void mole_refresh(void)
{
    lv_label_set_text_fmt(mole_score_label, "%u", (unsigned)mole_score);
    lv_label_set_text_fmt(mole_combo_label, "x%u", (unsigned)mole_combo);
    lv_label_set_text_fmt(mole_best_label, "%u", (unsigned)mole_best);
    lv_label_set_text_fmt(mole_time_label, "%us",
                          (unsigned)((mole_end_ms - lv_tick_get() + 999U) / 1000U));
}

/*********************************************************************
 * @fn      mole_light
 *
 * @brief   点亮/熄灭某按键对应的地鼠灯。
 *
 * @param[in] key  按键索引 0..7
 * @param[in] on   1=点亮 0=熄灭
 */
static void mole_light(uint8_t key, uint8_t on)
{
    LED_SetDevice(KEY_DeviceOfKey(key), on);
}

/*********************************************************************
 * @fn      mole_save_best
 *
 * @brief   将最高分写入 BKP_DR7，并用 BKP_DR8 标记有效。
 */
static void mole_save_best(void)
{
    if(mole_best == mole_best_saved)
    {
        return;
    }

    mole_best_saved = mole_best;
    BKP_WriteBackupRegister(BKP_DR7, (uint16_t)((mole_best > 0xFFFFU) ? 0xFFFFU : mole_best));
    BKP_WriteBackupRegister(BKP_DR8, MOLE_BKP_MAGIC);
}

/*********************************************************************
 * @fn      mole_end
 *
 * @brief   时间到：收灯、保存最高分、切换到结束提示。
 */
static void mole_end(void)
{
    if(mole_key != MOLE_NO_KEY)
    {
        mole_light(mole_key, 0);
        mole_key = MOLE_NO_KEY;
    }

    mole_state = MOLE_OVER;
    mole_time_shown = 0;

    if(mole_score > mole_best)
    {
        mole_best = mole_score;
    }
    mole_save_best();

    lv_label_set_text(mole_time_label, "0s");
    lv_label_set_text_fmt(mole_score_label, "%u", (unsigned)mole_score);
    lv_label_set_text_fmt(mole_combo_label, "x%u", (unsigned)mole_combo);
    lv_label_set_text_fmt(mole_best_label, "%u", (unsigned)mole_best);
    lv_label_set_text(mole_title_label, "时间到");
    lv_label_set_text(mole_hint_label, "按任意键再来一局\n长按SW2退出");

    Beep_Request(1200U, 100U);
    Beep_Request(800U, 150U);
    printf("MOLE OVER score=%u\r\n", (unsigned)mole_score);
}

/*********************************************************************
 * @fn      Mole_Start
 *
 * @brief   开始一局：清零得分、点亮游戏界面、30 秒倒计时。
 */
void Mole_Start(void)
{
    uint32_t now;

    mole_create_screen();

    now = lv_tick_get();
    mole_state = MOLE_RUN;
    mole_key = MOLE_NO_KEY;
    mole_last_key = MOLE_NO_KEY;
    mole_combo = 0;
    mole_score = 0;
    mole_time_shown = 0xFFFFFFFFU;
    mole_start_ms = now;
    mole_end_ms = now + MOLE_GAME_SEC * 1000U;
    mole_spawn_ms = now + 500U;
    mole_until_ms = now;
    mole_rng = now | 1U;

    LED_AllOff();
    LED_SetLevel(MOLE_LED_LEVEL);

    lv_label_set_text(mole_title_label, "打地鼠");
    lv_label_set_text(mole_hint_label, "按亮的灯对应按钮\n长按SW2退出");
    mole_refresh();

    lv_screen_load(mole_scr);
    Beep_Request(2000U, 60U);
    printf("MOLE START\r\n");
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
    LED_AllOff();
    LED_SetLevel(g_rgb_level);
    printf("MOLE STOP score=%u best=%u\r\n",
           (unsigned)mole_score, (unsigned)mole_best);
}

/*********************************************************************
 * @fn      Mole_Active
 *
 * @brief   游戏是否处于运行中或结算界面。
 *
 * @return  1=游戏占用界面 0=未进入游戏
 */
uint8_t Mole_Active(void)
{
    return (mole_state != MOLE_OFF) ? 1U : 0U;
}

/*********************************************************************
 * @fn      Mole_KeyPress
 *
 * @brief   按键按下沿：命中的按键熄灭地鼠并加分，否则断连击。
 *
 * @param[in] key  按键索引 0..7
 */
void Mole_KeyPress(uint8_t key)
{
    if(key >= KEY_NUM)
    {
        return;
    }

    if(mole_state == MOLE_OVER)
    {
        Mole_Start();
        return;
    }

    if(mole_state != MOLE_RUN)
    {
        return;
    }

    if((mole_key != MOLE_NO_KEY) && (key == mole_key))
    {
        mole_score += 10U + (uint32_t)mole_combo * 2U;
        mole_combo++;
        if(mole_score > mole_best)
        {
            mole_best = mole_score;
            mole_save_best();
        }

        mole_light(mole_key, 0);
        mole_key = MOLE_NO_KEY;
        mole_spawn_ms = lv_tick_get() + 180U;
        Beep_Request(3000U, 40U);
        mole_refresh();
    }
    else
    {
        mole_combo = 0;
        Beep_Request(800U, 50U);
        mole_refresh();
    }
}

/*********************************************************************
 * @fn      Mole_Tick
 *
 * @brief   游戏主循环：倒计时、地鼠超时、按难度刷新地鼠。
 */
void Mole_Tick(void)
{
    uint32_t now;
    uint32_t left;
    uint32_t elapsed;
    uint32_t span;
    uint8_t  key;

    if(mole_state != MOLE_RUN)
    {
        return;
    }

    now = lv_tick_get();

    if((int32_t)(now - mole_end_ms) >= 0)
    {
        mole_end();
        return;
    }

    left = (mole_end_ms - now + 999U) / 1000U;
    if(left != mole_time_shown)
    {
        mole_time_shown = left;
        lv_label_set_text_fmt(mole_time_label, "%us", (unsigned)left);
    }

    /* 地鼠躲回去：断连击，低音提示 */
    if((mole_key != MOLE_NO_KEY) && ((int32_t)(now - mole_until_ms) >= 0))
    {
        mole_light(mole_key, 0);
        mole_key = MOLE_NO_KEY;
        mole_combo = 0;
        mole_spawn_ms = now + 250U;
        Beep_Request(800U, 50U);
        mole_refresh();
    }

    /* 没有地鼠且冷却结束：随机点亮一颗，30 秒内从 900ms 缩短到 400ms */
    if((mole_key == MOLE_NO_KEY) && ((int32_t)(now - mole_spawn_ms) >= 0))
    {
        key = (uint8_t)(mole_rand() % KEY_NUM);
        if(key == mole_last_key)
        {
            key = (uint8_t)((key + 1U + (mole_rand() % (KEY_NUM - 1U))) % KEY_NUM);
        }
        mole_last_key = key;
        mole_key = key;

        elapsed = now - mole_start_ms;
        span = 900U - (elapsed / 5000U) * 80U;
        if(span < 400U)
        {
            span = 400U;
        }
        mole_until_ms = now + span;

        mole_light(key, 1);
    }
}

/*********************************************************************
 * @fn      Mole_Init
 *
 * @brief   读回历史最高分（BKP_DR7 + BKP_DR8 魔数）。
 */
void Mole_Init(void)
{
    uint16_t v;

    RCC_PB1PeriphClockCmd(RCC_PB1Periph_PWR | RCC_PB1Periph_BKP, ENABLE);
    PWR_BackupAccessCmd(ENABLE);

    if(BKP_ReadBackupRegister(BKP_DR8) == MOLE_BKP_MAGIC)
    {
        v = BKP_ReadBackupRegister(BKP_DR7);
        mole_best = v;
    }
    else
    {
        mole_best = 0;
    }

    mole_best_saved = mole_best;
    mole_state = MOLE_OFF;
    printf("MOLE INIT best=%u\r\n", (unsigned)mole_best);
}
