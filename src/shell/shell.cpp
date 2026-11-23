/**
 * @file    shell.cpp
 * @brief   桌面 Shell 实现
 * @version 0.2.0
 * @date    2026-11-23
 */
#include "shell.h"
#include "core/app_mgr.h"
#include "core/log.h"

#include <ctime>

namespace ldesk
{

namespace
{

struct ShellCtx
{
    AppManager *mgr = nullptr;
    float scale = 1.0f;
    lv_obj_t *launcher = nullptr;    ///< 启动器面板
    lv_obj_t *task_apps = nullptr;   ///< 任务栏运行中应用区
    lv_obj_t *clock_label = nullptr;
};

ShellCtx g_shell;

/**
 * @brief  刷新任务栏运行中应用按钮
 * @note   简单可靠:每秒重建一次按钮,应用规模小,开销可忽略
 */
void taskbar_refresh()
{
    lv_obj_clean(g_shell.task_apps);

    for (const AppInfo &info : g_shell.mgr->apps())
    {
        if (!info.running())
        {
            continue;
        }

        lv_obj_t *btn = lv_button_create(g_shell.task_apps);
        lv_obj_set_size(btn, LV_SIZE_CONTENT, LV_SIZE_CONTENT);

        bool is_fg = (g_shell.mgr->foreground_app() != nullptr &&
                     g_shell.mgr->foreground_app()->id == info.id);
        lv_obj_t *label = lv_label_create(btn);
        lv_label_set_text_fmt(label, "%s%s", info.name.c_str(), is_fg ? " ●" : "");

        /* user_data 指向 m_apps 中的稳定条目,scan 完成后 vector 不再变动 */
        lv_obj_add_event_cb(btn, [](lv_event_t *e)
        {
            const AppInfo *app = static_cast<const AppInfo *>(lv_event_get_user_data(e));
            g_shell.mgr->foreground(app->id);
        }, LV_EVENT_CLICKED, (void *)&info);

        /* 前台应用附关闭按钮 */
        if (is_fg)
        {
            lv_obj_t *close_btn = lv_button_create(g_shell.task_apps);
            lv_obj_set_size(close_btn, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
            lv_obj_t *x = lv_label_create(close_btn);
            lv_label_set_text(x, "✕");
            lv_obj_add_event_cb(close_btn, [](lv_event_t *e)
            {
                AppInfo *fg = g_shell.mgr->foreground_app();
                if (fg != nullptr)
                {
                    g_shell.mgr->close(fg->id);
                }
            }, LV_EVENT_CLICKED, nullptr);
        }
    }
}

/**
 * @brief  时钟与任务栏周期刷新(1s)
 */
void shell_timer_cb(lv_timer_t *)
{
    time_t now = time(nullptr);
    struct tm tm_buf = {};
    localtime_r(&now, &tm_buf);
    char text[16];
    strftime(text, sizeof(text), "%H:%M", &tm_buf);
    lv_label_set_text(g_shell.clock_label, text);

    taskbar_refresh();
}

/**
 * @brief  打开/关闭启动器
 */
void launcher_toggle(bool show)
{
    if (show)
    {
        lv_obj_remove_flag(g_shell.launcher, LV_OBJ_FLAG_HIDDEN);
        /* 打开启动器时刷新应用列表 */
        lv_obj_clean(lv_obj_get_child(g_shell.launcher, 0));
        lv_obj_t *grid = lv_obj_get_child(g_shell.launcher, 0);

        for (const AppInfo &info : g_shell.mgr->apps())
        {
            lv_obj_t *btn = lv_button_create(grid);
            lv_obj_set_size(btn, 120 * g_shell.scale, 100 * g_shell.scale);

            lv_obj_t *label = lv_label_create(btn);
            lv_label_set_text_fmt(label, "%s\n%s", info.name.c_str(),
                                  info.running() ? "(运行中)" : "");

            lv_obj_add_event_cb(btn, [](lv_event_t *e)
            {
                const AppInfo *app = static_cast<const AppInfo *>(lv_event_get_user_data(e));
                g_shell.mgr->launch(app->id);
                launcher_toggle(false);
            }, LV_EVENT_CLICKED, (void *)&info);
        }
    }
    else
    {
        lv_obj_add_flag(g_shell.launcher, LV_OBJ_FLAG_HIDDEN);
    }
}

} /* namespace */

lv_obj_t *shell_init(lv_obj_t *screen, AppManager *mgr, float scale)
{
    g_shell.mgr = mgr;
    g_shell.scale = scale;

    const int bar_h = (int)(48 * scale);

    /* 根布局:内容区 + 底部任务栏 */
    lv_obj_set_flex_flow(screen, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(screen, 0, 0);
    lv_obj_set_style_bg_color(screen, lv_color_hex(0x0f1115), 0);

    lv_obj_t *content = lv_obj_create(screen);
    lv_obj_set_width(content, lv_pct(100));
    lv_obj_set_flex_grow(content, 1);
    lv_obj_set_style_pad_all(content, 0, 0);
    lv_obj_set_style_border_width(content, 0, 0);
    lv_obj_set_style_bg_color(content, lv_color_hex(0x0f1115), 0);

    /* 启动器:内容区上的覆盖面板,默认隐藏 */
    g_shell.launcher = lv_obj_create(content);
    lv_obj_set_size(g_shell.launcher, lv_pct(100), lv_pct(100));
    lv_obj_set_style_bg_color(g_shell.launcher, lv_color_hex(0x161a22), 0);
    lv_obj_set_style_border_width(g_shell.launcher, 0, 0);
    lv_obj_add_flag(g_shell.launcher, LV_OBJ_FLAG_HIDDEN);

    lv_obj_t *grid = lv_obj_create(g_shell.launcher);
    lv_obj_set_size(grid, lv_pct(100), lv_pct(100));
    lv_obj_set_style_pad_all(grid, 20 * (int)scale, 0);
    lv_obj_set_style_border_width(grid, 0, 0);
    lv_obj_set_style_bg_opa(grid, LV_OPA_TRANSP, 0);
    lv_obj_set_flex_flow(grid, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(grid, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_SPACE_EVENLY);

    /* 任务栏 */
    lv_obj_t *bar = lv_obj_create(screen);
    lv_obj_set_size(bar, lv_pct(100), bar_h);
    lv_obj_set_style_pad_all(bar, 4 * (int)scale, 0);
    lv_obj_set_style_border_width(bar, 0, 0);
    lv_obj_set_style_bg_color(bar, lv_color_hex(0x1c2029), 0);
    lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(bar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    /* 启动按钮 */
    lv_obj_t *start = lv_button_create(bar);
    lv_obj_add_event_cb(start, [](lv_event_t *)
    {
        launcher_toggle(lv_obj_has_flag(g_shell.launcher, LV_OBJ_FLAG_HIDDEN));
    }, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *start_label = lv_label_create(start);
    lv_label_set_text(start_label, "ldesk");
    lv_obj_set_style_text_font(start_label, &lv_font_montserrat_14, 0);

    /* 运行中应用区 */
    g_shell.task_apps = lv_obj_create(bar);
    lv_obj_set_flex_grow(g_shell.task_apps, 1);
    lv_obj_set_height(g_shell.task_apps, lv_pct(100));
    lv_obj_set_style_pad_all(g_shell.task_apps, 0, 0);
    lv_obj_set_style_border_width(g_shell.task_apps, 0, 0);
    lv_obj_set_style_bg_opa(g_shell.task_apps, LV_OPA_TRANSP, 0);
    lv_obj_set_flex_flow(g_shell.task_apps, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(g_shell.task_apps, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);

    /* 时钟 */
    g_shell.clock_label = lv_label_create(bar);
    lv_obj_set_style_text_font(g_shell.clock_label, &lv_font_montserrat_14, 0);
    lv_label_set_text(g_shell.clock_label, "--:--");

    taskbar_refresh();
    lv_timer_create(shell_timer_cb, 1000, nullptr);
    return content;
}

} /* namespace ldesk */
