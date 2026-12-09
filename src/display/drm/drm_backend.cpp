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
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <fcntl.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

#if defined(__has_include)
#  if __has_include(<linux/dma-buf.h>)
#    include <linux/dma-buf.h>
#  else
struct dma_buf_sync { uint64_t flags; };
#    define DMA_BUF_SYNC_READ  (1U << 0)
#    define DMA_BUF_SYNC_WRITE (2U << 0)
#    define DMA_BUF_SYNC_START (0U << 2)
#    define DMA_BUF_SYNC_END   (1U << 2)
#    define DMA_BUF_BASE 'b'
#    define DMA_BUF_IOCTL_SYNC _IOW(DMA_BUF_BASE, 0, struct dma_buf_sync)
#  endif
#  if __has_include(<linux/dma-heap.h>)
#    include <linux/dma-heap.h>
#  else
struct dma_heap_allocation_data {
    uint64_t len;
    uint32_t fd;
    uint32_t fd_flags;
    uint64_t heap_flags;
};
#    define DMA_HEAP_IOC_MAGIC 'H'
#    define DMA_HEAP_IOCTL_ALLOC _IOWR(DMA_HEAP_IOC_MAGIC, 0x0, \
                                  struct dma_heap_allocation_data)
#  endif
#else
#  include <linux/dma-buf.h>
#  include <linux/dma-heap.h>
#endif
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

uint64_t now_us()
{
    using namespace std::chrono;
    return (uint64_t)duration_cast<microseconds>(
               steady_clock::now().time_since_epoch()).count();
}

int dma_heap_alloc(size_t size)
{
    const int heap = open("/dev/dma_heap/system", O_RDWR | O_CLOEXEC);
    if (heap < 0)
    {
        LDESK_LOGE("dma-buf: open /dev/dma_heap/system failed: %s",
                   strerror(errno));
        return -1;
    }
    struct dma_heap_allocation_data req = {};
    req.len = size;
    req.fd_flags = O_RDWR | O_CLOEXEC;
    if (ioctl(heap, DMA_HEAP_IOCTL_ALLOC, &req) != 0)
    {
        LDESK_LOGE("dma-buf: DMA_HEAP_IOCTL_ALLOC(%zu) failed: %s", size,
                   strerror(errno));
        close(heap);
        return -1;
    }
    close(heap);
    return (int)req.fd;
}

void dma_sync_cpu_write_end(int fd)
{
    if (fd < 0) return;
    struct dma_buf_sync sync = {};
    sync.flags = DMA_BUF_SYNC_END | DMA_BUF_SYNC_WRITE;
    if (ioctl(fd, DMA_BUF_IOCTL_SYNC, &sync) != 0)
    {
        LDESK_LOGW("dma-buf: sync end write failed: %s", strerror(errno));
    }
}

/* Tile size for the 32-bit display rotation.  LVGL's generic fallback walks
 * source columns and writes each destination row with a stride jump, which is
 * cache-hostile at 800x480.  Rotating 16x16 tiles keeps both the source reads
 * and the destination writes contiguous. */
constexpr int kRotateTile = 16;

bool rotate32_tiled(const uint8_t *src, uint8_t *dst, int32_t sw, int32_t sh,
                    int32_t src_stride, int32_t dst_stride,
                    lv_display_rotation_t rotation)
{
    if (rotation == LV_DISPLAY_ROTATION_180)
    {
        for (int32_t y = 0; y < sh; y++)
        {
            const uint32_t *s = reinterpret_cast<const uint32_t *>(
                src + (size_t)y * src_stride);
            uint32_t *d = reinterpret_cast<uint32_t *>(
                dst + (size_t)(sh - 1 - y) * dst_stride);
            for (int32_t x = 0; x < sw; x++) d[sw - 1 - x] = s[x];
        }
        return true;
    }

    if (rotation != LV_DISPLAY_ROTATION_90 &&
        rotation != LV_DISPLAY_ROTATION_270)
    {
        return false;
    }

    uint32_t tile[kRotateTile][kRotateTile];
    const bool clockwise = rotation == LV_DISPLAY_ROTATION_270;

    for (int32_t ty = 0; ty < sh; ty += kRotateTile)
    {
        const int32_t th = std::min<int32_t>(kRotateTile, sh - ty);
        for (int32_t tx = 0; tx < sw; tx += kRotateTile)
        {
            const int32_t tw = std::min<int32_t>(kRotateTile, sw - tx);
            for (int32_t sy = 0; sy < th; sy++)
            {
                const uint32_t *s = reinterpret_cast<const uint32_t *>(
                    src + (size_t)(ty + sy) * src_stride + (size_t)tx * 4U);
                for (int32_t sx = 0; sx < tw; sx++)
                {
                    if (clockwise)
                        tile[sx][th - 1 - sy] = s[sx];
                    else
                        tile[tw - 1 - sx][sy] = s[sx];
                }
            }

            for (int32_t row = 0; row < tw; row++)
            {
                const int32_t dst_row = clockwise ? (tx + row)
                                                  : (sw - tx - tw + row);
                const int32_t dst_col = clockwise ? (sh - ty - th) : ty;
                uint32_t *d = reinterpret_cast<uint32_t *>(
                    dst + (size_t)dst_row * dst_stride + (size_t)dst_col * 4U);
                memcpy(d, tile[row], (size_t)th * 4U);
            }
        }
    }
    return true;
}

