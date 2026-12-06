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

    /** File passed to the next spawned app (`LDESK_APP_FILE`). */
    void set_next_file(const std::string &path) { m_next_file = path; }

    /** Take a launch request sent by an app while it was in the foreground. */
    bool take_pending_launch(std::string &app_id, std::string &file)
    {
        if (m_pending_launch_id.empty()) return false;
        app_id = m_pending_launch_id;
        file = m_pending_launch_file;
        m_pending_launch_id.clear();
        m_pending_launch_file.clear();
        return true;
    }

    bool start(const AppInfo &app, lv_obj_t *root, AppInstance &inst) override;
    void stop(AppInstance &inst) override;
    void set_foreground(AppInstance &inst, bool foreground) override;
    bool blocks_while_foreground() const override { return true; }

    /** Reap any app-host children before the Shell restarts/exits. */
    void wait_for_children(int timeout_ms);

private:
    bool spawn_host(const AppInfo &app, AppInstance &inst);
    char wait_handoff(AppInstance &inst);
    void take_display_back(AppInstance &inst, char message);
    void finish_instance(AppInstance &inst);
    void apply_settings_change(const std::string &before_theme,
                               const std::string &before_locale,
                               const std::string &before_wallpaper,
                               const std::string &before_rotation);

    IDisplayBackend *m_backend = nullptr;
    InputRouter *m_input = nullptr;
    const ConfDisplay *m_display = nullptr;
    const ConfInput *m_input_conf = nullptr;
    std::function<void()> m_restart;
    int m_restart_pending = 0;
    std::string m_next_file;
    std::string m_pending_launch_id;
    std::string m_pending_launch_file;
};

} /* namespace ldesk */

#endif
