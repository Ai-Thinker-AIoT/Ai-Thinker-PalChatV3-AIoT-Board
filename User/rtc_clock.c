/**
 * @file rtc_clock.c
 * @brief RTC LSE 时钟与软件日历。
 * @author xemowo (xemowo@qq.com)
 * @version 0.1.1
 * @date 2026-12-10
 *
 * @copyright Copyright (c) 2026
 */

/********************************** (C) COPYRIGHT *******************************
* File Name          : rtc_clock.c
* Description        : RTC clock on CH32V467 (32.768kHz LSE, battery backed).
*
* RTC 硬件只有 32 位秒计数器；日期/星期用软件换算（2000-01-01 为起点）。
* 首次上电（BKP_DR3 无标记）用编译时间初始化，之后由 VBAT 电池保持。
*******************************************************************************/
#include "rtc_clock.h"
#include "debug.h"

#define RTC_INIT_MAGIC   0xA55BU
#define RTC_EPOCH_DAYS   10957   /* 2000-01-01 距 1970-01-01 的天数 */

/* 月份缩写（__DATE__ 用） */
static const char month_names[] = "JanFebMarAprMayJunJulAugSepOctNovDec";

/*********************************************************************
 * @fn      atoi_simple
 *
 * @brief   简单十进制解析（跳过空格）。
 *
 * @param   s - 字符串
 *
 * @return  数值
 */
static int atoi_simple(const char *s)
{
    int v = 0;

    while(*s == ' ')
    {
        s++;
    }
    while(*s >= '0' && *s <= '9')
    {
        v = v * 10 + (*s - '0');
        s++;
    }
    return v;
}

/*********************************************************************
 * @fn      month_from_abbr
 *
 * @brief   "Dec" -> 12
 *
 * @param   s - 三字母月份
 *
 * @return  1..12
 */
static uint8_t month_from_abbr(const char *s)
{
    uint8_t i;

    for(i = 0; i < 12; i++)
    {
        if(s[0] == month_names[i * 3] &&
           s[1] == month_names[i * 3 + 1] &&
           s[2] == month_names[i * 3 + 2])
        {
            return (uint8_t)(i + 1);
        }
    }
    return 1;
}

/*********************************************************************
 * @fn      days_from_civil
 *
 * @brief   公历日期 -> 距 2000-01-01 的天数（Howard Hinnant 算法）。
 *
 * @param   y, m, d - 日期
 *
 * @return  天数（可为负）
 */
static int32_t days_from_civil(int y, unsigned m, unsigned d)
{
    int era;
    unsigned yoe, doy, doe;

    y -= (m <= 2);
    era = (y >= 0 ? y : y - 399) / 400;
    yoe = (unsigned)(y - era * 400);
    doy = (153U * (m + (m > 2 ? (unsigned)-3 : 9U)) + 2U) / 5U + d - 1U;
    doe = yoe * 365U + yoe / 4U - yoe / 100U + doy;

    return (int32_t)era * 146097 + (int32_t)doe - 719468 - RTC_EPOCH_DAYS;
}

/*********************************************************************
 * @fn      civil_from_days
 *
 * @brief   距 2000-01-01 的天数 -> 公历日期。
 *
 * @param   z - 天数
 * @param   y, m, d - 输出日期
 *
 * @return  none
 */
static void civil_from_days(int32_t z, int *y, unsigned *m, unsigned *d)
{
    int era;
    unsigned doe, yoe, doy, mp;
    int yy;

    z += RTC_EPOCH_DAYS + 719468;

    era = (z >= 0 ? z : z - 146096) / 146097;
    doe = (unsigned)(z - era * 146097);
    yoe = (doe - doe / 1460U + doe / 36524U - doe / 146096U) / 365U;
    yy  = (int)yoe + era * 400;
    doy = doe - (365U * yoe + yoe / 4U - yoe / 100U);
    mp  = (5U * doy + 2U) / 153U;

    *d = doy - (153U * mp + 2U) / 5U + 1U;
    *m = mp + (mp < 10U ? 3U : (unsigned)-9);
    *y = yy + (*m <= 2U);
}

/*********************************************************************
 * @fn      compile_seconds
 *
 * @brief   用编译时间生成 RTC 初始秒数（距 2000-01-01）。
 *
 * @return  秒数
 */
