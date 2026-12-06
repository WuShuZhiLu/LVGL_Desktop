/**
 * @file    log.cpp
 * @brief   ldesk 日志模块实现
 * @version 0.1.0
 * @date    2026-11-23
 */
#include <ldesk/core/log.h>

namespace ldesk
{

namespace
{

zlog_category_t *g_cat = nullptr;  ///< 当前 category,未初始化为 nullptr

} /* namespace */

zlog_category_t *log_cat()
{
    return g_cat;
}

int log_init(const char *path1, const char *path2)
{
    const char *paths[2] = { path1, path2 };

    for (const char *path : paths)
    {
        if (path == nullptr)
        {
            continue;
        }
        if (zlog_init(path) == 0)
        {
            g_cat = zlog_get_category("ldesk");
            if (g_cat != nullptr)
            {
                return 0;
            }
            zlog_fini();
        }
    }
    return -1;
}

void log_deinit()
{
    if (g_cat != nullptr)
    {
        zlog_fini();
        g_cat = nullptr;
    }
}

} /* namespace ldesk */
