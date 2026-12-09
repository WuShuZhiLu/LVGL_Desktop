/**
 * @file    shell.cpp
 * @brief   手机式桌面 Shell:顶部状态栏 + 中间应用图标 + 底部 dock
 */
#include <ldesk/shell/shell.h>
#include <ldesk/app/app_manager.h>
#include <ldesk/core/log.h>
#include <ldesk/font.h>
#include <ldesk/i18n.h>
#include <ldesk/layout.h>
#include <ldesk/settings.h>
#include <ldesk/theme.h>
#include <ldesk/ui/font.h>
#include <ldesk/image.h>
#include <ldesk/ui/image_view.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <deque>
#include <map>

#include <dirent.h>
#include <unistd.h>
#include <vector>


namespace ldesk
{

namespace
{

lv_image_dsc_t g_wallpaper_dsc;
ldesk_raw_image_t g_wallpaper_raw;

void wallpaper_fade_cb(void *var, int32_t value)
{
    if (value < 0) value = 0;
    if (value > 255) value = 255;
    lv_obj_set_style_opa(static_cast<lv_obj_t *>(var), (lv_opa_t)value, 0);
}

void start_wallpaper_fade(lv_obj_t *wallpaper)
{
    if (wallpaper == nullptr) return;
    lv_obj_set_style_opa(wallpaper, LV_OPA_TRANSP, 0);
    lv_anim_t anim;
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, wallpaper);
    lv_anim_set_values(&anim, 0, 255);
    lv_anim_set_duration(&anim, 220);
    lv_anim_set_path_cb(&anim, lv_anim_path_ease_out);
    lv_anim_set_exec_cb(&anim, wallpaper_fade_cb);
    lv_anim_start(&anim);
}

struct ShellCtx
{
    AppManager *mgr = nullptr;
    float scale = 1.0f;
    bool light = false;
    lv_obj_t *content = nullptr;
    lv_obj_t *icons = nullptr;
    lv_obj_t *status = nullptr;
    lv_obj_t *dock = nullptr;
    lv_obj_t *wallpaper = nullptr;
    lv_obj_t *clock = nullptr;
    lv_obj_t *date = nullptr;
    lv_obj_t *net_status = nullptr;
    lv_obj_t *signal_status = nullptr;
    lv_obj_t *batt_status = nullptr;
    lv_obj_t *power_status = nullptr;
    lv_obj_t *big_clock_box = nullptr;
    lv_obj_t *big_clock = nullptr;
    lv_obj_t *big_date = nullptr;
    lv_timer_t *timer = nullptr;
    bool desk = false;
    bool portrait = false;
    lv_obj_t *dock_bubble = nullptr;
    std::string dock_bubble_app;
    std::string wallpaper_path;
};

ShellCtx g_shell;

std::map<std::string, const lv_image_dsc_t *> &app_icon_cache()
{
    static std::map<std::string, const lv_image_dsc_t *> cache;
    return cache;
}

/**
 * @brief  LVGL 图像路径需要长期存活,这里保存本次会话中用到的路径
 */
void add_to_focus_group(lv_obj_t *obj)
{
    lv_group_t *group = lv_group_get_default();
    if (group != nullptr)
    {
        lv_group_add_obj(group, obj);
    }
}

/**
 * @brief 桌面视觉主题:颜色/圆角/间距/尺寸集中在这里
 */
struct Theme
{
    static constexpr uint32_t status_bg = 0x0b0d10;
    static constexpr uint32_t dock_bg   = 0x141414;
    static constexpr uint32_t tile_bg   = 0x0a84ff;
    static constexpr uint8_t status_opa = 40;
    static constexpr uint8_t dock_opa   = 100;