static uint32_t compile_seconds(void)
{
    const char *date = __DATE__;
    const char *time = __TIME__;
    int year  = atoi_simple(date + 7);
    int month = (int)month_from_abbr(date);
    int day   = atoi_simple(date + 4);
    int hour  = atoi_simple(time);
    int min   = atoi_simple(time + 3);
    int sec   = atoi_simple(time + 6);
    int32_t days = days_from_civil(year, (unsigned)month, (unsigned)day);

    return (uint32_t)(days * 86400 + hour * 3600 + min * 60 + sec);
}

/*********************************************************************
 * @fn      RTC_ClockInit
 *
 * @brief   初始化 LSE + RTC；首次运行用编译时间写入计数器。
 *
 * @return  none
 */
/*********************************************************************
 * @fn      rtc_wait_bits
 *
 * @brief   带超时等待 RTC 寄存器标志，避免晶振不起振时卡死启动。
 *
 * @param   mask      - 标志位
 * @param   timeout_ms - 超时
 *
 * @return  1 = 置位, 0 = 超时
 */
static uint8_t rtc_wait_bits(uint16_t mask, uint32_t timeout_ms)
{
    uint32_t t = 0;

    while((RTC->CTLRL & mask) == 0U)
    {
        if(t >= timeout_ms)
        {
            return 0;
        }
        Delay_Ms(1);
        t++;
    }
    return 1;
}

/*********************************************************************
 * @fn      RTC_ClockInit
 *
 * @brief   初始化 LSE + RTC；首次运行用编译时间写入计数器。
 *
 * @return  none
 */
void RTC_ClockInit(void)
{
    uint32_t wait;

    RCC_PB1PeriphClockCmd(RCC_PB1Periph_PWR | RCC_PB1Periph_BKP, ENABLE);
    PWR_BackupAccessCmd(ENABLE);

    RCC_LSEConfig(RCC_LSE_ON);
    wait = 0;
    while(RCC_GetFlagStatus(RCC_FLAG_LSERDY) == RESET && wait < 5000U)
    {
        Delay_Ms(1);
        wait++;
    }

    if(RCC_GetFlagStatus(RCC_FLAG_LSERDY) == RESET)
    {
        printf("LSE NOT READY, RTC disabled\r\n");
        return;
    }

    RCC_RTCCLKConfig(RCC_RTCCLKSource_LSE);
    RCC_RTCCLKCmd(ENABLE);

    RTC->CTLRL &= (uint16_t)~RTC_FLAG_RSF;
    rtc_wait_bits(RTC_FLAG_RSF, 100U);

    if(BKP_ReadBackupRegister(BKP_DR3) != RTC_INIT_MAGIC)
    {
        RTC_SetPrescaler(32767U);       /* 32768Hz / 32768 = 1Hz */
        rtc_wait_bits(RTC_FLAG_RTOFF, 100U);
        RTC_SetCounter(compile_seconds());
        rtc_wait_bits(RTC_FLAG_RTOFF, 100U);
        BKP_WriteBackupRegister(BKP_DR3, RTC_INIT_MAGIC);
    }
}

/*********************************************************************
 * @fn      RTC_ClockSet
 *
 * @brief   把日期/时间写入 RTC 秒计数器。
 *
 * @param   dt - 时间日期
 *
 * @return  none
 */
void RTC_ClockSet(const rtc_datetime_t *dt)
{
    int32_t days = days_from_civil((int)dt->year, dt->month, dt->day);
    uint32_t sec = (uint32_t)(days * 86400 + dt->hour * 3600 + dt->minute * 60 + dt->second);

    RTC_SetCounter(sec);
    rtc_wait_bits(RTC_FLAG_RTOFF, 100U);
}

/*********************************************************************
 * @fn      RTC_ClockGet
 *
 * @brief   读取 RTC 并换算日期/星期。
 *
 * @param   dt - 输出
 *
 * @return  none
 */
void RTC_ClockGet(rtc_datetime_t *dt)
{
    uint32_t c = RTC_GetCounter();
    uint32_t days;
    int y;
    unsigned m, d;

    dt->second = (uint8_t)(c % 60U);
    c /= 60U;
    dt->minute = (uint8_t)(c % 60U);
    c /= 60U;
    dt->hour   = (uint8_t)(c % 24U);
    days = c / 24U;

    civil_from_days((int32_t)days, &y, &m, &d);

    dt->year    = (uint16_t)y;
    dt->month   = (uint8_t)m;
    dt->day     = (uint8_t)d;
    dt->weekday = (uint8_t)((days + 5U) % 7U);   /* 2000-01-01 = 周六, 周一=0 */
}
