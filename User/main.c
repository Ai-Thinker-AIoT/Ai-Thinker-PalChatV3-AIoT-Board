/**
 * @file main.c
 * @brief V3 扩展板主程序：初始化、FreeRTOS 任务与 UI 主循环。
 * @author xemowo (xemowo@qq.com)
 * @version 0.1.1
 * @date 2026-12-10
 *
 * @copyright Copyright (c) 2026
 */

/********************************** (C) COPYRIGHT *******************************
* File Name          : main.c
* Author             : WCH
* Version            : V1.0.0
* Date               : 2025/06/06
* Description        : V3 extension board UI on ST7789 240x284 LCD for CH32V407RET.
*********************************************************************************
* Copyright (c) 2021 Nanjing Qinheng Microelectronics Co., Ltd.
* Attention: This software (modified or not) and binary are used for
* microcontroller manufactured by Nanjing Qinheng Microelectronics.
*******************************************************************************/

/*
 *@Note
 * 屏幕：SCL=PB13 SDA=PB15 CS=PB12 DC=PD14 RST=PD15 BL=PB0（SPI2 25MHz）
 * 8 键：SW2=PC10 SW3=PC11 SW4=PC12 SW5=PD2 SW9=PB8 SW8=PB5 SW7=PB4 SW6=PB3
 * WS2812：PA15 ARGB+DMA 连续刷新（GRB 顺序，需拨到 CH 侧）
 * SHT30：PB6=SCL PB7=SDA，地址 0x44
 * 蜂鸣器：PB9（经 U5 模拟开关 -> Q2）
 * CH/M64 状态：PA8 输入（SW1 拨动开关，低=CH32，高=M64）
 * RTC：32.768kHz LSE + VBAT 电池
 * USART1_Tx(PA9) 115200。
 */

#include "debug.h"
#include "lcd_st7789.h"
#include "ws2812.h"
#include "key.h"
#include "sht30.h"
#include "lvgl.h"
#include "lv_port.h"
#include "lv_port_disp.h"
#include "ui_dash.h"
#include "ui_splash.h"
#include "rtc_clock.h"
#include "buzzer.h"
#include "fw_ver.h"
#include "hxd039b2.h"
#include "settings_menu.h"
#include "sys_info.h"
#include "app_tasks.h"
#include "ir_service.h"
#include "led_service.h"
#include "game_mole.h"
#include "psram_pool.h"
#include "env_history.h"
#include "m64_service.h"
#include "app_control.h"

#include "FreeRTOS.h"
#include "task.h"

#define KEY_DEBOUNCE_CNT    3
#define KEY_LONG_MS         800

#define APP_TASK_STACK      3072U   /* words, 12KB */
#define APP_TASK_PRIO       (tskIDLE_PRIORITY + 5)

static uint8_t dev_on[8];   /* 8 个设备的开关状态（按屏幕设备索引） */

/*********************************************************************
 * @fn      ch_mode_init
 *
 * @brief   PA8 配置为输入，用于读取 SW1 的 CH32/M64 选择状态。
 */
static void ch_mode_init(void)
{
    GPIO_InitTypeDef gpio = {0};

    RCC_PB2PeriphClockCmd(RCC_PB2Periph_GPIOA, ENABLE);

    gpio.GPIO_Pin   = GPIO_Pin_8;
    gpio.GPIO_Mode  = GPIO_Mode_IN_FLOATING;
    gpio.GPIO_Speed = GPIO_Speed_High;
    GPIO_Init(GPIOA, &gpio);
}

/*********************************************************************
 * @fn      App_SetDevice
 *
 * @brief   统一设置设备开关：状态、LED、屏幕图标、反馈动画、蜂鸣。
 *
 * @param   dev - 屏幕设备索引 0..7（0=灯）
 *          on  - 1=开，0=关
 */
