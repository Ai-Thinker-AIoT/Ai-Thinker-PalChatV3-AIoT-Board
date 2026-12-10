/**
 * @file rtc_clock.h
 * @brief RTC 时钟接口。
 * @author xemowo (xemowo@qq.com)
 * @version 0.1.1
 * @date 2026-12-10
 *
 * @copyright Copyright (c) 2026
 */

/********************************** (C) COPYRIGHT *******************************
* File Name          : rtc_clock.h
* Description        : RTC clock (LSE 32.768kHz + VBAT battery).
*******************************************************************************/
#ifndef __RTC_CLOCK_H
#define __RTC_CLOCK_H

#include <stdint.h>

typedef struct
{
    uint8_t  hour;
    uint8_t  minute;
    uint8_t  second;
    uint8_t  weekday;   /* 0 = 周一 ... 6 = 周日 */
    uint16_t year;
    uint8_t  month;
    uint8_t  day;
} rtc_datetime_t;

void RTC_ClockInit(void);
void RTC_ClockGet(rtc_datetime_t *dt);
void RTC_ClockSet(const rtc_datetime_t *dt);

#endif /* __RTC_CLOCK_H */
