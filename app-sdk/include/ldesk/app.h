/**
 * @file    app.h
 * @brief   ldesk 应用 SDK 公共头文件(运行时 ABI 契约)
 * @note    应用只依赖本头文件与 LVGL;不得直接访问 DRM/输入设备。
 *          ABI 主版本必须与 manifest 中的 runtime_abi 一致。
 * @version 0.1.0
 * @date    2026-11-25
 */
#ifndef LDESK_APP_H
#define LDESK_APP_H

#include <lvgl.h>

/** 当前运行时 ABI 主版本;不兼容变更时递增 */
#define LDESK_RUNTIME_ABI 1

#if defined(__GNUC__)
#define LDESK_APP_EXPORT __attribute__((visibility("default")))
#else
#define LDESK_APP_EXPORT
#endif

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief  应用入口
 * @param  parent  应用根容器,尺寸等于 Shell 分配的逻辑内容区
 * @return 0 成功;非 0 表示启动失败,宿主会回收容器并卸载模块
 */
LDESK_APP_EXPORT int ldesk_app_main(lv_obj_t *parent);

/**
 * @brief  应用退出钩子(可选)
 * @note   应用必须在这里删除自己创建的 LVGL timer、关闭 fd、释放资源。
 *         未实现时宿主只回收容器与模块句柄,残留 timer 可能访问已卸载代码。
 */
LDESK_APP_EXPORT void ldesk_app_deinit(void);

/**
 * @brief  请求关闭当前应用(窗口 × / exit 命令)
 * @note   app-host 中会结束进程并让 Shell 重新接管;inprocess 中会异步关闭
 *         前台实例。
 */
void ldesk_app_request_close(void);

/**
 * @brief  请求回到桌面,但保留应用实例在后台运行
 * @note   app-host 会挂起 LVGL 循环并让出显示/输入,再次点击图标时从当前
 *         页面和状态继续。inprocess 运行时没有后台进程可保留,会退化为关闭。
 */
void ldesk_app_request_home(void);

/**
 * @brief  请求打开另一个应用并传入文件路径
 * @note   app-host 会先挂起当前应用并回到 Shell,Shell 再启动目标应用并把
 *         `LDESK_APP_FILE` 传给目标。当前 app-host 的 Shell 不支持该请求时
 *         函数安全地不执行任何操作。
 */
void ldesk_app_open_file(const char *app_id, const char *path);

#ifdef __cplusplus
}
#endif

#endif /* LDESK_APP_H */