void App_SetDevice(uint8_t dev, uint8_t on)
{
    uint8_t changed;

    if(dev > 7U)
    {
        return;
    }

    changed = (dev_on[dev] != (on ? 1U : 0U)) ? 1U : 0U;
    dev_on[dev] = on ? 1U : 0U;
    LED_SetDevice(dev, dev_on[dev]);
    UI_DashSetDevice(dev, dev_on[dev]);

    if(changed)
    {
        UI_DashShowFeedback(dev, dev_on[dev]);

        if(GPIO_ReadInputDataBit(GPIOA, GPIO_Pin_8) == Bit_RESET)
        {
            /* CH32 模式：蜂鸣器在本侧 */
            Beep_Request(2700, 40);
        }
        else
        {
            /* M64 模式：按键也要把新状态同步给 M64 的灯链 */
            M64_SyncLedState();
        }
    }
}

/*********************************************************************
 * @fn      App_ReportDevice
 *
 * @brief   M64 本地控制灯后同步状态：更新屏幕和 LED 影子状态，不再蜂鸣。
 *
 * @param   dev - 屏幕设备索引 0..7（0=灯）
 *          on  - 1=开，0=关
 */
void App_ReportDevice(uint8_t dev, uint8_t on)
{
    if(dev > 7U)
    {
        return;
    }

    if(dev_on[dev] == (on ? 1U : 0U))
    {
        return;     /* M64 的 mcp_set 可能已先更新，避免重复动画 */
    }

    dev_on[dev] = on ? 1U : 0U;
    LED_SetDevice(dev, dev_on[dev]);    /* 保持 CH32 影子状态，切回 CH32 时立即正确 */
    UI_DashSetDevice(dev, dev_on[dev]);
    UI_DashShowFeedback(dev, dev_on[dev]);
}

/*********************************************************************
 * @fn      App_GetDevice
 *
 * @brief   读取设备当前开关状态。
 *
 * @param   dev - 屏幕设备索引 0..7
 *
 * @return  1=开，0=关；越界返回 0
 */
uint8_t App_GetDevice(uint8_t dev)
{
    if(dev > 7U)
    {
        return 0;
    }

    return dev_on[dev];
}

/*********************************************************************
 * @fn      App_GetDeviceMask
 *
 * @brief   8 个设备开关状态打包，bit0..bit7 对应灯/风扇/.../马桶。
 *
 * @return  位掩码
 */
uint8_t App_GetDeviceMask(void)
{
    uint8_t i;
    uint8_t mask = 0;

    for(i = 0; i < 8U; i++)
    {
        if(dev_on[i])
        {
            mask |= (uint8_t)(1U << i);
        }
    }

    return mask;
}

/*********************************************************************
 * @fn      app_task
 *
 * @brief   主应用任务：外设初始化 + UI 主循环。
 */
/*********************************************************************
 * @fn      app_task
 *
 * @brief   UI 主循环（初始化在 main() 中完成后才启动调度器）。
 */
