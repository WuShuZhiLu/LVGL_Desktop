/**
 * @file    lv_conf.h
 * @brief   LVGL9 裁剪配置(按 ldesk 最小需求)
 * @note    修改后需全量重编译
 * @version 0.1.0
 * @date    2026-11-23
 */
#ifndef LV_CONF_H
#define LV_CONF_H

/* 内存 */
#define LV_MEM_SIZE              (512U * 1024U)

/* 颜色 */
#define LV_COLOR_DEPTH           32

/* 心跳仍由 ldesk 主循环驱动;LVGL OS 只用于并行绘制工作线程。 */
#define LV_USE_STDLIB_MALLOC     LV_STDLIB_CLIB
#define LV_USE_STDLIB_STRING     LV_STDLIB_CLIB
#define LV_USE_STDLIB_SPRINTF    LV_STDLIB_CLIB

/* 软件渲染仍走 CPU,但把一帧的绘制任务分给 3 个工作线程,主线程负责
   输入/LVGL 树和 present。RK3588S 有 8 核,这样比单线程栅格化快得多。 */
#define LV_USE_OS                LV_OS_PTHREAD
#define LV_DRAW_SW_DRAW_UNIT_CNT 3
#define LV_DRAW_THREAD_STACK_SIZE (32 * 1024)

/* 16ms: input read + render at ~60Hz; raise to 33 if a slow panel needs it */
#define LV_DEF_REFR_PERIOD       16
#define LV_TICK_CUSTOM           0

/* 字体 */
#define LV_FONT_MONTSERRAT_14    1
#define LV_FONT_MONTSERRAT_20    1
#define LV_FONT_MONTSERRAT_28    1
#define LV_FONT_DEFAULT          &lv_font_montserrat_14

#define LV_USE_FS_STDIO          1
#define LV_FS_STDIO_LETTER       'S'
#define LV_FS_STDIO_PATH         ""

/* New app file pickers use LVGL's standard file explorer. */
#define LV_USE_TABLE             1
#define LV_USE_FILE_EXPLORER     1
#define LV_FILE_EXPLORER_QUICK_ACCESS 0
#define LV_FILE_EXPLORER_PATH_MAX_LEN 256

/* 图片解码:LVGL "S:" 路径与服务层共用 libpng/libjpeg-turbo */
#define LV_USE_LIBPNG           1
#define LV_USE_LIBJPEG_TURBO    1
#define LV_USE_LODEPNG          0
#define LV_USE_TJPGD            0
#define LV_USE_FREETYPE          1
#define LV_FREETYPE_CACHE_FT_GLYPH_CNT 512
#define LV_USE_EVDEV            0
#define LV_USE_LIBINPUT         0
#define LV_USE_LINUX_DRM        0
#define LV_USE_LINUX_FBDEV      0

/* 其余未列选项使用 LVGL9 默认值 */

#endif /* LV_CONF_H */
