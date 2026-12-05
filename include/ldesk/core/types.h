/**
 * @file    types.h
 * @brief   服务层纯数据类型(不依赖 LVGL)
 */
#ifndef LDESK_CORE_TYPES_H
#define LDESK_CORE_TYPES_H

#include <cstdint>

namespace ldesk
{

/**
 * @brief 解码后的图像,像素为 BGRA(8:8:8:8)
 * @note  data 由图像服务缓存持有,调用方只读
 */
struct RawImage
{
    int w = 0;
    int h = 0;
    uint32_t bpp = 4;
    const uint8_t *data = nullptr;
};

/**
 * @brief 显示设备信息
 */
struct DisplayInfo
{
    int width = 0;
    int height = 0;
    int dpi = 0;
    uint32_t format = 0;
};

} /* namespace ldesk */

#endif
