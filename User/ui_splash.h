/**
 * @file ui_splash.h
 * @brief 上电 Logo 接口。
 * @author xemowo (xemowo@qq.com)
 * @version 0.1.1
 * @date 2026-12-10
 *
 * @copyright Copyright (c) 2026
 */

/********************************** (C) COPYRIGHT *******************************
* File Name          : ui_splash.h
* Description        : Boot splash screen (logo + 2 s loading bar).
*******************************************************************************/
#ifndef __UI_SPLASH_H
#define __UI_SPLASH_H

#include <stdint.h>

void UI_SplashStart(void);
uint8_t UI_SplashActive(void);

#endif /* __UI_SPLASH_H */
