/**
 * @file    image_view.cpp
 * @brief   UI 层图片包装实现(LVGL 只出现在这一层)
 */
#include <ldesk/ui/image_view.h>
#include <deque>

namespace ldesk
{
namespace ui
{

namespace
{

std::deque<lv_image_dsc_t> g_descriptors;

} /* namespace */

const lv_image_dsc_t *image_view(const ldesk_raw_image_t *raw)
{
    if (raw == nullptr || raw->data == nullptr || raw->w <= 0 || raw->h <= 0 ||
        raw->bpp != 4)
    {
        return nullptr;
    }

    lv_image_dsc_t dsc = {};
    dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
    dsc.header.cf = LV_COLOR_FORMAT_ARGB8888;
    dsc.header.w = raw->w;
    dsc.header.h = raw->h;
    dsc.header.stride = (uint32_t)(raw->w * 4);
    dsc.data_size = (uint32_t)(raw->w * raw->h * 4);
    dsc.data = raw->data;

    g_descriptors.push_back(dsc);
    return &g_descriptors.back();
}

} /* namespace ui */
} /* namespace ldesk */
