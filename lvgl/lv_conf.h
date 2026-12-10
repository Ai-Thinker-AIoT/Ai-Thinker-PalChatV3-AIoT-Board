/**
 * @file lv_conf.h
 * Minimal LVGL 9.4 configuration for CH32V467RET (ST7789 SPI, no OS).
 */
#ifndef LV_CONF_H
#define LV_CONF_H

#include <stdint.h>

/* Color depth: RGB565 */
#define LV_COLOR_DEPTH          16

/* Bare metal, built-in memory pool */
#define LV_USE_OS               LV_OS_NONE
#define LV_USE_STDLIB_MALLOC    LV_STDLIB_BUILTIN

/*
 * 1 = LVGL 对象池放在内置 4MB PSRAM（0x80000000），需在 lv_init() 前完成
 *     PSRAM_InitAndTest()；0 = 退回内部 SRAM 48KB 池。
 */
#define PSRAM_LVGL_POOL_ENABLE  0
#if PSRAM_LVGL_POOL_ENABLE
#define LV_MEM_ADR              0x80000000U
#define LV_MEM_SIZE             (512U * 1024U)
#else
#define LV_MEM_ADR              0U
#define LV_MEM_SIZE             (48U * 1024U)
#endif

/* Refresh period: 10 ms target */
#define LV_DEF_REFR_PERIOD      10

/* Software renderer */
#define LV_USE_DRAW_SW          1

/* Flex layout (generated dashboard uses flex) */
#define LV_USE_FLEX             1

/* Widget runtime names (dashboard finds labels by name) */
#define LV_USE_OBJ_NAME         1

/* System monitor / FPS + CPU overlay */
#define LV_USE_SYSMON           1
#define LV_USE_OBSERVER         1
#define LV_USE_PERF_MONITOR     0
#define LV_USE_PERF_MONITOR_POS LV_ALIGN_BOTTOM_RIGHT

/* Default theme + Montserrat for Latin text */
#define LV_USE_THEME_DEFAULT    1
#define LV_FONT_MONTSERRAT_14   1
#define LV_FONT_MONTSERRAT_16   1
#define LV_FONT_DEFAULT         &lv_font_montserrat_14

/* Widgets used by this project */
#define LV_USE_ARC              1
#define LV_USE_BAR              1
#define LV_USE_LABEL            1
#define LV_USE_BUTTON           1

/* Unused widgets disabled to save flash */
#define LV_USE_ANIMIMG          0
#define LV_USE_ARCLABEL         0
#define LV_USE_BUTTONMATRIX     0
#define LV_USE_CALENDAR         0
#define LV_USE_CANVAS           0
#define LV_USE_CHART            0
#define LV_USE_CHECKBOX         0
#define LV_USE_DROPDOWN         0
#define LV_USE_IMAGE            1
#define LV_USE_IMAGEBUTTON      0
#define LV_USE_KEYBOARD         0
#define LV_USE_LED              0
#define LV_USE_LINE             0
#define LV_USE_LIST             0
#define LV_USE_MENU             0
#define LV_USE_MSGBOX           0
#define LV_USE_ROLLER           0
#define LV_USE_SCALE            0
#define LV_USE_SLIDER           0
#define LV_USE_SPAN             0
#define LV_USE_SPINBOX          0
#define LV_USE_SPINNER          0
#define LV_USE_SWITCH           0
#define LV_USE_TABLE            0
#define LV_USE_TABVIEW          0
#define LV_USE_TEXTAREA         0
#define LV_USE_TILEVIEW         0
#define LV_USE_WIN              0

/* Unused libraries disabled */
#define LV_USE_LODEPNG          0
#define LV_USE_LIBPNG           0
#define LV_USE_BMP              0
#define LV_USE_TJPGD            0
#define LV_USE_GIF              0
#define LV_USE_QRCODE           0
#define LV_USE_FREETYPE         0
#define LV_USE_RLOTTIE          0
#define LV_USE_VECTOR_GRAPHIC   0
#define LV_USE_THORVG_INTERNAL  0
#define LV_USE_THORVG_EXTERNAL  0
#define LV_USE_FFMPEG           0
#define LV_USE_SVG              0
#define LV_USE_LOTTIE           0

/* Logging off */
#define LV_USE_LOG              0

#endif /* LV_CONF_H */
