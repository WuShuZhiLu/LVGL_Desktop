/**
 * @file    font.h
 * @brief   Optional full CJK font fallback supplied by ldesk
 */
#ifndef LDESK_FONT_H
#define LDESK_FONT_H

#include <lvgl.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief  Get a cached FreeType font for missing CJK glyphs.
 * @param  pixel_size  requested size (11/14/16/20/22/26/28 supported)
 * @return font pointer, or NULL when no full font is installed.
 *
 * The host looks for LDESK_CJK_FONT, /opt/ldesk/fonts/NotoSansSC-Regular.ttf,
 * resources/fonts/NotoSansSC-Regular.ttf and the source-tree test font.
 */
const lv_font_t *ldesk_app_font_cjk(int pixel_size);

#ifdef __cplusplus
}
#endif

#endif
