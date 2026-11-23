/**
 * @file    backend.h
 * @brief   显示后端抽象接口
 * @note    后端可裁剪:DRM 为默认后端,后续可扩展 fbdev 等;
 *          加速器(RGA)不属于本接口,由 accel 模块单独挂接
 * @version 0.1.0
 * @date    2026-11-23
 */
#ifndef LDESK_BACKEND_BACKEND_H
#define LDESK_BACKEND_BACKEND_H

#include <lvgl.h>

namespace ldesk
{

class ConfDisplay;

/**
 * @brief 显示后端接口
 */
class IBackend
{
public:
    virtual ~IBackend() = default;

    /**
     * @brief  初始化后端(打开设备、选定 connector/mode、接管 CRTC)
     * @param  conf  显示配置
     * @return true 成功
     */
    virtual bool init(const ConfDisplay &conf) = 0;

    /**
     * @brief  创建 LVGL display 并绑定后端缓冲
     * @return 非 NULL 成功
     */
    virtual lv_display_t *create_lv_display() = 0;

    /**
     * @brief  获取实际生效的屏幕信息
     */
    virtual int width() const = 0;
    virtual int height() const = 0;
    virtual int dpi() const = 0;

    /**
     * @brief  释放后端资源
     */
    virtual void deinit() = 0;
};

} /* namespace ldesk */

#endif /* LDESK_BACKEND_BACKEND_H */
