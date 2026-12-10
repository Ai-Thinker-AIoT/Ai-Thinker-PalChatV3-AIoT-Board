/**
 * @file env_history.h
 * @brief 温湿度历史记录与曲线页接口。
 * @author xemowo (xemowo@qq.com)
 * @version 0.1.1
 * @date 2026-12-10
 *
 * @copyright Copyright (c) 2026
 */

#ifndef __ENV_HISTORY_H
#define __ENV_HISTORY_H

#include <stdint.h>

void EnvHistory_Init(void);
void EnvHistory_Push(int16_t temp_x10, uint16_t rh_x10);
void EnvHistory_ForceSample(void);
void EnvHistory_Show(void);
void EnvHistory_Hide(void);
void EnvHistory_Tick(void);

#endif /* __ENV_HISTORY_H */
