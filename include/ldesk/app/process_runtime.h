/**
 * @file    process_runtime.h
 * @brief   让出模型的应用运行时
 * @note    启动 app 时 Shell 让出 DRM master 与输入设备,阻塞等待 app 退出,
 *          然后重新接管显示与输入。
 */
#ifndef LDESK_APP_PROCESS_RUNTIME_H
#define LDESK_APP_PROCESS_RUNTIME_H

#include <ldesk/app/app_runtime.h>

#include <sys/types.h>

#include <functional>
#include <string>
#include <utility>

namespace ldesk
{

class IDisplayBackend;
class InputRouter;
struct ConfDisplay;
struct ConfInput;

class ProcessRuntime final : public IAppRuntime
{
public:
    const char *name() const override { return "process"; }

    void set_context(IDisplayBackend *backend, InputRouter *input,
                     const ConfDisplay *display, const ConfInput *input_conf);

    /** Called after an app changed a startup-only setting such as rotation. */
    void set_restart_callback(std::function<void()> callback)
    {
        m_restart = std::move(callback);
    }

    bool start(const AppInfo &app, lv_obj_t *root, AppInstance &inst) override;
    void stop(AppInstance &inst) override;
    void set_foreground(AppInstance &inst, bool foreground) override;

private:
    IDisplayBackend *m_backend = nullptr;
    InputRouter *m_input = nullptr;
    const ConfDisplay *m_display = nullptr;
    const ConfInput *m_input_conf = nullptr;
    std::function<void()> m_restart;
    pid_t m_pid = -1;
};

} /* namespace ldesk */

#endif
