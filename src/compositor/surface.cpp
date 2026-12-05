/**
 * @file    surface.cpp
 * @brief   surface 布局计算
 * @version 0.3.0
 * @date    2026-11-25
 */
#include <ldesk/compositor/surface.h>

#include <limits>

namespace ldesk
{

uint32_t pixel_format_bpp(PixelFormat format)
{
    switch (format)
    {
    case PixelFormat::XRGB8888:
    case PixelFormat::ARGB8888:
        return 4;
    case PixelFormat::RGB565:
        return 2;
    default:
        return 0;
    }
}

uint32_t surface_stride(uint32_t width, PixelFormat format)
{
    const uint32_t bpp = pixel_format_bpp(format);
    if (width == 0 || bpp == 0)
    {
        return 0;
    }
    const uint64_t bytes = (uint64_t)width * bpp;
    if (bytes > std::numeric_limits<uint32_t>::max() - 63)
    {
        return 0;
    }
    return (uint32_t)((bytes + 63) & ~(uint64_t)63);
}

bool surface_layout(SurfaceDesc &desc)
{
    if (desc.width == 0 || desc.height == 0 || desc.slots == 0 || desc.slots > 2)
    {
        return false;
    }

    const uint32_t bpp = pixel_format_bpp((PixelFormat)desc.format);
    if (bpp == 0)
    {
        return false;
    }

    if (desc.stride == 0)
    {
        desc.stride = surface_stride(desc.width, (PixelFormat)desc.format);
    }
    const uint32_t min_stride = surface_stride(desc.width, (PixelFormat)desc.format);
    if (desc.stride == 0 || desc.stride < min_stride)
    {
        return false;
    }

    const uint64_t slot_size = (uint64_t)desc.stride * desc.height;
    if (slot_size == 0 || slot_size > std::numeric_limits<uint64_t>::max() / desc.slots)
    {
        return false;
    }
    desc.slot_size = slot_size;
    desc.total_size = slot_size * desc.slots;
    return true;
}

} /* namespace ldesk */
