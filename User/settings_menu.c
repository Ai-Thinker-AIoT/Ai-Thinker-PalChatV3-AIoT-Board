/**
 * @file settings_menu.c
 * @brief 设置菜单（红外/码库/亮度/时间/日期/系统信息）。
 * @author xemowo (xemowo@qq.com)
 * @version 0.1.1
 * @date 2026-12-10
 *
 * @copyright Copyright (c) 2026
 */

/********************************** (C) COPYRIGHT *******************************
* File Name          : settings_menu.c
* Description        : Long-press SW2 settings menu.
*
* 菜单项：1 红外学习  2 RGB 亮度  3 屏幕亮度  4 时间调整  5 日期调整
* SW3 上，SW7 下，SW6 确定，短按 SW2 返回，长按 SW2 保存退出。
*******************************************************************************/
#include "lvgl.h"
#include "settings_menu.h"
#include "hxd039b2.h"
#include "lcd_st7789.h"
#include "ui_dash.h"
#include "ui_icons.h"
#include "rtc_clock.h"
#include "ir_ac_db.h"
#include "ir_service.h"
#include "app_tasks.h"
#include "buzzer.h"
#include "sys_info.h"
#include "fw_ver.h"
#include "game_mole.h"
#include "env_history.h"
#include "FreeRTOS.h"
#include "task.h"
#include "debug.h"

#define COL_BG          0x000000U
#define COL_TEXT        0xf2f5f8U
#define COL_MUTED       0x8a97a6U
#define COL_ACTIVE      0x86efacU
#define COL_WHITE       0xffffffU
#define COL_DARK        0x0a0e14U

extern const lv_font_t ui_font_menu;
extern const lv_font_t cn_font_16;

#define MENU_ITEMS 10
#define MENU_ROWS  5

uint8_t g_rgb_level = 8;
uint8_t g_screen_level = 100;
uint8_t g_weekday_offset = 0;

static lv_obj_t *menu_scr;
static lv_obj_t *main_scr;
static lv_obj_t *title_label;
static lv_obj_t *row_label[5];
static lv_obj_t *val_label[5];
static lv_obj_t *row_frame[5];

static uint8_t sel;         /* 0..MENU_ITEMS-1 */
static uint16_t top;        /* 列表滚动窗口 */
static uint8_t level;       /* 0=list 1=IR学习 2=RGB 3=LCD 4=time 5=date 6=码库品牌 7=码库码组 8/9=遥控页 10=系统信息 11=打地鼠设置 12=温湿度曲线 */
static uint8_t active;
static uint8_t ir_status;   /* 0=none 1=learning 2=done 3=timeout */
static uint8_t edit_field;  /* time: 0=hour 1=minute; date: 0=year 1=month 2=day 3=weekday */

static rtc_datetime_t edit_dt;

/* 红外码库状态 */
static uint16_t brand_sel;
static uint16_t brand_top;
static uint16_t code_sel;
static uint16_t code_top;
static uint8_t  ir_lib_chosen;  /* 有没有选过码组 */
static uint16_t ir_lib_brand;
static uint16_t ir_lib_code;
static uint8_t  ir_lib_sent;    /* 当前码组刚发送过 */

/* 遥控页状态 */
static uint8_t ac_power = 1;
static uint8_t ac_mode  = 1;    /* 0=自动 1=制冷 2=抽湿 3=送风 4=制热 */
static uint8_t ac_temp  = 26;   /* 16..31 */
static uint8_t ac_fan   = 0;    /* 0=自动 1=低 2=中 3=高 */
static uint8_t ac_swing = 0;    /* 0=关 1=开 */
static uint8_t ac_edit  = 0;    /* 0=开关 1=模式 2=温度 3=风速 4=扫风 */
static uint8_t ac_last_temp = 26;
static uint8_t ac_tx_flag = 0;      /* 刚发送过，标题短暂显示“已发送” */

/* 系统信息页 */
static uint8_t info_page;
static uint32_t info_last_ms;

/* 打地鼠设置子菜单 */
static uint8_t game_level;

static const char *const ac_item_names[5] = { "开关", "模式", "温度", "风速", "扫风" };
static const char *const ac_mode_names[5] = { "自动", "制冷", "抽湿", "送风", "制热" };
static const char *const ac_fan_names[4]  = { "自动", "低", "中", "高" };

static const char *const menu_names[MENU_ITEMS] =
{
    "红外学习", "红外码库", "RGB亮度", "屏幕亮度", "时间调整", "日期调整", "系统信息", "打地鼠", "温湿度记录", "提示音"
};

static const int32_t row_y[5] = { 40, 78, 116, 154, 192 };

static const char *const weekday_names[7] =
{
    "周一", "周二", "周三", "周四", "周五", "周六", "周日"
};

/*********************************************************************
 * @fn      make_label
 *
 * @brief   创建菜单标签。
 */
static lv_obj_t *make_label(lv_obj_t *parent, const char *text,
                            int32_t x, int32_t y, int32_t w,
                            lv_text_align_t align)
{
    lv_obj_t *l = lv_label_create(parent);

    lv_label_set_text(l, text);
    lv_obj_set_style_text_font(l, &ui_font_menu, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(COL_TEXT), 0);
    lv_obj_set_pos(l, x, y);
    lv_obj_set_width(l, w);
    lv_obj_set_style_text_align(l, align, 0);
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_CLIP);

    return l;
}

/*********************************************************************
 * @fn      days_in_month
 *
 * @brief   某年某月的天数。
 */
