/**
 * @file    app_manager.h
 * @brief   应用生命周期管理:注册表 + 运行时 + 前后台切换
 * @note    M3 仍使用 InProcessRuntime;M4 接入 ProcessRuntime 后
 *          应用在独立 ldesk-app-host 进程中运行,本类接口保持不变
 * @version 0.3.0
 * @date    2026-11-25
 */
#ifndef LDESK_APP_APP_MANAGER_H
#define LDESK_APP_APP_MANAGER_H

#include <ldesk/app/app_registry.h>
#include <ldesk/app/process_runtime.h>

#include <memory>
#include <string>
#include <vector>

namespace ldesk
{

struct InputEvent;

class IAppRuntime;
class InProcessRuntime;
class ProcessRuntime;

/**
 * @brief 应用管理器
 */
class AppManager
{
public:
    AppManager();
    ~AppManager();

    AppManager(const AppManager &) = delete;
    AppManager &operator=(const AppManager &) = delete;

    /**
     * @brief  绑定内容区(应用与启动器的父容器)
     */
    void init(lv_obj_t *content_area);

    /**
     * @brief  扫描应用目录
     * @return 应用数,-1 表示目录打不开
     */
    int scan(const std::string &dir);

    /**
     * @brief  启动应用并置前台;已在运行则直接置前台
     */
    bool launch(const std::string &id);

    /**
     * @brief  启动应用并传入文件路径;后台已有该应用时先关闭再重开
     */
    bool launch_with_file(const std::string &id, const std::string &path);

    /**
     * @brief  关闭应用;若是前台应用则前台清空
     */
    void close(const std::string &id);

    /**
     * @brief  关闭所有实例(重启/退出前调用)
     */
    void close_all();

    /**
     * @brief  置前台:隐藏原前台,显示目标
     */
    bool foreground(const std::string &id);

    const std::vector<AppInfo> &apps() const { return m_registry.apps(); }
    AppInfo *foreground_app();

    /**
     * @brief  选择应用运行时:inprocess | process
     */
    void set_runtime(const std::string &runtime) { m_runtime_name = runtime; }

    ProcessRuntime &process_runtime() { return *m_process; }

private:
    AppInfo *find(const std::string &id);
    AppInstance *find_instance(const AppInfo &app);
    void stop_instance(AppInstance *inst);

    lv_obj_t *m_root = nullptr;                    ///< 内容区
    AppRegistry m_registry;                        ///< 已注册应用
    std::unique_ptr<InProcessRuntime> m_inprocess; ///< 进程内运行时(兼容)
    std::unique_ptr<ProcessRuntime> m_process;     ///< 进程运行时(M4)
    IAppRuntime *m_runtime = nullptr;              ///< 当前默认运行时
    std::string m_runtime_name = "inprocess";     ///< conf.apps.runtime
    std::vector<std::unique_ptr<AppInstance>> m_instances; ///< 运行实例
    AppInstance *m_foreground = nullptr;           ///< 当前前台实例
};

} /* namespace ldesk */

#endif /* LDESK_APP_APP_MANAGER_H */
