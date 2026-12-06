/**
 * @file    settings.h
 * @brief   运行时设置持久化(纯数据,Shell/插件共用)
 */
#ifndef LDESK_SETTINGS_H
#define LDESK_SETTINGS_H

#include <ldesk/status.h>

#ifdef __cplusplus
extern "C" {
#endif

/** 默认设置文件路径;未初始化时显式调用 */
#define LDESK_SETTINGS_PATH "/var/lib/ldesk/settings.ini"

ldesk_status_t ldesk_settings_init(const char *path);
const char *ldesk_settings_get(const char *key, const char *fallback);
ldesk_status_t ldesk_settings_set(const char *key, const char *value);

#ifdef __cplusplus
}
#endif

#endif
