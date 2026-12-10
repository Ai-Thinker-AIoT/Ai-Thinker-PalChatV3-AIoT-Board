/**
 * @file FreeRTOSConfig.h
 * @brief FreeRTOS 配置（CH32V407RET）。
 * @author xemowo (xemowo@qq.com)
 * @version 0.1.1
 * @date 2026-12-10
 *
 * @copyright Copyright (c) 2026
 */

/*
 * FreeRTOSConfig.h - AiPi-Daley (CH32V203G6U6)
 *
 * 基于 WCH 官方 EVT/EXAM/FreeRTOS 示例的配置裁剪，适配 32KB Flash / 10KB RAM：
 *   - tick 由 SysTick 产生（QingKe V4B 没有内存映射的 mtime）
 *   - 堆 26KB，软件定时器关闭，任务栈从 FreeRTOS 堆里分配
 */

#ifndef FREERTOS_CONFIG_H
#define FREERTOS_CONFIG_H

#include "debug.h"

/*-----------------------------------------------------------
 * 硬件相关
 *----------------------------------------------------------*/
/* 没有 MTIME/MTIMECMP，使用 SysTick 作为 tick 源 */
#define configMTIME_BASE_ADDRESS            ( 0 )
#define configMTIMECMP_BASE_ADDRESS         ( 0 )

#define configCPU_CLOCK_HZ                  SystemCoreClock
#define configTICK_RATE_HZ                  ( ( TickType_t ) 1000 )

/*-----------------------------------------------------------
 * 调度器
 *----------------------------------------------------------*/
#define configUSE_PREEMPTION                1
#define configUSE_IDLE_HOOK                 0
#define configUSE_TICK_HOOK                 0
#define configMAX_PRIORITIES                ( 15 )
#define configMINIMAL_STACK_SIZE            ( ( unsigned short ) 256 )
#define configTOTAL_HEAP_SIZE               ( ( size_t ) ( 26 * 1024 ) )
#define configMAX_TASK_NAME_LEN             ( 16 )
#define configUSE_TRACE_FACILITY            0
#define configUSE_16_BIT_TICKS              0
#define configIDLE_SHOULD_YIELD             0
#define configUSE_PORT_OPTIMISED_TASK_SELECTION 0

/*-----------------------------------------------------------
 * 同步/内存
 *----------------------------------------------------------*/
#define configUSE_MUTEXES                   1
#define configUSE_RECURSIVE_MUTEXES         1
#define configUSE_COUNTING_SEMAPHORES       1
#define configQUEUE_REGISTRY_SIZE           8
#define configGENERATE_RUN_TIME_STATS       0

/*-----------------------------------------------------------
 * 调试钩子
 * 栈溢出检测 2：任务切换时检查栈边界，溢出进 vApplicationStackOverflowHook
 *----------------------------------------------------------*/
#define configCHECK_FOR_STACK_OVERFLOW      2
#define configUSE_MALLOC_FAILED_HOOK        0
#define configUSE_APPLICATION_TASK_TAG      0

/*-----------------------------------------------------------
 * 协程 / 软件定时器（本项目不用，关掉省 RAM）
 *----------------------------------------------------------*/
#define configUSE_CO_ROUTINES               0
#define configMAX_CO_ROUTINE_PRIORITIES     ( 2 )

#define configUSE_TIMERS                    0
#define configTIMER_TASK_PRIORITY           ( configMAX_PRIORITIES - 1 )
#define configTIMER_QUEUE_LENGTH            4
#define configTIMER_TASK_STACK_DEPTH        ( configMINIMAL_STACK_SIZE )

/*-----------------------------------------------------------
 * API 裁剪
 *----------------------------------------------------------*/
#define INCLUDE_vTaskPrioritySet            1
#define INCLUDE_uxTaskPriorityGet           1
#define INCLUDE_vTaskDelete                 1
#define INCLUDE_vTaskCleanUpResources       1
#define INCLUDE_vTaskSuspend                1
#define INCLUDE_vTaskDelayUntil             1
#define INCLUDE_vTaskDelay                  1
#define INCLUDE_eTaskGetState               1
#define INCLUDE_xTimerPendFunctionCall      0
#define INCLUDE_xTaskAbortDelay             1
#define INCLUDE_xTaskGetHandle              1
#define INCLUDE_xSemaphoreGetMutexHolder    1
#define INCLUDE_uxTaskGetStackHighWaterMark 1

/*-----------------------------------------------------------
 * 断言与打印
 *----------------------------------------------------------*/
#define configASSERT( x ) if( ( x ) == 0 ) { taskDISABLE_INTERRUPTS(); printf("FreeRTOS assert: line %d of file \"%s\"\r\n", __LINE__, __FILE__); while(1); }
#define configPRINT_STRING( pcString )  printf( pcString )

#endif /* FREERTOS_CONFIG_H */
