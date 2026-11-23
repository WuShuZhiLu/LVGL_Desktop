/**
 * @file    drm_backend.h
 * @brief   DRM/KMS 显示后端
 * @note    M1 阶段使用 dumb buffer + 单缓冲;RK 平台后续接入 RGA 合成
 * @version 0.1.0
 * @date    2026-11-23
 */
#ifndef LDESK_BACKEND_DRM_BACKEND_H
#define LDESK_BACKEND_DRM_BACKEND_H

#include "backend.h"

extern "C" {
#include <xf86drm.h>
#include <xf86drmMode.h>
}

namespace ldesk
{

/**
 * @brief 基于 libdrm 的后端实现
 */
class DrmBackend : public IBackend
{
public:
    DrmBackend();
    ~DrmBackend() override;

    bool init(const ConfDisplay &conf) override;
    lv_display_t *create_lv_display() override;
    int width() const override { return m_width; }
    int height() const override { return m_height; }
    int dpi() const override { return m_dpi; }
    void deinit() override;

private:
    int      m_fd = -1;          ///< DRM 设备 fd
    uint32_t m_crtc_id = 0;      ///< 选定的 CRTC id
    uint32_t m_conn_id = 0;      ///< 选定的 connector id
    uint32_t m_fb_id = 0;        ///< dumb buffer 对应的 framebuffer id
    uint32_t m_handle = 0;       ///< dumb buffer GEM handle
    uint32_t m_stride = 0;       ///< 行字节数
    uint32_t m_size = 0;         ///< buffer 总字节数
    void    *m_map = nullptr;     ///< mmap 映射地址

    int m_width = 0;             ///< 实际生效宽度
    int m_height = 0;            ///< 实际生效高度
    int m_dpi = 0;               ///< EDID 计算出的 dpi,0 表示未知
    int m_rotation = 0;          ///< 旋转角度(0/90/180/270)
    char m_conn_name[32] = {};   ///< 选中的 connector 名称,日志用
    drmModeModeInfo m_mode = {};      ///< 选定的显示 mode,SetCrtc 用

    lv_display_t *m_lv_disp = nullptr;
    void         *m_draw_buf = nullptr;  ///< LVGL 绘制缓冲
    void         *m_rot_buf = nullptr;    ///< 旋转临时缓冲(M2 后可换 RGA blit)

    /**
     * @brief  按名称或取第一个已连接的 connector
     */
    bool pick_connector(const ConfDisplay &conf);
};

} /* namespace ldesk */

#endif /* LDESK_BACKEND_DRM_BACKEND_H */
