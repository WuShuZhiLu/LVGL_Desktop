/**
 * @file    settings.cpp
 * @brief   运行时设置:key=value INI,写入即持久化
 */
#include <ldesk/settings.h>
#include <ldesk/status.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <sys/stat.h>

namespace
{

std::map<std::string, std::string> g_values;
std::string g_path = LDESK_SETTINGS_PATH;
bool g_loaded = false;

std::string trim(const std::string &s)
{
    size_t b = 0, e = s.size();
    while (b < e && (s[b] == ' ' || s[b] == '\t' || s[b] == '\r' || s[b] == '\n')) b++;
    while (e > b && (s[e-1] == ' ' || s[e-1] == '\t' || s[e-1] == '\r' || s[e-1] == '\n')) e--;
    return s.substr(b, e - b);
}

void ensure_parent(const std::string &path)
{
    const size_t slash = path.rfind('/');
    if (slash == std::string::npos || slash == 0) return;
    const std::string dir = path.substr(0, slash);
    mkdir(dir.c_str(), 0777);
}

void load()
{
    if (g_loaded) return;
    g_loaded = true;
    g_values.clear();
    FILE *f = fopen(g_path.c_str(), "r");
    if (f == nullptr) return;
    char line[512];
    while (fgets(line, sizeof(line), f) != nullptr)
    {
        const std::string s = trim(line);
        if (s.empty() || s[0] == '#' || s[0] == ';' || s[0] == '[') continue;
        const size_t eq = s.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = trim(s.substr(0, eq));
        std::string value = trim(s.substr(eq + 1));
        const size_t comment = value.find(';');
        if (comment != std::string::npos) value = trim(value.substr(0, comment));
        if (!key.empty()) g_values[key] = value;
    }
    fclose(f);
}

bool save()
{
    ensure_parent(g_path);
    FILE *f = fopen(g_path.c_str(), "w");
    if (f == nullptr) return false;
    fprintf(f, "# ldesk runtime settings\n");
    for (const auto &kv : g_values)
    {
        fprintf(f, "%s=%s\n", kv.first.c_str(), kv.second.c_str());
    }
    fclose(f);
    return true;
}

} /* namespace */

extern "C" ldesk_status_t ldesk_settings_init(const char *path)
{
    if (path != nullptr && path[0] != '\0')
    {
        g_path = path;
    }
    /* init 总是重读磁盘:app-host 改完设置退出后,Shell 靠这里拿到新值 */
    g_loaded = false;
    load();
    return LDESK_OK;
}

extern "C" const char *ldesk_settings_get(const char *key, const char *fallback)
{
    load();
    if (key == nullptr) return fallback;
    const auto it = g_values.find(key);
    if (it != g_values.end()) return it->second.c_str();
    return fallback;
}

extern "C" ldesk_status_t ldesk_settings_set(const char *key, const char *value)
{
    load();
    if (key == nullptr || value == nullptr) return LDESK_ERR_ARGUMENT;
    g_values[key] = value;
    return save() ? LDESK_OK : LDESK_ERR_IO;
}
