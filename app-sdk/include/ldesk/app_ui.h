/**
 * @file    app_ui.h
 * @brief   应用可用 UI / 服务辅助 API(由 app-host 导出)
 */
#ifndef LDESK_APP_UI_H
#define LDESK_APP_UI_H

#include <lvgl.h>
#include <ldesk/status.h>
#include <ldesk/theme.h>

#ifdef __cplusplus
extern "C" {
#endif

/** 在父对象上创建图片控件,加载 path 指定的 PNG/JPG */
lv_obj_t *ldesk_app_image_create(lv_obj_t *parent, const char *path);

/** 翻译字符串(缺键回退 en_US) */
const char *ldesk_app_tr(const char *key);

/** 当前语言的正文字体(中文含 CJK 字形) */
const lv_font_t *ldesk_app_font(void);

/** 当前语言的大号字体(标题/页头) */
const lv_font_t *ldesk_app_font_large(void);

/** 指定像素大小的 CJK 字体(11/12/13/14/16/17/18/19/20/22/26/28/30/31/44) */
const lv_font_t *ldesk_app_font_cjk(int pixel_size);

/** 当前主题调色板(只读) */
const ldesk_theme_t *ldesk_app_theme(void);

/** 写入运行时设置并持久化;修改主题/语言/壁纸后退出,Shell 会重建桌面 */
ldesk_status_t ldesk_app_settings_set(const char *key, const char *value);

#ifdef __cplusplus
}
#endif

#endif