static void app_task(void *arg)
{
    uint8_t stable = 0;
    uint8_t i;
    uint32_t sw2_press_ms = 0;
    uint8_t  sw2_long_fired = 0;
    uint32_t tv_press_ms = 0;
    uint8_t  tv_long_fired = 0;
    uint8_t  last_rgb_level;
    uint8_t  splash_beeped = 0;
    uint32_t last_hb_ms;
    ui_evt_t evt;

    (void)arg;

    last_hb_ms     = lv_tick_get();
    last_rgb_level = g_rgb_level;

    printf("APP TASK RUNNING\r\n");

    while(1)
    {
        lv_timer_handler();
        UI_DashTick();
        M64_Poll();         /* M64 指令解析/回复（在 UI 任务里执行动画） */

        /* ---------- 其他任务投递过来的 UI 事件 ---------- */
        while(UI_Receive(&evt))
        {
            switch(evt.type)
            {
                case UI_EVT_SENSOR:
                    UI_DashSetSensor((int16_t)evt.a, (uint16_t)evt.b);
                    EnvHistory_Push((int16_t)evt.a, (uint16_t)evt.b);
                    M64_ReportSensor((int16_t)evt.a, (uint16_t)evt.b);
                    break;

                case UI_EVT_TIME:
                {
                    uint8_t wd = (uint8_t)(((evt.c & 0xFF) + (int32_t)g_weekday_offset) % 7);
                    uint8_t sec = (uint8_t)((evt.c >> 24) & 0x3F);

                    UI_DashSetTime((uint8_t)evt.a, (uint8_t)evt.b, sec, wd,
                                   (uint8_t)((evt.c >> 8) & 0xFF),
                                   (uint8_t)((evt.c >> 16) & 0xFF));
                    break;
                }

                case UI_EVT_MODE:
                    UI_DashSetMode((uint8_t)evt.a);
                    M64_NotifyMode((uint8_t)evt.a);
                    break;

                case UI_EVT_KEY:
                {
                    uint8_t changed = (uint8_t)evt.a;

                    stable = (uint8_t)evt.b;

                    if(UI_SplashActive())
                    {
                        if(stable & 0x01)
                        {
                            sw2_press_ms = lv_tick_get();
                            sw2_long_fired = 0;
                        }
                        if(stable & (1 << 7))
                        {
                            tv_press_ms = lv_tick_get();
                            tv_long_fired = 0;
                        }
                        break;
                    }

            /* SW2 按下沿：开始长按计时 */
            if((changed & 0x01) && (stable & 0x01))
            {
                sw2_press_ms = lv_tick_get();
                sw2_long_fired = 0;
            }

            /* SW2 短按释放：菜单里返回列表 */
            if((changed & 0x01) && !(stable & 0x01))
            {
                if(Menu_Active() && !sw2_long_fired)
                {
                    Menu_Back();
                }
            }

            if(Mole_Active())
            {
                /* 打地鼠：8 个按键都是锤子，按下沿判定 */
                for(i = 0; i < KEY_NUM; i++)
                {
                    if(((changed & (uint8_t)(1 << i)) != 0) &&
                       ((stable & (uint8_t)(1 << i)) != 0))
                    {
                        Mole_KeyPress(i);
                    }
                }
            }
            else if(Menu_Active())
            {
                /* 菜单：SW3 上，SW7 下，SW6 确定 */
                if((changed & (1 << 1)) && (stable & (1 << 1)))
                {
                    Menu_Up();
                }
                if((changed & (1 << 6)) && (stable & (1 << 6)))
                {
                    Menu_Down();
                }
                if((changed & (1 << 7)) && (stable & (1 << 7)))
                {
                    Menu_Confirm();
                }
            }
            else
            {
                /* SW6（电视键，key 7）：按下沿立即切换；继续长按 800ms 额外发红外 */
                if((changed & (1 << 7)) && (stable & (1 << 7)))
                {
                    uint8_t dev = KEY_DeviceOfKey(7);
                    uint8_t on;

                    tv_press_ms = lv_tick_get();
                    tv_long_fired = 0;

                    on = dev_on[dev] ? 0U : 1U;
                    App_SetDevice(dev, on);
                    printf("%s %s\r\n", KEY_Name(7), on ? "ON" : "OFF");
                }

                /* 主界面其他键：按下沿切换对应设备/灯 */
                for(i = 0; i < KEY_NUM; i++)
                {
                    if(i == 7)
                    {
                        continue;   /* 电视键单独处理 */
                    }

                    if(((changed & (uint8_t)(1 << i)) == 0) ||
                       ((stable & (uint8_t)(1 << i)) == 0))
                    {
                        continue;
                    }

                    {
                        uint8_t dev = KEY_DeviceOfKey(i);
                        uint8_t on = dev_on[dev] ? 0U : 1U;

                        App_SetDevice(dev, on);
                        printf("%s %s\r\n", KEY_Name(i), on ? "ON" : "OFF");
                    }
                }
            }
                    break;
                }

                case UI_EVT_IR_LEARN:
                    Menu_OnIRLearnEvent((uint8_t)evt.a);
                    break;

                default:
                    break;
            }
        }

        if(UI_SplashActive())
        {
            if(!splash_beeped)
            {
                splash_beeped = 1;
                Beep_Melody();          /* 蜂鸣器任务播放上电提示音 */
            }
            vTaskDelay(pdMS_TO_TICKS(5));
            continue;
        }

        /* RGB 亮度被菜单调整后，刷新当前点亮的灯 */
        if(g_rgb_level != last_rgb_level)
        {
            last_rgb_level = g_rgb_level;
            LED_SetLevel(g_rgb_level);

            /* M64 模式下调亮度时同步给 M64 的灯链 */
            M64_SyncLedState();
        }



        /* SW2 长按 800ms：退出游戏 / 进入菜单 / 保存退出 */
        if((stable & 0x01) && !sw2_long_fired &&
           ((uint32_t)(lv_tick_get() - sw2_press_ms) >= KEY_LONG_MS))
        {
            sw2_long_fired = 1;

            if(Mole_Active())
            {
                Mole_Stop();
                for(i = 0; i < 8; i++)
                {
                    LED_SetDevice(i, dev_on[i]);
                }
                LED_SetLevel(g_rgb_level);
                Menu_OpenGameSettings();    /* 长按灯返回打地鼠设置 */
                printf("GAME EXIT\r\n");
            }
            else if(Menu_Active())
            {
                Menu_Save();
                Menu_Exit();
                printf("MENU EXIT\r\n");
            }
            else
            {
                UI_DashHideFeedback();
                Menu_Enter();
                printf("MENU ENTER\r\n");
            }
        }

        /* 主界面长按 SW6（电视键）800ms：发送已保存的红外码 */
        if(!Mole_Active() && !Menu_Active() && (stable & (1 << 7)) && !tv_long_fired &&
           ((uint32_t)(lv_tick_get() - tv_press_ms) >= KEY_LONG_MS))
        {
            tv_long_fired = 1;

            if(Menu_SendLearnedIR())
            {
                Beep_Request(2700, 40);
                Beep_Request(2700, 40);
                printf("TV IR REQ\r\n");
            }
            else
            {
                Beep_Request(2700, 150);
                printf("TV IR NOT READY\r\n");
            }
        }

        /* 设置菜单/系统信息页/打地鼠的定时刷新（红外在 ir_task 里） */
        Menu_Tick();
        Mole_Tick();

        if((uint32_t)(lv_tick_get() - last_hb_ms) >= 5000U)
        {
            last_hb_ms = lv_tick_get();
            printf("HB %u heap %u\r\n", (unsigned)last_hb_ms, (unsigned)xPortGetFreeHeapSize());
        }

        vTaskDelay(pdMS_TO_TICKS(5));
    }
}

