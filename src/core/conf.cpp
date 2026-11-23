/**
 * @file    conf.cpp
 * @brief   ldesk 配置解析实现
 * @version 0.1.0
 * @date    2026-11-23
 */
#include "conf.h"

#include <cctype>
#include <cstdio>
#include <fstream>
#include <map>

namespace ldesk
{

namespace
{

/**
 * @brief  去除字符串两端空白
 */
std::string trim(const std::string &str)
{
    size_t begin = 0;
    size_t end = str.size();

    while (begin < end && std::isspace(static_cast<unsigned char>(str[begin])))
    {
        begin++;
    }
    while (end > begin && std::isspace(static_cast<unsigned char>(str[end - 1])))
    {
        end--;
    }
    return str.substr(begin, end - begin);
}

/**
 * @brief  去除行内 ';' 注释
 */
std::string strip_comment(const std::string &line)
{
    size_t pos = line.find(';');
    if (pos == std::string::npos)
    {
        return line;
    }
    return line.substr(0, pos);
}

/**
 * @brief  解析 key = value 行
 * @return true 解析成功
 */
bool split_kv(const std::string &line, std::string &key, std::string &value)
{
    size_t pos = line.find('=');
    if (pos == std::string::npos)
    {
        return false;
    }
    key = trim(line.substr(0, pos));
    value = trim(line.substr(pos + 1));
    return !key.empty();
}

int to_int(const std::string &value, int defval)
{
    try
    {
        return std::stoi(value);
    }
    catch (...)
    {
        return defval;
    }
}

float to_float(const std::string &value, float defval)
{
    try
    {
        return std::stof(value);
    }
    catch (...)
    {
        return defval;
    }
}

} /* namespace */

int conf_load(const char *path, Conf &conf)
{
    std::ifstream file(path);
    if (!file.is_open())
    {
        return -1;
    }

    std::string section;
    std::string line;

    while (std::getline(file, line))
    {
        line = trim(strip_comment(line));
        if (line.empty())
        {
            continue;
        }

        /* 新的 section */
        if (line.front() == '[' && line.back() == ']')
        {
            section = trim(line.substr(1, line.size() - 2));
            continue;
        }

        std::string key;
        std::string value;
        if (!split_kv(line, key, value))
        {
            continue;
        }

        if (section == "display")
        {
            if (key == "connector")     { conf.display.connector = value; }
            else if (key == "width")     { conf.display.width = to_int(value, conf.display.width); }
            else if (key == "height")    { conf.display.height = to_int(value, conf.display.height); }
            else if (key == "rotation")  { conf.display.rotation = to_int(value, conf.display.rotation); }
            else if (key == "dpi")
            {
                conf.display.dpi = (value == "auto") ? 0 : to_int(value, 0);
            }
        }
        else if (section == "ui")
        {
            if (key == "scale")          { conf.ui.scale = to_float(value, conf.ui.scale); }
            else if (key == "theme")     { conf.ui.theme = value; }
            else if (key == "taskbar_pos") { conf.ui.taskbar_pos = value; }
        }
        else if (section == "input")
        {
            if (key == "touch")         { conf.input.touch = value; }
            else if (key == "mouse")    { conf.input.mouse = value; }
            else if (key == "keyboard") { conf.input.keyboard = value; }
            else if (key == "softkey")  { conf.input.softkey = value; }
        }
        else if (section == "accel")
        {
            if (key == "rga")           { conf.accel.rga = value; }
        }
        else if (section == "apps")
        {
            if (key == "dir")           { conf.apps.dir = value; }
        }
    }

    return 0;
}

} /* namespace ldesk */
