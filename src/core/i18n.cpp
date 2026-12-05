/**
 * @file    i18n.cpp
 * @brief   翻译服务:INI key=value,缺键回退 en_US
 */
#include <ldesk/i18n.h>

#include <cstdio>
#include <map>
#include <string>

namespace
{

std::string g_dir = LDESK_LANG_DIR;
std::string g_locale = "zh_CN";
std::map<std::string, std::map<std::string, std::string>> g_tables;

std::string trim(const std::string &s)
{
    size_t b = 0, e = s.size();
    while (b < e && (s[b] == ' ' || s[b] == '\t' || s[b] == '\r' || s[b] == '\n')) b++;
    while (e > b && (s[e-1] == ' ' || s[e-1] == '\t' || s[e-1] == '\r' || s[e-1] == '\n')) e--;
    return s.substr(b, e - b);
}

bool safe_name(const std::string &s)
{
    if (s.empty()) return false;
    for (char c : s)
    {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                        (c >= '0' && c <= '9') || c == '_' || c == '-';
        if (!ok) return false;
    }
    return true;
}

void load_locale(const std::string &locale)
{
    if (g_tables.count(locale) != 0 || !safe_name(locale)) return;
    auto &table = g_tables[locale];
    const std::string path = g_dir + "/" + locale + ".ini";
    FILE *f = fopen(path.c_str(), "r");
    if (f == nullptr) return;
    char line[1024];
    while (fgets(line, sizeof(line), f) != nullptr)
    {
        const std::string s = trim(line);
        if (s.empty() || s[0] == '#' || s[0] == ';' || s[0] == '[') continue;
        const size_t eq = s.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = trim(s.substr(0, eq));
        const std::string value = trim(s.substr(eq + 1));
        if (!key.empty()) table[key] = value;
    }
    fclose(f);
}

const std::string &find(const std::string &locale, const std::string &key)
{
    static const std::string empty;
    const auto it_locale = g_tables.find(locale);
    if (it_locale != g_tables.end())
    {
        const auto it = it_locale->second.find(key);
        if (it != it_locale->second.end()) return it->second;
    }
    return empty;
}

} /* namespace */

extern "C" int ldesk_i18n_init(const char *lang_dir, const char *locale)
{
    if (lang_dir != nullptr && lang_dir[0] != '\0') g_dir = lang_dir;
    if (locale != nullptr && locale[0] != '\0') g_locale = locale;
    load_locale(g_locale);
    load_locale("en_US");
    return 0;
}

extern "C" int ldesk_i18n_set_locale(const char *locale)
{
    if (locale == nullptr || locale[0] == '\0' || !safe_name(locale)) return 1;
    g_locale = locale;
    load_locale(g_locale);
    load_locale("en_US");
    return 0;
}

extern "C" const char *ldesk_i18n_locale(void)
{
    return g_locale.c_str();
}

extern "C" const char *ldesk_i18n_tr(const char *key)
{
    if (key == nullptr || key[0] == '\0') return "";
    const std::string k(key);
    const std::string &cur = find(g_locale, k);
    if (!cur.empty()) return cur.c_str();
    const std::string &base = find("en_US", k);
    if (!base.empty()) return base.c_str();
    return key;
}
