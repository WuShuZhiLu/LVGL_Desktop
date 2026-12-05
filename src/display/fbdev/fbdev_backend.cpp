/**
 * @file    fbdev_backend.cpp
 * @brief   framebuffer 后端实现
 */
#include <ldesk/display/fbdev_display_backend.h>
#include <ldesk/cast/frame_shm.h>
#include <ldesk/core/conf.h>
#include <ldesk/core/log.h>

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>
#include <utility>

namespace ldesk
{

namespace
{

void fbdev_fail(const char *what)
{
    LDESK_LOGE("%s failed: %s", what, strerror(errno));
}

} /* namespace */

bool FbdevDisplayBackend::init(const ConfDisplay &conf)
{
    if (conf.device.empty() || conf.width <= 0 || conf.height <= 0)
    {
        LDESK_LOGE("display config must set device, width and height explicitly");
        return false;
    }

    m_fd = open(conf.device.c_str(), O_RDWR | O_CLOEXEC);
    if (m_fd < 0)
    {
        fbdev_fail("open framebuffer");
        return false;
    }
    if (ioctl(m_fd, FBIOGET_VSCREENINFO, &m_var) != 0)
    {
        fbdev_fail("FBIOGET_VSCREENINFO");
        return false;
    }
    if (ioctl(m_fd, FBIOGET_FSCREENINFO, &m_fix) != 0)
    {
        fbdev_fail("FBIOGET_FSCREENINFO");
        return false;
    }

    m_width = m_var.xres;
    m_height = m_var.yres;
    m_rotation = (conf.rotation / 90) % 4 * 90;

    const uint32_t bpp = m_var.bits_per_pixel;
    if ((bpp != 16 && bpp != 32) ||
        m_width != conf.width || m_height != conf.height ||
        m_fix.line_length < (uint32_t)(m_width * (int)bpp / 8))
    {
        LDESK_LOGE("framebuffer mismatch: config %dx%d, fb %dx%d bpp=%u line=%u",
                   conf.width, conf.height, m_width, m_height, bpp, m_fix.line_length);
        return false;
    }

    const size_t one_frame = (size_t)m_fix.line_length * m_height;
    m_pan = (m_var.yres_virtual >= (uint32_t)m_height * 2) &&
            (m_fix.smem_len >= one_frame * 2);
    m_map_size = m_pan ? one_frame * 2 : one_frame;

    void *map = mmap(nullptr, m_map_size, PROT_READ | PROT_WRITE,
                     MAP_SHARED, m_fd, 0);
    if (map == MAP_FAILED)
    {
        fbdev_fail("mmap framebuffer");
        return false;
    }
    m_map = map;

    /* Keep the Shell's current frame visible while the app starts. */
    bool preserved = false;
    const char *preserve_env = getenv("LDESK_PRESERVE_DISPLAY");
    if (preserve_env != nullptr && strcmp(preserve_env, "1") == 0)
    {
        preserved = true;
        if (m_pan && m_height > 0)
        {
            m_front = ((int)(m_var.yoffset / (unsigned)m_height)) & 1;
            m_back = 1 - m_front;
        }
        else
        {
            m_front = 0;
            m_back = 0;
        }
    }
    else
    {
        memset(m_map, 0, m_map_size);
        m_back = m_pan ? 1 : 0;
    }

    LDESK_LOGI("fbdev %s %dx%d bpp=%u line=%u pan=%d rotation=%d%s",
               conf.device.c_str(), m_width, m_height, bpp,
               m_fix.line_length, m_pan, m_rotation,
               preserved ? " preserve" : "");
    return true;
}

lv_display_t *FbdevDisplayBackend::create_display()
{
    if (m_map == nullptr) return nullptr;

    const lv_color_format_t format = (m_var.bits_per_pixel == 16)
                                          ? LV_COLOR_FORMAT_RGB565
                                          : LV_COLOR_FORMAT_XRGB8888;
    const size_t draw_size = (size_t)m_width * m_height * 4 / 4;
    m_draw_buf = malloc(draw_size);
    if (m_draw_buf == nullptr)
    {
        LDESK_LOGE("alloc lv draw buffer failed");
        return nullptr;
    }

    m_display = lv_display_create(m_width, m_height);
    lv_display_set_color_format(m_display, format);
    lv_display_set_flush_cb(m_display, flush_cb);
    lv_display_set_buffers(m_display, m_draw_buf, nullptr, draw_size,
                            LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_user_data(m_display, this);

    switch (m_rotation)
    {
    case 90:  lv_display_set_rotation(m_display, LV_DISPLAY_ROTATION_270); break;
    case 180: lv_display_set_rotation(m_display, LV_DISPLAY_ROTATION_180); break;
    case 270: lv_display_set_rotation(m_display, LV_DISPLAY_ROTATION_90);  break;
    default: break;
    }
    return m_display;
}

void FbdevDisplayBackend::deinit()
{
    if (m_fd >= 0)
    {
        if (m_map != nullptr)
        {
            munmap(m_map, m_map_size);
            m_map = nullptr;
        }
        close(m_fd);
        m_fd = -1;
    }
    free(m_draw_buf);
    free(m_rot_buf);
    m_draw_buf = nullptr;
    m_rot_buf = nullptr;
    m_display = nullptr;
    m_pan = false;
    m_front = 0;
    m_back = 1;
    m_frame_started = false;
}

void FbdevDisplayBackend::present()
{
    if (!m_pan) return;

    struct fb_var_screeninfo var = m_var;
    var.yoffset = (unsigned)m_back * (unsigned)m_height;
    if (ioctl(m_fd, FBIOPAN_DISPLAY, &var) == 0)
    {
        std::swap(m_front, m_back);
        return;
    }

    LDESK_LOGW("fb pan failed (%s), falling back to single buffer", strerror(errno));
    m_pan = false;
    const size_t one_frame = (size_t)m_fix.line_length * m_height;
    memcpy(m_map, static_cast<uint8_t *>(m_map) + one_frame, one_frame);
    m_back = 0;
}

void FbdevDisplayBackend::flush_cb(lv_display_t *disp, const lv_area_t *area,
                                   uint8_t *px_map)
{
    static_cast<FbdevDisplayBackend *>(lv_display_get_user_data(disp))
        ->flush(disp, area, px_map);
}

void FbdevDisplayBackend::flush(lv_display_t *disp, const lv_area_t *area,
                                uint8_t *px_map)
{
    if (!m_frame_started)
    {
        if (m_pan)
        {
            const size_t one_frame = (size_t)m_fix.line_length * m_height;
            uint8_t *base = static_cast<uint8_t *>(m_map);
            memcpy(base + m_back * one_frame, base + m_front * one_frame, one_frame);
        }
        m_frame_started = true;
    }

    const lv_display_rotation_t rot = lv_display_get_rotation(disp);
    int32_t w = lv_area_get_width(area);
    int32_t h = lv_area_get_height(area);
    const uint32_t px = lv_color_format_get_size(lv_display_get_color_format(disp));
    const uint32_t src_stride = lv_draw_buf_width_to_stride(
        w, lv_display_get_color_format(disp));

    if (rot != LV_DISPLAY_ROTATION_0)
    {
        const size_t size = (size_t)w * h * px;
        void *rotated = realloc(m_rot_buf, size);
        if (rotated == nullptr)
        {
            LDESK_LOGE("alloc rotation buffer failed");
            lv_display_flush_ready(disp);
            return;
        }
        m_rot_buf = rotated;
        const uint32_t dst_stride = lv_draw_buf_width_to_stride(
            h, lv_display_get_color_format(disp));
        lv_draw_sw_rotate(px_map, m_rot_buf, w, h, src_stride, dst_stride,
                          rot, lv_display_get_color_format(disp));
        px_map = static_cast<uint8_t *>(m_rot_buf);
        lv_area_t dst = *area;
        lv_display_rotate_area(disp, &dst);
        area = &dst;
        const int32_t tmp = w;
        w = h;
        h = tmp;
    }

    uint8_t *base = static_cast<uint8_t *>(m_map);
    if (m_pan)
    {
        base += (size_t)m_back * m_fix.line_length * m_height;
    }
    const uint32_t row_bytes = (uint32_t)w * px;
    for (int32_t row = 0; row < h; row++)
    {
        uint8_t *dst = base + (uint32_t)(area->y1 + row) * m_fix.line_length +
                      (uint32_t)area->x1 * px;
        memcpy(dst, px_map + (uint32_t)row * row_bytes, row_bytes);
    }

    if (lv_display_flush_is_last(disp))
    {
        present();
        if (m_var.bits_per_pixel == 32)
        {
            const size_t one_frame = (size_t)m_fix.line_length * m_height;
            const uint8_t *src = m_pan
                ? static_cast<uint8_t *>(m_map) + (size_t)m_front * one_frame
                : static_cast<uint8_t *>(m_map);
            cast_publish_frame(src, m_width, m_height, (int)m_fix.line_length,
                               (360 - m_rotation) % 360);
        }
        m_frame_started = false;
    }
    lv_display_flush_ready(disp);
}

} /* namespace ldesk */
