/**
 * @file    sim_display_backend.cpp
 * @brief   In-memory display backend used by the app-host simulation build
 */
#include <ldesk/display/sim_display_backend.h>
#include <ldesk/core/conf.h>
#include <ldesk/core/log.h>

#include <algorithm>

namespace ldesk
{

bool SimDisplayBackend::init(const ConfDisplay &conf)
{
    m_physical_w = conf.width > 0 ? conf.width : 800;
    m_physical_h = conf.height > 0 ? conf.height : 480;
    m_rotation = ((conf.rotation % 360) + 360) % 360;
    const bool swapped = m_rotation == 90 || m_rotation == 270;
    m_logical_w = swapped ? m_physical_h : m_physical_w;
    m_logical_h = swapped ? m_physical_w : m_physical_h;
    LDESK_LOGI("sim display: physical=%dx%d rotation=%d logical=%dx%d",
               m_physical_w, m_physical_h, m_rotation, m_logical_w, m_logical_h);
    return true;
}

void SimDisplayBackend::flush_cb(lv_display_t *disp, const lv_area_t *,
                                 uint8_t *)
{
    lv_display_flush_ready(disp);
}

lv_display_t *SimDisplayBackend::create_display()
{
    m_disp = lv_display_create(m_physical_w, m_physical_h);
    if (m_disp == nullptr) return nullptr;
    lv_display_set_color_format(m_disp, LV_COLOR_FORMAT_ARGB8888);
    lv_display_set_flush_cb(m_disp, flush_cb);
    /* Match the DRM backend: quarter-screen partial buffer plus the same
       rotation compensation, so render paths are comparable. */
    const size_t draw_size = (size_t)m_physical_w * m_physical_h * 4 / 4;
    m_draw_buf.assign(draw_size, 0);
    lv_display_set_buffers(m_disp, m_draw_buf.data(), nullptr, m_draw_buf.size(),
                           LV_DISPLAY_RENDER_MODE_PARTIAL);
    switch (m_rotation)
    {
    case 90: lv_display_set_rotation(m_disp, LV_DISPLAY_ROTATION_270); break;
    case 180: lv_display_set_rotation(m_disp, LV_DISPLAY_ROTATION_180); break;
    case 270: lv_display_set_rotation(m_disp, LV_DISPLAY_ROTATION_90); break;
    default: break;
    }
    return m_disp;
}

void SimDisplayBackend::deinit()
{
    m_disp = nullptr;
    m_draw_buf.clear();
}

} /* namespace ldesk */
