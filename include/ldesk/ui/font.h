/**
 * @file    font.h
 * @brief   UI 字体选择:中文用内嵌 CJK 字体,其它语言用 Montserrat
 */
#ifndef LDESK_UI_FONT_H
#define LDESK_UI_FONT_H

#include <lvgl.h>

#ifdef __cplusplus
extern "C" {
#endif

extern const lv_font_t ldesk_font_cjk;
extern const lv_font_t ldesk_font_cjk_28;

const lv_font_t *ldesk_ui_font(void);
const lv_font_t *ldesk_ui_font_large(void);

#ifdef __cplusplus
}
#endif

#endif