/* The pointer bitmap is deliberately small and is uploaded once; moving it is
 * a single drmModeSetPlane ioctl, independent of LVGL's render cadence. */
constexpr int kCursorW = 11;
constexpr int kCursorH = 16;
constexpr int kCursorPlaneSize = 64;

const char *const kCursorShape[kCursorH] = {
    "#..........", "##.........", "#o#........", "#oo#.......", "#ooo#......",
    "#oooo#.....", "#ooooo#....", "#oooooo#...", "#ooooooo#..", "#oooo####..",
    "#oo#oo#....", "#o#.#oo#...", "##..#oo#...", "#....#oo#..",
    ".....#oo#..", "......##...",
};

void turn_cursor(int rotation, int &w, int &h, int &hotspot_x, int &hotspot_y)
{
    w = kCursorW;
    h = kCursorH;
    hotspot_x = 0;
    hotspot_y = 0;
    switch (rotation)
    {
    case 90:  /* logical -> physical: 90 degrees clockwise */
        w = kCursorH;
        h = kCursorW;
        hotspot_x = kCursorH - 1;
        hotspot_y = 0;
        break;
    case 180:
        hotspot_x = kCursorW - 1;
        hotspot_y = kCursorH - 1;
        break;
    case 270: /* 90 degrees counter-clockwise */
        w = kCursorH;
        h = kCursorW;
        hotspot_x = 0;
        hotspot_y = kCursorW - 1;
        break;
    default:
        break;
    }
}

void draw_cursor_shape(uint32_t *dst, int stride, int rotation)
{
    int out_w = 0, out_h = 0, hotspot_x = 0, hotspot_y = 0;
    turn_cursor(rotation, out_w, out_h, hotspot_x, hotspot_y);
    (void)hotspot_x;
    (void)hotspot_y;
    for (int sy = 0; sy < kCursorH; sy++)
    {
        for (int sx = 0; sx < kCursorW; sx++)
        {
            const char c = kCursorShape[sy][sx];
            if (c == '.') continue;
            const uint32_t pixel = c == '#' ? 0xff000000U : 0xffffffffU;
            int dx = sx;
            int dy = sy;
            switch (rotation)
            {
            case 90:  dx = kCursorH - 1 - sy; dy = sx; break;
            case 180: dx = kCursorW - 1 - sx; dy = kCursorH - 1 - sy; break;
            case 270: dx = sy; dy = kCursorW - 1 - sx; break;
            default: break;
            }
            if (dx >= 0 && dy >= 0 && dx < out_w && dy < out_h)
            {
                dst[(size_t)dy * stride + dx] = pixel;
            }
        }
    }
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
    if (drmSetClientCap(m_fd, DRM_CLIENT_CAP_UNIVERSAL_PLANES, 1) != 0)
    {
        LDESK_LOGW("drm: universal planes unavailable: %s", strerror(errno));
    }
    const char *dma_mode = getenv("LDESK_DMA_BUF");
    m_dma_buf = dma_mode != nullptr && strcmp(dma_mode, "on") == 0;
    LDESK_LOGI("drm: buffers=%s", m_dma_buf ? "dma-buf" : "dumb");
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
    init_cursor_plane();
    const char *rga_mode = getenv("LDESK_RGA");
    const bool rga_required = rga_mode != nullptr &&
                              strcmp(rga_mode, "on") == 0;
    if (rga_required)
    {
        if (!m_rga.init(rga_required))
        {
            LDESK_LOGE("drm: RGA required by config but initialization failed");
            return false;
        }
        LDESK_LOGI("drm: RGA rotation/copy enabled");
    }
    else
    {
        LDESK_LOGI("drm: RGA disabled by config");
    }
    const char *stats = getenv("LDESK_DRM_STATS");
    m_stats_enabled = stats != nullptr && strcmp(stats, "1") == 0;
    LDESK_LOGI("%s %ux%u@%uHz crtc=%u stride=%u dpi=%d rotation=%d double-buffer",
               m_conn_name, m_mode.hdisplay, m_mode.vdisplay, m_mode.vrefresh,
               m_crtc_id, m_bufs[0].pitch, m_dpi, m_rotation);
    if (m_stats_enabled) LDESK_LOGI("drm: stats enabled");
    return true;
}

