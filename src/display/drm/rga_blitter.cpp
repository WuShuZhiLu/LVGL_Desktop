/**
 * @file    rga_blitter.cpp
 * @brief   Optional Rockchip RGA rotation/copy accelerator
 */
#include <ldesk/accel/rga_blitter.h>
#include <ldesk/core/log.h>

#include <dlfcn.h>

#include <cstring>
#include <mutex>
#include <vector>

#if LDESK_HAS_RGA
#include <im2d.h>
#endif

namespace ldesk
{

namespace
{

constexpr int kMinPixels = 16 * 1024;

} /* namespace */

struct RgaBlitter::Impl
{
    bool ok = false;
    bool required = false;
    bool swap_rot = false;
    int failures = 0;
    std::mutex mutex;

#if LDESK_HAS_RGA
    void *handle = nullptr;
    decltype(&wrapbuffer_virtualaddr_t) wrap = nullptr;
    decltype(&wrapbuffer_fd_t) wrap_fd = nullptr;
    decltype(&imrotate_t) rotate = nullptr;
    decltype(&imcopy_t) copy = nullptr;
    decltype(&imcvtcolor_t) cvtcolor = nullptr;
#endif
};

RgaBlitter::RgaBlitter() : m_impl(new Impl()) {}

RgaBlitter::~RgaBlitter()
{
    deinit();
    delete m_impl;
    m_impl = nullptr;
}

#if LDESK_HAS_RGA
namespace
{

void ref_rotate(const uint32_t *src, int sw, int sh, int src_stride,
                uint32_t *dst, int dw, int dh, int dst_stride, int rotation)
{
    (void)dh;
    if (rotation == 180)
    {
        for (int y = 0; y < sh; y++)
            for (int x = 0; x < sw; x++)
                dst[(sh - 1 - y) * dst_stride + (sw - 1 - x)] =
                    src[y * src_stride + x];
        return;
    }
    if (rotation == 90)
    {
        /* 90 degrees counter-clockwise, matching lv_draw_sw_rotate(). */
        for (int y = 0; y < sh; y++)
            for (int x = 0; x < sw; x++)
                dst[(sw - 1 - x) * dst_stride + y] = src[y * src_stride + x];
    }
    else
    {
        /* 90 degrees clockwise. */
        for (int y = 0; y < sh; y++)
            for (int x = 0; x < sw; x++)
                dst[x * dst_stride + (sh - 1 - y)] = src[y * src_stride + x];
    }
}

bool self_test(RgaBlitter &blitter, int rotation)
{
    constexpr int kSrcW = 256;
    constexpr int kSrcH = 128;
    const int dst_w = (rotation == 90 || rotation == 270) ? kSrcH : kSrcW;
    const int dst_h = (rotation == 90 || rotation == 270) ? kSrcW : kSrcH;
    std::vector<uint32_t> src((size_t)kSrcW * kSrcH);
    std::vector<uint32_t> dst((size_t)dst_w * dst_h, 0);
    std::vector<uint32_t> ref((size_t)dst_w * dst_h, 0);
    for (int y = 0; y < kSrcH; y++)
        for (int x = 0; x < kSrcW; x++)
            src[(size_t)y * kSrcW + x] =
                0xFF000000U | ((uint32_t)y << 16) | ((uint32_t)x << 8) |
                (uint32_t)(x ^ y);

    ref_rotate(src.data(), kSrcW, kSrcH, kSrcW, ref.data(), dst_w, dst_h,
               dst_w, rotation);
    if (!blitter.rotate(src.data(), kSrcW, kSrcH, kSrcW * 4,
                        dst.data(), dst_w * 4, rotation))
    {
        return false;
    }
    return memcmp(dst.data(), ref.data(), dst.size() * 4) == 0;
}

bool self_test_copy(RgaBlitter &blitter)
{
    constexpr int kSize = 128;
    std::vector<uint32_t> src((size_t)kSize * kSize);
    std::vector<uint32_t> dst((size_t)kSize * kSize, 0);
    for (size_t i = 0; i < src.size(); i++)
        src[i] = 0xFF000000U | ((uint32_t)i * 2654435761U);
    if (!blitter.copy(src.data(), kSize, kSize, kSize * 4,
                      dst.data(), kSize * 4))
    {
        return false;
    }
    return memcmp(dst.data(), src.data(), src.size() * 4) == 0;
}

} /* namespace */
#endif

bool RgaBlitter::init(bool required)
{
    if (m_impl == nullptr) return false;
    m_impl->required = required;
    if (m_impl->ok) return true;

#if LDESK_HAS_RGA
    /* The dynamic loader searches /opt/ldesk/lib (ld.so.conf) and then the
       system paths. Keep this as sonames so the loader owns the path policy. */
    const char *names[] = {
        "librga.so.2",
        "librga.so.1",
        "librga.so",
    };
    for (const char *name : names)
    {
        void *handle = dlopen(name, RTLD_NOW | RTLD_LOCAL);
        if (handle == nullptr)
        {
            const char *reason = dlerror();
            if (required)
                LDESK_LOGE("rga: dlopen %s failed: %s", name,
                           reason != nullptr ? reason : "unknown");
            else
                LDESK_LOGW("rga: dlopen %s failed: %s", name,
                           reason != nullptr ? reason : "unknown");
            continue;
        }
        auto wrap = reinterpret_cast<decltype(&wrapbuffer_virtualaddr_t)>(
            dlsym(handle, "wrapbuffer_virtualaddr_t"));
        auto wrap_fd = reinterpret_cast<decltype(&wrapbuffer_fd_t)>(
            dlsym(handle, "wrapbuffer_fd_t"));
        auto rotate = reinterpret_cast<decltype(&imrotate_t)>(
            dlsym(handle, "imrotate_t"));
        auto copy = reinterpret_cast<decltype(&imcopy_t)>(
            dlsym(handle, "imcopy_t"));
        auto cvtcolor = reinterpret_cast<decltype(&imcvtcolor_t)>(
            dlsym(handle, "imcvtcolor_t"));
        if (wrap == nullptr || wrap_fd == nullptr || rotate == nullptr ||
            copy == nullptr || cvtcolor == nullptr)
        {
            const char *missing = wrap == nullptr ? "wrapbuffer_virtualaddr_t"
                                  : wrap_fd == nullptr ? "wrapbuffer_fd_t"
                                  : rotate == nullptr ? "imrotate_t"
                                  : copy == nullptr ? "imcopy_t"
                                  : "imcvtcolor_t";
            if (required)
                LDESK_LOGE("rga: %s is missing %s", name, missing);
            else
                LDESK_LOGW("rga: %s is missing %s", name, missing);
            dlclose(handle);
            continue;
        }
        m_impl->handle = handle;
        m_impl->wrap = wrap;
        m_impl->wrap_fd = wrap_fd;
        m_impl->rotate = rotate;
        m_impl->copy = copy;
        m_impl->cvtcolor = cvtcolor;
        m_impl->ok = true;
        m_impl->failures = 0;

        /* A wrong 90/270 mapping silently shows an upside-down/sideways
           frame. Try both directions and keep the one that matches LVGL. */
        bool verified = false;
        for (int attempt = 0; attempt < 2 && !verified; attempt++)
        {
            m_impl->swap_rot = attempt == 1;
            if (self_test(*this, 90) && self_test(*this, 270) &&
                self_test(*this, 180) && self_test_copy(*this))
            {
                verified = true;
            }
        }
        if (!verified)
        {
            if (required)
                LDESK_LOGE("rga: self-test failed (rotation/copy mismatch)");
            else
                LDESK_LOGW("rga: self-test failed (rotation/copy mismatch)");
            m_impl->ok = false;
            dlclose(handle);
            m_impl->handle = nullptr;
            continue;
        }
        LDESK_LOGI("rga: loaded (%s, self-test passed, rot_swap=%d)", name,
                   (int)m_impl->swap_rot);
        return true;
    }
    if (required)
        LDESK_LOGE("rga: not available");
    else
        LDESK_LOGW("rga: not available");
#else
    if (required)
        LDESK_LOGE("rga: built without RGA support");
    else
        LDESK_LOGW("rga: built without RGA support");
#endif
    return false;
}

void RgaBlitter::deinit()
{
    if (m_impl == nullptr) return;
#if LDESK_HAS_RGA
    if (m_impl->handle != nullptr)
    {
        dlclose(m_impl->handle);
        m_impl->handle = nullptr;
    }
    m_impl->wrap = nullptr;
    m_impl->wrap_fd = nullptr;
    m_impl->rotate = nullptr;
    m_impl->copy = nullptr;
    m_impl->cvtcolor = nullptr;
#endif
    m_impl->ok = false;
}

bool RgaBlitter::available() const
{
    return m_impl != nullptr && m_impl->ok;
}

bool RgaBlitter::rotate(const void *src, int src_w, int src_h, int src_stride,
                        void *dst, int dst_stride, int rotation)
{
#if LDESK_HAS_RGA
    if (m_impl == nullptr || !m_impl->ok || src == nullptr || dst == nullptr)
    {
        return false;
    }
    if (src_w <= 0 || src_h <= 0 || src_w * src_h < kMinPixels)
    {
        return false;
    }
    if ((src_stride % 4) != 0 || (dst_stride % 4) != 0) return false;

    int rga_rotation = 0;
    int dst_w = src_w;
    int dst_h = src_h;
    switch (rotation)
    {
    case 90:
        /* LVGL's ROTATION_90 is 90 degrees counter-clockwise. The self-test
           below flips this mapping if a board's RGA uses the other direction. */
        rga_rotation = m_impl->swap_rot ? IM_HAL_TRANSFORM_ROT_90
                                         : IM_HAL_TRANSFORM_ROT_270;
        dst_w = src_h;
        dst_h = src_w;
        break;
    case 180:
        rga_rotation = IM_HAL_TRANSFORM_ROT_180;
        break;
    case 270:
        rga_rotation = m_impl->swap_rot ? IM_HAL_TRANSFORM_ROT_270
                                         : IM_HAL_TRANSFORM_ROT_90;
        dst_w = src_h;
        dst_h = src_w;
        break;
    default:
        return false;
    }

    const std::lock_guard<std::mutex> lock(m_impl->mutex);
    rga_buffer_t s = m_impl->wrap(const_cast<void *>(src), src_w, src_h,
                                  src_stride / 4, src_h,
                                  RK_FORMAT_BGRA_8888);
    rga_buffer_t d = m_impl->wrap(dst, dst_w, dst_h, dst_stride / 4, dst_h,
                                  RK_FORMAT_BGRA_8888);
    const IM_STATUS status = m_impl->rotate(s, d, rga_rotation, 1);
    if (status == IM_STATUS_SUCCESS || status == IM_STATUS_NOERROR)
    {
        m_impl->failures = 0;
        return true;
    }
    if (m_impl->failures < 3)
    {
        if (m_impl->required)
            LDESK_LOGE("rga: rotate %dx%d r%d failed (%d)", src_w, src_h,
                       rotation, (int)status);
        else
            LDESK_LOGW("rga: rotate %dx%d r%d failed (%d)", src_w, src_h,
                       rotation, (int)status);
    }
    m_impl->failures++;
    return false;
#else
    (void)src;
    (void)src_w;
    (void)src_h;
    (void)src_stride;
    (void)dst;
    (void)dst_stride;
    (void)rotation;
    return false;
#endif
}

bool RgaBlitter::rotate_fd(int src_fd, int src_w, int src_h, int src_stride,
                           int dst_fd, int dst_stride, int rotation)
{
#if LDESK_HAS_RGA
    if (m_impl == nullptr || !m_impl->ok || src_fd < 0 || dst_fd < 0)
    {
        return false;
    }
    if (src_w <= 0 || src_h <= 0 || src_w * src_h < kMinPixels)
    {
        return false;
    }
    if ((src_stride % 4) != 0 || (dst_stride % 4) != 0) return false;

    int rga_rotation = 0;
    int dst_w = src_w;
    int dst_h = src_h;
    switch (rotation)
    {
    case 90:
        rga_rotation = m_impl->swap_rot ? IM_HAL_TRANSFORM_ROT_90
                                         : IM_HAL_TRANSFORM_ROT_270;
        dst_w = src_h;
        dst_h = src_w;
        break;
    case 180:
        rga_rotation = IM_HAL_TRANSFORM_ROT_180;
        break;
    case 270:
        rga_rotation = m_impl->swap_rot ? IM_HAL_TRANSFORM_ROT_270
                                         : IM_HAL_TRANSFORM_ROT_90;
        dst_w = src_h;
        dst_h = src_w;
        break;
    default:
        return false;
    }

    const std::lock_guard<std::mutex> lock(m_impl->mutex);
    rga_buffer_t s = m_impl->wrap_fd(src_fd, src_w, src_h, src_stride / 4,
                                     src_h, RK_FORMAT_BGRA_8888);
    rga_buffer_t d = m_impl->wrap_fd(dst_fd, dst_w, dst_h, dst_stride / 4,
                                     dst_h, RK_FORMAT_BGRA_8888);
    const IM_STATUS status = m_impl->rotate(s, d, rga_rotation, 1);
    if (status == IM_STATUS_SUCCESS || status == IM_STATUS_NOERROR)
    {
        m_impl->failures = 0;
        return true;
    }
    if (m_impl->failures < 3)
    {
        if (m_impl->required)
            LDESK_LOGE("rga: rotate_fd %dx%d r%d failed (%d)", src_w, src_h,
                       rotation, (int)status);
        else
            LDESK_LOGW("rga: rotate_fd %dx%d r%d failed (%d)", src_w, src_h,
                       rotation, (int)status);
    }
    m_impl->failures++;
    return false;
#else
    (void)src_fd;
    (void)src_w;
    (void)src_h;
    (void)src_stride;
    (void)dst_fd;
    (void)dst_stride;
    (void)rotation;
    return false;
#endif
}

bool RgaBlitter::convert_yuv_to_bgra(int src_fd, int src_w, int src_h,
                                     int src_stride, YuvFormat format,
                                     void *dst, int dst_stride)
{
#if LDESK_HAS_RGA
    if (m_impl == nullptr || !m_impl->ok || src_fd < 0 || dst == nullptr)
    {
        return false;
    }
    if (src_w <= 0 || src_h <= 0 || (dst_stride % 4) != 0)
    {
        return false;
    }

    int rga_format = 0;
    switch (format)
    {
    case YuvFormat::Nv12: rga_format = RK_FORMAT_YCbCr_420_SP; break;
    case YuvFormat::Nv21: rga_format = RK_FORMAT_YCrCb_420_SP; break;
    case YuvFormat::I420: rga_format = RK_FORMAT_YCbCr_420_P; break;
    default: return false;
    }

    const std::lock_guard<std::mutex> lock(m_impl->mutex);
    rga_buffer_t s = m_impl->wrap_fd(src_fd, src_w, src_h, src_stride, src_h,
                                     rga_format);
    rga_buffer_t d = m_impl->wrap(dst, src_w, src_h, dst_stride / 4, src_h,
                                  RK_FORMAT_BGRA_8888);
    const IM_STATUS status = m_impl->cvtcolor(s, d, rga_format,
                                              RK_FORMAT_BGRA_8888,
                                              IM_COLOR_SPACE_DEFAULT, 1);
    if (status == IM_STATUS_SUCCESS || status == IM_STATUS_NOERROR)
    {
        m_impl->failures = 0;
        return true;
    }
    if (m_impl->failures < 3)
    {
        if (m_impl->required)
            LDESK_LOGE("rga: yuv->bgra %dx%d fmt=0x%x failed (%d)", src_w,
                       src_h, rga_format, (int)status);
        else
            LDESK_LOGW("rga: yuv->bgra %dx%d fmt=0x%x failed (%d)", src_w,
                       src_h, rga_format, (int)status);
    }
    m_impl->failures++;
    return false;
#else
    (void)src_fd;
    (void)src_w;
    (void)src_h;
    (void)src_stride;
    (void)format;
    (void)dst;
    (void)dst_stride;
    return false;
#endif
}

bool RgaBlitter::rotate_to_fd(const void *src, int src_w, int src_h,
                              int src_stride, int dst_fd, int dst_stride,
                              int rotation)
{
#if LDESK_HAS_RGA
    if (m_impl == nullptr || !m_impl->ok || src == nullptr || dst_fd < 0)
    {
        return false;
    }
    if (src_w <= 0 || src_h <= 0 || src_w * src_h < kMinPixels)
    {
        return false;
    }
    if ((src_stride % 4) != 0 || (dst_stride % 4) != 0) return false;

    int rga_rotation = 0;
    int dst_w = src_w;
    int dst_h = src_h;
    switch (rotation)
    {
    case 90:
        rga_rotation = m_impl->swap_rot ? IM_HAL_TRANSFORM_ROT_90
                                         : IM_HAL_TRANSFORM_ROT_270;
        dst_w = src_h;
        dst_h = src_w;
        break;
    case 180:
        rga_rotation = IM_HAL_TRANSFORM_ROT_180;
        break;
    case 270:
        rga_rotation = m_impl->swap_rot ? IM_HAL_TRANSFORM_ROT_270
                                         : IM_HAL_TRANSFORM_ROT_90;
        dst_w = src_h;
        dst_h = src_w;
        break;
    default:
        return false;
    }

    const std::lock_guard<std::mutex> lock(m_impl->mutex);
    rga_buffer_t s = m_impl->wrap(const_cast<void *>(src), src_w, src_h,
                                  src_stride / 4, src_h,
                                  RK_FORMAT_BGRA_8888);
    rga_buffer_t d = m_impl->wrap_fd(dst_fd, dst_w, dst_h, dst_stride / 4,
                                     dst_h, RK_FORMAT_BGRA_8888);
    const IM_STATUS status = m_impl->rotate(s, d, rga_rotation, 1);
    if (status == IM_STATUS_SUCCESS || status == IM_STATUS_NOERROR)
    {
        m_impl->failures = 0;
        return true;
    }
    if (m_impl->failures < 3)
    {
        if (m_impl->required)
            LDESK_LOGE("rga: rotate_to_fd %dx%d r%d failed (%d)", src_w, src_h,
                       rotation, (int)status);
        else
            LDESK_LOGW("rga: rotate_to_fd %dx%d r%d failed (%d)", src_w, src_h,
                       rotation, (int)status);
    }
    m_impl->failures++;
    return false;
#else
    (void)src;
    (void)src_w;
    (void)src_h;
    (void)src_stride;
    (void)dst_fd;
    (void)dst_stride;
    (void)rotation;
    return false;
#endif
}

bool RgaBlitter::copy(const void *src, int width, int height, int src_stride,
                      void *dst, int dst_stride)
{
#if LDESK_HAS_RGA
    if (m_impl == nullptr || !m_impl->ok || src == nullptr || dst == nullptr)
    {
        return false;
    }
    if (width <= 0 || height <= 0 || width * height < kMinPixels)
    {
        return false;
    }
    if ((src_stride % 4) != 0 || (dst_stride % 4) != 0) return false;

    const std::lock_guard<std::mutex> lock(m_impl->mutex);
    rga_buffer_t s = m_impl->wrap(const_cast<void *>(src), width, height,
                                  src_stride / 4, height,
                                  RK_FORMAT_BGRA_8888);
    rga_buffer_t d = m_impl->wrap(dst, width, height, dst_stride / 4, height,
                                  RK_FORMAT_BGRA_8888);
    const IM_STATUS status = m_impl->copy(s, d, 1);
    if (status == IM_STATUS_SUCCESS || status == IM_STATUS_NOERROR)
    {
        m_impl->failures = 0;
        return true;
    }
    if (m_impl->failures < 3)
    {
        if (m_impl->required)
            LDESK_LOGE("rga: copy %dx%d failed (%d)", width, height, (int)status);
        else
            LDESK_LOGW("rga: copy %dx%d failed (%d)", width, height, (int)status);
    }
    m_impl->failures++;
    return false;
#else
    (void)src;
    (void)width;
    (void)height;
    (void)src_stride;
    (void)dst;
    (void)dst_stride;
    return false;
#endif
}

bool RgaBlitter::copy_to_fd(const void *src, int width, int height,
                            int src_stride, int dst_fd, int dst_stride)
{
#if LDESK_HAS_RGA
    if (m_impl == nullptr || !m_impl->ok || src == nullptr || dst_fd < 0)
    {
        return false;
    }
    if (width <= 0 || height <= 0 || width * height < kMinPixels)
    {
        return false;
    }
    if ((src_stride % 4) != 0 || (dst_stride % 4) != 0) return false;

    const std::lock_guard<std::mutex> lock(m_impl->mutex);
    rga_buffer_t s = m_impl->wrap(const_cast<void *>(src), width, height,
                                  src_stride / 4, height,
                                  RK_FORMAT_BGRA_8888);
    rga_buffer_t d = m_impl->wrap_fd(dst_fd, width, height, dst_stride / 4,
                                     height, RK_FORMAT_BGRA_8888);
    const IM_STATUS status = m_impl->copy(s, d, 1);
    if (status == IM_STATUS_SUCCESS || status == IM_STATUS_NOERROR)
    {
        m_impl->failures = 0;
        return true;
    }
    if (m_impl->failures < 3)
    {
        if (m_impl->required)
            LDESK_LOGE("rga: copy_to_fd %dx%d failed (%d)", width, height,
                       (int)status);
        else
            LDESK_LOGW("rga: copy_to_fd %dx%d failed (%d)", width, height,
                       (int)status);
    }
    m_impl->failures++;
    return false;
#else
    (void)src;
    (void)width;
    (void)height;
    (void)src_stride;
    (void)dst_fd;
    (void)dst_stride;
    return false;
#endif
}

bool RgaBlitter::copy_fd(int src_fd, int width, int height, int src_stride,
                         int dst_fd, int dst_stride)
{
#if LDESK_HAS_RGA
    if (m_impl == nullptr || !m_impl->ok || src_fd < 0 || dst_fd < 0)
    {
        return false;
    }
    if (width <= 0 || height <= 0 || width * height < kMinPixels)
    {
        return false;
    }
    if ((src_stride % 4) != 0 || (dst_stride % 4) != 0) return false;

    const std::lock_guard<std::mutex> lock(m_impl->mutex);
    rga_buffer_t s = m_impl->wrap_fd(src_fd, width, height, src_stride / 4,
                                     height, RK_FORMAT_BGRA_8888);
    rga_buffer_t d = m_impl->wrap_fd(dst_fd, width, height, dst_stride / 4,
                                     height, RK_FORMAT_BGRA_8888);
    const IM_STATUS status = m_impl->copy(s, d, 1);
    if (status == IM_STATUS_SUCCESS || status == IM_STATUS_NOERROR)
    {
        m_impl->failures = 0;
        return true;
    }
    if (m_impl->failures < 3)
    {
        if (m_impl->required)
            LDESK_LOGE("rga: copy_fd %dx%d failed (%d)", width, height,
                       (int)status);
        else
            LDESK_LOGW("rga: copy_fd %dx%d failed (%d)", width, height,
                       (int)status);
    }
    m_impl->failures++;
    return false;
#else
    (void)src_fd;
    (void)width;
    (void)height;
    (void)src_stride;
    (void)dst_fd;
    (void)dst_stride;
    return false;
#endif
}

} /* namespace ldesk */
