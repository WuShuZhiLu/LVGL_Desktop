/**
 * @file    app_mgr.cpp
 * @brief   应用管理器实现
 * @version 0.2.0
 * @date    2026-11-23
 */
#include "app_mgr.h"
#include "log.h"

#include <cJSON.h>
#include <dlfcn.h>

#include <dirent.h>
#include <sys/stat.h>

namespace ldesk
{

namespace
{

/**
 * @brief  解析单个应用的 manifest.json
 * @return true 成功并填充 id/name/so_path
 */
bool parse_manifest(const std::string &dir, AppInfo &info)
{
    FILE *file = fopen((dir + "/manifest.json").c_str(), "r");
    if (file == nullptr)
    {
        return false;
    }

    std::string text;
    char buf[512];
    size_t nread = 0;
    while ((nread = fread(buf, 1, sizeof(buf), file)) > 0)
    {
        text.append(buf, nread);
    }
    fclose(file);

    cJSON *root = cJSON_Parse(text.c_str());
    if (root == nullptr)
    {
        LDESK_LOGW("manifest parse failed: %s", (dir + "/manifest.json").c_str());
        return false;
    }

    const cJSON *id = cJSON_GetObjectItem(root, "id");
    const cJSON *name = cJSON_GetObjectItem(root, "name");
    const cJSON *entry = cJSON_GetObjectItem(root, "entry");
    bool ok = (cJSON_IsString(id) && cJSON_IsString(name) && cJSON_IsString(entry));
    if (ok)
    {
        info.id = id->valuestring;
        info.name = name->valuestring;
        info.so_path = dir + "/" + entry->valuestring;
    }
    cJSON_Delete(root);
    return ok;
}

} /* namespace */

void AppManager::init(lv_obj_t *content_area)
{
    m_root = content_area;
}

int AppManager::scan(const std::string &dir)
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
        std::string sub = dir + "/" + entry->d_name;

        struct stat st = {};
        if (stat(sub.c_str(), &st) != 0 || !S_ISDIR(st.st_mode))
        {
            continue;
        }

        AppInfo info;
        if (parse_manifest(sub, info))
        {
            m_apps.push_back(info);
            LDESK_LOGI("app found: %s (%s)", info.id.c_str(), info.name.c_str());
        }
    }
    closedir(dp);
    return (int)m_apps.size();
}

AppInfo *AppManager::find(const std::string &id)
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

bool AppManager::launch(const std::string &id)
{
    AppInfo *info = find(id);
    if (info == nullptr)
    {
        LDESK_LOGW("launch: no such app '%s'", id.c_str());
        return false;
    }

    if (info->running())
    {
        foreground(id);
        return true;
    }

    info->dl_handle = dlopen(info->so_path.c_str(), RTLD_NOW);
    if (info->dl_handle == nullptr)
    {
        LDESK_LOGE("dlopen %s failed: %s", info->so_path.c_str(), dlerror());
        return false;
    }

    using AppMain = int (*)(lv_obj_t *);
    AppMain app_main = (AppMain)dlsym(info->dl_handle, "ldesk_app_main");
    if (app_main == nullptr)
    {
        LDESK_LOGE("dlsym ldesk_app_main failed: %s", dlerror());
        dlclose(info->dl_handle);
        info->dl_handle = nullptr;
        return false;
    }

    info->container = lv_obj_create(m_root);
    lv_obj_set_size(info->container, lv_pct(100), lv_pct(100));
    lv_obj_set_style_bg_color(info->container, lv_color_hex(0x1a1a2e), 0);
    lv_obj_set_style_pad_all(info->container, 0, 0);
    lv_obj_set_style_border_width(info->container, 0, 0);
    lv_obj_center(info->container);

    if (app_main(info->container) != 0)
    {
        LDESK_LOGE("app %s entry returned error", id.c_str());
        lv_obj_delete(info->container);
        info->container = nullptr;
        dlclose(info->dl_handle);
        info->dl_handle = nullptr;
        return false;
    }

    LDESK_LOGI("app launched: %s", id.c_str());
    foreground(id);
    return true;
}

void AppManager::close(const std::string &id)
{
    AppInfo *info = find(id);
    if (info == nullptr || !info->running())
    {
        return;
    }

    if (m_foreground == info)
    {
        m_foreground = nullptr;
    }
    lv_obj_delete(info->container);
    info->container = nullptr;
    dlclose(info->dl_handle);
    info->dl_handle = nullptr;
    LDESK_LOGI("app closed: %s", id.c_str());
}

bool AppManager::foreground(const std::string &id)
{
    AppInfo *info = find(id);
    if (info == nullptr || !info->running())
    {
        return false;
    }

    if (m_foreground != nullptr && m_foreground != info)
    {
        lv_obj_add_flag(m_foreground->container, LV_OBJ_FLAG_HIDDEN);
    }
    lv_obj_remove_flag(info->container, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_to_index(info->container, -1);
    m_foreground = info;
    return true;
}

} /* namespace ldesk */
