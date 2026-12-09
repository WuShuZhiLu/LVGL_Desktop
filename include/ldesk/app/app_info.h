/**
 * @file    app_info.h
 * @brief   应用静态元数据与运行实例
 * @note    AppInfo 由 manifest 解析得到,scan 完成后不再变动,
 *          Shell 的事件回调可以安全持有其指针;
 *          AppInstance 由运行时创建/销毁,运行状态只放在实例里
 * @version 0.3.0
 * @date    2026-11-25
 */
#ifndef LDESK_APP_APP_INFO_H
#define LDESK_APP_APP_INFO_H

#include <lvgl.h>

#include <cstdint>
#include <string>
#include <vector>

namespace ldesk
{

class IAppRuntime;

struct AppInfo;

/**
 * @brief 应用运行实例(运行时私有状态)
 */
struct AppInstance
{
    AppInfo *app = nullptr;              ///< 所属应用(指向 registry 中的稳定条目)
    IAppRuntime *runtime = nullptr;      ///< 创建该实例的运行时
    void *handle = nullptr;              ///< 运行时私有句柄(dlopen 句柄等)
    lv_obj_t *container = nullptr;       ///< 应用内容容器(仅进程内运行时使用)
    bool running = false;                ///< 应用入口已成功执行
    int control_fd = -1;                 ///< 进程运行时控制 socket
    int pid = -1;                        ///< app-host 进程号
    bool suspended = false;              ///< app-host 已让出显示/输入,等待恢复
};

/**
 * @brief 应用静态信息(manifest 解析结果)
 */
struct AppInfo
{
    std::string id;                  ///< 应用标识,同时作为目录名
    std::string name;                ///< 显示名
    std::string version;             ///< 应用版本(semver)
    std::string dir;                 ///< 应用包目录(当前版本)
    std::string so_path;             ///< 插件全路径
    std::string icon;                ///< 图标资源相对路径,可为空
    std::string icon_color;          ///< 图标颜色(如 #2e7d32),manifest 提供
    bool dock = false;               ///< 是否固定在 dock
    int dock_order = 1000;           ///< 固定 dock 内的排序(小在前)
    uint32_t runtime_abi = 0;        ///< 应用期望的运行时 ABI 主版本
    std::vector<std::string> permissions; ///< 申请的权限名(默认全部拒绝)
    int min_width = 0;               ///< 应用可接受的最小逻辑宽度,0 表示不限
    int min_height = 0;              ///< 应用可接受的最小逻辑高度,0 表示不限
    bool autostart = false;          ///< Shell 启动后是否自动拉起

    AppInstance *instance = nullptr; ///< 当前运行实例,未运行为 nullptr

    bool running() const { return instance != nullptr && instance->running; }

    /**
     * @brief  判断 manifest 声明的 ABI 是否与宿主兼容
     * @param  host_abi 宿主支持的运行时 ABI 主版本
     */
    bool abi_compatible(uint32_t host_abi) const { return runtime_abi == host_abi; }

    /**
     * @brief  是否申请了指定权限
     */
    bool has_permission(const std::string &permission) const;
};

} /* namespace ldesk */

#endif /* LDESK_APP_APP_INFO_H */
