/**
 * @file    inprocess_runtime.h
 * @brief   进程内插件运行时:dlopen + 共享 LVGL 实例
 * @note    兼容现有 M2 应用模型;不具备崩溃隔离,作为无 app-host 时的回退
 * @version 0.3.0
 * @date    2026-11-25
 */
#ifndef LDESK_APP_INPROCESS_RUNTIME_H
#define LDESK_APP_INPROCESS_RUNTIME_H

#include <ldesk/app/app_runtime.h>

namespace ldesk
{

/**
 * @brief 在当前进程内加载应用 .so
 */
class InProcessRuntime : public IAppRuntime
{
public:
    const char *name() const override { return "inprocess"; }

    bool start(const AppInfo &app, lv_obj_t *root, AppInstance &inst) override;
    void stop(AppInstance &inst) override;
    void set_foreground(AppInstance &inst, bool foreground) override;
};

} /* namespace ldesk */

#endif /* LDESK_APP_INPROCESS_RUNTIME_H */
