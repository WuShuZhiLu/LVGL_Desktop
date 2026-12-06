/**
 * @file    fbdev_display_backend.h
 * @brief   framebuffer 显示后端
 * @note    只依赖 /dev/fb*;支持 FBIOPAN_DISPLAY 双缓冲,否则单缓冲。
 */
#ifndef LDESK_DISPLAY_FBDEV_BACKEND_H
#define LDESK_DISPLAY_FBDEV_BACKEND_H

#include <ldesk/display/display_backend.h>

#include <linux/fb.h>

namespace ldesk
{

/**
 * @brief framebuffer 后端
 */
class FbdevDisplayBackend final : public IDisplayBackend
{
public:
    FbdevDisplayBackend() = default;
    ~FbdevDisplayBackend() override { deinit(); }

    FbdevDisplayBackend(const FbdevDisplayBackend &) = delete;
    FbdevDisplayBackend &operator=(const FbdevDisplayBackend &) = delete;

    bool init(const ConfDisplay &conf) override;
    lv_display_t *create_display() override;
    int width() const override { return m_width; }
    int height() const override { return m_height; }
    int dpi() const override { return 0; } /* 无 EDID,由 LVGL 用默认值 */
    void deinit() override;

private:
    void present();
    void flush(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map);
    static void flush_cb(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map);

    int m_fd = -1;
    struct fb_var_screeninfo m_var = {};
    struct fb_fix_screeninfo m_fix = {};
    void *m_map = nullptr;
    size_t m_map_size = 0;

    bool m_pan = false;
    int m_front = 0;
    int m_back = 1;
    bool m_frame_started = false;

    int m_width = 0;
    int m_height = 0;
    int m_rotation = 0;

    lv_display_t *m_display = nullptr;
    void *m_draw_buf = nullptr;
    void *m_rot_buf = nullptr;
};

} /* namespace ldesk */

#endif /* LDESK_DISPLAY_FBDEV_BACKEND_H */
