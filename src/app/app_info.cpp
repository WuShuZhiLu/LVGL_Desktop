/**
 * @file    app_info.cpp
 * @brief   应用元数据辅助函数
 * @version 0.3.0
 * @date    2026-11-25
 */
#include <ldesk/app/app_info.h>

#include <algorithm>

namespace ldesk
{

bool AppInfo::has_permission(const std::string &permission) const
{
    return std::find(permissions.begin(), permissions.end(), permission) != permissions.end();
}

} /* namespace ldesk */
