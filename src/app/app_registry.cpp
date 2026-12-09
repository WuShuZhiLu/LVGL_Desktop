/**
 * @file    app_registry.cpp
 * @brief   应用注册表实现
 * @version 0.3.0
 * @date    2026-11-25
 */
#include <ldesk/app/app_registry.h>
#include <ldesk/core/log.h>

#include <cJSON.h>
#include <ldesk/app.h>

#include <dirent.h>
#include <sys/stat.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace ldesk
{

namespace
{

constexpr size_t kMaxManifestSize = 1024 * 1024; ///< manifest 上限,防止误读大文件
constexpr int kManifestSchema = 1;               ///< 支持的 manifest schema 版本

/**
 * @brief  读取整个文本文件
 */
bool read_text_file(const std::string &path, std::string &text)
{
    FILE *file = fopen(path.c_str(), "r");
    if (file == nullptr)
    {
        return false;
    }

    char buf[512];
    size_t nread = 0;
    while ((nread = fread(buf, 1, sizeof(buf), file)) > 0)
    {
        text.append(buf, nread);
        if (text.size() > kMaxManifestSize)
        {
            fclose(file);
            return false;
        }
    }
    fclose(file);
    return true;
}

/**
 * @brief  校验应用 id:小写字母/数字/.-_,且不能以 '.' 开头
 */
bool valid_app_id(const std::string &id)
{
    if (id.empty() || id.front() == '.')
    {
        return false;
    }
    for (char ch : id)
    {
        const bool ok = (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') ||
                        ch == '-' || ch == '_' || ch == '.';
        if (!ok)
        {
            return false;
        }
    }
    return true;
}

/**
 * @brief  校验包内相对路径,拒绝绝对路径与 "."/".." 分量
 */
bool safe_relative_path(const std::string &path)
{
    if (path.empty() || path.front() == '/')
    {
        return false;
    }

    size_t begin = 0;
    while (begin <= path.size())
    {
        const size_t end = path.find('/', begin);
        const std::string part = path.substr(begin, end == std::string::npos
                                                         ? std::string::npos
                                                         : end - begin);
        if (part.empty() || part == "." || part == "..")
        {
            return false;
        }
        if (end == std::string::npos)
        {
            break;
        }
        begin = end + 1;
    }
    return true;
}

/**
 * @brief  解析 runtime_abi,支持数字或字符串;缺失时按 ABI 1 处理
 */
uint32_t parse_runtime_abi(const cJSON *item)
{
    if (item == nullptr)
    {
        return LDESK_RUNTIME_ABI; /* 兼容 M2 旧 manifest */
    }
    if (cJSON_IsNumber(item))
    {
        return item->valueint > 0 ? (uint32_t)item->valueint : 0;
    }
    if (cJSON_IsString(item) && item->valuestring != nullptr)
    {
        char *end = nullptr;
        const long value = strtol(item->valuestring, &end, 10);
        if (end == item->valuestring || *end != '\0' || value <= 0 ||
            (unsigned long)value > 0xFFFFFFFFul)
        {
            return 0;
        }
        return (uint32_t)value;
    }
    return 0;
}

/**
 * @brief  解析权限数组,未知权限名保留给后续运行时校验
 */
void parse_permissions(const cJSON *array, std::vector<std::string> &out)
{
    if (!cJSON_IsArray(array))
    {
        return;
    }
    const int count = cJSON_GetArraySize(array);
    for (int idx = 0; idx < count && (int)out.size() < 32; idx++)
    {
        const cJSON *item = cJSON_GetArrayItem(array, idx);
        if (cJSON_IsString(item) && item->valuestring[0] != '\0')
        {
            out.emplace_back(item->valuestring);
        }
    }
}

int json_int(const cJSON *item, int defval)
{
    return cJSON_IsNumber(item) ? item->valueint : defval;
}

} /* namespace */

bool app_manifest_load(const std::string &dir, AppInfo &info)
{
    /* 兼容两种布局:开发模式直接放 manifest;安装模式经 current 符号链接 */
    std::string manifest_dir = dir;
    std::string path = dir + "/manifest.json";
    struct stat st = {};
    if (stat(path.c_str(), &st) != 0)
    {
        manifest_dir = dir + "/current";
        path = manifest_dir + "/manifest.json";
    }

    std::string text;
    if (!read_text_file(path, text))
    {
        LDESK_LOGW("manifest not readable: %s", path.c_str());
        return false;
    }

    cJSON *root = cJSON_Parse(text.c_str());
    if (root == nullptr)
    {
        LDESK_LOGW("manifest parse failed: %s", path.c_str());
        return false;
    }

    bool ok = false;
    do
    {
        const cJSON *schema = cJSON_GetObjectItem(root, "schema_version");
        if (cJSON_IsNumber(schema) && schema->valueint > kManifestSchema)
        {
            LDESK_LOGW("%s: unsupported schema_version %d", path.c_str(), schema->valueint);
            break;
        }

        const cJSON *id = cJSON_GetObjectItem(root, "id");
        const cJSON *name = cJSON_GetObjectItem(root, "name");
        const cJSON *entry = cJSON_GetObjectItem(root, "entry");
        if (!cJSON_IsString(id) || !cJSON_IsString(name) || !cJSON_IsString(entry))
        {
            LDESK_LOGW("%s: id/name/entry are required strings", path.c_str());
            break;
        }
        if (!valid_app_id(id->valuestring))
        {
            LDESK_LOGW("%s: invalid app id '%s'", path.c_str(), id->valuestring);
            break;
        }
        if (!safe_relative_path(entry->valuestring))
        {
            LDESK_LOGW("%s: unsafe entry path '%s'", path.c_str(), entry->valuestring);
            break;
        }

        AppInfo parsed;
        parsed.id = id->valuestring;
        parsed.name = name->valuestring;
        parsed.dir = manifest_dir;
        parsed.so_path = manifest_dir + "/" + entry->valuestring;
        parsed.runtime_abi = parse_runtime_abi(cJSON_GetObjectItem(root, "runtime_abi"));

        const cJSON *version = cJSON_GetObjectItem(root, "version");
        parsed.version = cJSON_IsString(version) ? version->valuestring : "0.0.0";

        const cJSON *icon = cJSON_GetObjectItem(root, "icon");
        if (cJSON_IsString(icon) && safe_relative_path(icon->valuestring))
        {
            parsed.icon = icon->valuestring;
        }

        const cJSON *icon_color = cJSON_GetObjectItem(root, "icon_color");
        if (cJSON_IsString(icon_color) && icon_color->valuestring[0] == '#')
        {
            parsed.icon_color = icon_color->valuestring;
        }

        parsed.dock = cJSON_IsTrue(cJSON_GetObjectItem(root, "dock"));
        parsed.dock_order = json_int(cJSON_GetObjectItem(root, "dock_order"), 1000);

        parsed.min_width = json_int(cJSON_GetObjectItem(root, "min_width"), 0);
        parsed.min_height = json_int(cJSON_GetObjectItem(root, "min_height"), 0);
        parsed.autostart = cJSON_IsTrue(cJSON_GetObjectItem(root, "autostart"));
        parse_permissions(cJSON_GetObjectItem(root, "permissions"), parsed.permissions);

        struct stat entry_st = {};
        if (stat(parsed.so_path.c_str(), &entry_st) != 0 || !S_ISREG(entry_st.st_mode))
        {
            LDESK_LOGW("%s: entry not found: %s", path.c_str(), parsed.so_path.c_str());
            break;
        }

        info = std::move(parsed);
        ok = true;
    } while (false);

    cJSON_Delete(root);
    return ok;
}

int AppRegistry::scan(const std::string &dir)
{
    DIR *dp = opendir(dir.c_str());
    if (dp == nullptr)
    {
        LDESK_LOGE("open app dir %s failed", dir.c_str());
        return -1;
    }

    struct dirent *entry = nullptr;
    while ((entry = readdir(dp)) != nullptr)
    {
        if (entry->d_name[0] == '.')
        {
            continue;
        }
        const std::string sub = dir + "/" + entry->d_name;

        struct stat st = {};
        if (stat(sub.c_str(), &st) != 0 || !S_ISDIR(st.st_mode))
        {
            continue;
        }

        AppInfo info;
        if (!app_manifest_load(sub, info))
        {
            continue;
        }
        if (info.runtime_abi == 0)
        {
            LDESK_LOGW("app %s: invalid runtime_abi, skipped", info.id.c_str());
            continue;
        }
        if (find(info.id) != nullptr)
        {
            LDESK_LOGW("app %s: duplicate id in %s, skipped", info.id.c_str(), sub.c_str());
            continue;
        }
        if (info.runtime_abi != LDESK_RUNTIME_ABI)
        {
            LDESK_LOGW("app %s: runtime_abi %u != host %u, skipped",
                       info.id.c_str(), info.runtime_abi, (unsigned)LDESK_RUNTIME_ABI);
            continue;
        }

        LDESK_LOGI("app found: %s (%s) v%s abi=%u",
                   info.id.c_str(), info.name.c_str(), info.version.c_str(),
                   info.runtime_abi);
        m_apps.push_back(std::move(info));
    }
    closedir(dp);
    return (int)m_apps.size();
}

AppInfo *AppRegistry::find(const std::string &id)
{
    for (AppInfo &info : m_apps)
    {
        if (info.id == id)
        {
            return &info;
        }
    }
    return nullptr;
}

} /* namespace ldesk */