static uint8_t days_in_month(uint16_t year, uint8_t month)
{
    static const uint8_t dom[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    uint8_t leap = ((year % 4U == 0U && year % 100U != 0U) || (year % 400U == 0U)) ? 1U : 0U;

    if(month == 2U)
    {
        return (uint8_t)(28U + leap);
    }
    return dom[(month - 1U) % 12U];
}

static void set_list_fonts(uint8_t row, uint8_t cn);
static void menu_row_style(uint8_t row, uint8_t selected);

/*********************************************************************
 * @fn      ac_send_cmd
 *
 * @brief   把 5 字节空调单键命令投递给 IR 任务（不阻塞 UI）。
 */
static void ac_send_cmd(uint8_t cmd)
{
    const ir_ac_brand_t *b = &ir_ac_brands[brand_sel];
    uint16_t idx = b->codes[code_sel];
    uint8_t buf[5];

    buf[0] = 0x30;
    buf[1] = 0x06;
    buf[2] = (uint8_t)(idx >> 8);
    buf[3] = (uint8_t)(idx & 0xFF);
    buf[4] = cmd;

    IR_RequestSendRaw(buf, sizeof(buf));
    ac_tx_flag = 1;
    Beep_Request(2700, 40);
    printf("IR CMD %s %u %02x\r\n", b->name, (unsigned)idx, (unsigned)cmd);
}

/*********************************************************************
 * @fn      ac_send_state
 *
 * @brief   把 16 字节整机状态帧投递给 IR 任务（不阻塞 UI）。
 */
static void ac_send_state(uint8_t key)
{
    const ir_ac_brand_t *b = &ir_ac_brands[brand_sel];
    uint16_t idx = b->codes[code_sel];
    uint8_t buf[16];
    uint8_t i;
    uint8_t sum = 0;

    buf[0]  = 0x30;
    buf[1]  = 0x01;
    buf[2]  = (uint8_t)(idx >> 8);
    buf[3]  = (uint8_t)(idx & 0xFF);
    buf[4]  = (uint8_t)(0x10U + (ac_temp - 16U));   /* 16..31℃ -> 0x10..0x1F */
    buf[5]  = (uint8_t)(0x01U + ac_fan);            /* 自动/低/中/高 -> 01..04 */
    buf[6]  = 0x02;                                  /* 手动风向：中 */
    buf[7]  = ac_swing ? 0x01 : 0x00;                /* 自动风向 */
    buf[8]  = ac_power ? 0x01 : 0x00;                /* 开关 */
    buf[9]  = key;                                   /* 键值 */
    buf[10] = (uint8_t)(0x01U + ac_mode);            /* 自动/制冷/抽湿/送风/制热 -> 01..05 */
    buf[11] = 0x00;                                  /* 睡眠关 */
    buf[12] = 0x00;                                  /* 辅热关 */
    buf[13] = 0x01;                                  /* 灯光开 */
    buf[14] = 0x00;                                  /* 节能关 */

    for(i = 0; i < 15U; i++)
    {
        sum = (uint8_t)(sum + buf[i]);
    }
    buf[15] = sum;

    IR_RequestSendRaw(buf, sizeof(buf));
    ac_tx_flag = 1;
    Beep_Request(2700, 40);
    printf("IR STATE %s %u key=%02x t=%u m=%u f=%u s=%u\r\n",
           b->name, (unsigned)idx, (unsigned)key, (unsigned)ac_temp,
           (unsigned)ac_mode, (unsigned)ac_fan, (unsigned)ac_swing);
}

/*********************************************************************
 * @fn      ac_menu_update
 *
 * @brief   刷新遥控页（开关/模式/温度/风速/扫风）。
 */
static void ac_menu_update(void)
{
    char buf[24];
    uint8_t i;
    const ir_ac_brand_t *b = &ir_ac_brands[brand_sel];

    lv_obj_set_style_text_font(title_label, &cn_font_16, 0);
    if(ac_tx_flag)
    {
        ac_tx_flag = 0;
        lv_label_set_text(title_label, "已发送");
    }
    else
    {
        lv_snprintf(buf, sizeof(buf), "%s %u%s", b->name,
                    (unsigned)b->codes[code_sel], (level == 9) ? " *" : "");
        lv_label_set_text(title_label, buf);
    }

    for(i = 0; i < MENU_ROWS; i++)
    {
        set_list_fonts(i, 1);
        lv_label_set_text(row_label[i], ac_item_names[i]);

        switch(i)
        {
            case 0:
                lv_label_set_text(val_label[i], ac_power ? "开" : "关");
                break;
            case 1:
                lv_label_set_text(val_label[i], ac_mode_names[ac_mode]);
                break;
            case 2:
                lv_snprintf(buf, sizeof(buf), "%u℃", (unsigned)ac_temp);
                lv_label_set_text(val_label[i], buf);
                break;
            case 3:
                lv_label_set_text(val_label[i], ac_fan_names[ac_fan]);
                break;
            case 4:
                lv_label_set_text(val_label[i], ac_swing ? "开" : "关");
                break;
        }

        menu_row_style(i, i == ac_edit);
    }
}

/*********************************************************************
 * @fn      menu_update
 *
 * @brief   刷新选中项、数值和状态。
 */
static void set_list_fonts(uint8_t row, uint8_t cn)
{
    lv_obj_set_style_text_font(row_label[row], cn ? &cn_font_16 : &ui_font_menu, 0);
    lv_obj_set_style_text_font(val_label[row], cn ? &cn_font_16 : &ui_font_menu, 0);
}

static void menu_row_style(uint8_t row, uint8_t selected)
{
    lv_obj_set_style_bg_opa(row_frame[row], selected ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    lv_obj_set_style_bg_color(row_frame[row], lv_color_hex(COL_ACTIVE), 0);
    lv_obj_set_style_border_color(row_frame[row],
                                  lv_color_hex(selected ? COL_ACTIVE : COL_WHITE), 0);
    lv_obj_set_style_text_color(row_label[row],
                                lv_color_hex(selected ? COL_DARK : COL_MUTED), 0);
    lv_obj_set_style_text_color(val_label[row],
                                lv_color_hex(selected ? COL_DARK : COL_MUTED), 0);
}

/*********************************************************************
 * @fn      game_menu_update
 *
 * @brief   打地鼠设置子菜单：关卡 / 历史最高 / 开始 / 速度 / 调关卡。
 */
static void game_menu_update(void)
{
    char buf[24];
    uint8_t i;

    if((game_level < MOLE_LEVEL_MIN) || (game_level > MOLE_LEVEL_MAX))
    {
        game_level = Mole_GetLastLevel();
    }

    lv_obj_set_style_text_font(title_label, &cn_font_16, 0);
    lv_label_set_text(title_label, "打地鼠设置");

    for(i = 0; i < MENU_ROWS; i++)
    {
        set_list_fonts(i, 1);
        lv_label_set_text(row_label[i], "");
        lv_label_set_text(val_label[i], "");
        lv_obj_set_style_bg_opa(row_frame[i], LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_color(row_frame[i], lv_color_hex(COL_WHITE), 0);
    }

    lv_label_set_text(row_label[0], "关卡");
    lv_snprintf(buf, sizeof(buf), "第 %u 关", (unsigned)game_level);
    lv_label_set_text(val_label[0], buf);

    lv_label_set_text(row_label[1], "历史最高");
    lv_snprintf(buf, sizeof(buf), "%u", (unsigned)Mole_GetBest());
    lv_label_set_text(val_label[1], buf);

    lv_label_set_text(row_label[2], "开始游戏");
    lv_label_set_text(val_label[2], "按电视");

    lv_label_set_text(row_label[3], "速度");
    lv_snprintf(buf, sizeof(buf), "%u/5", (unsigned)game_level);
    lv_label_set_text(val_label[3], buf);

    lv_label_set_text(row_label[4], "调关卡");
    lv_label_set_text(val_label[4], "SW3/7");

    for(i = 0; i < MENU_ROWS; i++)
    {
        menu_row_style(i, (i == 0U) ? 1U : 0U);
    }
    for(i = 1; i < MENU_ROWS; i++)
    {
        lv_obj_set_style_text_color(val_label[i], lv_color_hex(COL_TEXT), 0);
    }
}

/*********************************************************************
 * @fn      sysinfo_update
 *
 * @brief   刷新系统信息页（4 页，SW3/SW7 翻页）。
 */
static void sysinfo_update(void)
{
    char buf[24];
    uint8_t i;
    uint32_t uid[3];
    uint32_t up;

    lv_obj_set_style_text_font(title_label, &cn_font_16, 0);
    lv_snprintf(buf, sizeof(buf), "系统信息 %u/4", (unsigned)(info_page + 1U));
    lv_label_set_text(title_label, buf);

    for(i = 0; i < MENU_ROWS; i++)
    {
        set_list_fonts(i, 1);
        lv_label_set_text(row_label[i], "");
        lv_label_set_text(val_label[i], "");
        lv_obj_set_style_bg_opa(row_frame[i], LV_OPA_TRANSP, 0);
        lv_obj_set_style_text_color(row_label[i], lv_color_hex(COL_TEXT), 0);
        lv_obj_set_style_text_color(val_label[i], lv_color_hex(COL_ACTIVE), 0);
        lv_obj_set_style_border_color(row_frame[i], lv_color_hex(COL_WHITE), 0);
    }

    SysInfo_Uid(uid);

    switch(info_page)
    {
        case 0:
            lv_label_set_text(row_label[0], "电压");
            lv_snprintf(buf, sizeof(buf), "%umV", (unsigned)SysInfo_CachedVddMv());
            lv_label_set_text(val_label[0], buf);

            lv_label_set_text(row_label[1], "温度");
            lv_snprintf(buf, sizeof(buf), "%d℃", (int)SysInfo_CachedTempC());
            lv_label_set_text(val_label[1], buf);

            lv_label_set_text(row_label[2], "主频");
            lv_snprintf(buf, sizeof(buf), "%uMHz", (unsigned)(SysInfo_HclkHz() / 1000000UL));
            lv_label_set_text(val_label[2], buf);

            up = SysInfo_UptimeSec();
            lv_snprintf(buf, sizeof(buf), "%02u:%02u:%02u",
                        (unsigned)(up / 3600UL), (unsigned)((up / 60UL) % 60UL), (unsigned)(up % 60UL));
            lv_label_set_text(row_label[3], "运行");
            lv_label_set_text(val_label[3], buf);

            lv_label_set_text(row_label[4], "复位");
            lv_label_set_text(val_label[4], SysInfo_ResetCause());
            break;

        case 1:
            lv_label_set_text(row_label[0], "ChipID");
            lv_snprintf(buf, sizeof(buf), "%08X", (unsigned)SysInfo_ChipId());
            lv_label_set_text(val_label[0], buf);

            lv_label_set_text(row_label[1], "REVID");
            lv_snprintf(buf, sizeof(buf), "%08X", (unsigned)SysInfo_RevId());
            lv_label_set_text(val_label[1], buf);

            lv_label_set_text(row_label[2], "DEVID");
            lv_snprintf(buf, sizeof(buf), "%08X", (unsigned)SysInfo_DevId());
            lv_label_set_text(val_label[2], buf);

            lv_label_set_text(row_label[3], "UID1");
            lv_snprintf(buf, sizeof(buf), "%08X", (unsigned)uid[0]);
            lv_label_set_text(val_label[3], buf);

            lv_label_set_text(row_label[4], "UID2");
            lv_snprintf(buf, sizeof(buf), "%08X", (unsigned)uid[1]);
            lv_label_set_text(val_label[4], buf);
            break;

        case 2:
            lv_label_set_text(row_label[0], "UID3");
            lv_snprintf(buf, sizeof(buf), "%08X", (unsigned)uid[2]);
            lv_label_set_text(val_label[0], buf);

            lv_label_set_text(row_label[1], "Flash");
            lv_snprintf(buf, sizeof(buf), "%uKB", (unsigned)SysInfo_FlashKb());
            lv_label_set_text(val_label[1], buf);

            lv_label_set_text(row_label[2], "选项");
            lv_snprintf(buf, sizeof(buf), "%08X", (unsigned)SysInfo_OptionByte());
            lv_label_set_text(val_label[2], buf);

            lv_label_set_text(row_label[3], "固件");
            lv_label_set_text(val_label[3], FW_VER);

            lv_label_set_text(row_label[4], "RTOS");
            lv_label_set_text(val_label[4], tskKERNEL_VERSION_NUMBER);
            break;

        default:
            lv_label_set_text(row_label[0], "堆余");
            lv_snprintf(buf, sizeof(buf), "%uB", (unsigned)SysInfo_FreeHeap());
            lv_label_set_text(val_label[0], buf);

            lv_label_set_text(row_label[1], "栈余");
            lv_snprintf(buf, sizeof(buf), "%uB", (unsigned)SysInfo_StackFreeBytes());
            lv_label_set_text(val_label[1], buf);

            lv_label_set_text(row_label[2], "任务");
            lv_snprintf(buf, sizeof(buf), "%u", (unsigned)SysInfo_TaskCount());
            lv_label_set_text(val_label[2], buf);

            lv_label_set_text(row_label[3], "堆总");
            lv_snprintf(buf, sizeof(buf), "%uKB", (unsigned)(configTOTAL_HEAP_SIZE / 1024U));
            lv_label_set_text(val_label[3], buf);

            lv_label_set_text(row_label[4], "UI栈");
            lv_label_set_text(val_label[4], "12KB");
            break;
    }
}

static void ensure_visible(uint16_t s, uint16_t *t, uint16_t count)
{
    if(s < *t)
    {
        *t = s;
    }
    else if(s >= (uint16_t)(*t + MENU_ROWS))
    {
        *t = (uint16_t)(s - MENU_ROWS + 1U);
    }

    if(count <= MENU_ROWS)
    {
        *t = 0;
    }
    else if(*t > (uint16_t)(count - MENU_ROWS))
    {
        *t = (uint16_t)(count - MENU_ROWS);
    }
}

/*********************************************************************
 * @fn      ir_lib_update
 *
 * @brief   刷新红外码库的品牌列表 / 码组列表。
 */
static void ir_lib_update(void)
{
    char buf[24];
    uint8_t i;

    lv_obj_set_style_text_font(title_label, &cn_font_16, 0);

    if(level == 6)
    {
        lv_label_set_text(title_label, "红外码库");

        for(i = 0; i < MENU_ROWS; i++)
        {
            uint16_t idx = (uint16_t)(brand_top + i);

            set_list_fonts(i, 1);
            if(idx < ir_ac_brand_count)
            {
                lv_label_set_text(row_label[i], ir_ac_brands[idx].name);
                lv_snprintf(buf, sizeof(buf), "%u", (unsigned)ir_ac_brands[idx].count);
                lv_label_set_text(val_label[i], buf);
            }
            else
            {
                lv_label_set_text(row_label[i], "");
                lv_label_set_text(val_label[i], "");
            }

            menu_row_style(i, idx == brand_sel);
        }
        return;
    }

    /* level == 7：码组列表 */
    {
        const ir_ac_brand_t *b = &ir_ac_brands[brand_sel];

        lv_label_set_text(title_label, b->name);

        for(i = 0; i < MENU_ROWS; i++)
        {
            uint16_t idx = (uint16_t)(code_top + i);

            set_list_fonts(i, 1);
            if(idx < b->count)
            {
                lv_snprintf(buf, sizeof(buf), "码 %u", (unsigned)b->codes[idx]);
                lv_label_set_text(row_label[i], buf);

                if((idx == code_sel) && ir_lib_sent)
                {
                    lv_label_set_text(val_label[i], "已发送");
                }
                else
                {
                    lv_snprintf(buf, sizeof(buf), "%u/%u",
                                (unsigned)(idx + 1U), (unsigned)b->count);
                    lv_label_set_text(val_label[i], buf);
                }
            }
            else
            {
                lv_label_set_text(row_label[i], "");
                lv_label_set_text(val_label[i], "");
            }

            menu_row_style(i, idx == code_sel);
        }
    }
}

/*********************************************************************
 * @fn      menu_update
 *
 * @brief   刷新选中项、数值和状态。
 */
static void menu_update(void)
{
    char buf[24];
    rtc_datetime_t now;
    uint8_t i, item;

    if(level == 11)
    {
        game_menu_update();
        return;
    }

    if(level == 12)
    {
        EnvHistory_Tick();
        return;
    }

    if(level == 6 || level == 7)
    {
        ir_lib_update();
        return;
    }

    if(level == 8 || level == 9)
    {
        ac_menu_update();
        return;
    }

    if(level == 10)
    {
        sysinfo_update();
        return;
    }

    lv_obj_set_style_text_font(title_label, &ui_font_menu, 0);
    lv_label_set_text(title_label, "设置");

    for(i = 0; i < MENU_ROWS; i++)
    {
        item = (uint8_t)(top + i);

        set_list_fonts(i, (item == 1) || (item == 6) || (item == 7) || (item == 8) || (item == 9));
        lv_label_set_text(row_label[i], menu_names[item]);

        menu_row_style(i, item == sel);

        switch(item)
        {
            case 0:
                if(ir_status == 1)
                {
                    lv_label_set_text(val_label[i], "学习中");
                }
                else if(ir_status == 2)
                {
                    lv_label_set_text(val_label[i], "完成");
                }
                else if(ir_status == 3)
                {
                    lv_label_set_text(val_label[i], "超时");
                }
                else
                {
                    lv_label_set_text(val_label[i], "未学习");
                }
                break;

            case 1:
                if(ir_lib_chosen)
                {
                    lv_snprintf(buf, sizeof(buf), "%s %u",
                                ir_ac_brands[ir_lib_brand].name,
                                (unsigned)ir_lib_code);
                    lv_label_set_text(val_label[i], buf);
                }
                else
                {
                    lv_label_set_text(val_label[i], "选择");
                }
                break;

            case 2:
                lv_snprintf(buf, sizeof(buf), "%u/16", (unsigned)g_rgb_level);
                lv_label_set_text(val_label[i], buf);
                break;

            case 3:
                lv_snprintf(buf, sizeof(buf), "%u%%", (unsigned)g_screen_level);
                lv_label_set_text(val_label[i], buf);
                break;

            case 4:
                if(level == 4)
                {
                    if(edit_field == 0)
                    {
                        lv_snprintf(buf, sizeof(buf), "时 %02u", (unsigned)edit_dt.hour);
                    }
                    else
                    {
                        lv_snprintf(buf, sizeof(buf), "分 %02u", (unsigned)edit_dt.minute);
                    }
                    lv_label_set_text(val_label[i], buf);
                }
                else
                {
                    RTC_ClockGet(&now);
                    lv_snprintf(buf, sizeof(buf), "%02u:%02u",
                                (unsigned)now.hour, (unsigned)now.minute);
                    lv_label_set_text(val_label[i], buf);
                }
                break;

            case 5:
                if(level == 5)
                {
                    if(edit_field == 0)
                    {
                        lv_snprintf(buf, sizeof(buf), "年 %04u", (unsigned)edit_dt.year);
                        lv_label_set_text(val_label[i], buf);
                    }
                    else if(edit_field == 1)
                    {
                        lv_snprintf(buf, sizeof(buf), "月 %02u", (unsigned)edit_dt.month);
                        lv_label_set_text(val_label[i], buf);
                    }
                    else if(edit_field == 2)
                    {
                        lv_snprintf(buf, sizeof(buf), "日 %02u", (unsigned)edit_dt.day);
                        lv_label_set_text(val_label[i], buf);
                    }
                    else
                    {
                        RTC_ClockGet(&now);
                        lv_label_set_text(val_label[i],
                                          weekday_names[(now.weekday + g_weekday_offset) % 7U]);
                    }
                }
                else
                {
                    RTC_ClockGet(&now);
                    lv_snprintf(buf, sizeof(buf), "%02u/%02u/%02u",
                                (unsigned)(now.year % 100U), (unsigned)now.month, (unsigned)now.day);
                    lv_label_set_text(val_label[i], buf);
                }
                break;

            case 6:
                lv_label_set_text(val_label[i], "查看");
                break;

            case 7:
                lv_label_set_text(val_label[i], "设置");
                break;

            case 8:
                lv_label_set_text(val_label[i], "查看");
                break;

            case 9:
                lv_label_set_text(val_label[i], BUZZ_IsEnabled() ? "开" : "关");
                break;
        }
    }
}

/*********************************************************************
 * @fn      Menu_Init
 *
 * @brief   创建菜单界面并从 BKP 读回亮度设置。
 */
void Menu_Init(void)
{
    uint16_t v;
    uint8_t i;

    main_scr = lv_screen_active();

    RCC_PB1PeriphClockCmd(RCC_PB1Periph_PWR | RCC_PB1Periph_BKP, ENABLE);
    PWR_BackupAccessCmd(ENABLE);

    v = BKP_ReadBackupRegister(BKP_DR4);
    g_rgb_level = ((v & 0xFF00U) == 0x5A00U) ? (uint8_t)(v & 0xFFU) : 8U;
    if(g_rgb_level > 16U)
    {
        g_rgb_level = 16U;
    }

    v = BKP_ReadBackupRegister(BKP_DR5);
    g_screen_level = ((v & 0xFF00U) == 0x5A00U) ? (uint8_t)(v & 0xFFU) : 100U;
    if(g_screen_level > 100U)
    {
        g_screen_level = 100U;
    }

    v = BKP_ReadBackupRegister(BKP_DR6);
    g_weekday_offset = ((v & 0xFF00U) == 0x5A00U) ? (uint8_t)(v & 0x07U) : 0U;
    if(g_weekday_offset > 6U)
    {
        g_weekday_offset = 0;
    }

    /* 提示音开关：BKP_DR11，默认开启 */
    v = BKP_ReadBackupRegister(BKP_DR11);
    BUZZ_SetEnabled(((v & 0xFF00U) == 0x5B00U) ? (uint8_t)(v & 0x01U) : 1U);

    /* 码库上次选择的品牌/码组 */
    brand_sel = 0;
    code_sel = 0;
    ir_lib_chosen = 0;
    v = BKP_ReadBackupRegister(BKP_DR1);
    if((v >= 1U) && (v <= ir_ac_brand_count))
    {
        brand_sel = (uint16_t)(v - 1U);
        v = BKP_ReadBackupRegister(BKP_DR2);
        if(v < ir_ac_brands[brand_sel].count)
        {
            code_sel = v;
            ir_lib_brand = brand_sel;
            ir_lib_code = ir_ac_brands[brand_sel].codes[code_sel];
            ir_lib_chosen = 1;
        }
    }

    LCD_BacklightSet(g_screen_level);

    menu_scr = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(menu_scr, lv_color_hex(COL_BG), 0);
    lv_obj_set_style_bg_opa(menu_scr, LV_OPA_COVER, 0);
    lv_obj_set_flag(menu_scr, LV_OBJ_FLAG_SCROLLABLE, false);

    title_label = make_label(menu_scr, "设置", 0, 4, 240, LV_TEXT_ALIGN_CENTER);
    lv_obj_set_style_text_color(title_label, lv_color_hex(COL_TEXT), 0);

    for(i = 0; i < 5; i++)
    {
        row_label[i] = make_label(menu_scr, menu_names[i], 24, row_y[i], 120, LV_TEXT_ALIGN_LEFT);
        val_label[i] = make_label(menu_scr, "", 150, row_y[i], 74, LV_TEXT_ALIGN_RIGHT);
    }

    for(i = 0; i < 5; i++)
    {
        row_frame[i] = lv_obj_create(menu_scr);
        lv_obj_set_size(row_frame[i], 216, 30);
        lv_obj_set_pos(row_frame[i], 12, row_y[i] - 4);
        lv_obj_set_style_bg_opa(row_frame[i], LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(row_frame[i], 2, 0);
        lv_obj_set_style_border_color(row_frame[i], lv_color_hex(COL_WHITE), 0);
        lv_obj_set_style_radius(row_frame[i], 10, 0);
        lv_obj_set_style_pad_all(row_frame[i], 0, 0);
        lv_obj_set_flag(row_frame[i], LV_OBJ_FLAG_SCROLLABLE, false);
        lv_obj_move_background(row_frame[i]);   /* 放在标签下面，填充时不遮字 */
    }

    {
        lv_obj_t *ic;
        lv_obj_t *lb;

        ic = lv_image_create(menu_scr);
        lv_image_set_src(ic, &ui_icon_fan_32);
        lv_obj_set_size(ic, 24, 24);
        lv_image_set_scale(ic, 192);
        lv_obj_set_pos(ic, 6, 236);
        lv_obj_set_style_image_recolor(ic, lv_color_white(), 0);
        lv_obj_set_style_image_recolor_opa(ic, LV_OPA_COVER, 0);
        lb = make_label(menu_scr, "上", 32, 240, 20, LV_TEXT_ALIGN_LEFT);
        lv_obj_set_style_text_color(lb, lv_color_hex(COL_MUTED), 0);

        ic = lv_image_create(menu_scr);
        lv_image_set_src(ic, &ui_icon_vacuum_32);
        lv_obj_set_size(ic, 24, 24);
        lv_image_set_scale(ic, 192);
        lv_obj_set_pos(ic, 54, 236);
        lv_obj_set_style_image_recolor(ic, lv_color_white(), 0);
        lv_obj_set_style_image_recolor_opa(ic, LV_OPA_COVER, 0);
        lb = make_label(menu_scr, "下", 80, 240, 20, LV_TEXT_ALIGN_LEFT);
        lv_obj_set_style_text_color(lb, lv_color_hex(COL_MUTED), 0);

        ic = lv_image_create(menu_scr);
        lv_image_set_src(ic, &ui_icon_tv_32);
        lv_obj_set_size(ic, 24, 24);
        lv_image_set_scale(ic, 192);
        lv_obj_set_pos(ic, 102, 236);
        lv_obj_set_style_image_recolor(ic, lv_color_white(), 0);
        lv_obj_set_style_image_recolor_opa(ic, LV_OPA_COVER, 0);
        lb = make_label(menu_scr, "确定", 128, 240, 40, LV_TEXT_ALIGN_LEFT);
        lv_obj_set_style_text_color(lb, lv_color_hex(COL_MUTED), 0);

        ic = lv_image_create(menu_scr);
        lv_image_set_src(ic, &ui_icon_light_32);
        lv_obj_set_size(ic, 24, 24);
        lv_image_set_scale(ic, 192);
        lv_obj_set_pos(ic, 166, 236);
        lv_obj_set_style_image_recolor(ic, lv_color_white(), 0);
        lv_obj_set_style_image_recolor_opa(ic, LV_OPA_COVER, 0);
        lb = make_label(menu_scr, "返回", 192, 240, 40, LV_TEXT_ALIGN_LEFT);
        lv_obj_set_style_text_color(lb, lv_color_hex(COL_MUTED), 0);
    }

    sel = 0;
    top = 0;
    level = 0;
    active = 0;
    edit_field = 0;
    brand_top = 0;
    code_top = 0;
    ir_lib_sent = 0;
    ir_lib_brand = brand_sel;
    ir_lib_code = ir_ac_brands[brand_sel].codes[code_sel];

    printf("FLASH OB %08x\r\n", (unsigned)FLASH_GetUserOptionByte());

    {
        uint8_t  code[HXD_LEARN_DATA_LEN];
        uint16_t n = IR_GetLearnedCode(code, sizeof(code));

        if(n == HXD_LEARN_DATA_LEN)
        {
            ir_status = 2;
            UI_DashSetIRCode(code, n);
            printf("IR LOAD OK len=%u\r\n", (unsigned)n);
        }
        else
        {
            ir_status = 0;
            printf("IR LOAD NONE\r\n");
        }
    }

    menu_update();
}

/*********************************************************************
 * @fn      Menu_Enter
 *
 * @brief   进入设置菜单。
 */
void Menu_Enter(void)
{
    if(menu_scr == NULL)
    {
        return;
    }

    IR_RequestLearnStop();
    active = 1;
    level = 0;
    sel = 0;
    top = 0;
    ir_lib_sent = 0;
    ac_power = 1;
    ac_mode = 1;
    ac_temp = 26;
    ac_fan = 0;
    ac_swing = 0;
    ac_edit = 0;
    ac_last_temp = ac_temp;
    ac_tx_flag = 0;
    info_page = 0;
    info_last_ms = 0;
    menu_update();
    lv_screen_load(menu_scr);
}

/*********************************************************************
 * @fn      Menu_OpenGameSettings
 *
 * @brief   从游戏界面长按灯返回时，直接打开“打地鼠设置”子菜单。
 */
void Menu_OpenGameSettings(void)
{
    Menu_Enter();
    game_level = Mole_GetLastLevel();
    sel = 7U;                           /* 打地鼠固定在第 8 项（索引 7） */
    ensure_visible(sel, &top, MENU_ITEMS);
    level = 11;
    menu_update();
    printf("GAME MENU OPEN L%u\r\n", (unsigned)game_level);
}

/*********************************************************************
 * @fn      Menu_Exit
 *
 * @brief   退出设置菜单，回到主界面。
 */
void Menu_Exit(void)
{
    IR_RequestLearnStop();
    EnvHistory_Hide();
    active = 0;
    lv_screen_load(main_scr);
}

/*********************************************************************
 * @fn      Menu_Up
 *
 * @brief   SW3：列表上移 / 数值增加。
 */
void Menu_Up(void)
{
    if(!active)
    {
        return;
    }

    if(level == 0)
    {
        sel = (sel == 0) ? (MENU_ITEMS - 1) : (uint8_t)(sel - 1);
        ensure_visible(sel, &top, MENU_ITEMS);
    }
    else if(level == 6)
    {
        brand_sel = (brand_sel == 0) ? (uint16_t)(ir_ac_brand_count - 1U)
                                     : (uint16_t)(brand_sel - 1U);
        ensure_visible(brand_sel, &brand_top, ir_ac_brand_count);
        ir_lib_sent = 0;
    }
    else if(level == 7)
    {
        const ir_ac_brand_t *b = &ir_ac_brands[brand_sel];

        code_sel = (code_sel == 0) ? (uint16_t)(b->count - 1U)
                                   : (uint16_t)(code_sel - 1U);
        ensure_visible(code_sel, &code_top, b->count);
        ir_lib_sent = 0;
    }
    else if(level == 8)
    {
        ac_edit = (ac_edit == 0) ? 4 : (uint8_t)(ac_edit - 1U);
    }
    else if(level == 9)
    {
        switch(ac_edit)
        {
            case 1:
                ac_mode = (ac_mode >= 4U) ? 0 : (uint8_t)(ac_mode + 1U);
                break;
            case 2:
                ac_temp = (ac_temp >= 31U) ? 16 : (uint8_t)(ac_temp + 1U);
                break;
            case 3:
                ac_fan = (ac_fan >= 3U) ? 0 : (uint8_t)(ac_fan + 1U);
                break;
            case 4:
                ac_swing = 1;
                break;
            default:
                break;
        }
    }
    else if(level == 10)
    {
        info_page = (info_page == 0U) ? 3U : (uint8_t)(info_page - 1U);
        info_last_ms = lv_tick_get();
    }
    else if(level == 11)
    {
        game_level = (game_level >= MOLE_LEVEL_MAX) ? 1U : (uint8_t)(game_level + 1U);
    }
    else if(level == 2)
    {
        if(g_rgb_level < 16U)
        {
            g_rgb_level++;
        }
    }
    else if(level == 3)
    {
        if(g_screen_level < 100U)
        {
            g_screen_level = (uint8_t)(g_screen_level + 10U);
            if(g_screen_level > 100U)
            {
                g_screen_level = 100U;
            }
            LCD_BacklightSet(g_screen_level);
        }
    }
    else if(level == 4)
    {
        edit_dt.second = 0;
        if(edit_field == 0)
        {
            edit_dt.hour = (uint8_t)((edit_dt.hour + 1U) % 24U);
        }
        else
        {
            edit_dt.minute = (uint8_t)((edit_dt.minute + 1U) % 60U);
        }
        RTC_ClockSet(&edit_dt);
    }
    else if(level == 5)
    {
        if(edit_field == 0)
        {
            edit_dt.year = (edit_dt.year >= 2099U) ? 2000U : (uint16_t)(edit_dt.year + 1U);
        }
        else if(edit_field == 1)
        {
            edit_dt.month = (edit_dt.month >= 12U) ? 1U : (uint8_t)(edit_dt.month + 1U);
        }
        else if(edit_field == 2)
        {
            uint8_t dm = days_in_month(edit_dt.year, edit_dt.month);
            edit_dt.day = (edit_dt.day >= dm) ? 1U : (uint8_t)(edit_dt.day + 1U);
        }
        else
        {
            rtc_datetime_t now;
            uint8_t wd, target;

            RTC_ClockGet(&now);
            wd = (uint8_t)((now.weekday + g_weekday_offset) % 7U);
            target = (uint8_t)((wd + 1U) % 7U);
            g_weekday_offset = (uint8_t)((target + 7U - now.weekday) % 7U);
        }

        if(edit_field != 3)
        {
            if(edit_dt.day > days_in_month(edit_dt.year, edit_dt.month))
            {
                edit_dt.day = days_in_month(edit_dt.year, edit_dt.month);
            }
            RTC_ClockSet(&edit_dt);
        }
    }

    menu_update();
}

/*********************************************************************
 * @fn      Menu_Down
 *
 * @brief   SW7：列表下移 / 数值减少。
 */
void Menu_Down(void)
{
    if(!active)
    {
        return;
    }

    if(level == 0)
    {
        sel = (uint8_t)((sel + 1U) % MENU_ITEMS);
        ensure_visible(sel, &top, MENU_ITEMS);
    }
    else if(level == 6)
    {
        brand_sel = (uint16_t)((brand_sel + 1U) % ir_ac_brand_count);
        ensure_visible(brand_sel, &brand_top, ir_ac_brand_count);
        ir_lib_sent = 0;
    }
    else if(level == 7)
    {
        const ir_ac_brand_t *b = &ir_ac_brands[brand_sel];

        code_sel = (uint16_t)((code_sel + 1U) % b->count);
        ensure_visible(code_sel, &code_top, b->count);
        ir_lib_sent = 0;
    }
    else if(level == 8)
    {
        ac_edit = (uint8_t)((ac_edit + 1U) % 5U);
    }
    else if(level == 9)
    {
        switch(ac_edit)
        {
            case 1:
                ac_mode = (ac_mode == 0U) ? 4 : (uint8_t)(ac_mode - 1U);
                break;
            case 2:
                ac_temp = (ac_temp <= 16U) ? 31 : (uint8_t)(ac_temp - 1U);
                break;
            case 3:
                ac_fan = (ac_fan == 0U) ? 3 : (uint8_t)(ac_fan - 1U);
                break;
            case 4:
                ac_swing = 0;
                break;
            default:
                break;
        }
    }
    else if(level == 10)
    {
        info_page = (uint8_t)((info_page + 1U) % 4U);
        info_last_ms = lv_tick_get();
    }
    else if(level == 11)
    {
        game_level = (game_level <= MOLE_LEVEL_MIN) ? MOLE_LEVEL_MAX
                                                     : (uint8_t)(game_level - 1U);
    }
    else if(level == 2)
    {
        if(g_rgb_level > 0U)
        {
            g_rgb_level--;
        }
    }
    else if(level == 3)
    {
        if(g_screen_level >= 10U)
        {
            g_screen_level = (uint8_t)(g_screen_level - 10U);
        }
        else
        {
            g_screen_level = 0;
        }
        LCD_BacklightSet(g_screen_level);
    }
    else if(level == 4)
    {
        edit_dt.second = 0;
        if(edit_field == 0)
        {
            edit_dt.hour = (edit_dt.hour == 0U) ? 23U : (uint8_t)(edit_dt.hour - 1U);
        }
        else
        {
            edit_dt.minute = (edit_dt.minute == 0U) ? 59U : (uint8_t)(edit_dt.minute - 1U);
        }
        RTC_ClockSet(&edit_dt);
    }
    else if(level == 5)
    {
        if(edit_field == 0)
        {
            edit_dt.year = (edit_dt.year <= 2000U) ? 2099U : (uint16_t)(edit_dt.year - 1U);
        }
        else if(edit_field == 1)
        {
            edit_dt.month = (edit_dt.month <= 1U) ? 12U : (uint8_t)(edit_dt.month - 1U);
        }
        else if(edit_field == 2)
        {
            uint8_t dm = days_in_month(edit_dt.year, edit_dt.month);
            edit_dt.day = (edit_dt.day <= 1U) ? dm : (uint8_t)(edit_dt.day - 1U);
        }
        else
        {
            rtc_datetime_t now;
            uint8_t wd, target;

            RTC_ClockGet(&now);
            wd = (uint8_t)((now.weekday + g_weekday_offset) % 7U);
            target = (uint8_t)((wd + 6U) % 7U);
            g_weekday_offset = (uint8_t)((target + 7U - now.weekday) % 7U);
        }

        if(edit_field != 3)
        {
            if(edit_dt.day > days_in_month(edit_dt.year, edit_dt.month))
            {
                edit_dt.day = days_in_month(edit_dt.year, edit_dt.month);
            }
            RTC_ClockSet(&edit_dt);
        }
    }

    menu_update();
}

/*********************************************************************
 * @fn      Menu_Confirm
 *
 * @brief   SW6：进入子项 / 切换时间日期编辑字段 / 完成调整。
 */
void Menu_Confirm(void)
{
    if(!active)
    {
        return;
    }

    if(level == 12)
    {
        EnvHistory_ForceSample();
        EnvHistory_Tick();
        Beep_Request(2700, 40);
        return;
    }

    if(level == 11)
    {
        Menu_Exit();
        Mole_EnterReady(game_level);
        return;
    }

    if(level == 0)
    {
        if(sel == 0)
        {
            IR_RequestLearnStart();
            ir_status = 1;
            level = 1;
        }
        else if(sel == 1)
        {
            ensure_visible(brand_sel, &brand_top, ir_ac_brand_count);
            ir_lib_sent = 0;
            level = 6;
        }
        else if(sel == 2)
        {
            level = 2;
        }
        else if(sel == 3)
        {
            level = 3;
        }
        else if(sel == 4)
        {
            RTC_ClockGet(&edit_dt);
            edit_dt.second = 0;
            edit_field = 0;
            level = 4;
        }
        else if(sel == 5)
        {
            RTC_ClockGet(&edit_dt);
            edit_field = 0;
            level = 5;
        }
        else if(sel == 6)
        {
            info_page = 0;
            info_last_ms = lv_tick_get();
            level = 10;
        }
        else if(sel == 7)
        {
            game_level = Mole_GetLastLevel();
            level = 11;
            printf("GAME MENU L%u\r\n", (unsigned)game_level);
        }
        else if(sel == 8)
        {
            level = 12;
            EnvHistory_Show();
            return;
        }
        else if(sel == 9)
        {
            uint8_t on = BUZZ_IsEnabled() ? 0U : 1U;

            BUZZ_SetEnabled(on);
            PWR_BackupAccessCmd(ENABLE);
            BKP_WriteBackupRegister(BKP_DR11, (uint16_t)(0x5B00U | on));

            if(on)
            {
                Beep_Request(2700, 40);
            }
            printf("SOUND %s\r\n", on ? "ON" : "OFF");
        }
    }
    else if(level == 6)
    {
        code_sel = 0;
        code_top = 0;
        ir_lib_sent = 0;
        level = 7;
    }
    else if(level == 7)
    {
        const ir_ac_brand_t *b = &ir_ac_brands[brand_sel];

        ir_lib_brand = brand_sel;
        ir_lib_code = b->codes[code_sel];
        ir_lib_chosen = 1;
        ir_lib_sent = 1;
        printf("IR LIB %s %u\r\n", b->name, (unsigned)ir_lib_code);
        ac_power = 1;
        ac_edit = 0;
        ac_last_temp = ac_temp;
        ac_send_cmd(0x81);      /* 5B 开机码（队列） */
        ac_send_state(0x01);    /* 16B 状态帧同步开机（队列） */
        level = 8;              /* 进入遥控页 */
    }
    else if(level == 8)
    {
        if(ac_edit == 0)
        {
            ac_power ^= 1;
            ac_send_cmd(ac_power ? 0x81 : 0x80);
            ac_send_state(0x01);
        }
        else
        {
            level = 9;          /* 进入值调整 */
        }
    }
    else if(level == 9)
    {
        /* 诊断期双发：5 字节单键 + 16 字节整机状态帧，哪个被模块接受都能动 */
        switch(ac_edit)
        {
            case 1:
                ac_send_cmd((uint8_t)(0xA1U + ac_mode));
                ac_send_state(0x02);
                break;
            case 2:
                ac_send_cmd((uint8_t)(0x40U + (ac_temp - 16U)));
                ac_send_state((ac_temp >= ac_last_temp) ? 0x06 : 0x07);
                ac_last_temp = ac_temp;
                break;
            case 3:
                ac_send_cmd((uint8_t)(0x51U + ac_fan));
                ac_send_state(0x03);
                break;
            case 4:
                ac_send_cmd(ac_swing ? 0x71 : 0x70);
                ac_send_state(0x05);
                break;
            default:
                break;
        }
        level = 8;
    }
    else if(level == 10)
    {
        info_last_ms = lv_tick_get();   /* 手动刷新当前页 */
    }
    else if(level == 1)
    {
        IR_RequestLearnStart();
        ir_status = 1;
    }
    else if(level == 4)
    {
        if(edit_field == 0)
        {
            edit_field = 1;
        }
        else
        {
            level = 0;      /* 最后一次确定：保存并返回列表 */
        }
    }
    else if(level == 5)
    {
        if(edit_field < 3)
        {
            edit_field++;
        }
        else
        {
            level = 0;      /* 最后一次确定：保存并返回列表 */
        }
    }
    else
    {
        level = 0;
    }

    menu_update();
}

/*********************************************************************
 * @fn      Menu_Back
 *
 * @brief   短按 SW2：从子项返回列表。
 */
void Menu_Back(void)
{
    if(!active)
    {
        return;
    }

    if(level == 12)
    {
        EnvHistory_Hide();
        lv_screen_load(menu_scr);
        level = 0;
        menu_update();
        return;
    }

    if(level == 10)
    {
        level = 0;
        menu_update();
        return;
    }

    if(level == 9)
    {
        level = 8;
        menu_update();
        return;
    }

    if(level == 8)
    {
        level = 7;
        menu_update();
        return;
    }

    if(level == 7)
    {
        ir_lib_sent = 0;
        level = 6;
        menu_update();
        return;
    }

    if(level == 6)
    {
        level = 0;
        menu_update();
        return;
    }

    if(level == 1)
    {
        IR_RequestLearnStop();
    }

    level = 0;
    menu_update();
}

/*********************************************************************
 * @fn      Menu_Tick
 *
 * @brief   UI 页面的定时刷新（系统信息页）；红外/匹配已移到 ir_task。
 */
void Menu_Tick(void)
{
    if(!active)
    {
        return;
    }

    if(level == 12)
    {
        EnvHistory_Tick();
        return;
    }

    if(level == 10)
    {
        if((uint32_t)(lv_tick_get() - info_last_ms) >= 1000U)
        {
            info_last_ms = lv_tick_get();
            if(info_page == 0U || info_page == 3U)
            {
                menu_update();
            }
        }
    }
}

/*********************************************************************
 * @fn      Menu_OnIRLearnEvent
 *
 * @brief   ir_task 学习结果事件：0=学习中 1=完成 2=超时。
 */
void Menu_OnIRLearnEvent(uint8_t status)
{
    if(status == 1)
    {
        uint8_t  code[HXD_LEARN_DATA_LEN];
        uint16_t n = IR_GetLearnedCode(code, sizeof(code));

        ir_status = 2;
        if(n == HXD_LEARN_DATA_LEN)
        {
            UI_DashSetIRCode(code, n);
        }
        printf("IR LEARN DONE len=%u\r\n", (unsigned)n);
    }
    else if(status == 2)
    {
        ir_status = 3;
    }
    else
    {
        ir_status = 1;
    }

    menu_update();
}

/*********************************************************************
 * @fn      Menu_SendLearnedIR
 *
 * @brief   主界面电视键长按：请求 ir_task 发送已保存的学习码。
 *
 * @return  1 = 已投递，0 = 没有学习码
 */
uint8_t Menu_SendLearnedIR(void)
{
    if(!IR_HasLearnedCode())
    {
        return 0;
    }

    IR_RequestSendLearned();
    return 1;
}

/*********************************************************************
 * @fn      Menu_Save
 *
 * @brief   保存 RGB / 屏幕亮度到 BKP。
 */
void Menu_Save(void)
{
    PWR_BackupAccessCmd(ENABLE);
    BKP_WriteBackupRegister(BKP_DR4, (uint16_t)(0x5A00U | g_rgb_level));
    BKP_WriteBackupRegister(BKP_DR5, (uint16_t)(0x5A00U | g_screen_level));
    BKP_WriteBackupRegister(BKP_DR6, (uint16_t)(0x5A00U | (g_weekday_offset & 0x07U)));
    BKP_WriteBackupRegister(BKP_DR11, (uint16_t)(0x5B00U | (BUZZ_IsEnabled() ? 1U : 0U)));
    BKP_WriteBackupRegister(BKP_DR1, ir_lib_chosen ? (uint16_t)(ir_lib_brand + 1U) : 0U);
    BKP_WriteBackupRegister(BKP_DR2, ir_lib_chosen ? ir_lib_code : 0U);
}

/*********************************************************************
 * @fn      Menu_Active
 *
 * @brief   是否在菜单里。
 */
uint8_t Menu_Active(void)
{
    return active;
}
