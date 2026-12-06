/**
 * @file    app_manager.cpp
 * @brief   应用生命周期管理实现
 * @version 0.3.0
 * @date    2026-11-25
 */
#include <ldesk/app/app_manager.h>
#include <ldesk/app/inprocess_runtime.h>
#include <ldesk/app/process_runtime.h>
#include <ldesk/core/log.h>

#include <algorithm>

namespace ldesk
{

AppManager::AppManager()
    : m_inprocess(std::make_unique<InProcessRuntime>()),
      m_process(std::make_unique<ProcessRuntime>())
{
    m_runtime = m_inprocess.get();
}

AppManager::~AppManager()
{
    for (auto &inst : m_instances)
    {
        if (inst->runtime != nullptr)
        {
            inst->runtime->stop(*inst);
        }
        if (inst->app != nullptr)
        {
            inst->app->instance = nullptr;
        }
    }
    m_instances.clear();
    m_foreground = nullptr;
    m_process->wait_for_children(1000);
}

void AppManager::init(lv_obj_t *content_area)
{
    m_root = content_area;
}

int AppManager::scan(const std::string &dir)
{
    return m_registry.scan(dir);
}

AppInfo *AppManager::find(const std::string &id)
{
    return m_registry.find(id);
}

AppInstance *AppManager::find_instance(const AppInfo &app)
{
    return app.running() ? app.instance : nullptr;
}

bool AppManager::launch(const std::string &id)
{
    AppInfo *app = find(id);
    if (app == nullptr)
    {
        LDESK_LOGW("launch: no such app '%s'", id.c_str());
        return false;
    }

    if (find_instance(*app) != nullptr)
    {
        return foreground(id);
    }

    if (m_root == nullptr)
    {
        LDESK_LOGE("launch %s: content area not initialized", id.c_str());
        return false;
    }

    auto inst = std::make_unique<AppInstance>();
    inst->app = app;

    IAppRuntime *runtime = m_inprocess.get();
    if (m_runtime_name == "process")
    {
        runtime = m_process.get();
    }
    inst->runtime = runtime;

    if (!runtime->start(*app, m_root, *inst))
    {
        return false;
    }

    /* app 启动后立刻退出/崩溃:没有可保留的实例。 */
    if (!inst->running)
    {
        return true;
    }

    app->instance = inst.get();
    m_instances.push_back(std::move(inst));

    /* ProcessRuntime::start only returns after the app has gone to the
       background, so the desktop is already visible; do not foreground it
       again (that would immediately resume the app). */
    if (runtime->blocks_while_foreground())
    {
        m_foreground = nullptr;
        return true;
    }
    return foreground(id);
}

bool AppManager::launch_with_file(const std::string &id, const std::string &path)
{
    AppInfo *app = find(id);
    if (app == nullptr)
    {
        LDESK_LOGW("launch_with_file: no such app '%s'", id.c_str());
        return false;
    }
    if (!app->running() && m_runtime_name != "process")
    {
        return launch(id);
    }

    /* Re-opening a background app with a file is intentionally a restart:
       it guarantees the app sees LDESK_APP_FILE during init. */
    if (app->instance != nullptr)
    {
        if (m_foreground == app->instance) m_foreground = nullptr;
        stop_instance(app->instance);
    }
    m_process->set_next_file(path);
    return launch(id);
}

void AppManager::stop_instance(AppInstance *inst)
{
    if (inst == nullptr)
    {
        return;
    }

    if (inst->runtime != nullptr)
    {
        inst->runtime->stop(*inst);
    }
    if (inst->app != nullptr)
    {
        inst->app->instance = nullptr;
    }

    m_instances.erase(
        std::remove_if(m_instances.begin(), m_instances.end(),
                       [inst](const std::unique_ptr<AppInstance> &item)
                       { return item.get() == inst; }),
        m_instances.end());
}

void AppManager::close(const std::string &id)
{
    AppInfo *app = find(id);
    if (app == nullptr || app->instance == nullptr)
    {
        return;
    }

    AppInstance *inst = app->instance;
    if (m_foreground == inst)
    {
        m_foreground = nullptr;
    }
    stop_instance(inst);
}

void AppManager::close_all()
{
    while (!m_instances.empty())
    {
        AppInstance *inst = m_instances.back().get();
        m_foreground = nullptr;
        stop_instance(inst);
    }
    /* Process apps reap on a worker thread; a restart/exit must not leave
       app-host zombies behind. */
    m_process->wait_for_children(1000);
}

bool AppManager::foreground(const std::string &id)
{
    AppInfo *app = find(id);
    if (app == nullptr || !app->running())
    {
        return false;
    }

    AppInstance *inst = app->instance;
    if (m_foreground == inst)
    {
        return true;
    }

    if (m_foreground != nullptr)
    {
        m_foreground->runtime->set_foreground(*m_foreground, false);
    }

    /* For ProcessRuntime this call blocks until the app returns home or
       exits; on return the app is in the background, not the foreground. */
    inst->runtime->set_foreground(*inst, true);
    if (!inst->running)
    {
        stop_instance(inst);
        m_foreground = nullptr;
        return true;
    }
    m_foreground = inst->runtime->blocks_while_foreground() ? nullptr : inst;
    return true;
}

AppInfo *AppManager::foreground_app()
{
    return (m_foreground != nullptr) ? const_cast<AppInfo *>(m_foreground->app) : nullptr;
}

} /* namespace ldesk */
