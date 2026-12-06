/**
 * @file    image_view.h
 * @brief   UI 层图片包装:RawImage → LVGL image descriptor
 */
#ifndef LDESK_UI_IMAGE_VIEW_H
#define LDESK_UI_IMAGE_VIEW_H

#include <ldesk/image.h>
#include <lvgl.h>

namespace ldesk
{
namespace ui
{

/**
 * @brief  把服务层 RawImage 包装成 LVGL image descriptor
 * @return 成功返回 descriptor(由 UI 层缓存持有);失败返回 nullptr
 */
const lv_image_dsc_t *image_view(const ldesk_raw_image_t *raw);

} /* namespace ui */
} /* namespace ldesk */

#endif
