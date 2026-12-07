/**
 * @file    conf.cpp
 * @brief   基于 inih 的严格 INI 配置解析
 * @note    任何未知 section/key、非法值都会导致 conf_load 返回 -1;
 *          include 用两遍解析:先递归解析被包含文件,再应用本文件键值。
 */
#include <ldesk/core/conf.h>

#include <ini.h>

#include <filesystem>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <string>
#include <vector>

namespace ldesk
{

namespace
{

constexpr int kMaxIncludeDepth = 8;

struct ParseCtx
{
    Conf *conf = nullptr;
    std::vector<std::string> includes;
    bool collect_only = true;
    bool invalid = false;
    std::string error;
};

bool parse_int(const std::string &text, int &out)
{
    try
    {
        size_t pos = 0;
        const long value = std::stol(text, &pos);
        if (pos != text.size() || value < INT32_MIN || value > INT32_MAX)
        {
            return false;
        }
        out = (int)value;
        return true;
    }
    catch (...)
    {
        return false;
    }
}

bool parse_float(const std::string &text, float &out)
{
    try
    {
        size_t pos = 0;
        const float value = std::stof(text, &pos);
        if (pos != text.size() || !std::isfinite(value))
        {
            return false;
        }
        out = value;
        return true;
    }
    catch (...)
    {
        return false;
    }
}

bool parse_bool(const std::string &text, bool &out)
{
    if (text == "on" || text == "yes" || text == "true" || text == "1")
    {
        out = true;
        return true;
    }
    if (text == "off" || text == "no" || text == "false" || text == "0")
    {
        out = false;
        return true;
    }
    return false;
}

void fail(ParseCtx &ctx, const std::string &section,
          const std::string &key, const char *reason)
{
    if (ctx.invalid)
    {
        return;
    }
    ctx.invalid = true;
    ctx.error = "[" + section + "] " + key + ": " + reason;
}

void set_int(ParseCtx &ctx, const std::string &section, const std::string &key,
             const std::string &value, int &out, bool positive)
{
    int parsed = 0;
    if (!parse_int(value, parsed) || (positive && parsed <= 0))
    {
        fail(ctx, section, key, positive ? "must be a positive integer"
                                         : "must be an integer");
        return;
    }
    out = parsed;
}

void set_float(ParseCtx &ctx, const std::string &section, const std::string &key,
               const std::string &value, float &out, bool positive)
{
    float parsed = 0.0f;
    if (!parse_float(value, parsed) || (positive && parsed <= 0.0f))
    {
        fail(ctx, section, key, positive ? "must be a positive number"
                                         : "must be a number");
        return;
    }
    out = parsed;
}

void set_bool(ParseCtx &ctx, const std::string &section, const std::string &key,
              const std::string &value, bool &out)
{
    bool parsed = false;
    if (!parse_bool(value, parsed))
    {
        fail(ctx, section, key, "must be on/off");
        return;
    }
    out = parsed;
}

void set_input_device(ParseCtx &ctx, const std::string &section,
                      const std::string &key, const std::string &value,
                      std::string &out, bool allow_auto)
{
    if (allow_auto && value == "auto")
    {
        out = value;
        return;
    }
    if (value.empty() || value.compare(0, 5, "/dev/") != 0)
    {
        fail(ctx, section, key,
             allow_auto ? "must be auto or a /dev/ path" : "must be a /dev/ path");
        return;
    }
    out = value;
}

void set_enum(ParseCtx &ctx, const std::string &section, const std::string &key,
              const std::string &value, std::string &out,
              std::initializer_list<const char *> allowed)
{
    bool ok = false;
    for (const char *item : allowed)
    {
        if (value == item)
        {
            ok = true;
            break;
        }
    }
    if (!ok)
    {
        fail(ctx, section, key, "invalid value");
        return;
    }
    out = value;
}

void apply(ParseCtx &ctx, const std::string &section,
           const std::string &key, const std::string &value)
{
    Conf &conf = *ctx.conf;

    if (section == "display")
    {
        if (key == "backend")
        {
            set_enum(ctx, section, key, value, conf.display.backend, {"drm", "fbdev"});
        }
        else if (key == "device")
        {
            if (value.empty())
            {
                fail(ctx, section, key, "must not be empty");
            }
            else
            {
                conf.display.device = value;
            }
        }
        else if (key == "width")
        {
            set_int(ctx, section, key, value, conf.display.width, true);
        }
        else if (key == "height")
        {
            set_int(ctx, section, key, value, conf.display.height, true);
        }
        else if (key == "diagonal_in")
        {
            set_float(ctx, section, key, value, conf.display.diagonal_in, false);
        }
        else if (key == "rotation")
        {
            int rotation = 0;
            set_int(ctx, section, key, value, rotation, false);
            if (!ctx.invalid && rotation != 0 && rotation != 90 &&
                rotation != 180 && rotation != 270)
            {
                fail(ctx, section, key, "must be 0/90/180/270");
            }
            else if (!ctx.invalid)
            {
                conf.display.rotation = rotation;
            }
        }
        else
        {
            fail(ctx, section, key, "unknown key");
        }
    }
    else if (section == "ui")
    {
        if (key == "scale")
        {
            set_float(ctx, section, key, value, conf.ui.scale, true);
        }
        else if (key == "theme")
        {
            conf.ui.theme = value;
        }
        else if (key == "taskbar_pos")
        {
            set_enum(ctx, section, key, value, conf.ui.taskbar_pos, {"bottom", "top"});
        }
        else if (key == "wallpaper")
        {
            conf.ui.wallpaper = value;
        }
        else if (key == "wallpaper_dir")
        {
            if (value.empty())
            {
                fail(ctx, section, key, "must not be empty");
            }
            else
            {
                conf.ui.wallpaper_dir = value;
            }
        }
        else
        {
            fail(ctx, section, key, "unknown key");
        }
    }
    else if (section == "input")
    {
        if (key == "touch")         { set_input_device(ctx, section, key, value, conf.input.touch, true); }
        else if (key == "mouse")    { set_input_device(ctx, section, key, value, conf.input.mouse, true); }
        else if (key == "keyboard") { set_input_device(ctx, section, key, value, conf.input.keyboard, true); }
        else if (key == "softkey")  { set_enum(ctx, section, key, value, conf.input.softkey, {"on", "off"}); }
        else if (key == "touch_swap_xy")  { set_bool(ctx, section, key, value, conf.input.touch_swap_xy); }
        else if (key == "touch_invert_x") { set_bool(ctx, section, key, value, conf.input.touch_invert_x); }
        else if (key == "touch_invert_y") { set_bool(ctx, section, key, value, conf.input.touch_invert_y); }
        else
        {
            fail(ctx, section, key, "unknown key");
        }
    }
    else if (section == "accel")
    {
        if (key == "rga")       { set_enum(ctx, section, key, value, conf.accel.rga, {"on", "off"}); }
        else if (key == "dma_buf")  { set_enum(ctx, section, key, value, conf.accel.dma_buf, {"on", "off"}); }
        else if (key == "mpp")      { set_enum(ctx, section, key, value, conf.accel.mpp, {"on", "off"}); }
        else if (key == "dma2d")    { set_enum(ctx, section, key, value, conf.accel.dma2d, {"on", "off"}); }
        else if (key == "drm_plane") { set_enum(ctx, section, key, value, conf.accel.drm_plane, {"on", "off"}); }
        else if (key == "gpu")      { set_enum(ctx, section, key, value, conf.accel.gpu, {"on", "off"}); }
        else
        {
            fail(ctx, section, key, "unknown key");
        }
    }
    else if (section == "apps")
    {
        if (key == "dir")
        {
            if (value.empty())
            {
                fail(ctx, section, key, "must not be empty");
            }
            else
            {
                conf.apps.dir = value;
            }
        }
        else if (key == "runtime")
        {
            set_enum(ctx, section, key, value, conf.apps.runtime, {"inprocess", "process"});
        }
        else if (key == "restart")
        {
            set_enum(ctx, section, key, value, conf.apps.restart, {"none", "restart"});
        }
        else
        {
            fail(ctx, section, key, "unknown key");
        }
    }
    else if (section == "backlight")
    {
        if (key == "device")
        {
            if (value == "none" ||
                value.compare(0, 21, "/sys/class/backlight/") == 0)
            {
                conf.backlight.device = value;
            }
            else
            {
                fail(ctx, section, key,
                     "must be none or /sys/class/backlight/<name>");
            }
        }
        else
        {
            fail(ctx, section, key, "unknown key");
        }
    }
    else if (section == "network")
    {
        if (key == "backend")
        {
            set_enum(ctx, section, key, value, conf.network.backend, {"none", "nm"});
        }
        else
        {
            fail(ctx, section, key, "unknown key");
        }
    }
    else
    {
        fail(ctx, section, key, "unknown section");
    }
}

int handler(void *user, const char *section, const char *name, const char *value)
{
    auto *ctx = static_cast<ParseCtx *>(user);
    if (section == nullptr || section[0] == '\0')
    {
        if (strcmp(name, "include") == 0 && value[0] != '\0')
        {
            ctx->includes.emplace_back(value);
            return 1;
        }
    }
    if (ctx->collect_only || ctx->invalid)
    {
        return 1;
    }
    apply(*ctx, section == nullptr ? std::string() : std::string(section),
          name, value);
    return 1;
}

int load_file(const std::string &path, Conf &conf, int depth)
{
    if (depth > kMaxIncludeDepth)
    {
        fprintf(stderr, "ldesk: include depth exceeded at %s\n", path.c_str());
        return -1;
    }

    ParseCtx ctx;
    ctx.conf = &conf;

    if (ini_parse(path.c_str(), handler, &ctx) < 0)
    {
        return -1;
    }

    const std::filesystem::path base(path);
    for (const std::string &inc : ctx.includes)
    {
        std::filesystem::path resolved(inc);
        if (resolved.is_relative())
        {
            resolved = base.parent_path() / resolved;
        }
        if (load_file(resolved.string(), conf, depth + 1) != 0)
        {
            fprintf(stderr, "ldesk: cannot include %s\n", resolved.c_str());
            return -1;
        }
    }

    ctx.includes.clear();
    ctx.collect_only = false;
    const int result = ini_parse(path.c_str(), handler, &ctx);
    if (result > 0)
    {
        fprintf(stderr, "ldesk: %s:%d: parse error\n", path.c_str(), result);
        return -1;
    }
    if (ctx.invalid)
    {
        fprintf(stderr, "ldesk: %s: %s\n", path.c_str(), ctx.error.c_str());
        return -1;
    }

    /* 必填项只在主配置文件校验;被包含文件可以只提供部分字段 */
    if (depth == 0)
    {
        if (conf.display.backend.empty() || conf.display.device.empty() ||
            conf.display.width <= 0 || conf.display.height <= 0)
        {
            fprintf(stderr, "ldesk: display requires backend, device, width, height\n");
            return -1;
        }
        if (conf.input.touch.empty())
        {
            fprintf(stderr, "ldesk: [input] touch must be auto or a /dev/ path\n");
            return -1;
        }
    }
    return 0;
}

} /* namespace */

int conf_load(const char *path, Conf &conf)
{
    if (path == nullptr)
    {
        return -1;
    }
    return load_file(path, conf, 0);
}

} /* namespace ldesk */
