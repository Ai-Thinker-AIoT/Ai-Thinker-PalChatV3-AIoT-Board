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

#define MOLE_LEVEL_MIN      1U
#define MOLE_LEVEL_MAX      5U

void Mole_Init(void);
void Mole_EnterReady(uint8_t level);
void Mole_Stop(void);
uint8_t Mole_Active(void);
void Mole_Tick(void);
void Mole_KeyPress(uint8_t key);
uint32_t Mole_GetBest(void);
uint8_t Mole_GetLastLevel(void);

#endif /* __GAME_MOLE_H */
