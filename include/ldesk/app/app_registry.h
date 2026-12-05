/**
 * @file    app_registry.h
 * @brief   应用注册表:扫描应用目录并解析 manifest
 * @note    只负责"有哪些应用",不负责加载与生命周期;
 *          manifest 解析失败或 ABI 不兼容的应用会被跳过并记录日志
 * @version 0.3.0
 * @date    2026-11-25
 */
#ifndef LDESK_APP_APP_REGISTRY_H
#define LDESK_APP_APP_REGISTRY_H

#include <ldesk/app/app_info.h>

#include <string>
#include <vector>

namespace ldesk
{

/**
 * @brief 应用注册表
 */
class AppRegistry
{
public:
    /**
     * @brief  扫描目录下的所有应用包
     * @param  dir  应用根目录(每个子目录一个应用)
     * @return 注册成功的应用数,-1 表示目录打不开
     */
    int scan(const std::string &dir);

    const std::vector<AppInfo> &apps() const { return m_apps; }

    /**
     * @brief  按 id 查找应用,未找到返回 nullptr
     */
    AppInfo *find(const std::string &id);

private:
    std::vector<AppInfo> m_apps;
};

/**
 * @brief  解析单个应用目录的 manifest.json
 * @param  dir   应用目录
 * @param  info  [out] 解析结果
 * @return true 成功;false 表示文件缺失、JSON 错误或必填字段非法
 */
bool app_manifest_load(const std::string &dir, AppInfo &info);

} /* namespace ldesk */

#endif /* LDESK_APP_APP_REGISTRY_H */
