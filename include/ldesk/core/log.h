/**
 * @file    log.h
 * @brief   ldesk 日志模块(zlog 封装)
 * @note    log_init 成功后走 zlog;失败或未初始化时宏自动退化为 stderr,
 *          保证任何情况下日志都不丢
 * @version 0.1.0
 * @date    2026-11-23
 */
#ifndef LDESK_CORE_LOG_H
#define LDESK_CORE_LOG_H

#include <cstdio>

#ifdef __cplusplus
extern "C" {
#endif
#include <zlog.h>
#ifdef __cplusplus
}
#endif

namespace ldesk
{

/**
 * @brief  当前 zlog category,未初始化返回 nullptr
 */
zlog_category_t *log_cat();

/**
 * @brief  初始化日志,可传多个候选配置路径依次尝试
 * @return 0 成功;非 0 全部失败(调用方继续运行,宏退化为 stderr)
 */
int log_init(const char *path1, const char *path2 = nullptr);

/**
 * @brief  释放日志资源
 */
void log_deinit();

} /* namespace ldesk */

#define LDESK_LOGD(fmt, ...)                                                  \
    do                                                                       \
    {                                                                        \
        if (ldesk::log_cat() != nullptr)                                     \
            zlog_debug(ldesk::log_cat(), fmt, ##__VA_ARGS__);               \
        else fprintf(stderr, "ldesk D: " fmt "\n", ##__VA_ARGS__);           \
    } while (0)

#define LDESK_LOGI(fmt, ...)                                                 \
    do                                                                       \
    {                                                                        \
        if (ldesk::log_cat() != nullptr)                                     \
            zlog_info(ldesk::log_cat(), fmt, ##__VA_ARGS__);                 \
        else fprintf(stderr, "ldesk I: " fmt "\n", ##__VA_ARGS__);           \
    } while (0)

#define LDESK_LOGW(fmt, ...)                                                 \
    do                                                                       \
    {                                                                        \
        if (ldesk::log_cat() != nullptr)                                     \
            zlog_warn(ldesk::log_cat(), fmt, ##__VA_ARGS__);                 \
        else fprintf(stderr, "ldesk W: " fmt "\n", ##__VA_ARGS__);           \
    } while (0)

#define LDESK_LOGE(fmt, ...)                                                 \
    do                                                                       \
    {                                                                        \
        if (ldesk::log_cat() != nullptr)                                     \
            zlog_error(ldesk::log_cat(), fmt, ##__VA_ARGS__);                \
        else fprintf(stderr, "ldesk E: " fmt "\n", ##__VA_ARGS__);          \
    } while (0)

#endif /* LDESK_CORE_LOG_H */
