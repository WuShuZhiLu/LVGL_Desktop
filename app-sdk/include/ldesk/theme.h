/**
 * @file    theme.h
 * @brief   主题调色板(纯数据,不依赖 LVGL)
 */
#ifndef LDESK_THEME_H
#define LDESK_THEME_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ldesk_theme {
    int dark;
    uint32_t bg;        ///< 屏幕背景
    uint32_t surface;   ///< 面板/卡片
    uint32_t surface2;  ///< 次级面板
    uint32_t text;      ///< 主文字
    uint32_t text_dim;  ///< 次级文字
    uint32_t accent;    ///< 强调色
    uint32_t border;    ///< 边框
    int radius;         ///< 圆角(px)
} ldesk_theme_t;

/** 从 settings 读取 theme.mode 生成调色板 */
void ldesk_theme_load(ldesk_theme_t *out);
/** 取当前进程缓存的调色板(需先调用 ldesk_theme_load) */
const ldesk_theme_t *ldesk_theme_current(void);

#ifdef __cplusplus
}
#endif

#endif
