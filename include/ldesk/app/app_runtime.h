/**
 * @file    app_runtime.h
 * @brief   应用运行时抽象
 * @note    进程内运行时(InProcessRuntime)是 M3 的兼容实现;
 *          M4 增加 ProcessRuntime(ldesk-app-host),Shell 无需感知差异
 * @version 0.3.0
 * @date    2026-11-25
 */
#ifndef LDESK_APP_APP_RUNTIME_H
#define LDESK_APP_APP_RUNTIME_H

#include <ldesk/app/app_info.h>

namespace ldesk
{

/**
 * @brief 应用运行时接口
 */
class IAppRuntime
{
public:
    virtual ~IAppRuntime() = default;

    /**
     * @brief  运行时名称,日志与能力上报用
     */
    virtual const char *name() const = 0;

    /**
     * @brief  启动应用并填充实例状态
     * @param  app   应用元数据
     * @param  root  应用容器的父对象(仅进程内运行时使用)
     * @param  inst  [out] 由 AppManager 持有的实例
     * @return true 成功;失败时运行时必须自行回滚
     */
    virtual bool start(const AppInfo &app, lv_obj_t *root, AppInstance &inst) = 0;

    /**
     * @brief  停止应用并释放实例持有的资源
     */
    virtual void stop(AppInstance &inst) = 0;

    /**
     * @brief  切换前后台(后台应用不参与渲染/输入)
     */
    virtual void set_foreground(AppInstance &inst, bool foreground) = 0;

    /**
     * @brief  置前台是否会一直占用显示,直到应用回到桌面
     * @note   process 运行时返回 true:调用 set_foreground(true) 会阻塞,
     *         应用退到后台后才返回。inprocess 运行时只切换可见性。
     */
    virtual bool blocks_while_foreground() const { return false; }
};

} /* namespace ldesk */

#endif /* LDESK_APP_APP_RUNTIME_H */
