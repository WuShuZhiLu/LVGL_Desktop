/**
 * @file    drm_backend.cpp
 * @brief   DRM/KMS 显示后端实现
 * @note    双 dumb buffer + page flip;不支持时回退 SetCrtc。
 */
#include <ldesk/display/drm_display_backend.h>
#include <ldesk/cast/frame_shm.h>
#include <ldesk/core/conf.h>
#include <ldesk/core/log.h>

#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <sys/mman.h>
#include <unistd.h>
#include <utility>
#include <vector>

#include <drm_fourcc.h>

namespace ldesk
{

namespace
{

void drm_fail(const char *what)
{
    LDESK_LOGE("%s failed: %s", what, strerror(errno));
}

} /* namespace */

bool DrmDisplayBackend::init(const ConfDisplay &conf)
{
    if (conf.device.empty() || conf.width <= 0 || conf.height <= 0)
    {
        LDESK_LOGE("display config must set device, width and height explicitly");
        return false;
    }

    m_fd = open("/dev/dri/card0", O_RDWR | O_CLOEXEC);
    if (m_fd < 0)
    {
        drm_fail("open /dev/dri/card0");
        return false;
    }
    if (!select_connector(conf)) return false;
    if (!alloc_buffer(m_bufs[0]) || !alloc_buffer(m_bufs[1])) return false;

    m_event_ctx.version = DRM_EVENT_CONTEXT_VERSION;
    m_event_ctx.page_flip_handler = on_page_flip;

    /* In the yield model the Shell's last frame is still being scanned out.
       Replacing the CRTC here would flash a blank buffer before the app's
       first frame; keep the current scanout until present() replaces it. */
    bool preserved = false;
    const char *preserve_env = getenv("LDESK_PRESERVE_DISPLAY");
    if (preserve_env != nullptr && strcmp(preserve_env, "1") == 0)
    {
        drmModeCrtc *current = drmModeGetCrtc(m_fd, m_crtc_id);
        if (current != nullptr)
        {
            preserved = current->mode_valid && current->buffer_id != 0;
            drmModeFreeCrtc(current);
        }
    }

    if (!preserved &&
        drmModeSetCrtc(m_fd, m_crtc_id, m_bufs[0].fb_id, 0, 0,
                       &m_conn_id, 1, &m_mode) != 0)
    {
        drm_fail("set crtc");
        return false;
    }

    m_front = 0;
    m_back = 1;
    LDESK_LOGI("%s %ux%u@%uHz crtc=%u stride=%u dpi=%d rotation=%d double-buffer",
               m_conn_name, m_mode.hdisplay, m_mode.vdisplay, m_mode.vrefresh,
               m_crtc_id, m_bufs[0].pitch, m_dpi, m_rotation);
    return true;
}

lv_display_t *DrmDisplayBackend::create_display()
{
    if (m_bufs[m_back].map == nullptr) return nullptr;

    const size_t draw_size = (size_t)m_width * m_height * 4 / 4;
    m_draw_buf = malloc(draw_size);
    if (m_draw_buf == nullptr)
    {
        LDESK_LOGE("alloc lv draw buffer failed");
        return nullptr;
    }

    m_display = lv_display_create(m_width, m_height);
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

void DrmDisplayBackend::deinit()
{
    if (m_fd >= 0)
    {
        wait_flip();
        destroy_buffer(m_bufs[0]);
        destroy_buffer(m_bufs[1]);
        close(m_fd);
        m_fd = -1;
    }
    free(m_draw_buf);
    free(m_rot_buf);
    m_draw_buf = nullptr;
    m_rot_buf = nullptr;
    m_display = nullptr;
    m_front = 0;
    m_back = 1;
    m_frame_started = false;
}

void DrmDisplayBackend::yield()
{
    if (m_fd >= 0)
    {
        if (drmDropMaster(m_fd) != 0)
        {
            LDESK_LOGW("drmDropMaster failed: %s", strerror(errno));
        }
    }
}

void DrmDisplayBackend::acquire()
{
    if (m_fd >= 0)
    {
        if (drmSetMaster(m_fd) != 0)
        {
            LDESK_LOGE("drmSetMaster failed: %s", strerror(errno));
        }
    }
}

void DrmDisplayBackend::restore()
{
    if (m_fd < 0 || m_bufs[m_front].fb_id == 0) return;
    if (drmModeSetCrtc(m_fd, m_crtc_id, m_bufs[m_front].fb_id, 0, 0,
                       &m_conn_id, 1, &m_mode) != 0)
    {
        drm_fail("restore crtc");
    }
}

bool DrmDisplayBackend::select_connector(const ConfDisplay &conf)
{
    drmModeRes *res = drmModeGetResources(m_fd);
    if (res == nullptr)
    {
        drm_fail("get resources");
        return false;
    }

    drmModeConnector *chosen = nullptr;
    char connected[256] = {};
    for (int idx = 0; idx < res->count_connectors; idx++)
    {
        drmModeConnector *conn = drmModeGetConnector(m_fd, res->connectors[idx]);
        if (conn == nullptr) continue;

        char name[32];
        snprintf(name, sizeof(name), "%s-%u",
                 drmModeGetConnectorTypeName(conn->connector_type),
                 conn->connector_type_id);
        if (conn->connection == DRM_MODE_CONNECTED)
        {
            if (connected[0] != '\0')
                strncat(connected, ",", sizeof(connected) - strlen(connected) - 1);
            strncat(connected, name, sizeof(connected) - strlen(connected) - 1);
        }
        if (conn->connection == DRM_MODE_CONNECTED &&
            strstr(name, conf.device.c_str()) != nullptr)
        {
            chosen = conn;
            m_conn_id = conn->connector_id;
            strncpy(m_conn_name, name, sizeof(m_conn_name) - 1);
            break;
        }
        drmModeFreeConnector(conn);
    }

    if (chosen == nullptr || chosen->count_modes == 0)
    {
        LDESK_LOGE("no connector '%s' (connected: %s)", conf.device.c_str(),
                   connected[0] ? connected : "none");
        drmModeFreeConnector(chosen);
        drmModeFreeResources(res);
        return false;
    }

    drmModeModeInfo *mode = nullptr;
    drmModeModeInfo *preferred = nullptr;
    char modes[256] = {};
    for (int idx = 0; idx < chosen->count_modes; idx++)
    {
        drmModeModeInfo *item = &chosen->modes[idx];
        char entry[32];
        snprintf(entry, sizeof(entry), "%ux%u@%uHz ",
                 item->hdisplay, item->vdisplay, item->vrefresh);
        strncat(modes, entry, sizeof(modes) - strlen(modes) - 1);
        if (item->hdisplay != (uint32_t)conf.width ||
            item->vdisplay != (uint32_t)conf.height)
        {
            continue;
        }
        if (mode == nullptr)
        {
            mode = item;
        }
        if (item->type & DRM_MODE_TYPE_PREFERRED)
        {
            preferred = item;
            break;
        }
    }
    mode = (preferred != nullptr) ? preferred : mode;
    if (mode == nullptr)
    {
        LDESK_LOGE("connector %s has no mode %dx%d (available: %s)",
                   m_conn_name, conf.width, conf.height, modes);
        drmModeFreeConnector(chosen);
        drmModeFreeResources(res);
        return false;
    }

    m_width = mode->hdisplay;
    m_height = mode->vdisplay;
    m_mode = *mode;

    /* Prefer the panel size from config; fall back to EDID when absent. */
    if (conf.diagonal_in > 0.0f)
    {
        const float diag_px = sqrtf((float)m_width * m_width +
                                    (float)m_height * m_height);
        m_dpi = (int)(diag_px / conf.diagonal_in);
    }
    else if (chosen->mmWidth > 0 && chosen->mmHeight > 0)
    {
        const float diag_px = sqrtf((float)m_width * m_width +
                                    (float)m_height * m_height);
        const float diag_mm = sqrtf((float)chosen->mmWidth * chosen->mmWidth +
                                    (float)chosen->mmHeight * chosen->mmHeight);
        m_dpi = (int)(diag_px / (diag_mm / 25.4f));
    }

    drmModeEncoder *enc = (chosen->encoder_id != 0)
                              ? drmModeGetEncoder(m_fd, chosen->encoder_id) : nullptr;
    if (enc == nullptr && chosen->count_encoders > 0)
    {
        enc = drmModeGetEncoder(m_fd, chosen->encoders[0]);
    }
    if (enc != nullptr)
    {
        if (enc->crtc_id != 0)
        {
            m_crtc_id = enc->crtc_id;
        }
        else
        {
            for (int idx = 0; idx < res->count_crtcs; idx++)
            {
                if (enc->possible_crtcs & (1U << idx))
                {
                    m_crtc_id = res->crtcs[idx];
                    break;
                }
            }
        }
        drmModeFreeEncoder(enc);
    }
    if (m_crtc_id == 0 && res->count_crtcs > 0)
    {
        m_crtc_id = res->crtcs[0];
    }

    m_rotation = (conf.rotation / 90) % 4 * 90;
    const bool ok = (m_crtc_id != 0);
    if (!ok) drm_fail("no crtc");

    drmModeFreeConnector(chosen);
    drmModeFreeResources(res);
    return ok;
}

bool DrmDisplayBackend::alloc_buffer(Buffer &buf)
{
    drm_mode_create_dumb req = {};
    req.width = m_width;
    req.height = m_height;
    req.bpp = 32;
    if (drmIoctl(m_fd, DRM_IOCTL_MODE_CREATE_DUMB, &req) != 0)
    {
        drm_fail("create dumb buffer");
        return false;
    }
    buf.handle = req.handle;
    buf.pitch = req.pitch;
    buf.size = req.size;

    drm_mode_map_dumb map_req = {};
    map_req.handle = buf.handle;
    if (drmIoctl(m_fd, DRM_IOCTL_MODE_MAP_DUMB, &map_req) != 0)
    {
        drm_fail("map dumb buffer");
        destroy_buffer(buf);
        return false;
    }
    void *map = mmap(nullptr, buf.size, PROT_READ | PROT_WRITE,
                     MAP_SHARED, m_fd, map_req.offset);
    if (map == MAP_FAILED)
    {
        drm_fail("mmap framebuffer");
        destroy_buffer(buf);
        return false;
    }
    buf.map = map;

    uint32_t handles[4] = { buf.handle, 0, 0, 0 };
    uint32_t pitches[4] = { buf.pitch, 0, 0, 0 };
    uint32_t offsets[4] = { 0, 0, 0, 0 };
    if (drmModeAddFB2(m_fd, m_width, m_height, DRM_FORMAT_XRGB8888,
                      handles, pitches, offsets, &buf.fb_id, 0) != 0)
    {
        drm_fail("add framebuffer");
        destroy_buffer(buf);
        return false;
    }
    /* Avoid a pure-black first frame during boot; the Shell paints over it. */
    uint32_t *pixels = static_cast<uint32_t *>(buf.map);
    const size_t count = buf.size / 4;
    for (size_t i = 0; i < count; i++) pixels[i] = 0x000b0d10U;
    return true;
}

void DrmDisplayBackend::destroy_buffer(Buffer &buf)
{
    if (buf.map != nullptr)
    {
        munmap(buf.map, buf.size);
        buf.map = nullptr;
    }
    if (m_fd >= 0 && buf.fb_id != 0) drmModeRmFB(m_fd, buf.fb_id);
    if (m_fd >= 0 && buf.handle != 0)
    {
        drm_mode_destroy_dumb req = {};
        req.handle = buf.handle;
        drmIoctl(m_fd, DRM_IOCTL_MODE_DESTROY_DUMB, &req);
    }
    buf = Buffer{};
}

void DrmDisplayBackend::on_page_flip(int, unsigned int, unsigned int,
                                     unsigned int, void *data)
{
    static_cast<DrmDisplayBackend *>(data)->m_flip_pending = false;
}

void DrmDisplayBackend::wait_flip()
{
    if (!m_flip_pending) return;

    struct pollfd pfd = {};
    pfd.fd = m_fd;
    pfd.events = POLLIN;
    while (m_flip_pending)
    {
        const int ret = poll(&pfd, 1, 1000);
        if (ret < 0)
        {
            if (errno == EINTR) continue;
            drm_fail("poll page flip");
            break;
        }
        if (ret == 0)
        {
            LDESK_LOGW("page flip timeout, continuing");
            break;
        }
        if (drmHandleEvent(m_fd, &m_event_ctx) != 0)
        {
            drm_fail("handle drm event");
            break;
        }
    }
    m_flip_pending = false;
}

void DrmDisplayBackend::present()
{
    Buffer &buf = m_bufs[m_back];

    /* 同步提交:某些 RK DSI 时序下 legacy page flip 返回成功但不切扫描缓冲,
     * MVP 先用 SetCrtc 保证提交真正生效;双缓冲与帧首整帧拷贝保持不变。 */
    if (drmModeSetCrtc(m_fd, m_crtc_id, buf.fb_id, 0, 0,
                       &m_conn_id, 1, &m_mode) == 0)
    {
        std::swap(m_front, m_back);
        const int rotation_cw = (360 - m_rotation) % 360;
        cast_publish_frame(static_cast<const uint8_t *>(m_bufs[m_front].map),
                           m_width, m_height, (int)m_bufs[m_front].pitch,
                           rotation_cw);
    }
    else
    {
        drm_fail("set crtc");
    }
}

void DrmDisplayBackend::flush_cb(lv_display_t *disp, const lv_area_t *area,
                                 uint8_t *px_map)
{
    static_cast<DrmDisplayBackend *>(lv_display_get_user_data(disp))
        ->flush(disp, area, px_map);
}

void DrmDisplayBackend::flush(lv_display_t *disp, const lv_area_t *area,
                              uint8_t *px_map)
{
    if (!m_frame_started)
    {
        /* 等上一帧 flip 完成,再把 front 整帧复制到 back,
         * 之后只叠加 LVGL 的脏区域,避免 back buffer 残留旧数据 */
        wait_flip();
        const Buffer &front = m_bufs[m_front];
        const Buffer &back = m_bufs[m_back];
        memcpy(back.map, front.map, back.size);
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

    const Buffer &buf = m_bufs[m_back];
    const uint32_t row_bytes = (uint32_t)w * px;
    for (int32_t row = 0; row < h; row++)
    {
        uint8_t *dst = static_cast<uint8_t *>(buf.map) +
                       (uint32_t)(area->y1 + row) * buf.pitch +
                       (uint32_t)area->x1 * px;
        memcpy(dst, px_map + (uint32_t)row * row_bytes, row_bytes);
    }

    if (lv_display_flush_is_last(disp))
    {
        present();
        m_frame_started = false;
    }
    lv_display_flush_ready(disp);
}

} /* namespace ldesk */