lv_display_t *DrmDisplayBackend::create_display()
{
    if (m_bufs[m_back].map == nullptr) return nullptr;

    m_draw_size = (size_t)m_width * m_height * 4U;
    if (m_dma_buf)
    {
        m_draw_fd = dma_heap_alloc(m_draw_size);
        if (m_draw_fd < 0) return nullptr;
        m_draw_buf = mmap(nullptr, m_draw_size, PROT_READ | PROT_WRITE,
                          MAP_SHARED, m_draw_fd, 0);
        if (m_draw_buf == MAP_FAILED)
        {
            m_draw_buf = nullptr;
            close(m_draw_fd);
            m_draw_fd = -1;
            LDESK_LOGE("mmap lv dma-buf draw failed");
            return nullptr;
        }
        m_draw_dma = true;
    }
    else
    {
        m_draw_buf = malloc(m_draw_size);
        if (m_draw_buf == nullptr)
        {
            LDESK_LOGE("alloc lv draw buffer failed");
            return nullptr;
        }
    }

    m_display = lv_display_create(m_width, m_height);
    lv_display_set_flush_cb(m_display, flush_cb);
    lv_display_set_buffers(m_display, m_draw_buf, nullptr, m_draw_size,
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
        destroy_cursor_plane();
        destroy_buffer(m_bufs[0]);
        destroy_buffer(m_bufs[1]);
        close(m_fd);
        m_fd = -1;
    }
    if (m_draw_buf != nullptr)
    {
        if (m_draw_dma) munmap(m_draw_buf, m_draw_size);
        else free(m_draw_buf);
    }
    if (m_draw_fd >= 0) close(m_draw_fd);
    m_draw_fd = -1;
    m_draw_dma = false;
    m_draw_buf = nullptr;
    m_draw_size = 0;
    free(m_rot_buf);
    m_rot_buf = nullptr;
    m_rot_cap = 0;
    m_display = nullptr;
    m_front = 0;
    m_back = 1;
    m_flip_pending = false;
    m_page_flip = true;
    m_page_flip_verified = false;
    m_frame_started = false;
    m_damage_valid = false;
    m_damage = {};
}

void DrmDisplayBackend::yield()
{
    if (m_fd >= 0)
    {
        {
            const std::lock_guard<std::mutex> lock(m_cursor_mutex);
            if (m_cursor_plane != 0 && m_cursor_visible)
            {
                drmModeSetPlane(m_fd, m_cursor_plane, m_crtc_id, 0, 0,
                                0, 0, 0, 0, 0, 0, 0, 0);
                m_cursor_visible = false;
                m_cursor_x = -1;
                m_cursor_y = -1;
            }
        }
        wait_flip(300);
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
        const std::lock_guard<std::mutex> lock(m_cursor_mutex);
        if (m_cursor_plane != 0)
        {
            /* Clear a cursor plane left enabled by a crashed app-host. */
            drmModeSetPlane(m_fd, m_cursor_plane, m_crtc_id, 0, 0,
                            0, 0, 0, 0, 0, 0, 0, 0);
        }
        m_cursor_visible = false;
        m_cursor_x = -1;
        m_cursor_y = -1;
    }
}

void DrmDisplayBackend::restore()
{
    if (m_fd < 0 || m_bufs[m_front].fb_id == 0) return;
    wait_flip(300);
    if (drmModeSetCrtc(m_fd, m_crtc_id, m_bufs[m_front].fb_id, 0, 0,
                       &m_conn_id, 1, &m_mode) != 0)
    {
        drm_fail("restore crtc");
    }
}

