/**
 * @file    drm_backend.h
 * @brief   DRM/KMS 显示后端
 * @note    对象自己持有资源,析构自动释放。
 */
#ifndef LDESK_DISPLAY_DRM_BACKEND_H
#define LDESK_DISPLAY_DRM_BACKEND_H

#include <ldesk/display/display_backend.h>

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

private:
    struct Buffer
    {
        uint32_t handle = 0;
        uint32_t fb_id = 0;
        uint32_t pitch = 0;
        uint32_t size = 0;
        void *map = nullptr;
    };

    bool select_connector(const ConfDisplay &conf);
    bool alloc_buffer(Buffer &buf);
    void destroy_buffer(Buffer &buf);
    void wait_flip();
    void present();
    void flush(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map);
    static void on_page_flip(int fd, unsigned int frame, unsigned int sec,
                             unsigned int usec, void *data);
    static void flush_cb(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map);

    int m_fd = -1;
    uint32_t m_crtc_id = 0;
    uint32_t m_conn_id = 0;

    Buffer m_bufs[2];
    int m_front = 0;
    int m_back = 1;
    bool m_flip_pending = false;
    bool m_page_flip = true;
    bool m_frame_started = false;

    int m_width = 0;
    int m_height = 0;
    int m_dpi = 0;
    int m_rotation = 0;
    char m_conn_name[32] = {};
    drmModeModeInfo m_mode = {};
    drmEventContext m_event_ctx = {};

    lv_display_t *m_display = nullptr;
    void *m_draw_buf = nullptr;
    void *m_rot_buf = nullptr;
};

} /* namespace ldesk */

#endif /* LDESK_DISPLAY_DRM_BACKEND_H */