    static constexpr int status_h = 48;
    static constexpr int dock_h   = 96;
    static constexpr int dock_width_pct = 42; /* 70% * 60%: 40% shorter */
    static constexpr int tile     = 64;
    static constexpr int gap      = 16;
    static constexpr int pad      = 16;
    static constexpr int dock_radius = 28;
    static constexpr int tile_radius  = 10;
};

lv_color_t text_color();

/**
 * @brief 应用显示名:优先翻译表(app.<id>),没有则用 manifest 名
 */
const char *app_label(const AppInfo &app)
{
    const std::string key = "app." + app.id;
    const char *tr = ldesk_i18n_tr(key.c_str());
    return (tr != key) ? tr : app.name.c_str();
}

const lv_font_t *shell_font(int size, const lv_font_t *fallback)
{
    const lv_font_t *full = ldesk_app_font_cjk(size);
    return full != nullptr ? full : fallback;
}

/**
 * @brief 预制图标档位(降序),与 scripts/gen_app_icons.py 的输出保持一致
 */
constexpr int kIconSizes[] = {256, 192, 160, 128, 96, 80, 64, 48};

/**
 * @brief 取应用图标在 size 尺寸下的图像描述符并缓存
 * @note  icon 为图标目录,内含各档位 <边长>.png;选用不小于 size 的最小档位,
 *        整档直接解码,否则从该档缩放
 * @return 成功返回缓存的描述符;图标无法解码时返回 nullptr
 */
const lv_image_dsc_t *app_icon_image(const AppInfo &app, int size)
{
    const std::string key = app.dir + "/" + app.icon + "@" + std::to_string(size);
    auto &cache = app_icon_cache();
    auto found = cache.find(key);
    if (found != cache.end())
    {
        return found->second;
    }
    const std::string base = app.dir + "/" + app.icon;
    const int count = (int)(sizeof(kIconSizes) / sizeof(kIconSizes[0]));
    /* 取不小于图块的最小档;图块超过最大档时用最大档 */
    int bucket = kIconSizes[0];
    for (int idx = count - 1; idx >= 0; idx--)
    {
        if (kIconSizes[idx] >= size)
        {
            bucket = kIconSizes[idx];
            break;
        }
    }
    const std::string path = base + "/" + std::to_string(bucket) + ".png";
    ldesk_raw_image_t raw = {};
    /* 档位比图块大时面积平均缩小,比图块小时(图块超过最大档)双线性放大 */
    const ldesk_status_t status = bucket == size
        ? ldesk_image_decode(path.c_str(), &raw)
        : bucket > size ? ldesk_image_scale(path.c_str(), size, size, &raw)
                        : ldesk_image_cover(path.c_str(), size, size, &raw);
    if (status != LDESK_OK)
    {
        LDESK_LOGW("app icon decode failed: %s", path.c_str());
        return nullptr;
    }
    const lv_image_dsc_t *dsc = ui::image_view(&raw);
    cache[key] = dsc;
    return dsc;
}

/**
 * @brief  Common press feedback for launch/dock icons.
 * @note   Animating bg_opa is a plain fill; scaling the button would create a
 *         transform layer per icon.
 */
const lv_style_transition_dsc_t *icon_press_transition()
{
    static lv_style_transition_dsc_t transition;
    static const lv_style_prop_t props[] = {LV_STYLE_BG_OPA, 0};
    static bool ready = false;
    if (!ready)
    {
        lv_style_transition_dsc_init(&transition, props,
                                     lv_anim_path_ease_out, 80, 0, nullptr);
        ready = true;
    }
    return &transition;
}

/**
 * @brief 创建应用图标:直接显示包内 PNG + 可选下方文字,不额外套纯色框
 * @param show_label  false for dock icons (icons only)
 */
lv_obj_t *make_app_icon(lv_obj_t *parent, const AppInfo &app, bool show_label = true,
                        bool rail = false)
{
    const int tile = (int)(Theme::tile * g_shell.scale);
    const int label_h = (int)(30 * g_shell.scale);
    const bool large = lv_display_get_horizontal_resolution(nullptr) >= 1000;
    const int rail_icon = large ? (int)(68 * g_shell.scale)
                                : (int)(54 * g_shell.scale);
    const int icon_size = rail ? rail_icon : tile;
    const int width = rail ? (int)((large ? 120 : 110) * g_shell.scale) : tile;
    const int height = rail
        ? rail_icon + (int)((large ? 28 : 24) * g_shell.scale)
        : (show_label ? tile + label_h : tile);
    lv_obj_t *btn = lv_button_create(parent);
    lv_obj_set_size(btn, width, height);
    lv_obj_set_flex_flow(btn, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(btn, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(btn, 0, 0);
    lv_obj_set_style_pad_gap(btn, rail ? (int)((large ? 6 : 5) * g_shell.scale)
                                       : (int)(3 * g_shell.scale), 0);
    lv_obj_set_style_bg_opa(btn, LV_OPA_TRANSP, 0);
    lv_obj_set_style_radius(btn, (int)(10 * g_shell.scale), 0);
    static const bool has_mouse = []() {
        const char *value = getenv("LDESK_HAS_MOUSE");
        return value != nullptr && strcmp(value, "1") == 0;
    }();
    if (has_mouse)
    {
        lv_obj_set_style_bg_color(btn, text_color(), LV_STATE_HOVERED);
        lv_obj_set_style_bg_opa(btn, 14, LV_STATE_HOVERED);
    }
    lv_obj_set_style_bg_color(btn, text_color(), LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(btn, 26, LV_STATE_PRESSED);
    lv_obj_set_style_transition(btn, icon_press_transition(), 0);
    lv_obj_set_style_border_width(btn, 0, 0);
    lv_obj_set_style_shadow_width(btn, 0, 0);
    add_to_focus_group(btn);

    bool shown = false;
    if (!app.icon.empty() && !app.dir.empty())
    {
        lv_obj_t *img = lv_image_create(btn);
        lv_obj_set_size(img, icon_size, icon_size);
        /* 预制多档图标按图块尺寸选档后缓存:避免 LVGL 每帧重解码与最近邻缩放 */
        const lv_image_dsc_t *dsc = app_icon_image(app, icon_size);
        if (dsc != nullptr)
        {
            lv_image_set_src(img, dsc);
            shown = true;
        }
    }
    const lv_font_t *label_font = rail
        ? shell_font(large ? 13 : 12, &lv_font_montserrat_14)
        : ldesk_ui_font();
    if (!shown)
    {
        lv_obj_t *label = lv_label_create(btn);
        lv_label_set_text(label, app_label(app));
        lv_obj_set_style_text_font(label, label_font, 0);
        lv_obj_set_style_text_color(label, text_color(), 0);
    }

    if (show_label)
    {
        lv_obj_t *text = lv_label_create(btn);
        lv_label_set_text(text, app_label(app));
        lv_obj_set_style_text_font(text, label_font, 0);
        lv_obj_set_style_text_color(text, text_color(), 0);
        if (rail)
        {
            lv_obj_set_width(text, lv_pct(100));
            lv_obj_set_style_text_align(text, LV_TEXT_ALIGN_CENTER, 0);
            lv_label_set_long_mode(text, LV_LABEL_LONG_DOT);
        }
    }
    return btn;
}

lv_color_t text_color()
{
    return lv_color_hex(ldesk_theme_current()->text);
}

void desktop_refresh();
void dock_refresh();

void dock_clear_bubble()
{
    if (g_shell.dock_bubble != nullptr)
    {
        if (lv_obj_is_valid(g_shell.dock_bubble))
        {
            lv_obj_delete(g_shell.dock_bubble);
        }
        g_shell.dock_bubble = nullptr;
    }
    g_shell.dock_bubble_app.clear();
}

void dock_close_bubble_cb(lv_event_t *e)
{
    auto *app = static_cast<AppInfo *>(lv_event_get_user_data(e));
    lv_obj_t *bubble = static_cast<lv_obj_t *>(lv_event_get_target(e));
    if (g_shell.dock_bubble == bubble)
    {
        g_shell.dock_bubble = nullptr;
        g_shell.dock_bubble_app.clear();
        /* Deferred: this callback is running inside the bubble's CLICKED event. */
        lv_obj_delete_async(bubble);
    }
    if (app != nullptr && app->running() && g_shell.mgr != nullptr)
    {
        g_shell.mgr->close(app->id);
    }
    desktop_refresh();
    dock_refresh();
}

void dock_show_bubble(const AppInfo &app, lv_obj_t *anchor)
{
    dock_clear_bubble();
    if (anchor == nullptr || g_shell.mgr == nullptr) return;

    lv_area_t area = {};
    lv_obj_get_coords(anchor, &area);
    lv_area_t dock_area = area;
    lv_obj_t *dock = lv_obj_get_parent(anchor);
    if (dock != nullptr)
    {
        lv_obj_get_coords(dock, &dock_area);
    }

    const int size = (int)(32 * g_shell.scale);
    const int gap = std::max(5, (int)(7 * g_shell.scale));
    const int screen_w = lv_obj_get_width(lv_screen_active());
    int x = (area.x1 + area.x2) / 2 - size / 2;
    /* The prototype bubble sits above the dock, not above the icon: its
       bottom edge is dock_top - 7, with a small triangle pointing down. */
    int y = dock_area.y1 - gap - size;
    if (x < 4) x = 4;
    if (x + size > screen_w - 4) x = screen_w - size - 4;
    if (y < 4) y = dock_area.y2 + gap;

    const uint32_t danger = ldesk_theme_current()->dark ? 0xff453a : 0xc62828;
    lv_obj_t *bubble = lv_button_create(lv_screen_active());
    lv_obj_add_flag(bubble, LV_OBJ_FLAG_IGNORE_LAYOUT);
    lv_obj_add_flag(bubble, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    lv_obj_set_size(bubble, size, size);
    lv_obj_set_pos(bubble, x, y);
    lv_obj_set_style_radius(bubble, 999, 0);
    lv_obj_set_style_border_width(bubble, 0, 0);
    lv_obj_set_style_pad_all(bubble, 0, 0);
    lv_obj_set_style_bg_color(bubble, lv_color_hex(danger), 0);
    lv_obj_set_style_bg_opa(bubble, LV_OPA_COVER, 0);
    lv_obj_set_style_shadow_width(bubble, (int)(10 * g_shell.scale), 0);
    lv_obj_set_style_shadow_opa(bubble, 60, 0);
    lv_obj_set_style_shadow_color(bubble, lv_color_hex(0x000000), 0);
    lv_obj_set_style_shadow_offset_y(bubble, 2, 0);

    lv_obj_t *arrow = lv_obj_create(bubble);
    lv_obj_add_flag(arrow, LV_OBJ_FLAG_IGNORE_LAYOUT);
    lv_obj_clear_flag(arrow, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(arrow, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(arrow, (int)(9 * g_shell.scale), (int)(9 * g_shell.scale));
    lv_obj_set_pos(arrow, (size - (int)(9 * g_shell.scale)) / 2,
                   size - (int)(4 * g_shell.scale));
    lv_obj_set_style_radius(arrow, 1, 0);
    lv_obj_set_style_border_width(arrow, 0, 0);
    lv_obj_set_style_bg_color(arrow, lv_color_hex(danger), 0);
    lv_obj_set_style_bg_opa(arrow, LV_OPA_COVER, 0);
    lv_obj_set_style_transform_pivot_x(arrow, (int)(4.5 * g_shell.scale), 0);
    lv_obj_set_style_transform_pivot_y(arrow, (int)(4.5 * g_shell.scale), 0);
    lv_obj_set_style_transform_rotation(arrow, 450, 0);

    /* Draw the X with two bars: the prototype glyph is an SVG, and a font
       "×" is missing in the Montserrat subset. */
    const int bar_w = std::max(8, (int)(10 * g_shell.scale));
    const int bar_h = std::max(2, (int)(2 * g_shell.scale));
    for (int direction = -1; direction <= 1; direction += 2)
    {
        lv_obj_t *bar = lv_obj_create(bubble);
        lv_obj_add_flag(bar, LV_OBJ_FLAG_IGNORE_LAYOUT);
        lv_obj_clear_flag(bar, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_clear_flag(bar, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_size(bar, bar_w, bar_h);
        lv_obj_set_pos(bar, (size - bar_w) / 2, (size - bar_h) / 2);
        lv_obj_set_style_radius(bar, bar_h, 0);
        lv_obj_set_style_border_width(bar, 0, 0);
        lv_obj_set_style_bg_color(bar, lv_color_hex(0xffffff), 0);
        lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
        lv_obj_set_style_transform_pivot_x(bar, bar_w / 2, 0);
        lv_obj_set_style_transform_pivot_y(bar, bar_h / 2, 0);
        lv_obj_set_style_transform_rotation(bar, direction * 450, 0);
    }
    lv_obj_move_foreground(bubble);

    g_shell.dock_bubble = bubble;
    g_shell.dock_bubble_app = app.id;
    lv_obj_add_event_cb(bubble, dock_close_bubble_cb, LV_EVENT_CLICKED,
                        const_cast<AppInfo *>(&app));

    /* Small pop-in so the long-press close affordance does not appear as a
       hard cut. The bubble is tiny, so the opacity layer stays cheap. */
    lv_obj_set_style_opa(bubble, LV_OPA_TRANSP, 0);
    lv_anim_t anim;
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, bubble);
    lv_anim_set_values(&anim, 0, 255);
    lv_anim_set_duration(&anim, 120);
    lv_anim_set_path_cb(&anim, lv_anim_path_ease_out);
    lv_anim_set_exec_cb(&anim, wallpaper_fade_cb);
    lv_anim_start(&anim);
}

void dock_long_pressed(lv_event_t *e)
{
    auto *app = static_cast<AppInfo *>(lv_event_get_user_data(e));
    if (app == nullptr || !app->running()) return;

    /* Do not let the release open/foreground the app after a long press. */
    lv_indev_t *indev = lv_indev_active();
    if (indev != nullptr)
    {
        lv_indev_wait_release(indev);
    }
    dock_show_bubble(*app, static_cast<lv_obj_t *>(lv_event_get_target(e)));
}

void dock_dismiss_pressed(lv_event_t *)
{
    dock_clear_bubble();
}

void refresh_desktop_cb(lv_timer_t *)
{
    desktop_refresh();
    dock_refresh();
}

/* Rebuilding the icon row and dock takes long enough to be visible right at
   the end of an app handoff. Let the restored desktop paint first. */
void refresh_desktop_soon()
{
    lv_timer_t *timer = lv_timer_create(refresh_desktop_cb, 30, nullptr);
    if (timer != nullptr) lv_timer_set_repeat_count(timer, 1);
}

void open_app(const std::string &id)
{
    if (g_shell.mgr == nullptr)
    {
        return;
    }
    AppInfo *app = nullptr;
    for (const AppInfo &item : g_shell.mgr->apps())
    {
        if (item.id == id)
        {
            app = const_cast<AppInfo *>(&item);
            break;
        }
    }
    if (app == nullptr)
    {
        LDESK_LOGW("no app '%s' for dock/icon", id.c_str());
        return;
    }
    if (app->running())
    {
        g_shell.mgr->foreground(app->id);
    }
    else
    {
        g_shell.mgr->launch(app->id);
    }

    /* A foreground app can ask the Shell to open a file in another app.  The
       request arrives on the app-host control socket before it backgrounds. */
    std::string next_id;
    std::string next_file;
    while (g_shell.mgr->process_runtime().take_pending_launch(next_id, next_file))
    {
        g_shell.mgr->launch_with_file(next_id, next_file);
    }

    refresh_desktop_soon();
}

void add_running_dot(lv_obj_t *btn, int icon_size)
{
    /* Keep the dot inside the button's flex layout: a child positioned below
       a 64 px button is clipped by LVGL and never reached the framebuffer. */
    const int dot = std::max(5, (int)(5 * g_shell.scale));
    const int gap = std::max(1, (int)g_shell.scale);
    lv_obj_set_style_pad_gap(btn, gap, 0);
    lv_obj_set_height(btn, icon_size + gap + dot);

    lv_obj_t *indicator = lv_obj_create(btn);
    lv_obj_clear_flag(indicator, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(indicator, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(indicator, dot, dot);
    lv_obj_set_style_radius(indicator, 999, 0);
    lv_obj_set_style_border_width(indicator, 0, 0);
    lv_obj_set_style_bg_color(indicator, lv_color_hex(ldesk_theme_current()->accent), 0);
    lv_obj_set_style_bg_opa(indicator, LV_OPA_COVER, 0);
}

lv_obj_t *make_dock_button(lv_obj_t *parent, const AppInfo &app)
{
    lv_obj_t *btn = make_app_icon(parent, app, false);
    if (!app.running())
    {
        return btn;
    }
    add_running_dot(btn, (int)(Theme::tile * g_shell.scale));
    return btn;
}

std::vector<const AppInfo *> ordered_apps()
{
    std::vector<const AppInfo *> apps;
    if (g_shell.mgr == nullptr) return apps;
    for (const AppInfo &info : g_shell.mgr->apps())
    {
        apps.push_back(&info);
    }
    std::sort(apps.begin(), apps.end(),
              [](const AppInfo *a, const AppInfo *b)
              {
                  if (a->dock != b->dock) return a->dock;
                  if (a->dock_order != b->dock_order)
                      return a->dock_order < b->dock_order;
                  return a->id < b->id;
              });
    return apps;
}

void desktop_refresh()
{
    if (g_shell.icons == nullptr || g_shell.mgr == nullptr)
    {
        return;
    }
    lv_obj_clean(g_shell.icons);

    for (const AppInfo *info : ordered_apps())
    {
        lv_obj_t *btn = make_app_icon(g_shell.icons, *info, true, g_shell.desk);
        if (!g_shell.desk)
        {
            lv_obj_set_width(btn, (int)(88 * g_shell.scale));
        }

        AppInfo *app = const_cast<AppInfo *>(info);
        lv_obj_add_event_cb(btn, [](lv_event_t *e)
                            {
                                auto *app = static_cast<AppInfo *>(lv_event_get_user_data(e));
                                open_app(app->id);
                            }, LV_EVENT_CLICKED, app);
    }
}

void dock_refresh()
{
    if (g_shell.dock == nullptr || g_shell.mgr == nullptr)
    {
        return;
    }
    dock_clear_bubble();
    lv_obj_clean(g_shell.dock);

    /* dock 固定应用:由包 manifest 的 dock 字段决定, dock_order 决定顺序 */
    for (const AppInfo *info : ordered_apps())
    {
        if (!info->dock) continue;
        lv_obj_t *btn = make_dock_button(g_shell.dock, *info);
        AppInfo *app = const_cast<AppInfo *>(info);
        lv_obj_add_event_cb(btn, [](lv_event_t *e)
                            {
                                auto *app = static_cast<AppInfo *>(lv_event_get_user_data(e));
                                open_app(app->id);
                            }, LV_EVENT_CLICKED, app);
        lv_obj_add_event_cb(btn, dock_long_pressed, LV_EVENT_LONG_PRESSED, app);
    }

    /* 运行中但不在 dock 固定栏的应用:按 id 排序, 避免目录扫描顺序抖动 */
    for (const AppInfo *info : ordered_apps())
    {
        if (!info->running() || info->dock) continue;
        lv_obj_t *btn = make_dock_button(g_shell.dock, *info);
        AppInfo *app = const_cast<AppInfo *>(info);
        lv_obj_add_event_cb(btn, [](lv_event_t *e)
                            {
                                auto *app = static_cast<AppInfo *>(lv_event_get_user_data(e));
                                open_app(app->id);
                            }, LV_EVENT_CLICKED, app);
        lv_obj_add_event_cb(btn, dock_long_pressed, LV_EVENT_LONG_PRESSED, app);
    }
}

std::string sys_text(const std::string &path)
{
    FILE *f = fopen(path.c_str(), "rb");
    if (f == nullptr) return {};
    char buf[128] = {};
    const size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    std::string out(buf, n);
    while (!out.empty() && (out.back() == '\n' || out.back() == '\r'))
        out.pop_back();
    return out;
}

int sys_int(const std::string &path, int fallback)
{
    const std::string text = sys_text(path);
    if (text.empty()) return fallback;
    return atoi(text.c_str());
}

int wifi_quality()
{
    FILE *file = fopen("/proc/net/wireless", "rb");
    if (file == nullptr) return -1;
    char line[256];
    int quality = -1;
    while (fgets(line, sizeof(line), file) != nullptr)
    {
        char ifname[32] = {};
        int status = 0;
        int link = 0;
        if (sscanf(line, "%31[^:]: %d %d", ifname, &status, &link) == 3 &&
            strncmp(ifname, "wl", 2) == 0)
        {
            if (link < 0) link = 0;
            if (link > 100) link = 100;
            quality = link;
            break;
        }
    }
    fclose(file);
    return quality;
}

void update_status()
{
    bool wifi = false;
    bool wired = false;
    if (DIR *dir = opendir("/sys/class/net"))
    {
        while (struct dirent *entry = readdir(dir))
        {
            const std::string name(entry->d_name);
            if (name == "." || name == ".." || name == "lo") continue;
            if (sys_text("/sys/class/net/" + name + "/operstate") != "up") continue;
            if (name.compare(0, 2, "wl") == 0) wifi = true;
            else if (name.compare(0, 2, "en") == 0 ||
                     name.compare(0, 3, "eth") == 0) wired = true;
        }
        closedir(dir);
    }
    const int quality = wifi ? wifi_quality() : -1;
    if (g_shell.net_status != nullptr)
    {
        if (wifi || wired)
        {
            lv_label_set_text(g_shell.net_status, wifi ? LV_SYMBOL_WIFI : "ETH");
            lv_obj_clear_flag(g_shell.net_status, LV_OBJ_FLAG_HIDDEN);
        }
        else
        {
            lv_obj_add_flag(g_shell.net_status, LV_OBJ_FLAG_HIDDEN);
        }
    }
    if (g_shell.signal_status != nullptr)
    {
        if (quality >= 0)
        {
            char pct[16];
            snprintf(pct, sizeof(pct), "%d%%", quality);
            lv_label_set_text(g_shell.signal_status, pct);
            lv_obj_clear_flag(g_shell.signal_status, LV_OBJ_FLAG_HIDDEN);
        }
        else
        {
            lv_obj_add_flag(g_shell.signal_status, LV_OBJ_FLAG_HIDDEN);
        }
    }

    int capacity = -1;
    bool charging = false;
    bool ac = false;
    bool battery_present = false;
    if (DIR *dir = opendir("/sys/class/power_supply"))
    {
        while (struct dirent *entry = readdir(dir))
        {
            const std::string name(entry->d_name);
            if (name == "." || name == "..") continue;
            const std::string base = "/sys/class/power_supply/" + name;
            const std::string type = sys_text(base + "/type");
            const bool has_capacity = access((base + "/capacity").c_str(), R_OK) == 0;
            if (type == "Battery" || has_capacity)
            {
                battery_present = true;
                int value = sys_int(base + "/capacity", -1);
                if (value < 0 || value > 100)
                {
                    /* Some drivers expose energy/charge counters instead of
                       a normalized capacity file. */
                    const int energy_now = sys_int(base + "/energy_now", -1);
                    const int energy_full = sys_int(base + "/energy_full", -1);
                    if (energy_now >= 0 && energy_full > 0)
                    {
                        value = energy_now * 100 / energy_full;
                    }
                    else
                    {
                        const int charge_now = sys_int(base + "/charge_now", -1);
                        const int charge_full = sys_int(base + "/charge_full", -1);
                        if (charge_now >= 0 && charge_full > 0)
                        {
                            value = charge_now * 100 / charge_full;
                        }
                    }
                }
                if (value >= 0 && value <= 100) capacity = value;
                if (sys_text(base + "/status") == "Charging") charging = true;
            }
            else if (type == "Mains" || type == "USB" || type == "USB_C" ||
                     access((base + "/online").c_str(), R_OK) == 0)
            {
                if (sys_int(base + "/online", 0) != 0) ac = true;
            }
        }
        closedir(dir);
    }
    if (g_shell.batt_status != nullptr)
    {
        if (capacity >= 0)
        {
            const char *icon = capacity >= 90 ? LV_SYMBOL_BATTERY_FULL
                              : capacity >= 65 ? LV_SYMBOL_BATTERY_3
                              : capacity >= 40 ? LV_SYMBOL_BATTERY_2
                              : capacity >= 15 ? LV_SYMBOL_BATTERY_1
                                               : LV_SYMBOL_BATTERY_EMPTY;
            char pct[32];
            snprintf(pct, sizeof(pct), "%s %d%%", icon, capacity);
            lv_label_set_text(g_shell.batt_status, pct);
            lv_obj_clear_flag(g_shell.batt_status, LV_OBJ_FLAG_HIDDEN);
        }
        else if (battery_present)
        {
            lv_label_set_text(g_shell.batt_status, "--%");
            lv_obj_clear_flag(g_shell.batt_status, LV_OBJ_FLAG_HIDDEN);
        }
        else
        {
            lv_obj_add_flag(g_shell.batt_status, LV_OBJ_FLAG_HIDDEN);
        }
    }
    if (g_shell.power_status != nullptr)
    {
        const bool external = ac || charging || !battery_present;
        if (external)
        {
            lv_label_set_text(g_shell.power_status, LV_SYMBOL_CHARGE " AC");
            lv_obj_clear_flag(g_shell.power_status, LV_OBJ_FLAG_HIDDEN);
        }
        else
        {
            lv_obj_add_flag(g_shell.power_status, LV_OBJ_FLAG_HIDDEN);
        }
    }
}

void shell_timer_cb(lv_timer_t *)
{
    static int status_tick = 0;
    if (status_tick++ % 5 == 0) update_status();
    time_t now = time(nullptr);
    struct tm tm_buf = {};
    localtime_r(&now, &tm_buf);
    char text[16];
    strftime(text, sizeof(text), "%H:%M", &tm_buf);
    if (g_shell.clock != nullptr)
    {
        lv_label_set_text(g_shell.clock, text);
    }

    char date_text[32];
    if (strncmp(ldesk_i18n_locale(), "zh", 2) == 0)
    {
        strftime(date_text, sizeof(date_text), "%Y年%m月%d日", &tm_buf);
    }
    else
    {
        strftime(date_text, sizeof(date_text), "%Y-%m-%d", &tm_buf);
    }
    if (g_shell.date != nullptr)
    {
        lv_label_set_text(g_shell.date, date_text);
    }
    if (g_shell.big_clock != nullptr)
    {
        lv_label_set_text(g_shell.big_clock, text);
    }
    if (g_shell.big_date != nullptr)
    {
        lv_label_set_text(g_shell.big_date, date_text);
    }
}

int dock_width_pct()
{
    if (g_shell.desk) return 30;
    /* Three 64 px dock icons plus gaps need more than 42% of a 480 px
       portrait canvas. */
    if (g_shell.portrait) return 62;
    return Theme::dock_width_pct;
}

} /* namespace */

void shell_resize()
{
    lv_obj_t *screen = lv_screen_active();
    const int32_t w = lv_obj_get_width(screen);
    const int32_t h = lv_obj_get_height(screen);
    const int status_h = (int)(Theme::status_h * g_shell.scale);
    const int dock_h = (int)(96 * g_shell.scale);

    if (g_shell.wallpaper != nullptr)
    {
        lv_obj_set_size(g_shell.wallpaper, w, h);
    }
    if (g_shell.status != nullptr)
    {
        lv_obj_set_size(g_shell.status, w, status_h);
        lv_obj_set_pos(g_shell.status, 0, 0);
    }
    if (g_shell.content != nullptr)
    {
        lv_obj_set_size(g_shell.content, w, h - status_h - dock_h);
        lv_obj_set_pos(g_shell.content, 0, status_h);
    }
    if (g_shell.dock != nullptr)
    {
        const int dock_w = w * dock_width_pct() / 100;
        lv_obj_set_size(g_shell.dock, dock_w, dock_h);
        lv_obj_set_pos(g_shell.dock, (w - dock_w) / 2, h - dock_h - 8);
    }
    if (g_shell.big_clock_box != nullptr)
    {
        if (g_shell.portrait)
        {
            lv_obj_align(g_shell.big_clock_box, LV_ALIGN_TOP_MID, 0,
                         status_h + (int)(26 * g_shell.scale));
        }
        else
        {
            lv_obj_align(g_shell.big_clock_box, LV_ALIGN_TOP_RIGHT,
                         (int)(-40 * g_shell.scale), (int)(72 * g_shell.scale));
        }
    }
}

lv_obj_t *shell_init(lv_obj_t *screen, AppManager *mgr, float scale,
                     const std::string &wallpaper)
{
    g_shell.mgr = mgr;
    g_shell.scale = scale;
    g_shell.dock_bubble = nullptr;
    g_shell.dock_bubble_app.clear();
    g_shell.big_clock_box = nullptr;
    g_shell.big_clock = nullptr;
    g_shell.big_date = nullptr;
    g_shell.wallpaper_path = wallpaper;
    const ldesk_theme_t *th = ldesk_theme_current();
    g_shell.light = !th->dark;

    const int status_h = (int)(Theme::status_h * scale);
    const int dock_h = (int)(Theme::dock_h * scale);
    const int32_t w = lv_obj_get_width(screen);
    const int32_t h = lv_obj_get_height(screen);

    const ldesk::ScreenLayout layout = ldesk::screen_layout(w, h);
    g_shell.portrait = layout.portrait;
    g_shell.desk = !layout.portrait && !layout.small;

    lv_obj_set_style_pad_all(screen, 0, 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_TRANSP, 0);

    /* 壁纸铺满整屏,作为最底层 */
    g_shell.wallpaper = lv_image_create(screen);
    /* Decode/scale/crop outside LVGL: TJPGD cannot upscale horizontally, and
       wallpaper files can be any size. ldesk_image_cover returns exactly w×h. */
    if (ldesk_image_cover(wallpaper.c_str(), w, h, &g_wallpaper_raw) == LDESK_OK)
    {
        g_wallpaper_dsc = {};
        g_wallpaper_dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
        g_wallpaper_dsc.header.cf = LV_COLOR_FORMAT_ARGB8888;
        g_wallpaper_dsc.header.w = w;
        g_wallpaper_dsc.header.h = h;
        g_wallpaper_dsc.header.stride = w * 4;
        g_wallpaper_dsc.data_size = (uint32_t)w * h * 4;
        g_wallpaper_dsc.data = g_wallpaper_raw.data;
        lv_image_set_src(g_shell.wallpaper, &g_wallpaper_dsc);
    }
    else
    {
        const std::string source = "S:" + wallpaper;
        lv_image_set_src(g_shell.wallpaper, source.c_str());
    }
    lv_obj_set_size(g_shell.wallpaper, w, h);
    lv_obj_set_pos(g_shell.wallpaper, 0, 0);
    lv_obj_clear_flag(g_shell.wallpaper, LV_OBJ_FLAG_CLICKABLE);
    lv_image_set_align(g_shell.wallpaper, LV_IMAGE_ALIGN_CENTER);
    lv_obj_move_to_index(g_shell.wallpaper, 0);
    start_wallpaper_fade(g_shell.wallpaper);

    /* 顶部状态栏:半透明深色 */
    g_shell.status = lv_obj_create(screen);
    lv_obj_clear_flag(g_shell.status, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(g_shell.status, w, status_h);
    lv_obj_set_pos(g_shell.status, 0, 0);
    lv_obj_set_style_pad_all(g_shell.status, 0, 0);
    lv_obj_set_style_radius(g_shell.status, 0, 0);
    lv_obj_set_style_border_width(g_shell.status, 0, 0);
    lv_obj_set_style_bg_color(g_shell.status, lv_color_hex(th->surface), 0);
    lv_obj_set_style_bg_opa(g_shell.status, 40, 0);
    lv_obj_set_style_pad_left(g_shell.status, 8, 0);
    lv_obj_set_style_pad_right(g_shell.status, 8, 0);
    lv_obj_set_flex_flow(g_shell.status, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(g_shell.status, LV_FLEX_ALIGN_SPACE_BETWEEN,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_add_event_cb(g_shell.status, dock_dismiss_pressed, LV_EVENT_PRESSED, nullptr);

    lv_obj_t *status_left = lv_obj_create(g_shell.status);
    lv_obj_remove_style_all(status_left);
    lv_obj_set_size(status_left, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(status_left, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(status_left, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(status_left, 10, 0);

    g_shell.clock = lv_label_create(status_left);
    lv_label_set_text(g_shell.clock, "--:--");
    lv_obj_set_style_text_font(g_shell.clock, ldesk_ui_font(), 0);
    lv_obj_set_style_text_color(g_shell.clock, text_color(), 0);

    /* 日期与时间同字体同颜色:两个标签行高一致,并排时基线自然对齐 */
    g_shell.date = lv_label_create(status_left);
    lv_label_set_text(g_shell.date, "");
    lv_obj_set_style_text_font(g_shell.date, ldesk_ui_font(), 0);
    lv_obj_set_style_text_color(g_shell.date, text_color(), 0);

    /* Portrait has the large clock below; avoid showing the same time twice. */
    if (g_shell.portrait)
    {
        lv_obj_add_flag(g_shell.clock, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(g_shell.date, LV_OBJ_FLAG_HIDDEN);
    }

    /* 右上角网络 / 电量 / 供电状态 */
    lv_obj_t *status_right = lv_obj_create(g_shell.status);
    lv_obj_remove_style_all(status_right);
    lv_obj_set_size(status_right, 264, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(status_right, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(status_right, LV_FLEX_ALIGN_END,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(status_right, 8, 0);

    g_shell.net_status = lv_label_create(status_right);
    lv_label_set_text(g_shell.net_status, LV_SYMBOL_WIFI);
    lv_obj_set_width(g_shell.net_status, 40);
lv_obj_set_height(g_shell.net_status, lv_font_get_line_height(ldesk_ui_font()));
lv_label_set_long_mode(g_shell.net_status, LV_LABEL_LONG_CLIP);
    lv_obj_set_style_text_align(g_shell.net_status, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_style_text_font(g_shell.net_status, ldesk_ui_font(), 0);
    lv_obj_set_style_text_color(g_shell.net_status, text_color(), 0);

    g_shell.signal_status = lv_label_create(status_right);
    lv_label_set_text(g_shell.signal_status, "86%");
    lv_obj_set_width(g_shell.signal_status, 44);
    lv_obj_set_height(g_shell.signal_status, lv_font_get_line_height(ldesk_ui_font()));
    lv_label_set_long_mode(g_shell.signal_status, LV_LABEL_LONG_CLIP);
    lv_obj_set_style_text_align(g_shell.signal_status, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_style_text_font(g_shell.signal_status, ldesk_ui_font(), 0);
    lv_obj_set_style_text_color(g_shell.signal_status, text_color(), 0);

    g_shell.batt_status = lv_label_create(status_right);
    lv_label_set_text(g_shell.batt_status, "--%");
    lv_obj_set_width(g_shell.batt_status, 88);
lv_obj_set_height(g_shell.batt_status, lv_font_get_line_height(ldesk_ui_font()));
lv_label_set_long_mode(g_shell.batt_status, LV_LABEL_LONG_CLIP);
    lv_obj_set_style_text_align(g_shell.batt_status, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_style_text_font(g_shell.batt_status, ldesk_ui_font(), 0);
    lv_obj_set_style_text_color(g_shell.batt_status, text_color(), 0);

    g_shell.power_status = lv_label_create(status_right);
    lv_label_set_text(g_shell.power_status, "AC");
    lv_obj_set_width(g_shell.power_status, 58);
lv_obj_set_height(g_shell.power_status, lv_font_get_line_height(ldesk_ui_font()));
lv_label_set_long_mode(g_shell.power_status, LV_LABEL_LONG_CLIP);
    lv_obj_set_style_text_align(g_shell.power_status, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_style_text_font(g_shell.power_status, ldesk_ui_font(), 0);
    lv_obj_set_style_text_color(g_shell.power_status, text_color(), 0);
    update_status();

    /* 中间桌面:图标层 + 应用容器层 */
    g_shell.content = lv_obj_create(screen);
    lv_obj_clear_flag(g_shell.content, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(g_shell.content, w, h - status_h - dock_h);
    lv_obj_set_pos(g_shell.content, 0, status_h);
    lv_obj_set_style_pad_all(g_shell.content, 0, 0);
    lv_obj_set_style_radius(g_shell.content, 0, 0);
    lv_obj_set_style_border_width(g_shell.content, 0, 0);
    lv_obj_set_style_bg_opa(g_shell.content, LV_OPA_TRANSP, 0);

    g_shell.icons = lv_obj_create(g_shell.content);
    lv_obj_clear_flag(g_shell.icons, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(g_shell.icons,
                    g_shell.desk ? (int)((w >= 1000 ? 260 : 200) * scale)
                                 : lv_pct(100),
                    lv_pct(100));
    lv_obj_set_pos(g_shell.icons, 0, 0);
    lv_obj_set_style_pad_left(g_shell.icons,
                              g_shell.portrait ? (int)(Theme::pad * scale)
                              : g_shell.desk ? (int)((w >= 1000 ? 54 : 36) * scale)
                                             : (int)(Theme::pad * scale), 0);
    lv_obj_set_style_pad_top(g_shell.icons,
                             g_shell.desk ? (int)(44 * scale)
                                          : (int)(Theme::pad * scale), 0);
    lv_obj_set_style_pad_right(g_shell.icons,
                               g_shell.portrait ? (int)(Theme::pad * scale) : 0, 0);
    lv_obj_set_style_pad_bottom(g_shell.icons,
                                g_shell.portrait ? (int)(12 * scale) : 0, 0);
    lv_obj_set_style_pad_gap(g_shell.icons,
                             g_shell.portrait ? (int)(20 * scale)
                             : g_shell.desk ? (int)((w >= 1000 ? 26 : 20) * scale)
                                            : (int)(Theme::gap * scale), 0);
    lv_obj_set_style_radius(g_shell.icons, 0, 0);
    lv_obj_set_style_border_width(g_shell.icons, 0, 0);
    lv_obj_set_style_bg_opa(g_shell.icons, LV_OPA_TRANSP, 0);
    lv_obj_set_flex_flow(g_shell.icons,
                         g_shell.desk ? LV_FLEX_FLOW_COLUMN : LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(g_shell.icons,
                          g_shell.portrait ? LV_FLEX_ALIGN_CENTER
                                           : LV_FLEX_ALIGN_START,
                          g_shell.portrait ? LV_FLEX_ALIGN_END
                                           : LV_FLEX_ALIGN_START,
                          g_shell.portrait ? LV_FLEX_ALIGN_CENTER
                                           : LV_FLEX_ALIGN_START);
    lv_obj_add_event_cb(g_shell.content, dock_dismiss_pressed, LV_EVENT_PRESSED, nullptr);

    /* 底部 dock */
    g_shell.dock = lv_obj_create(screen);
    lv_obj_clear_flag(g_shell.dock, LV_OBJ_FLAG_SCROLLABLE);
    int dock_count = 0;
    if (g_shell.mgr != nullptr)
    {
        for (const AppInfo &app : g_shell.mgr->apps())
        {
            if (app.dock) dock_count++;
        }
    }
    const int dock_tile = (int)(Theme::tile * scale);
    const int dock_gap = (int)(Theme::gap * scale);
    const int dock_pad = (int)(8 * scale);
    const int dock_needed = std::max(0, dock_count) * dock_tile +
                            std::max(0, dock_count - 1) * dock_gap + dock_pad * 2;
    int dock_w = w * dock_width_pct() / 100;
    if (dock_needed > dock_w)
    {
        dock_w = std::min(w - (int)(16 * scale), dock_needed);
    }
    lv_obj_set_size(g_shell.dock, dock_w, dock_h);
    lv_obj_set_pos(g_shell.dock, (w - dock_w) / 2, h - dock_h - 8);
    lv_obj_set_style_pad_all(g_shell.dock, (int)(8 * scale), 0);
    lv_obj_set_style_pad_gap(g_shell.dock, (int)(Theme::gap * scale), 0);
    lv_obj_set_style_radius(g_shell.dock, th->radius * 2, 0);
    lv_obj_set_style_border_width(g_shell.dock, 1, 0);
    lv_obj_set_style_border_color(g_shell.dock, lv_color_hex(th->border), 0);
    lv_obj_set_style_border_opa(g_shell.dock, th->dark ? 80 : 120, 0);
    lv_obj_set_style_bg_color(g_shell.dock, lv_color_hex(th->surface), 0);
    lv_obj_set_style_bg_opa(g_shell.dock, th->dark ? 100 : 90, 0);
    lv_obj_set_flex_flow(g_shell.dock, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(g_shell.dock, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_add_event_cb(g_shell.dock, dock_dismiss_pressed, LV_EVENT_PRESSED, nullptr);

    if (g_shell.desk || g_shell.portrait)
    {
        lv_obj_t *clock_box = lv_obj_create(screen);
        lv_obj_remove_style_all(clock_box);
        lv_obj_add_flag(clock_box, LV_OBJ_FLAG_IGNORE_LAYOUT);
        lv_obj_clear_flag(clock_box, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_clear_flag(clock_box, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_size(clock_box, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
        if (g_shell.portrait)
        {
            lv_obj_align(clock_box, LV_ALIGN_TOP_MID, 0,
                         status_h + (int)(26 * scale));
            lv_obj_set_flex_align(clock_box, LV_FLEX_ALIGN_CENTER,
                                  LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        }
        else
        {
            lv_obj_align(clock_box, LV_ALIGN_TOP_RIGHT, (int)(-40 * scale),
                         (int)(72 * scale));
            lv_obj_set_flex_align(clock_box, LV_FLEX_ALIGN_START,
                                  LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
        }
        lv_obj_set_flex_flow(clock_box, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_style_pad_row(clock_box, 2, 0);
        g_shell.big_clock_box = clock_box;

        g_shell.big_clock = lv_label_create(clock_box);
        lv_label_set_text(g_shell.big_clock, "--:--");
        lv_obj_set_style_text_font(
            g_shell.big_clock, shell_font(44, &lv_font_montserrat_28), 0);
        lv_obj_set_style_text_color(g_shell.big_clock, text_color(), 0);

        g_shell.big_date = lv_label_create(clock_box);
        lv_label_set_text(g_shell.big_date, "");
        lv_obj_set_style_text_font(
            g_shell.big_date, shell_font(18, &lv_font_montserrat_20), 0);
        lv_obj_set_style_text_color(
            g_shell.big_date, lv_color_hex(th->text_dim), 0);
    }

    desktop_refresh();
    dock_refresh();
    LDESK_LOGI("shell: screen=%dx%d portrait=%d status=%d content=%dx%d dock=%dx%d",
               (int)w, (int)h, g_shell.portrait ? 1 : 0, status_h, (int)w,
               (int)(h - status_h - dock_h), dock_w, dock_h);
    g_shell.timer = lv_timer_create(shell_timer_cb, 1000, nullptr);
    shell_timer_cb(nullptr);
    return g_shell.content;
}

void shell_reload()
{
    if (g_shell.mgr == nullptr)
    {
        return;
    }
    AppManager *mgr = g_shell.mgr;
    const float scale = g_shell.scale;

    if (g_shell.timer != nullptr)
    {
        lv_timer_delete(g_shell.timer);
        g_shell.timer = nullptr;
    }
    g_shell.dock_bubble = nullptr;
    g_shell.dock_bubble_app.clear();
    lv_obj_clean(lv_screen_active());

    ldesk_settings_init(nullptr);
    ldesk_i18n_init(nullptr, ldesk_settings_get("i18n.locale", "zh_CN"));
    ldesk_theme_load(nullptr);

    const char *saved = ldesk_settings_get("ui.wallpaper", "");
    const std::string wallpaper = saved[0] != '\0' ? saved : g_shell.wallpaper_path;
    shell_init(lv_screen_active(), mgr, scale, wallpaper);
    mgr->init(g_shell.content);
}

namespace
{
void close_foreground_async(void *)
{
    if (g_shell.mgr == nullptr)
    {
        return;
    }
    AppInfo *app = g_shell.mgr->foreground_app();
    if (app != nullptr)
    {
        const std::string id = app->id;
        g_shell.mgr->close(id);
    }
    desktop_refresh();
    dock_refresh();
}
} /* namespace */

extern "C" void ldesk_app_request_close(void)
{
    /* 在 LVGL 事件回调返回后删除容器/卸载模块,避免删掉正在执行的代码 */
    lv_async_call(close_foreground_async, nullptr);
}

extern "C" void ldesk_app_request_home(void)
{
    /* inprocess 运行时没有独立进程可挂起,退化为关闭;process 运行时由
       app-host 自己实现同名符号。 */
    lv_async_call(close_foreground_async, nullptr);
}

extern "C" void ldesk_app_open_file(const char *, const char *)
{
    /* inprocess 调试运行时没有跨应用启动通道;process 运行时由 app-host
       把请求发给 Shell。 */
}
} /* namespace ldesk */
