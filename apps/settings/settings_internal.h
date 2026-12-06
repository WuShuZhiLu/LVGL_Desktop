/**
 * @file    settings_internal.h
 * @brief   Settings app shared state/helpers across page translation units
 */
#ifndef LDESK_SETTINGS_INTERNAL_H
#define LDESK_SETTINGS_INTERNAL_H

#include <ldesk/app.h>
#include <ldesk/app_ui.h>
#include <ldesk/backlight.h>
#include <ldesk/i18n.h>
#include <ldesk/image.h>
#include <ldesk/settings.h>
#include <ldesk/sysinfo.h>
#include <ldesk/theme.h>

#include <lvgl.h>

#include <cstdint>
#include <functional>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "icons.h"

#ifndef LDESK_APP_VERSION
#define LDESK_APP_VERSION "0.1.0"
#endif

namespace lds
{

/* Prototype metrics: 800x480 logical canvas. */
constexpr int kSidebarW = 212;
constexpr int kHeaderH = 78;
constexpr int kPagePadX = 24;
constexpr int kPagePadY = 18;
constexpr int kPagePadBottom = 20;
constexpr int kPageGap = 12;
/* Compact (3.5") layout is the prototype metrics scaled by 1.2. */
constexpr float kCompactScale = 1.2f;
constexpr int compact_px(int px)
{
    return (int)(px * kCompactScale + 0.5f);
}
constexpr int kCompactHeaderH = compact_px(64);
constexpr int kCompactPadX = compact_px(14);
constexpr int kCompactPadY = compact_px(12);
constexpr int kCompactPadBottom = compact_px(18);

enum class Page
{
    Display,
    Theme,
    Wallpaper,
    Language,
    Hardware,
    Network,
    About,
    Debug,
};

enum class Detail
{
    None,
    Cpu,
    Gpu,
    Npu,
    Temp,
    Storage,
};

struct Wallpaper
{
    std::string path;
    std::string stem;
    std::string name;
    std::string preview;
    std::string thumb;
    std::string hero;
    std::string theme;
    int width = 0;
    int height = 0;
};

struct WifiNetwork
{
    std::string ssid;
    std::string security;
    int signal = 0;
    bool active = false;
};

struct NetworkState
{
    bool nm = false;
    std::string wifi_dev;
    std::string wired_dev;
    bool wifi_connected = false;
    bool wired_connected = false;
    std::string wifi_ssid;
    std::string wifi_conn;
    std::string wired_conn;
    std::string wifi_ip;
    std::string wifi_gateway;
    std::string wifi_dns;
    std::string wifi_mac;
    std::string wired_ip;
    std::string wired_gateway;
    std::string wired_dns;
    std::string wired_mac;
    std::vector<WifiNetwork> networks;
};

enum class BindKind
{
    CpuTotal,
    GpuTotal,
    NpuTotal,
    TempTotal,
    CpuCore,
    NpuCore,
    TempZone,
    MemPoolLabel,
    MemRamLabel,
    MemSwapLabel,
    MemCachedLabel,
    MemFreeLabel,
    MemRamSeg,
    MemSwapSeg,
};

struct Binding
{
    BindKind kind;
    int index;
    lv_obj_t *label;
    lv_obj_t *bar;
};

struct App
{
    lv_obj_t *root = nullptr;
    lv_obj_t *sidebar = nullptr;
    lv_obj_t *main = nullptr;
    lv_obj_t *header = nullptr;
    lv_obj_t *page_scroll = nullptr;
    lv_obj_t *page = nullptr;
    lv_obj_t *title = nullptr;
    lv_obj_t *subtitle = nullptr;
    lv_obj_t *meta = nullptr;
    lv_obj_t *controls = nullptr;
    lv_timer_t *hover_timer = nullptr;
    lv_obj_t *bright_slider = nullptr;
    lv_obj_t *bright_value = nullptr;
    lv_timer_t *hw_timer = nullptr;
    lv_obj_t *modal = nullptr;
    lv_obj_t *modal_error = nullptr;
    lv_obj_t *modal_password = nullptr;
    lv_obj_t *modal_keyboard = nullptr;
    lv_obj_t *net_error_label = nullptr;
    std::string connect_ssid;
    bool connect_secure = false;
    bool has_mouse = false;

    bool compact = false;                       ///< 小屏紧凑布局:无侧栏,分类入口页 + 带返回的页头
    bool compact_home = true;                   ///< 紧凑布局停在分类入口页
    bool portrait = false;                      ///< 逻辑画布为竖屏(height > width)
    bool wide = false;                          ///< 7" 宽屏 / 1280x800
    bool dense = false;                         ///< 7" 键鼠,较紧凑的桌面布局
    int sidebar_w = kSidebarW;
    int header_h = kHeaderH;
    int page_pad_x = kPagePadX;
    int page_pad_y = kPagePadY;
    int page_pad_bottom = kPagePadBottom;
    int nav_h = 44;
    Page current = Page::Display;
    Detail detail = Detail::None;
    std::string lang;
    std::string wallpaper;
    std::string net_backend;
    std::string net_error;
    bool net_stale = true;                      ///< 网络状态待重新加载
    int net_tab = 0;
    int display_w = 800;
    int display_h = 480;
    int phys_w = 480;
    int phys_h = 800;
    int rotation = 90;                          ///< rotation used by this process
    int saved_rotation = 90;                    ///< settings.ini value, after restart
    std::string connector;
    std::string display_backend;

