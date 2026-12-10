/**
 * @file game_mole.h
 * @brief 打地鼠小游戏接口：RGB 灯当地鼠、8 个按键当锤子。
 * @author xemowo (xemowo@qq.com)
 * @version 0.1.1
 * @date 2026-12-10
 *
 * @copyright Copyright (c) 2026
 */

#ifndef __GAME_MOLE_H
#define __GAME_MOLE_H

#include <stdint.h>

void Mole_Init(void);
void Mole_Start(void);
void Mole_Stop(void);
uint8_t Mole_Active(void);
void Mole_Tick(void);
void Mole_KeyPress(uint8_t key);

#endif /* __GAME_MOLE_H */