bool DrmDisplayBackend::init_cursor_plane()
{
    if (m_fd < 0 || m_crtc_index < 0) return false;

    drmModePlaneRes *planes = drmModeGetPlaneResources(m_fd);
    if (planes == nullptr)
    {
        LDESK_LOGW("drm: no hardware cursor (plane resources unavailable)");
        return false;
    }

    /* Only a real cursor plane is safe: the Rockchip overlay plane on this
       panel accepts drmModeSetPlane but does not reliably composite our ARGB
       cursor above the primary plane, leaving the pointer invisible while
       hover still works.  Keep overlay as an explicit debug opt-in. */
    const char *hw_cursor = getenv("LDESK_HW_CURSOR");
    const bool allow_overlay = hw_cursor != nullptr &&
                               strcmp(hw_cursor, "overlay") == 0;
    uint32_t best_plane = 0;
    int best_score = 0;
    bool best_is_cursor = false;
    for (uint32_t i = 0; i < planes->count_planes; i++)
    {
        const uint32_t id = planes->planes[i];
        drmModePlane *plane = drmModeGetPlane(m_fd, id);
        if (plane == nullptr) continue;
        const bool matches_crtc =
            (plane->possible_crtcs & (1U << m_crtc_index)) != 0;
        bool has_argb = false;
        for (uint32_t f = 0; f < plane->count_formats; f++)
        {
            if (plane->formats[f] == DRM_FORMAT_ARGB8888)
            {
                has_argb = true;
                break;
            }
        }

        int score = 0;
        bool is_cursor = false;
        if (matches_crtc && has_argb)
        {
            drmModeObjectProperties *props =
                drmModeObjectGetProperties(m_fd, id, DRM_MODE_OBJECT_PLANE);
            if (props != nullptr)
            {
                for (uint32_t p = 0; p < props->count_props; p++)
                {
                    drmModePropertyRes *prop =
                        drmModeGetProperty(m_fd, props->props[p]);
                    if (prop == nullptr) continue;
                    if (strcmp(prop->name, "type") == 0)
                    {
                        const uint64_t type = props->prop_values[p];
                        if (type == DRM_PLANE_TYPE_CURSOR)
                        {
                            score = 2;
                            is_cursor = true;
                        }
                        else if (type == DRM_PLANE_TYPE_OVERLAY && allow_overlay)
                        {
                            score = 1;
                        }
                    }
                    drmModeFreeProperty(prop);
                }
                drmModeFreeObjectProperties(props);
            }
        }
        drmModeFreePlane(plane);
        if (score > best_score)
        {
            best_score = score;
            best_plane = id;
            best_is_cursor = is_cursor;
        }
    }
    drmModeFreePlaneResources(planes);
    if (best_plane == 0)
    {
        LDESK_LOGW("drm: no hardware cursor plane, using LVGL cursor%s",
                   allow_overlay ? "" : " (overlay disabled)");
        m_cursor_failed = true;
        return false;
    }

    drm_mode_create_dumb req = {};
    req.width = kCursorPlaneSize;
    req.height = kCursorPlaneSize;
    req.bpp = 32;
    if (drmIoctl(m_fd, DRM_IOCTL_MODE_CREATE_DUMB, &req) != 0)
    {
        LDESK_LOGW("drm: cursor buffer alloc failed: %s", strerror(errno));
        m_cursor_failed = true;
        return false;
    }
    m_cursor_handle = req.handle;
    m_cursor_pitch = req.pitch;
    m_cursor_size = req.size;

    drm_mode_map_dumb map_req = {};
    map_req.handle = m_cursor_handle;
    if (drmIoctl(m_fd, DRM_IOCTL_MODE_MAP_DUMB, &map_req) != 0)
    {
        LDESK_LOGW("drm: cursor map failed: %s", strerror(errno));
        destroy_cursor_plane();
        m_cursor_failed = true;
        return false;
    }
    m_cursor_map = mmap(nullptr, m_cursor_size, PROT_READ | PROT_WRITE,
                        MAP_SHARED, m_fd, map_req.offset);
    if (m_cursor_map == MAP_FAILED)
    {
        m_cursor_map = nullptr;
        LDESK_LOGW("drm: cursor mmap failed: %s", strerror(errno));
        destroy_cursor_plane();
        m_cursor_failed = true;
        return false;
    }
    memset(m_cursor_map, 0, m_cursor_size);
    draw_cursor_shape(static_cast<uint32_t *>(m_cursor_map),
                      (int)(m_cursor_pitch / 4), m_rotation);

    uint32_t handles[4] = { m_cursor_handle, 0, 0, 0 };
    uint32_t pitches[4] = { m_cursor_pitch, 0, 0, 0 };
    uint32_t offsets[4] = { 0, 0, 0, 0 };
    if (drmModeAddFB2(m_fd, kCursorPlaneSize, kCursorPlaneSize,
                      DRM_FORMAT_ARGB8888, handles, pitches, offsets,
                      &m_cursor_fb, 0) != 0)
    {
        LDESK_LOGW("drm: cursor framebuffer failed: %s", strerror(errno));
        destroy_cursor_plane();
        m_cursor_failed = true;
        return false;
    }

    m_cursor_plane = best_plane;

    /* An overlay plane may default to no alpha blending.  Explicitly select a
       per-pixel blend mode and full plane alpha so the 64x64 cursor does not
       appear as an opaque black square. */
    drmModeObjectProperties *props =
        drmModeObjectGetProperties(m_fd, m_cursor_plane, DRM_MODE_OBJECT_PLANE);
    if (props != nullptr)
    {
        for (uint32_t p = 0; p < props->count_props; p++)
        {
            drmModePropertyRes *prop =
                drmModeGetProperty(m_fd, props->props[p]);
            if (prop == nullptr) continue;
            if (strcmp(prop->name, "pixel blend mode") == 0 &&
                (prop->flags & DRM_MODE_PROP_ENUM))
            {
                for (int e = 0; e < prop->count_enums; e++)
                {
                    if (strcmp(prop->enums[e].name, "Pre-multiplied") == 0 ||
                        strcmp(prop->enums[e].name, "Coverage") == 0)
                    {
                        m_cursor_blend_prop = prop->prop_id;
                        m_cursor_blend_value = prop->enums[e].value;
                        break;
                    }
                }
            }
            else if (strcmp(prop->name, "alpha") == 0)
            {
                m_cursor_alpha_prop = prop->prop_id;
            }
            else if (strcmp(prop->name, "zpos") == 0 &&
                     prop->count_values >= 2)
            {
                m_cursor_zpos_prop = prop->prop_id;
                m_cursor_zpos_value = prop->values[1];
            }
            drmModeFreeProperty(prop);
        }
        drmModeFreeObjectProperties(props);
    }
    if (m_cursor_blend_prop != 0)
    {
        drmModeObjectSetProperty(m_fd, m_cursor_plane, DRM_MODE_OBJECT_PLANE,
                                 m_cursor_blend_prop, m_cursor_blend_value);
    }
    if (m_cursor_alpha_prop != 0)
    {
        drmModeObjectSetProperty(m_fd, m_cursor_plane, DRM_MODE_OBJECT_PLANE,
                                 m_cursor_alpha_prop, 0xffff);
    }
    if (m_cursor_zpos_prop != 0)
    {
        drmModeObjectSetProperty(m_fd, m_cursor_plane, DRM_MODE_OBJECT_PLANE,
                                 m_cursor_zpos_prop, m_cursor_zpos_value);
    }

    int unused_w = 0, unused_h = 0;
    turn_cursor(m_rotation, unused_w, unused_h, m_cursor_hotspot_x,
                m_cursor_hotspot_y);
    (void)unused_w;
    (void)unused_h;
    LDESK_LOGI("drm: hardware cursor plane %u (%s, %dx%d)",
               m_cursor_plane, best_is_cursor ? "cursor" : "overlay",
               kCursorPlaneSize, kCursorPlaneSize);
    return true;
}

