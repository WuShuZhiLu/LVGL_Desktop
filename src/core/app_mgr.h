/**
 * @file    app_mgr.h
 * @brief   应用管理器:manifest 扫描 / dlopen 加载 / 前后台切换 / 关闭
 * @note    单进程内插件模型;应用 UI 挂在各自 container 上,
 *          后台 = container 隐藏(渲染暂停),状态保留
 * @version 0.2.0
 * @date    2026-11-23
 */
#ifndef LDESK_CORE_APP_MGR_H
#define LDESK_CORE_APP_MGR_H

#include <lvgl.h>

#include <string>
#include <vector>

namespace ldesk
{

/**
 * @brief 应用信息(manifest 解析结果 + 运行状态)
 */
struct AppInfo
{
    std::string id;               ///< 应用标识(目录名)
    std::string name;             ///< 显示名
    std::string so_path;          ///< 插件全路径
    void *dl_handle = nullptr;     ///< dlopen 句柄,未运行为 nullptr
    lv_obj_t *container = nullptr; ///< 全屏容器,未运行为 nullptr

    bool running() const { return container != nullptr; }
};

/**
 * @brief 应用生命周期与应用切换
 * @note  M2 应用入口 ABI:int ldesk_app_main(lv_obj_t *parent),
 *        应用把 UI 建在 parent 上并返回 0;SDK 化在 M4 打包时进行
 */
class AppManager
{
public:
    /**
     * @brief  绑定内容区(应用与启动器的父容器)
     */
    void init(lv_obj_t *content_area);

    /**
     * @brief  扫描应用目录,读取每个子目录的 manifest.json
     * @return 扫到的应用数,-1 表示目录打不开
     */
    int scan(const std::string &dir);

    /**
     * @brief  启动应用(dlopen + 建容器 + 调入口)并置前台
     * @return true 成功;已在运行则直接置前台
     */
    bool launch(const std::string &id);

    /**
     * @brief  关闭应用(销毁容器 + dlclose);若是前台应用则前台清空
     */
    void close(const std::string &id);

    /**
     * @brief  置前台:隐藏原前台容器,显示目标容器
     */
    bool foreground(const std::string &id);

    const std::vector<AppInfo> &apps() const { return m_apps; }
    AppInfo *foreground_app() { return m_foreground; }

private:
    lv_obj_t *m_root = nullptr;     ///< 内容区
    std::vector<AppInfo> m_apps;    ///< 已扫描应用
    AppInfo *m_foreground = nullptr; ///< 当前前台应用

    AppInfo *find(const std::string &id);
};

} /* namespace ldesk */

#endif /* LDESK_CORE_APP_MGR_H */
