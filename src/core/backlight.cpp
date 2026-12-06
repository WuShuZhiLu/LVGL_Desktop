/**
 * @file    backlight.cpp
 * @brief   可选 sysfs 背光控制
 */
#include <ldesk/backlight.h>
#include <ldesk/settings.h>
#include <ldesk/status.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace
{

std::string device_dir()
{
    const char *env = getenv("LDESK_BACKLIGHT_DEVICE");
    if (env == nullptr || env[0] == '\0' || strcmp(env, "none") == 0)
    {
        return {};
    }
    return std::string(env);
}

bool read_int(const std::string &path, int &out)
{
    FILE *f = fopen(path.c_str(), "r");
    if (f == nullptr)
    {
        return false;
    }
    int value = 0;
    const int got = fscanf(f, "%d", &value);
    fclose(f);
    if (got != 1)
    {
        return false;
    }
    out = value;
    return true;
}

} /* namespace */

extern "C" int ldesk_backlight_available(void)
{
    const std::string dir = device_dir();
    if (dir.empty())
    {
        return 0;
    }
    int max = 0;
    return read_int(dir + "/max_brightness", max) && max > 0;
}

extern "C" int ldesk_backlight_get(void)
{
    const std::string dir = device_dir();
    int max = 0;
    int value = 0;
    if (dir.empty() || !read_int(dir + "/max_brightness", max) || max <= 0 ||
        !read_int(dir + "/brightness", value))
    {
        return -1;
    }
    int percent = (value * 100 + max / 2) / max;
    if (percent < 1) percent = 1;
    if (percent > 100) percent = 100;
    return percent;
}

extern "C" ldesk_status_t ldesk_backlight_set(int percent)
{
    const std::string dir = device_dir();
    int max = 0;
    if (dir.empty() || !read_int(dir + "/max_brightness", max) || max <= 0)
    {
        return LDESK_ERR_UNSUPPORTED;
    }
    if (percent < 1) percent = 1;
    if (percent > 100) percent = 100;
    int value = (max * percent + 50) / 100;
    if (value < 1) value = 1;
    if (value > max) value = max;

    FILE *f = fopen((dir + "/brightness").c_str(), "w");
    if (f == nullptr)
    {
        return LDESK_ERR_IO;
    }
    const int wrote = fprintf(f, "%d\n", value);
    fclose(f);
    return wrote > 0 ? LDESK_OK : LDESK_ERR_IO;
}

extern "C" ldesk_status_t ldesk_backlight_apply_saved(void)
{
    if (!ldesk_backlight_available())
    {
        return LDESK_ERR_UNSUPPORTED;
    }
    const char *saved = ldesk_settings_get("display.brightness", "");
    if (saved[0] == '\0')
    {
        return LDESK_OK;
    }
    const int percent = atoi(saved);
    return ldesk_backlight_set(percent);
}