void DrmDisplayBackend::destroy_cursor_plane()
{
    if (m_fd >= 0 && m_cursor_plane != 0)
    {
        drmModeSetPlane(m_fd, m_cursor_plane, m_crtc_id, 0, 0,
                        0, 0, 0, 0, 0, 0, 0, 0);
    }
    m_cursor_visible = false;
    if (m_fd >= 0 && m_cursor_fb != 0)
    {
        drmModeRmFB(m_fd, m_cursor_fb);
        m_cursor_fb = 0;
    }
    if (m_cursor_map != nullptr)
    {
        munmap(m_cursor_map, m_cursor_size);
        m_cursor_map = nullptr;
    }
    if (m_fd >= 0 && m_cursor_handle != 0)
    {
        drm_mode_destroy_dumb req = {};
        req.handle = m_cursor_handle;
        drmIoctl(m_fd, DRM_IOCTL_MODE_DESTROY_DUMB, &req);
        m_cursor_handle = 0;
    }
    m_cursor_plane = 0;
}

bool DrmDisplayBackend::set_cursor(int x, int y, bool visible)
{
    if (m_fd < 0 || m_cursor_plane == 0 || m_cursor_failed) return false;

    const std::lock_guard<std::mutex> lock(m_cursor_mutex);
    if (!visible)
    {
        if (!m_cursor_visible) return true;
        if (drmModeSetPlane(m_fd, m_cursor_plane, m_crtc_id, 0, 0,
                            0, 0, 0, 0, 0, 0, 0, 0) != 0)
        {
            return false;
        }
        m_cursor_visible = false;
        m_cursor_x = -1;
        m_cursor_y = -1;
        return true;
    }

    if (m_cursor_visible && x == m_cursor_x && y == m_cursor_y)
    {
        return true;
    }

    int px = x;
    int py = y;
    switch (m_rotation)
    {
    case 90:  px = m_width - 1 - y; py = x; break;
    case 180: px = m_width - 1 - x; py = m_height - 1 - y; break;
    case 270: px = y; py = m_height - 1 - x; break;
    default: break;
    }

    int crtc_x = px - m_cursor_hotspot_x;
    int crtc_y = py - m_cursor_hotspot_y;
    int rc = drmModeSetPlane(m_fd, m_cursor_plane, m_crtc_id, m_cursor_fb, 0,
                             crtc_x, crtc_y, kCursorPlaneSize, kCursorPlaneSize,
                             0, 0, kCursorPlaneSize << 16,
                             kCursorPlaneSize << 16);
    if (rc != 0)
    {
        /* Some drivers reject a plane that extends past the CRTC edge; retry
           with the bitmap fully on-screen before giving up. */
        const int max_x = std::max(0, m_width - kCursorPlaneSize);
        const int max_y = std::max(0, m_height - kCursorPlaneSize);
        crtc_x = std::clamp(crtc_x, 0, max_x);
        crtc_y = std::clamp(crtc_y, 0, max_y);
        rc = drmModeSetPlane(m_fd, m_cursor_plane, m_crtc_id, m_cursor_fb, 0,
                             crtc_x, crtc_y, kCursorPlaneSize, kCursorPlaneSize,
                             0, 0, kCursorPlaneSize << 16,
                             kCursorPlaneSize << 16);
    }
    if (rc != 0)
    {
        LDESK_LOGW("drm: hardware cursor update failed: %s", strerror(errno));
        m_cursor_failed = true;
        m_cursor_plane = 0;
        return false;
    }
    m_cursor_visible = true;
    m_cursor_x = x;
    m_cursor_y = y;
    return true;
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
    char modes[512] = {};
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
        /* Prefer the highest refresh for the configured resolution instead
           of blindly taking the first/preferred timing. */
        if (mode == nullptr || item->vrefresh > mode->vrefresh)
        {
            mode = item;
        }
    }
    LDESK_LOGI("drm: connector %s modes: %s", m_conn_name, modes);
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
    LDESK_LOGI("drm: selected mode %ux%u@%uHz", m_mode.hdisplay,
               m_mode.vdisplay, m_mode.vrefresh);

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
    m_crtc_index = -1;
    for (int idx = 0; idx < res->count_crtcs; idx++)
    {
        if (res->crtcs[idx] == m_crtc_id)
        {
            m_crtc_index = idx;
            break;
        }
    }

    drmModeFreeConnector(chosen);
    drmModeFreeResources(res);
    return ok;
}

