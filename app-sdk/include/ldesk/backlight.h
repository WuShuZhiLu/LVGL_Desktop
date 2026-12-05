/**
 * @file    backlight.h
 * @brief   可选背光控制(由 [backlight] device 配置,经 LDESK_BACKLIGHT_DEVICE 传入)
 */
#ifndef LDESK_BACKLIGHT_H
#define LDESK_BACKLIGHT_H

#include <ldesk/status.h>

#ifdef __cplusplus
extern "C" {
#endif

/** 当前设备是否有可写背光 */
int ldesk_backlight_available(void);

/** 当前亮度百分比(1..100);不可用时返回 -1 */
int ldesk_backlight_get(void);

/** 写入亮度百分比(1..100);不持久化,返回 LDESK_OK 或 LDESK_ERR_* */
ldesk_status_t ldesk_backlight_set(int percent);

/** 读取 settings 的 display.brightness 并应用;启动时由 Shell 调用 */
ldesk_status_t ldesk_backlight_apply_saved(void);

#ifdef __cplusplus
}
#endif

#endif /* LDESK_BACKLIGHT_H */
