/**
 * @file    drm_backend.h
 * @brief   DRM/KMS 显示后端
 * @note    对象自己持有资源,析构自动释放。
 */
#ifndef LDESK_DISPLAY_DRM_BACKEND_H
#define LDESK_DISPLAY_DRM_BACKEND_H

#include <ldesk/display/display_backend.h>
#include <ldesk/accel/rga_blitter.h>

#include <cstdint>
#include <mutex>

extern "C" {
#include <xf86drm.h>
#include <xf86drmMode.h>
}

namespace ldesk
{

/**
 * @brief DRM/KMS 后端:双 dumb buffer + page flip
 */
class DrmDisplayBackend final : public IDisplayBackend
{
public:
    DrmDisplayBackend() = default;
    ~DrmDisplayBackend() override { deinit(); }

    DrmDisplayBackend(const DrmDisplayBackend &) = delete;
    DrmDisplayBackend &operator=(const DrmDisplayBackend &) = delete;

    bool init(const ConfDisplay &conf) override;
    lv_display_t *create_display() override;
    int width() const override { return m_width; }
    int height() const override { return m_height; }
    int dpi() const override { return m_dpi; }
    void deinit() override;
    void yield() override;
    void acquire() override;
    void restore() override;
    bool set_cursor(int x, int y, bool visible) override;

private:
    struct Buffer
    {
        uint32_t handle = 0;
        uint32_t fb_id = 0;
        uint32_t pitch = 0;
        uint32_t size = 0;
        void *map = nullptr;
        int dma_fd = -1;
        bool dma = false;
    };

    bool select_connector(const ConfDisplay &conf);
    bool init_cursor_plane();
    void destroy_cursor_plane();
    bool alloc_buffer(Buffer &buf);
    void destroy_buffer(Buffer &buf);
    bool wait_flip(int timeout_ms = 1000);
    bool force_front_scanout();
    void present();
    void flush(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map);
    static void on_page_flip(int fd, unsigned int frame, unsigned int sec,
                             unsigned int usec, void *data);
    static void flush_cb(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map);

    int m_fd = -1;
    uint32_t m_crtc_id = 0;
    uint32_t m_conn_id = 0;
    int m_crtc_index = -1;

    Buffer m_bufs[2];
    int m_front = 0;
    int m_back = 1;
    bool m_flip_pending = false;
    bool m_page_flip = true;
    bool m_page_flip_verified = false;
    bool m_frame_started = false;
    bool m_damage_valid = false;
    lv_area_t m_damage = {};

    bool m_stats_enabled = false;
    uint64_t m_stats_last_present_ms = 0;
    uint64_t m_stats_interval_ms = 0;
    uint64_t m_stats_flush_us = 0;
    uint64_t m_stats_flush_calls = 0;
    uint64_t m_stats_present_us = 0;
    uint64_t m_stats_rga_calls = 0;
    uint32_t m_stats_frames = 0;

    int m_width = 0;
    int m_height = 0;
    int m_dpi = 0;
    int m_rotation = 0;
    char m_conn_name[32] = {};
    drmModeModeInfo m_mode = {};
    drmEventContext m_event_ctx = {};

    RgaBlitter m_rga;
    lv_display_t *m_display = nullptr;
    void *m_draw_buf = nullptr;
    size_t m_draw_size = 0;
    int m_draw_fd = -1;
    bool m_draw_dma = false;
    void *m_rot_buf = nullptr;
    size_t m_rot_cap = 0;
    bool m_dma_buf = false;

    /* Hardware cursor: a dedicated ARGB plane moved without a page flip. */
    std::mutex m_cursor_mutex;
    uint32_t m_cursor_plane = 0;
    uint32_t m_cursor_blend_prop = 0;
    uint64_t m_cursor_blend_value = 0;
    uint32_t m_cursor_alpha_prop = 0;
    uint32_t m_cursor_zpos_prop = 0;
    uint64_t m_cursor_zpos_value = 0;
    uint32_t m_cursor_fb = 0;
    uint32_t m_cursor_handle = 0;
    uint32_t m_cursor_pitch = 0;
    uint32_t m_cursor_size = 0;
    void *m_cursor_map = nullptr;
    int m_cursor_hotspot_x = 0;
    int m_cursor_hotspot_y = 0;
    int m_cursor_x = -1;
    int m_cursor_y = -1;
    bool m_cursor_visible = false;
    bool m_cursor_failed = false;
};

} /* namespace ldesk */

#endif /* LDESK_DISPLAY_DRM_BACKEND_H */