bool DrmDisplayBackend::alloc_buffer(Buffer &buf)
{
    const size_t bytes = (size_t)m_width * m_height * 4U;
    if (m_dma_buf)
    {
        buf.dma = true;
        buf.dma_fd = dma_heap_alloc(bytes);
        if (buf.dma_fd < 0) return false;
        buf.size = (uint32_t)bytes;
        buf.pitch = (uint32_t)m_width * 4U;
        buf.map = mmap(nullptr, bytes, PROT_READ | PROT_WRITE, MAP_SHARED,
                       buf.dma_fd, 0);
        if (buf.map == MAP_FAILED)
        {
            buf.map = nullptr;
            drm_fail("mmap dma-buf scanout");
            destroy_buffer(buf);
            return false;
        }
        if (drmPrimeFDToHandle(m_fd, buf.dma_fd, &buf.handle) != 0)
        {
            drm_fail("drmPrimeFDToHandle");
            destroy_buffer(buf);
            return false;
        }
        uint32_t handles[4] = { buf.handle, 0, 0, 0 };
        uint32_t pitches[4] = { buf.pitch, 0, 0, 0 };
        uint32_t offsets[4] = { 0, 0, 0, 0 };
        if (drmModeAddFB2(m_fd, m_width, m_height, DRM_FORMAT_XRGB8888,
                          handles, pitches, offsets, &buf.fb_id, 0) != 0)
        {
            drm_fail("add dma-buf framebuffer");
            destroy_buffer(buf);
            return false;
        }
    }
    else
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
    }

    /* Avoid a pure-black first frame during boot; the Shell paints over it. */
    uint32_t *pixels = static_cast<uint32_t *>(buf.map);
    const size_t count = buf.size / 4;
    for (size_t i = 0; i < count; i++) pixels[i] = 0x000b0d10U;
    if (buf.dma) dma_sync_cpu_write_end(buf.dma_fd);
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
    if (buf.dma)
    {
        if (m_fd >= 0 && buf.handle != 0) drmCloseBufferHandle(m_fd, buf.handle);
        if (buf.dma_fd >= 0) close(buf.dma_fd);
    }
    else if (m_fd >= 0 && buf.handle != 0)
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

bool DrmDisplayBackend::wait_flip(int timeout_ms)
{
    if (!m_flip_pending) return true;

    struct pollfd pfd = {};
    pfd.fd = m_fd;
    pfd.events = POLLIN;
    while (m_flip_pending)
    {
        const int ret = poll(&pfd, 1, timeout_ms);
        if (ret < 0)
        {
            if (errno == EINTR) continue;
            drm_fail("poll page flip");
            return false;
        }
        if (ret == 0)
        {
            LDESK_LOGW("page flip timeout after %dms", timeout_ms);
            return false;
        }
        if (drmHandleEvent(m_fd, &m_event_ctx) != 0)
        {
            drm_fail("handle drm event");
            return false;
        }
    }
    return true;
}

bool DrmDisplayBackend::force_front_scanout()
{
    /* A pending flip may never have reached the panel.  Re-assert the front
       buffer so the back buffer is safe to reuse, then fall back to SetCrtc
       for the rest of the session. */
    if (drmModeSetCrtc(m_fd, m_crtc_id, m_bufs[m_front].fb_id, 0, 0,
                       &m_conn_id, 1, &m_mode) != 0)
    {
        drm_fail("set crtc (recover pending flip)");
        return false;
    }
    m_flip_pending = false;
    m_page_flip = false;
    return true;
}