    ldesk_sysinfo_t sys = {};
    bool sys_loaded = false;                    ///< 系统信息已加载
    bool sys_loading = false;                   ///< 系统信息加载中
    std::vector<Wallpaper> wallpapers;
    std::vector<Binding> bindings;
    NetworkState net;
};

extern App g;

inline bool rotation_valid(int rotation)
{
    return rotation == 0 || rotation == 90 || rotation == 180 || rotation == 270;
}

inline bool rotation_landscape(int rotation)
{
    return rotation == 90 || rotation == 270;
}

inline bool rotation_pending()
{
    return g.saved_rotation != g.rotation;
}

inline int rotation_target_w()
{
    return rotation_landscape(g.saved_rotation) ? g.phys_h : g.phys_w;
}

inline int rotation_target_h()
{
    return rotation_landscape(g.saved_rotation) ? g.phys_w : g.phys_h;
}

/* text */
const char *T(const char *key);
std::string F(const char *fmt, ...);
void set_label(lv_obj_t *label, const std::string &text);
std::string config_get(const char *key, const char *fallback);
std::string lang_short();
std::string theme_label_text();
std::string wallpaper_name(const std::string &path);
std::string wallpaper_aspect(const Wallpaper &w);
std::string upload_time();

/* colors */
const ldesk_theme_t *theme();
uint32_t col_bg();
uint32_t col_surface();
uint32_t col_surface2();
uint32_t col_text();
uint32_t col_dim();
uint32_t col_accent();
uint32_t col_border();
uint32_t col_success();
uint32_t col_warning();
uint32_t col_danger();
lv_color_t C(uint32_t value);

/* fonts (Settings-local subsets, matching the prototype scale) */
void fonts_init();
const lv_font_t *font_large();      /* 23 semibold, titles */
const lv_font_t *font_body();       /* 14 medium, navigation/body */
const lv_font_t *font_small();      /* 12 medium, data rows */
const lv_font_t *font_tiny();       /* 10 medium, labels/footnotes */
const lv_font_t *font_num();        /* 10 mono, values */
const lv_font_t *font_num_large();  /* 28 mono, metric values */
const lv_font_t *font_mono();
const lv_font_t *font_mono_small();
const lv_font_t *font_mono_large();

/* icons */
const lv_image_dsc_t *dim_icon(const lv_image_dsc_t *dark,
                               const lv_image_dsc_t *light);
const lv_image_dsc_t *accent_icon(const lv_image_dsc_t *dark,
                                  const lv_image_dsc_t *light);
const lv_image_dsc_t *nav_icon(Page page, bool active);

/* widgets */
lv_obj_t *box(lv_obj_t *parent);
void flex_col(lv_obj_t *obj, int gap = 0);
void flex_row(lv_obj_t *obj, int gap = 0);
lv_obj_t *label(lv_obj_t *parent, const char *text, const lv_font_t *font,
                uint32_t color);
lv_obj_t *section_label(lv_obj_t *parent, const char *text);
lv_obj_t *card(lv_obj_t *parent);
lv_obj_t *text_button(lv_obj_t *parent, const char *text, uint32_t color);
lv_obj_t *solid_button(lv_obj_t *parent, const char *text, uint32_t bg, uint32_t fg);
lv_obj_t *bar(lv_obj_t *parent, int value, int max, uint32_t color);
void style_bar(lv_obj_t *bar, uint32_t color);
lv_obj_t *segment(lv_obj_t *parent, uint32_t color, int pct);
lv_obj_t *divider(lv_obj_t *parent);
lv_obj_t *data_row(lv_obj_t *parent, const char *key, const std::string &value,
                   bool last = false);
lv_obj_t *icon_img(lv_obj_t *parent, const lv_image_dsc_t *src);
lv_obj_t *photo(lv_obj_t *parent, const std::string &path, int width, int height);
lv_obj_t *pill(lv_obj_t *parent, const char *text, uint32_t bg, uint32_t fg,
               int height = 16);
lv_obj_t *check_badge(lv_obj_t *parent, int size = 19);

/* pages */
void render_display();
void render_theme();
void render_wallpaper();
void render_language();
void render_hardware();
void render_hardware_detail();
void render_network();
void net_async_reset();                           ///< 应用启动时复位网络后台任务状态
void render_about();
void render_debug();

/* lifecycle / cross-page */
void rebuild_all();
void update_header();
void start_hw_timer();
void hw_timer_cb(lv_timer_t *timer);
void refresh_hw();
bool sys_ready();                               ///< 系统信息未就绪时发起后台加载并返回 false
void sys_load_async(std::function<void()> then); ///< 后台读取系统信息,完成后在 UI 线程调用 then
void close_modal();
void scan_wallpapers();

} /* namespace lds */

#endif /* LDESK_SETTINGS_INTERNAL_H */