/*********************************************************************
 * @fn      vApplicationStackOverflowHook
 *
 * @brief   FreeRTOS 栈溢出钩子。
 */
void vApplicationStackOverflowHook(TaskHandle_t xTask, char *pcTaskName)
{
    (void)xTask;
    taskDISABLE_INTERRUPTS();
    printf("STACK OVERFLOW: %s\r\n", pcTaskName);
    while(1)
    {
    }
}

/*********************************************************************
 * @fn      main
 *
 * @brief   全部外设/UI 初始化完成后创建任务并启动调度器。
 */
int main(void)
{
    uint8_t i;
    int16_t temp;
    uint16_t rh;
    rtc_datetime_t dt;

    SystemCoreClockUpdate();

    /* 早期视觉指示：PB0 拉高点亮背光，证明 main 已经开始运行 */
    {
        GPIO_InitTypeDef gpio = {0};

        RCC_PB2PeriphClockCmd(RCC_PB2Periph_GPIOB, ENABLE);
        gpio.GPIO_Pin   = GPIO_Pin_0;
        gpio.GPIO_Mode  = GPIO_Mode_Out_PP;
        gpio.GPIO_Speed = GPIO_Speed_High;
        GPIO_Init(GPIOB, &gpio);
        GPIO_SetBits(GPIOB, GPIO_Pin_0);
    }

    Delay_Init();
    USART_Printf_Init(115200);

    printf("\r\n\r\n=== V3 BOOT ===\r\n");

#if PSRAM_LVGL_POOL_ENABLE
    /* PSRAM 池需要 467 芯片；当前板上 U8 是 407，先跳过。 */
    if(!PSRAM_InitAndTest())
    {
        printf("PSRAM REQUIRED FOR LVGL, HALT\r\n");
        while(1)
        {
        }
    }
#endif

    SysInfo_Init();     /* 先捕获复位原因，再初始化 ADC */

    printf("RESET:%s VDD:%umV DIE:%dC\r\n",
           SysInfo_ResetCause(), (unsigned)SysInfo_VddMv(), (int)SysInfo_DieTempC());
    printf("SystemClk:%d\r\n", SystemCoreClock);
    printf("ChipID:%08x\r\n", DBGMCU_GetCHIPID());
    printf("V3 dashboard, FW %s\r\n", FW_VER);
    printf("FreeRTOS %s, heap %u bytes\r\n", tskKERNEL_VERSION_NUMBER, (unsigned)configTOTAL_HEAP_SIZE);
    printf("LCD 240x284 SPI2 %dMHz, SHT30 PB6/PB7, HXD PA2/PA3\r\n", LCD_SPI_CLOCK_MHZ);

    ch_mode_init();
    BUZZ_Init();
    printf("BUZZ OK\r\n");

    LCD_Init();
    LCD_Backlight(1);
    LCD_Fill(LCD_BLACK);
    printf("LCD OK\r\n");

    WS2812_Init();
    LED_ServiceInit();
    printf("WS OK\r\n");
    KEY_Init();
    printf("KEY OK\r\n");
    SHT30_Init();
    printf("SHT OK\r\n");
    printf("HXD UART %s\r\n", HXD_Init() ? "OK" : "ERR");
    M64_Init();
    printf("M64 UART OK\r\n");
    printf("PERIPH OK\r\n");

    RTC_ClockInit();
    RTC_ClockGet(&dt);
    printf("RTC %04u-%02u-%02u %02u:%02u:%02u\r\n",
           dt.year, dt.month, dt.day, dt.hour, dt.minute, dt.second);

    lv_port_tick_init();
    lv_init();
    lv_tick_set_cb(lv_port_tick_get_ms);
    lv_port_disp_init();
    printf("LVGL DISP OK\r\n");

    UI_DashInit();
    EnvHistory_Init();  /* 温湿度历史缓冲 */
    IR_ServiceInit();   /* 先读回红外学习码，Menu_Init 才能显示 */
    Menu_Init();        /* 创建设置菜单，并记录主界面供退出返回 */
    Mole_Init();        /* 读回打地鼠最高分 */
    LED_SetLevel(g_rgb_level);  /* 用 BKP 里的亮度初始化灯 */
    M64_SyncLedState();         /* 上电补发实际亮度到 M64 */
    {
        lv_mem_monitor_t mon;

        lv_mem_monitor(&mon);
        printf("LVGL MEM free=%u frag=%u%%\r\n",
               (unsigned)mon.free_size, (unsigned)mon.frag_pct);
    }
    printf("UI OK, heap free %u bytes\r\n", (unsigned)xPortGetFreeHeapSize());

    for(i = 0; i < 8; i++)
    {
        dev_on[i] = 0;
        UI_DashSetDevice(i, 0);
    }

    UI_DashSetTime(dt.hour, dt.minute, dt.second,
                   (uint8_t)((dt.weekday + g_weekday_offset) % 7U), dt.month, dt.day);

    if(SHT30_Read(&temp, &rh) == 0)
    {
        UI_DashSetSensor(temp, rh);
        EnvHistory_Push(temp, rh);
    }

    UI_SplashStart();   /* 上电 LOGO + 2 秒加载条 */
    AppTasks_Init();    /* 事件队列 + 蜂鸣器/传感器/维护任务 */

    printf("INIT DONE, creating task...\r\n");

    if(xTaskCreate(app_task, "app", APP_TASK_STACK, NULL, APP_TASK_PRIO, NULL) != pdPASS)
    {
        printf("TASK CREATE FAIL\r\n");
        while(1)
        {
        }
    }

    printf("START SCHEDULER...\r\n");
    vTaskStartScheduler();

    printf("SCHEDULER RETURNED\r\n");
    while(1)
    {
    }
}
