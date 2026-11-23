/**
 * @file    drm_backend.cpp
 * @brief   DRM/KMS 显示后端实现
 * @note    M1 使用 dumb buffer 单缓冲,flush 直接 memcpy 到映射显存;
 *          RK3588S 后续接入 RGA 与双缓冲 page flip
 * @version 0.1.0
 * @date    2026-11-23
 */
#include "drm_backend.h"
#include "core/conf.h"
#include "core/log.h"

#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>

#include <drm_fourcc.h>

namespace ldesk
{

namespace
{

/**
 * @brief  打印后端失败原因
 */
void drm_fail(const char *what)
{
    LDESK_LOGE("%s failed: %s", what, strerror(errno));
}

} /* namespace */

DrmBackend::DrmBackend() = default;

DrmBackend::~DrmBackend()
{
    deinit();
}

bool DrmBackend::pick_connector(const ConfDisplay &conf)
{
    drmModeRes *res = drmModeGetResources(m_fd);
    if (res == nullptr)
    {
        drm_fail("get resources");
        return false;
    }

    drmModeConnector *chosen = nullptr;
    std::string conn_list;  /* 已连接 connector 清单,失败时用于诊断 */
    for (int idx = 0; idx < res->count_connectors; idx++)
    {
        drmModeConnector *conn = drmModeGetConnector(m_fd, res->connectors[idx]);
        if (conn == nullptr)
        {
            continue;
        }

        /* libdrm 无 name 成员,按 type+id 拼出 "DSI-1" 形式 */
        char conn_name[32];
        snprintf(conn_name, sizeof(conn_name), "%s-%u",
                 drmModeGetConnectorTypeName(conn->connector_type),
                 conn->connector_type_id);

        if (conn->connection == DRM_MODE_CONNECTED)
        {
            if (!conn_list.empty())
            {
                conn_list += ",";
            }
            conn_list += conn_name;
        }

        bool name_match = conf.connector.empty() ||
                          strstr(conn_name, conf.connector.c_str()) != nullptr;
        if (conn->connection == DRM_MODE_CONNECTED && name_match)
        {
            chosen = conn;
            m_conn_id = conn->connector_id;
            strncpy(m_conn_name, conn_name, sizeof(m_conn_name) - 1);
            break;
        }
        drmModeFreeConnector(conn);
    }

    if (chosen != nullptr && chosen->count_modes > 0)
    {
        /* 优先用 preferred mode;配置指定了宽高则匹配之 */
        drmModeModeInfo *mode = &chosen->modes[0];
        for (int idx = 0; idx < chosen->count_modes; idx++)
        {
            drmModeModeInfo *item = &chosen->modes[idx];
            if (item->type & DRM_MODE_TYPE_PREFERRED)
            {
                mode = item;
            }
            if (conf.width != 0 && conf.height != 0 &&
                item->hdisplay == (uint32_t)conf.width &&
                item->vdisplay == (uint32_t)conf.height)
            {
                mode = item;
                break;
            }
        }

        m_width = mode->hdisplay;
        m_height = mode->vdisplay;
        m_mode = *mode;

        /* 由 EDID 物理尺寸计算 dpi;invalid 时保持 0(auto 失败) */
        if (conf.dpi == 0 && chosen->mmWidth > 0 && chosen->mmHeight > 0)
        {
            float diag_px = sqrtf((float)m_width * m_width + (float)m_height * m_height);
            float diag_mm = sqrtf((float)chosen->mmWidth * chosen->mmWidth +
                                  (float)chosen->mmHeight * chosen->mmHeight);
            m_dpi = (int)(diag_px / (diag_mm / 25.4f));
        }
        else if (conf.dpi != 0)
        {
            m_dpi = conf.dpi;
        }

        /* 选 CRTC:优先 encoder 当前绑定;否则按 possible_crtcs 位图配对
         * RK3588 的 CRTC(VideoPort) 与 connector 有配对约束,不能盲取 crtcs[0] */
        drmModeEncoder *enc = (chosen->encoder_id != 0) ?
                                  drmModeGetEncoder(m_fd, chosen->encoder_id) : nullptr;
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
    }

    m_rotation = (conf.rotation / 90) % 4 * 90;

    bool ok = (chosen != nullptr && chosen->count_modes > 0 && m_crtc_id != 0);
    if (!ok)
    {
        if (chosen == nullptr)
        {
            LDESK_LOGE("no connected connector matching '%s' (connected: %s)",
                        conf.connector.c_str(),
                        conn_list.empty() ? "none" : conn_list.c_str());
        }
        else if (chosen->count_modes == 0)
        {
            LDESK_LOGE("connector %s has no mode", m_conn_name);
        }
        else
        {
            drm_fail("no crtc");
        }
    }

    drmModeFreeConnector(chosen);
    drmModeFreeResources(res);
    return ok;
}

bool DrmBackend::init(const ConfDisplay &conf)
{
    m_fd = open("/dev/dri/card0", O_RDWR | O_CLOEXEC);
    if (m_fd < 0)
    {
        drm_fail("open /dev/dri/card0");
        return false;
    }

    if (!pick_connector(conf))
    {
        return false;
    }

    /* 创建 dumb buffer */
    drm_mode_create_dumb create_req = {};
    create_req.width = m_width;
    create_req.height = m_height;
    create_req.bpp = 32;
    if (drmIoctl(m_fd, DRM_IOCTL_MODE_CREATE_DUMB, &create_req) != 0)
    {
        drm_fail("create dumb buffer");
        return false;
    }
    m_handle = create_req.handle;
    m_stride = create_req.pitch;
    m_size = create_req.size;

    drm_mode_map_dumb map_req = {};
    map_req.handle = m_handle;
    if (drmIoctl(m_fd, DRM_IOCTL_MODE_MAP_DUMB, &map_req) != 0)
    {
        drm_fail("map dumb buffer");
        return false;
    }
    m_map = mmap(nullptr, m_size, PROT_READ | PROT_WRITE, MAP_SHARED, m_fd, map_req.offset);
    if (m_map == MAP_FAILED)
    {
        drm_fail("mmap framebuffer");
        m_map = nullptr;
        return false;
    }

    uint32_t handles[4] = { m_handle, 0, 0, 0 };
    uint32_t pitches[4] = { m_stride, 0, 0, 0 };
    uint32_t offsets[4] = { 0, 0, 0, 0 };
    if (drmModeAddFB2(m_fd, m_width, m_height, DRM_FORMAT_XRGB8888,
                      handles, pitches, offsets, &m_fb_id, 0) != 0)
    {
        drm_fail("add framebuffer");
        return false;
    }

    if (drmModeSetCrtc(m_fd, m_crtc_id, m_fb_id, 0, 0,
                       &m_conn_id, 1, &m_mode) != 0)
    {
        drm_fail("set crtc");
        return false;
    }

    LDESK_LOGI("%s %ux%u@%uHz crtc=%u stride=%u dpi=%d rotation=%d",
               m_conn_name, m_mode.hdisplay, m_mode.vdisplay,
               m_mode.vrefresh, m_crtc_id, m_stride, m_dpi, m_rotation);
    return true;
}

lv_display_t *DrmBackend::create_lv_display()
{
    if (m_map == nullptr)
    {
        return nullptr;
    }

    /* 绘制缓冲为屏幕 1/4 尺寸,LVGL 分块渲染后拷入显存 */
    const size_t draw_size = m_width * m_height * 4 / 4;
    m_draw_buf = malloc(draw_size);
    m_lv_disp = lv_display_create(m_width, m_height);
    lv_display_set_flush_cb(m_lv_disp, [](lv_display_t *disp, const lv_area_t *area, uint8_t *px_map)
    {
        /* LVGL9 分块模式不代做旋转,按官方 fbdev 驱动约定:
         * 像素旋转 + 区域坐标旋转,再按物理坐标写入显存。
         * TODO(M4): RK3588S 上换 RGA blit,或探测 plane 扫描输出硬件旋转 */
        auto *self = static_cast<DrmBackend *>(lv_display_get_user_data(disp));
        const lv_display_rotation_t rot = lv_display_get_rotation(disp);

        int32_t w = lv_area_get_width(area);
        int32_t h = lv_area_get_height(area);
        const uint32_t px = lv_color_format_get_size(lv_display_get_color_format(disp));
        const uint32_t src_stride = lv_draw_buf_width_to_stride(w, lv_display_get_color_format(disp));

        if (rot != LV_DISPLAY_ROTATION_0)
        {
            /* 旋转像素缓冲 */
            const size_t buf_size = (size_t)w * h * px;
            self->m_rot_buf = realloc(self->m_rot_buf, buf_size);
            const uint32_t dst_stride = lv_draw_buf_width_to_stride(h, lv_display_get_color_format(disp));
            lv_draw_sw_rotate(px_map, self->m_rot_buf, w, h,
                              src_stride, dst_stride, rot, lv_display_get_color_format(disp));
            px_map = (uint8_t *)self->m_rot_buf;

            /* 旋转区域坐标,并交换宽高 */
            lv_area_t dst_area = *area;
            lv_display_rotate_area(disp, &dst_area);
            area = &dst_area;
            const int32_t tmp = w;
            w = h;
            h = tmp;
        }

        const uint32_t row_bytes = (uint32_t)w * px;
        for (int32_t row = 0; row < h; row++)
        {
            uint8_t *dst = (uint8_t *)self->m_map +
                           ((uint32_t)(area->y1 + row) * self->m_stride) +
                           ((uint32_t)area->x1 * px);
            memcpy(dst, px_map + (uint32_t)row * row_bytes, row_bytes);
        }
        lv_display_flush_ready(disp);
    });
    lv_display_set_buffers(m_lv_disp, m_draw_buf, nullptr, draw_size,
                            LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_user_data(m_lv_disp, this);

    /* conf 的 rotation 为用户视角顺时针角度;LVGL 枚举方向相反,90/270 互换映射 */
    switch (m_rotation)
    {
    case 90:  lv_display_set_rotation(m_lv_disp, LV_DISPLAY_ROTATION_270); break;
    case 180: lv_display_set_rotation(m_lv_disp, LV_DISPLAY_ROTATION_180); break;
    case 270: lv_display_set_rotation(m_lv_disp, LV_DISPLAY_ROTATION_90);  break;
    default:  break;
    }
    return m_lv_disp;
}

void DrmBackend::deinit()
{
    if (m_fd >= 0)
    {
        if (m_map != nullptr)
        {
            munmap(m_map, m_size);
            m_map = nullptr;
        }
        if (m_fb_id != 0)
        {
            drmModeRmFB(m_fd, m_fb_id);
            m_fb_id = 0;
        }
        if (m_handle != 0)
        {
            drm_mode_destroy_dumb destroy_req = { .handle = m_handle };
            drmIoctl(m_fd, DRM_IOCTL_MODE_DESTROY_DUMB, &destroy_req);
            m_handle = 0;
        }
        close(m_fd);
        m_fd = -1;
    }
    if (m_draw_buf != nullptr)
    {
        free(m_draw_buf);
        m_draw_buf = nullptr;
    }
    if (m_rot_buf != nullptr)
    {
        free(m_rot_buf);
        m_rot_buf = nullptr;
    }
}

} /* namespace ldesk */