void DrmDisplayBackend::present()
{
    const uint64_t present_start = m_stats_enabled ? now_us() : 0;
    Buffer &buf = m_bufs[m_back];
    bool submitted = false;

    if (m_page_flip)
    {
        if (drmModePageFlip(m_fd, m_crtc_id, buf.fb_id,
                            DRM_MODE_PAGE_FLIP_EVENT, this) == 0)
        {
            m_flip_pending = true;
            /* Verify the first flip actually reaches the CRTC.  Some RK DSI
               configurations accept the ioctl without switching scanout.
               Once verified, later flips stay asynchronous so rendering the
               next frame overlaps the current scanout. */
            if (!m_page_flip_verified)
            {
                if (wait_flip(300))
                {
                    drmModeCrtc *current = drmModeGetCrtc(m_fd, m_crtc_id);
                    const uint32_t crtc_fb = current != nullptr
                                                 ? current->buffer_id : 0;
                    const bool switched = crtc_fb == buf.fb_id;
                    if (current != nullptr) drmModeFreeCrtc(current);
                    if (switched)
                    {
                        m_page_flip_verified = true;
                        submitted = true;
                        LDESK_LOGI("drm: page flip verified (fb=%u)", buf.fb_id);
                    }
                    else
                    {
                        LDESK_LOGW("drm: page flip did not switch (crtc fb=%u, "
                                   "wanted %u), using SetCrtc",
                                   crtc_fb, buf.fb_id);
                        m_page_flip = false;
                    }
                }
                else
                {
                    LDESK_LOGW("drm: page flip was not confirmed, using SetCrtc");
                    m_page_flip = false;
                }
            }
            else
            {
                submitted = true;
            }
        }
        else
        {
            LDESK_LOGW("drm: page flip unavailable, using SetCrtc");
            m_page_flip = false;
        }
    }

    if (!submitted)
    {
        if (m_flip_pending && !force_front_scanout()) return;
        if (drmModeSetCrtc(m_fd, m_crtc_id, buf.fb_id, 0, 0,
                           &m_conn_id, 1, &m_mode) != 0)
        {
            drm_fail("set crtc");
            /* The back buffer already holds this frame; do not copy the old
               front damage over it on the next flush. */
            m_damage_valid = false;
            return;
        }
        submitted = true;
    }

    if (submitted)
    {
        std::swap(m_front, m_back);
        const int rotation_cw = (360 - m_rotation) % 360;
        cast_publish_frame(static_cast<const uint8_t *>(m_bufs[m_front].map),
                           m_width, m_height, (int)m_bufs[m_front].pitch,
                           rotation_cw);
    }

    if (m_stats_enabled && submitted)
    {
        const uint64_t now = now_us();
        const uint64_t now_ms = now / 1000ULL;
        if (m_stats_last_present_ms != 0)
            m_stats_interval_ms += now_ms - m_stats_last_present_ms;
        m_stats_last_present_ms = now_ms;
        m_stats_present_us += now - present_start;
        m_stats_frames++;
        if (m_stats_frames >= 120)
        {
            const double secs = (double)m_stats_interval_ms / 1000.0;
            const double frames = m_stats_frames > 1 ? m_stats_frames - 1 : 1;
            const double fps = secs > 0.0 ? frames / secs : 0.0;
            const double frame_ms = secs > 0.0 ? secs * 1000.0 / frames : 0.0;
            const double flush_ms = m_stats_flush_calls > 0
                ? (double)m_stats_flush_us / (1000.0 * m_stats_flush_calls) : 0.0;
            const double present_ms = (double)m_stats_present_us /
                                      (1000.0 * m_stats_frames);
            LDESK_LOGI("drm: stats fps=%.1f frame=%.2fms flush=%.2fms/%llu "
                       "present=%.2fms flip=%d rga=%llu",
                       fps, frame_ms, flush_ms,
                       (unsigned long long)m_stats_flush_calls, present_ms,
                       m_page_flip ? 1 : 0,
                       (unsigned long long)m_stats_rga_calls);
            m_stats_frames = 0;
            m_stats_interval_ms = 0;
            m_stats_last_present_ms = 0;
            m_stats_flush_us = 0;
            m_stats_flush_calls = 0;
            m_stats_present_us = 0;
            m_stats_rga_calls = 0;
        }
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
    if (!m_frame_started && m_draw_dma && m_rga.available())
    {
        /* LVGL has finished writing this frame through the CPU mmap. */
        dma_sync_cpu_write_end(m_draw_fd);
    }

    if (!m_frame_started)
    {
        /* 等上一帧 flip 完成,再把上一帧的脏区域从 front 同步到 back。
           LVGL 只重绘脏区,整帧 memcpy 会白白复制 1.5MB/帧。
           present() 在验证成功后不再阻塞,这里等待同时把渲染与扫描错开。 */
        if (!wait_flip(500))
        {
            LDESK_LOGW("drm: pending flip stuck, recovering with SetCrtc");
            force_front_scanout();
        }
        const Buffer &front = m_bufs[m_front];
        Buffer &back = m_bufs[m_back];
        bool copied_damage = false;
        if (m_damage_valid)
        {
            int32_t x1 = std::max<int32_t>(m_damage.x1, 0);
            int32_t y1 = std::max<int32_t>(m_damage.y1, 0);
            int32_t x2 = std::min<int32_t>(m_damage.x2, m_width - 1);
            int32_t y2 = std::min<int32_t>(m_damage.y2, m_height - 1);
            if (x1 <= x2 && y1 <= y2)
            {
                const size_t row_bytes = (size_t)(x2 - x1 + 1) * 4U;
                for (int32_t y = y1; y <= y2; y++)
                {
                    memcpy(static_cast<uint8_t *>(back.map) +
                               (size_t)y * back.pitch + (size_t)x1 * 4U,
                           static_cast<const uint8_t *>(front.map) +
                               (size_t)y * front.pitch + (size_t)x1 * 4U,
                           row_bytes);
                }
                copied_damage = true;
            }
        }
        if (copied_damage && back.dma) dma_sync_cpu_write_end(back.dma_fd);
        m_damage_valid = false;
        m_frame_started = true;
    }

    const uint64_t flush_start = m_stats_enabled ? now_us() : 0;
    const lv_display_rotation_t rot = lv_display_get_rotation(disp);
    const lv_color_format_t fmt = lv_display_get_color_format(disp);
    int32_t w = lv_area_get_width(area);
    int32_t h = lv_area_get_height(area);
    const uint32_t px = lv_color_format_get_size(fmt);
    const uint32_t src_stride = lv_draw_buf_width_to_stride(w, fmt);

    lv_area_t physical_area = *area;
    if (rot != LV_DISPLAY_ROTATION_0)
    {
        lv_display_rotate_area(disp, &physical_area);
        area = &physical_area;
    }

    const Buffer &buf = m_bufs[m_back];
    const bool draw_fd_source = m_draw_dma && buf.dma &&
                                px_map == m_draw_buf &&
                                src_stride == (uint32_t)w * 4U;
    bool written = false;
    bool cpu_wrote = false;
    if (rot != LV_DISPLAY_ROTATION_0)
    {
        /* Rotate straight into the back buffer: the old path rotated into a
           temporary and then copied the same pixels again. */
        const bool fast32 = fmt == LV_COLOR_FORMAT_ARGB8888 ||
                            fmt == LV_COLOR_FORMAT_XRGB8888;
        if (fast32)
        {
            uint8_t *dst = static_cast<uint8_t *>(buf.map) +
                           (size_t)area->y1 * buf.pitch +
                           (size_t)area->x1 * 4U;
            if (m_rga.available())
            {
                if (draw_fd_source)
                    written = m_rga.rotate_fd(m_draw_fd, w, h, (int)src_stride,
                                              buf.dma_fd, (int)buf.pitch,
                                              (int)rot);
                else if (buf.dma)
                    written = m_rga.rotate_to_fd(px_map, w, h, (int)src_stride,
                                                 buf.dma_fd, (int)buf.pitch,
                                                 (int)rot);
                else
                    written = m_rga.rotate(px_map, w, h, (int)src_stride, dst,
                                           (int)buf.pitch, (int)rot);
                if (written) m_stats_rga_calls++;
            }
            if (!written)
            {
                written = rotate32_tiled(px_map, dst, w, h,
                                         (int32_t)src_stride,
                                         (int32_t)buf.pitch, rot);
                if (written) cpu_wrote = true;
            }
        }
        if (!written)
        {
            const size_t size = (size_t)w * h * px;
            if (size > m_rot_cap)
            {
                void *rotated = realloc(m_rot_buf, size);
                if (rotated == nullptr)
                {
                    LDESK_LOGE("alloc rotation buffer failed");
                    lv_display_flush_ready(disp);
                    return;
                }
                m_rot_buf = rotated;
                m_rot_cap = size;
            }
            const uint32_t dst_stride = lv_draw_buf_width_to_stride(h, fmt);
            lv_draw_sw_rotate(px_map, m_rot_buf, w, h, src_stride, dst_stride,
                              rot, fmt);
            px_map = static_cast<uint8_t *>(m_rot_buf);
            const int32_t tmp = w;
            w = h;
            h = tmp;
        }
    }

    if (!written && px == 4 && m_rga.available())
    {
        uint8_t *dst = static_cast<uint8_t *>(buf.map) +
                       (size_t)area->y1 * buf.pitch +
                       (size_t)area->x1 * 4U;
        if (draw_fd_source)
            written = m_rga.copy_fd(m_draw_fd, w, h, (int)src_stride,
                                    buf.dma_fd, (int)buf.pitch);
        else if (buf.dma)
            written = m_rga.copy_to_fd(px_map, w, h, (int)src_stride,
                                       buf.dma_fd, (int)buf.pitch);
        else
            written = m_rga.copy(px_map, w, h, (int)src_stride, dst,
                                 (int)buf.pitch);
        if (written) m_stats_rga_calls++;
    }

    if (!written)
    {
        const uint32_t row_bytes = (uint32_t)w * px;
        for (int32_t row = 0; row < h; row++)
        {
            uint8_t *dst = static_cast<uint8_t *>(buf.map) +
                           (uint32_t)(area->y1 + row) * buf.pitch +
                           (uint32_t)area->x1 * px;
            memcpy(dst, px_map + (uint32_t)row * row_bytes, row_bytes);
        }
        cpu_wrote = true;
    }

    if (cpu_wrote && buf.dma) dma_sync_cpu_write_end(buf.dma_fd);

    if (!m_damage_valid)
    {
        m_damage = *area;
        m_damage_valid = true;
    }
    else
    {
        m_damage.x1 = std::min(m_damage.x1, area->x1);
        m_damage.y1 = std::min(m_damage.y1, area->y1);
        m_damage.x2 = std::max(m_damage.x2, area->x2);
        m_damage.y2 = std::max(m_damage.y2, area->y2);
    }

    if (lv_display_flush_is_last(disp))
    {
        present();
        m_frame_started = false;
    }
    if (m_stats_enabled)
    {
        m_stats_flush_us += now_us() - flush_start;
        m_stats_flush_calls++;
    }
    lv_display_flush_ready(disp);
}

} /* namespace ldesk */
