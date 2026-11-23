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

/* OS/心跳:由 ldesk 主循环驱动,不用 LVGL 内置 OS */
#define LV_USE_OS                LV_OS_NONE
#define LV_TICK_CUSTOM           0

/* 字体 */
#define LV_FONT_MONTSERRAT_14    1
#define LV_FONT_MONTSERRAT_28    1
#define LV_FONT_DEFAULT          &lv_font_montserrat_14

/* 输入设备由后端层喂给 LVGL,内置驱动全关 */
#define LV_USE_EVDEV            0
#define LV_USE_LIBINPUT         0
#define LV_USE_LINUX_DRM        0
#define LV_USE_LINUX_FBDEV      0

/* 其余未列选项使用 LVGL9 默认值 */

#endif /* LV_CONF_H */
