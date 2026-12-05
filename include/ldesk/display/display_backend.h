/**
 * @file    backend.h
 * @brief   显示后端接口与显式工厂
 * @note    后端由配置显式选择;没有 auto,也不做运行时猜测。
 *          资源由各后端对象用 RAII 管理,调用方只持有 IDisplayBackend。
 */
#ifndef LDESK_DISPLAY_BACKEND_H
#define LDESK_DISPLAY_BACKEND_H

#include <lvgl.h>

#include <memory>

namespace ldesk
{

struct ConfDisplay;

/**
 * @brief 显示后端接口
 */
class IDisplayBackend
{
public:
    virtual ~IDisplayBackend() = default;

    virtual bool init(const ConfDisplay &conf) = 0;
    virtual lv_display_t *create_display() = 0;
    virtual int width() const = 0;
    virtual int height() const = 0;
    virtual int dpi() const = 0;
    virtual void deinit() = 0;

    /** 让出/接管显示设备(让出模型下启动 app 时调用) */
    virtual void yield() {}
    virtual void acquire() {}
    /** 重新提交当前前台缓冲(应用退出、Shell 接管时恢复旧桌面) */
    virtual void restore() {}

};

/**
 * @brief  按配置创建后端,失败返回 nullptr
 * @note    编译期不可用的后端会记录日志并返回 nullptr,
 *          绝不回退到另一个后端。
 */
std::unique_ptr<IDisplayBackend> create_display_backend(const ConfDisplay &conf);

} /* namespace ldesk */

#endif /* LDESK_DISPLAY_BACKEND_H */
