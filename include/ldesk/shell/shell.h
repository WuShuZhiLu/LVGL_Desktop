/**
 * @file    shell.h
 * @brief   桌面 Shell:任务栏 + 启动器 + 时钟
 * @note    布局:screen = 内容区(flex grow) + 底部任务栏;
 *          启动器为内容区上的覆盖面板,启动按钮切换
 * @version 0.2.0
 * @date    2026-11-23
 */
#ifndef LDESK_SHELL_SHELL_H
#define LDESK_SHELL_SHELL_H

#include <lvgl.h>

#include <string>

namespace ldesk
{

class AppManager;

/**
 * @brief  创建 Shell 并绑定应用管理器
 * @param  screen  根屏幕
 * @param  mgr     应用管理器(需已完成 init)
 * @param  scale   全局缩放比(conf.ui.scale)
 * @return 内容区指针,AppManager::init 需要它
 */
lv_obj_t *shell_init(lv_obj_t *screen, AppManager *mgr, float scale,
                     const std::string &wallpaper);

/**
 * @brief  屏幕尺寸变化时重排 Shell 顶层布局
 */
void shell_resize();

/**
 * @brief  设置/语言/主题/壁纸发生变化后重建桌面
 */
void shell_reload();

} /* namespace ldesk */

#endif /* LDESK_SHELL_SHELL_H */
