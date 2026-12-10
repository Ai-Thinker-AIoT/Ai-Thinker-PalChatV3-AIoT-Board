/**
 * @file settings_menu.h
 * @brief 设置菜单接口。
 * @author xemowo (xemowo@qq.com)
 * @version 0.1.1
 * @date 2026-12-10
 *
 * @copyright Copyright (c) 2026
 */

/********************************** (C) COPYRIGHT *******************************
* File Name          : settings_menu.h
* Description        : Long-press SW2 settings menu (IR learning / RGB / LCD).
*******************************************************************************/
#ifndef __SETTINGS_MENU_H
#define __SETTINGS_MENU_H

#include <stdint.h>

extern uint8_t g_rgb_level;       /* 0..16, default 8 */
extern uint8_t g_screen_level;    /* 0..100, default 100 */
extern uint8_t g_weekday_offset;  /* 0..6, display offset */

void Menu_Init(void);
void Menu_Enter(void);
void Menu_OpenGameSettings(void);
void Menu_Exit(void);
void Menu_Up(void);
void Menu_Down(void);
void Menu_Confirm(void);
void Menu_Back(void);
void Menu_Tick(void);
void Menu_OnIRLearnEvent(uint8_t status);
void Menu_Save(void);
uint8_t Menu_Active(void);
uint8_t Menu_SendLearnedIR(void);   /* 主界面电视键长按：发送已保存的红外码 */

#endif /* __SETTINGS_MENU_H */
