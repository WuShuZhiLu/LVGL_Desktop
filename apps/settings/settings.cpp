#include "settings_internal.h"

#include <ldesk/async_task.h>

#include <ldesk/font.h>
#include <ldesk/layout.h>
#include <ldesk/swipe_gesture.h>

#include <algorithm>
#include <cctype>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>

extern "C" {
extern const lv_font_t ldesk_settings_cjk_11;
extern const lv_font_t ldesk_settings_cjk_14;
extern const lv_font_t ldesk_settings_cjk_16;
extern const lv_font_t ldesk_settings_cjk_26;
extern const lv_font_t ldesk_settings_mont_11;
extern const lv_font_t ldesk_settings_mont_14;
extern const lv_font_t ldesk_settings_mont_16;
extern const lv_font_t ldesk_settings_mont_sb_26;
extern const lv_font_t ldesk_settings_mono_10;
extern const lv_font_t ldesk_settings_mono_11;
extern const lv_font_t ldesk_settings_mono_32;
}

namespace lds
{

App g;
ldesk::SwipeGesture g_swipe;

void open_app_about();

/* Copy the generated fonts so a fallback can be attached without touching the
   const descriptors.  Montserrat is primary so Latin keeps the prototype's
   metrics; Noto Sans SC supplies Chinese and symbols.  Both fonts in a pair use
   the same line height/base line so fallback glyphs sit on the same baseline. */
namespace
{
std::map<std::string, lv_image_dsc_t *> g_photo_cache;

lv_font_t f_title;
lv_font_t f_body;
lv_font_t f_small;
lv_font_t f_tiny;
lv_font_t f_mono;
lv_font_t f_mono_small;
lv_font_t f_mono_large;
lv_font_t cjk11;
lv_font_t cjk14;
lv_font_t cjk16;
lv_font_t cjk26;

void init_pair(lv_font_t &out, const lv_font_t &latin, const lv_font_t &cjk)
{
    out = latin;
    out.fallback = &cjk;
}
} /* namespace */

void fonts_init()
{
    static bool ready = false;
    if (ready) return;
    ready = true;
    auto install_cjk = [](lv_font_t &dst, const lv_font_t &src, int size) {
        dst = src;
        const lv_font_t *full = ldesk_app_font_cjk(size);
        if (full != nullptr) dst.fallback = full;
    };
    install_cjk(cjk11, ldesk_settings_cjk_11, 11);
    install_cjk(cjk14, ldesk_settings_cjk_14, 14);
    install_cjk(cjk16, ldesk_settings_cjk_16, 16);
    install_cjk(cjk26, ldesk_settings_cjk_26, 26);
    init_pair(f_title, ldesk_settings_mont_sb_26, cjk26);
    init_pair(f_body, ldesk_settings_mont_16, cjk16);
    init_pair(f_small, ldesk_settings_mont_14, cjk14);
    init_pair(f_tiny, ldesk_settings_mont_11, cjk11);
    init_pair(f_mono, ldesk_settings_mono_11, cjk11);
    init_pair(f_mono_small, ldesk_settings_mono_10, cjk11);
    init_pair(f_mono_large, ldesk_settings_mono_32, cjk16);
}

const lv_font_t *font_large()
{
    const lv_font_t *full = ldesk_app_font_cjk(28);
    return full != nullptr ? full : &f_title;
}
const lv_font_t *font_body()
{
    if (g.compact)
    {
        const lv_font_t *full = ldesk_app_font_cjk(20);
        if (full != nullptr) return full;
    }
    else if (g.wide)
    {
        const lv_font_t *full = ldesk_app_font_cjk(20);
        if (full != nullptr) return full;
    }
    return &f_body;
}
const lv_font_t *font_small()
{
    if (g.compact)
    {
        const lv_font_t *full = ldesk_app_font_cjk(16);
        if (full != nullptr) return full;
    }
    else if (g.wide)
    {
        const lv_font_t *full = ldesk_app_font_cjk(16);
        if (full != nullptr) return full;
    }
    return &f_small;
}
const lv_font_t *font_tiny()
{
    if (g.compact)
    {
        const lv_font_t *full = ldesk_app_font_cjk(14);
        if (full != nullptr) return full;
    }
    else if (g.wide)
    {
        const lv_font_t *full = ldesk_app_font_cjk(14);
        if (full != nullptr) return full;
    }
    return &f_tiny;
}
const lv_font_t *font_num() { return &f_mono; }
const lv_font_t *font_num_large() { return &f_mono_large; }
const lv_font_t *font_mono() { return &f_mono; }
const lv_font_t *font_mono_small() { return &f_mono_small; }
const lv_font_t *font_mono_large() { return &f_mono_large; }

/* ------------------------------------------------------------------ text */

const char *T(const char *key)
{
    return ldesk_app_tr(key);
}

std::string F(const char *fmt, ...)
{
    char buf[512];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    return std::string(buf);
}

void set_label(lv_obj_t *label, const std::string &text)
{
    if (label != nullptr)
    {
        lv_label_set_text(label, text.c_str());
    }
}

/* ---------------------------------------------------------------- colors */

const ldesk_theme_t *theme()
{
    return ldesk_app_theme();
}

uint32_t col_bg() { return theme()->bg; }
uint32_t col_surface() { return theme()->surface; }
uint32_t col_surface2() { return theme()->surface2; }
uint32_t col_text() { return theme()->text; }
uint32_t col_dim() { return theme()->text_dim; }
uint32_t col_accent() { return theme()->accent; }
uint32_t col_border() { return theme()->border; }
uint32_t col_success() { return theme()->dark ? 0x30d158 : 0x18864b; }
uint32_t col_warning() { return theme()->dark ? 0xff9f0a : 0xa95a00; }
uint32_t col_danger() { return theme()->dark ? 0xff453a : 0xc62828; }

lv_color_t C(uint32_t value)
{
    return lv_color_hex(value);
}

/* ----------------------------------------------------------------- icons */

const lv_image_dsc_t *dim_icon(const lv_image_dsc_t *dark,
                               const lv_image_dsc_t *light)
{
    return theme()->dark ? dark : light;
}

const lv_image_dsc_t *accent_icon(const lv_image_dsc_t *dark,
                                  const lv_image_dsc_t *light)
{
    return theme()->dark ? dark : light;
}

const lv_image_dsc_t *nav_icon(Page page, bool active)
{
    switch (page)
    {
        case Page::Display:
            return active ? accent_icon(&ic_display_18_accent_dark, &ic_display_18_accent_light)
                          : dim_icon(&ic_display_18_dim_dark, &ic_display_18_dim_light);
        case Page::Theme:
            return active ? accent_icon(&ic_theme_18_accent_dark, &ic_theme_18_accent_light)
                          : dim_icon(&ic_theme_18_dim_dark, &ic_theme_18_dim_light);
        case Page::Wallpaper:
            return active ? accent_icon(&ic_wallpaper_18_accent_dark, &ic_wallpaper_18_accent_light)
                          : dim_icon(&ic_wallpaper_18_dim_dark, &ic_wallpaper_18_dim_light);
        case Page::Language:
            return active ? accent_icon(&ic_language_18_accent_dark, &ic_language_18_accent_light)
                          : dim_icon(&ic_language_18_dim_dark, &ic_language_18_dim_light);
        case Page::Hardware:
            return active ? accent_icon(&ic_hardware_18_accent_dark, &ic_hardware_18_accent_light)
                          : dim_icon(&ic_hardware_18_dim_dark, &ic_hardware_18_dim_light);
        case Page::Network:
            return active ? accent_icon(&ic_network_18_accent_dark, &ic_network_18_accent_light)
                          : dim_icon(&ic_network_18_dim_dark, &ic_network_18_dim_light);
        case Page::Debug:
            return active ? accent_icon(&ic_hardware_18_accent_dark, &ic_hardware_18_accent_light)
                          : dim_icon(&ic_hardware_18_dim_dark, &ic_hardware_18_dim_light);
        case Page::About:
        default:
            return active ? accent_icon(&ic_about_18_accent_dark, &ic_about_18_accent_light)
                          : dim_icon(&ic_about_18_dim_dark, &ic_about_18_dim_light);
    }
}

/* --------------------------------------------------------------- objects */

lv_obj_t *box(lv_obj_t *parent)
{
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    /* Plain containers must not swallow clicks from their clickable parent
       (LVGL objects are clickable by default). */
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(obj, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    return obj;
}

void flex_col(lv_obj_t *obj, int gap)
{
    lv_obj_set_flex_flow(obj, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(obj, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_row(obj, gap, 0);
}

void flex_row(lv_obj_t *obj, int gap)
{
    lv_obj_set_flex_flow(obj, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(obj, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(obj, gap, 0);
}

lv_obj_t *label(lv_obj_t *parent, const char *text, const lv_font_t *font,
                uint32_t color)
{
    lv_obj_t *obj = lv_label_create(parent);
    lv_label_set_text(obj, text != nullptr ? text : "");
    lv_obj_set_style_text_font(obj, font, 0);
    lv_obj_set_style_text_color(obj, C(color), 0);
    lv_obj_set_style_text_line_space(obj, 0, 0);
    return obj;
}

lv_obj_t *section_label(lv_obj_t *parent, const char *text)
{
    lv_obj_t *obj = label(parent, text, font_tiny(), col_dim());
    lv_obj_set_style_text_letter_space(obj, 1, 0);
    return obj;
}

lv_obj_t *card(lv_obj_t *parent)
{
    lv_obj_t *obj = box(parent);
    lv_obj_set_width(obj, lv_pct(100));
    lv_obj_set_height(obj, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_color(obj, C(col_surface()), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(obj, 1, 0);
    lv_obj_set_style_border_color(obj, C(col_border()), 0);
    lv_obj_set_style_radius(obj, theme()->radius, 0);
    lv_obj_set_style_pad_left(obj, g.compact ? compact_px(18) : 18, 0);
    lv_obj_set_style_pad_right(obj, g.compact ? compact_px(18) : 18, 0);
    lv_obj_set_style_pad_top(obj, g.compact ? compact_px(15) : 15, 0);
    lv_obj_set_style_pad_bottom(obj, g.compact ? compact_px(15) : 15, 0);
    lv_obj_set_style_clip_corner(obj, true, 0);
    flex_col(obj, 0);
    return obj;
}

lv_obj_t *text_button(lv_obj_t *parent, const char *text, uint32_t color)
{
    lv_obj_t *btn = lv_button_create(parent);
    lv_obj_remove_style_all(btn);
    lv_obj_add_flag(btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_height(btn, g.compact ? compact_px(26) : 26);
    lv_obj_set_style_pad_left(btn, 8, 0);
    lv_obj_set_style_pad_right(btn, 8, 0);
    lv_obj_set_style_radius(btn, 6, 0);
    lv_obj_set_style_bg_opa(btn, LV_OPA_TRANSP, 0);
    lv_obj_set_style_bg_color(btn, C(col_accent()), 0);
    lv_obj_set_style_bg_opa(btn, 0, LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(btn, 25, LV_STATE_PRESSED);
    lv_obj_t *text_label = label(btn, text, font_tiny(), color);
    lv_obj_set_style_text_letter_space(text_label, 0, 0);
    lv_obj_center(text_label);
    return btn;
}

lv_obj_t *solid_button(lv_obj_t *parent, const char *text, uint32_t bg,
                       uint32_t fg)
{
    lv_obj_t *btn = lv_button_create(parent);
    lv_obj_remove_style_all(btn);
    lv_obj_add_flag(btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_height(btn, g.compact ? compact_px(34) : 34);
    lv_obj_set_style_pad_left(btn, g.compact ? compact_px(14) : 14, 0);
    lv_obj_set_style_pad_right(btn, g.compact ? compact_px(14) : 14, 0);
    lv_obj_set_style_bg_color(btn, C(bg), 0);
    lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(btn, 8, 0);
    lv_obj_t *text_label = label(btn, text, font_small(), fg);
    lv_obj_center(text_label);
    return btn;
}

void style_bar(lv_obj_t *bar, uint32_t color)
{
    lv_obj_set_height(bar, 4);
    lv_obj_set_style_bg_color(bar, C(col_surface2()), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(bar, 3, LV_PART_MAIN);
    lv_obj_set_style_bg_color(bar, C(color), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_radius(bar, 3, LV_PART_INDICATOR);
}

lv_obj_t *bar(lv_obj_t *parent, int value, int max, uint32_t color)
{
    lv_obj_t *obj = lv_bar_create(parent);
    lv_obj_set_width(obj, lv_pct(100));
    style_bar(obj, color);
    lv_bar_set_range(obj, 0, max > 0 ? max : 100);
    lv_bar_set_value(obj, value, LV_ANIM_OFF);
    return obj;
}

lv_obj_t *segment(lv_obj_t *parent, uint32_t color, int pct)
{
    lv_obj_t *obj = box(parent);
    lv_obj_set_height(obj, lv_pct(100));
    lv_obj_set_width(obj, lv_pct(pct));
    lv_obj_set_style_bg_color(obj, C(color), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    return obj;
}

lv_obj_t *divider(lv_obj_t *parent)
{
    lv_obj_t *obj = box(parent);
    lv_obj_set_width(obj, lv_pct(100));
    lv_obj_set_height(obj, 1);
    lv_obj_set_style_bg_color(obj, C(col_border()), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_60, 0);
    return obj;
}

lv_obj_t *data_row(lv_obj_t *parent, const char *key, const std::string &value,
                   bool last)
{
    lv_obj_t *row = box(parent);
    lv_obj_set_width(row, lv_pct(100));
    lv_obj_set_height(row, g.compact ? 56 : (g.wide ? 44 : 31));
    lv_obj_set_style_border_width(row, 1, 0);
    lv_obj_set_style_border_side(row, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_color(row, C(col_border()), 0);
    lv_obj_set_style_border_opa(row, LV_OPA_60, 0);
    if (last) lv_obj_set_style_border_width(row, 0, 0);
    flex_row(row, 8);
    lv_obj_t *k = label(row, key, font_small(), col_dim());
    lv_obj_set_flex_grow(k, 1);
    lv_obj_set_width(k, 1);
    lv_obj_t *v = label(row, value.c_str(),
                        (g.compact || g.wide) ? font_small() : font_mono(),
                        col_text());
    lv_obj_set_style_text_align(v, LV_TEXT_ALIGN_RIGHT, 0);
    return row;
}

lv_obj_t *icon_img(lv_obj_t *parent, const lv_image_dsc_t *src)
{
    lv_obj_t *img = lv_image_create(parent);
    lv_image_set_src(img, src);
    lv_obj_set_size(img, src->header.w, src->header.h);
    lv_image_set_inner_align(img, LV_IMAGE_ALIGN_CENTER);
    return img;
}

/**
 * @brief 用已解码的图片创建图像对象
 */
lv_obj_t *photo_view(lv_obj_t *parent, lv_image_dsc_t *dsc, int width, int height)
{
    lv_obj_t *img = lv_image_create(parent);
    lv_image_set_src(img, dsc);
    lv_obj_set_size(img, width, height);
    lv_obj_update_layout(img);
    lv_image_set_inner_align(img, LV_IMAGE_ALIGN_CENTER);
    lv_image_set_inner_align(img, LV_IMAGE_ALIGN_STRETCH);
    lv_obj_align(img, LV_ALIGN_CENTER, 0, 0);
    return img;
}

/**
 * @brief 图片:未解码时先返回同尺寸空对象,后台解码完成后填充
 */
lv_obj_t *photo(lv_obj_t *parent, const std::string &path, int width, int height)
{
    const std::string key = path + "@" + std::to_string(width) + "x" +
                            std::to_string(height);
    auto it = g_photo_cache.find(key);
    if (it != g_photo_cache.end())
    {
        return photo_view(parent, it->second, width, height);
    }

    lv_obj_t *img = lv_image_create(parent);
    lv_obj_set_size(img, width, height);
    lv_obj_align(img, LV_ALIGN_CENTER, 0, 0);
    /* 对象可能先于解码完成被删除,用共享标记避免访问已释放控件 */
    const auto alive = std::make_shared<bool>(true);
    lv_obj_add_event_cb(img, [](lv_event_t *e)
    {
        const auto flag = static_cast<std::shared_ptr<bool> *>(lv_event_get_user_data(e));
        **flag = false;
        delete flag;
    }, LV_EVENT_DELETE, new std::shared_ptr<bool>(alive));

    ldesk::async_run<lv_image_dsc_t *>(
        [path, width, height]() -> lv_image_dsc_t *
        {
            ldesk_raw_image_t raw = {};
            if (ldesk_image_cover(path.c_str(), width, height, &raw) != LDESK_OK)
            {
                return nullptr;
            }
            auto *dsc = new lv_image_dsc_t{};
            dsc->header.magic = LV_IMAGE_HEADER_MAGIC;
            dsc->header.cf = LV_COLOR_FORMAT_ARGB8888;
            dsc->header.w = width;
            dsc->header.h = height;
            dsc->header.stride = width * 4;
            dsc->data_size = (uint32_t)width * height * 4;
            dsc->data = raw.data;
            return dsc;
        },
        [img, alive, key](lv_image_dsc_t *dsc)
        {
            if (dsc == nullptr) return;
            g_photo_cache[key] = dsc;
            if (*alive)
            {
                lv_image_set_src(img, dsc);
            }
        });
    return img;
}

lv_obj_t *pill(lv_obj_t *parent, const char *text, uint32_t bg, uint32_t fg,
               int height)
{
    lv_obj_t *obj = box(parent);
    lv_obj_set_height(obj, height);
    lv_obj_set_style_bg_color(obj, C(bg), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(obj, 999, 0);
    lv_obj_set_style_pad_left(obj, 6, 0);
    lv_obj_set_style_pad_right(obj, 6, 0);
    flex_row(obj, 0);
    lv_obj_t *text_label = label(obj, text, font_tiny(), fg);
    lv_obj_center(text_label);
    return obj;
}

lv_obj_t *check_badge(lv_obj_t *parent, int size)
{
    lv_obj_t *badge = box(parent);
    lv_obj_set_size(badge, size, size);
    lv_obj_set_style_radius(badge, 999, 0);
    lv_obj_set_style_bg_color(badge, C(col_accent()), 0);
    lv_obj_set_style_bg_opa(badge, LV_OPA_COVER, 0);
    lv_obj_t *check = icon_img(badge, size >= 19 ? &ic_check_12_white
                                                   : &ic_check_10_white);
    lv_obj_center(check);
    return badge;
}

/* ---------------------------------------------------------------- state */

std::string lang_short()
{
    return strncmp(ldesk_i18n_locale(), "zh", 2) == 0 ? "zh" : "en";
}

std::string config_get(const char *key, const char *fallback)
{
    return std::string(ldesk_settings_get(key, fallback));
}

std::string theme_label_text()
{
    return T(theme()->dark ? "settings.theme.dark" : "settings.theme.light");
}

std::string wallpaper_name(const std::string &path)
{
    size_t slash = path.find_last_of('/');
    std::string stem = slash == std::string::npos ? path : path.substr(slash + 1);
    const size_t dot = stem.find_last_of('.');
    if (dot != std::string::npos) stem.resize(dot);
    const std::string key = "settings.wallpaper." + stem;
    const char *tr = T(key.c_str());
    if (strcmp(tr, key.c_str()) != 0)
    {
        return tr;
    }
    std::string name = stem;
    for (char &c : name)
    {
        if (c == '-') c = ' ';
    }
    return name;
}

std::string upload_time()
{
    const unsigned long seconds = g.sys.uptime_s;
    const unsigned long days = seconds / 86400UL;
    const unsigned long hours = (seconds % 86400UL) / 3600UL;
    const unsigned long minutes = (seconds % 3600UL) / 60UL;
    return F("%lud %02lu:%02lu", days, hours, minutes);
}

/* ------------------------------------------------------------------- nav */

struct NavItem
{
    Page page;
    const char *key;
};

const NavItem kNav[] = {
    {Page::Display, "settings.nav.display"},
    {Page::Theme, "settings.nav.theme"},
    {Page::Wallpaper, "settings.nav.wallpaper"},
    {Page::Language, "settings.nav.language"},
    {Page::Hardware, "settings.nav.hardware"},
    {Page::Network, "settings.nav.network"},
    {Page::About, "settings.nav.about"},
    {Page::Debug, "settings.nav.debug"},
};

bool nav_visible(const NavItem &item)
{
    return item.page != Page::Network || g.net_backend == "nm";
}

void nav_clicked(lv_event_t *e)
{
    const Page page = (Page)(intptr_t)lv_event_get_user_data(e);
    g.current = page;
    g.detail = Detail::None;
    g.net_error.clear();
    if (page == Page::Network) g.net_stale = true;
    g.bindings.clear();
    if (g.hw_timer != nullptr)
    {
        lv_timer_delete(g.hw_timer);
        g.hw_timer = nullptr;
    }
    if (g.root != nullptr)
    {
        lv_obj_clean(g.root);
        g.sidebar = nullptr;
        g.main = nullptr;
        g.header = nullptr;
        g.page_scroll = nullptr;
        g.page = nullptr;
        g.title = nullptr;
        g.subtitle = nullptr;
        g.meta = nullptr;
        g.bright_slider = nullptr;
        g.bright_value = nullptr;
        g.net_error_label = nullptr;
        g.bindings.clear();
    }
    rebuild_all();
}

void close_clicked(lv_event_t *)
{
    ldesk_app_request_close();
}

/* --------------------------------------------------------------- header */

std::string meta_text()
{
    if (g.current == Page::Display)
    {
        std::string backend = g.display_backend;
        for (char &c : backend) c = (char)toupper((unsigned char)c);
        if (backend == "DRM") backend = "DRM";
        else if (backend == "FBDEV") backend = "FBDEV";
        if (g.connector.empty() && backend.empty()) return "—";
        if (backend.empty()) return g.connector;
        return backend + (g.connector.empty() ? "" : " · " + g.connector);
    }
    if (g.current == Page::Theme)
    {
        return T("settings.theme.count");
    }
    if (g.current == Page::Wallpaper)
    {
        for (const Wallpaper &w : g.wallpapers)
        {
            if (w.path == g.wallpaper)
            {
                const char *dot = strrchr(w.path.c_str(), '.');
                std::string ext = dot ? dot + 1 : "IMG";
                for (char &c : ext) c = (char)toupper((unsigned char)c);
                return wallpaper_aspect(w) + " · " + ext;
            }
        }
        return "—";
    }
    if (g.current == Page::Language)
    {
        return "UTF-8";
    }
    if (g.current == Page::Hardware)
    {
        if (g.detail == Detail::None) return "1s · live";
        if (g.detail == Detail::Cpu) return F("%dC", g.sys.cpu_count);
        if (g.detail == Detail::Gpu) return "TOTAL";
        if (g.detail == Detail::Npu) return g.sys.npu_per_core ? F("%dC", g.sys.npu_cores) : "TOTAL";
        if (g.detail == Detail::Temp) return F("%dZ", g.sys.temp_count);
        return F("%dD", g.sys.storage_count);
    }
    if (g.current == Page::Network) return "nm · nmcli";
    if (g.current == Page::Debug) return "MJPEG · HTTP";
    return g.sys.arch[0] != '\0' ? g.sys.arch : "—";
}

void update_header()
{
    if (g.title == nullptr || g.subtitle == nullptr)
    {
        return;
    }
    if (g.compact && g.compact_home)
    {
        set_label(g.title, T("settings.title"));
        set_label(g.subtitle, T("settings.compact.choose"));
        set_label(g.meta, "");
        return;
    }
    std::string title;
    std::string subtitle;
    if (g.current == Page::Display)
    {
        title = T("settings.nav.display");
        subtitle = T(ldesk_backlight_available()
                         ? "settings.page.display.sub"
                         : "settings.page.display.subNoBacklight");
    }
    else if (g.current == Page::Theme)
    {
        title = T("settings.nav.theme");
        subtitle = T("settings.page.theme.sub");
    }
    else if (g.current == Page::Wallpaper)
    {
        title = T("settings.nav.wallpaper");
        subtitle = T("settings.page.wallpaper.sub");
    }
    else if (g.current == Page::Language)
    {
        title = T("settings.nav.language");
        subtitle = T("settings.page.language.sub");
    }
    else if (g.current == Page::Hardware)
    {
        if (g.detail == Detail::None)
        {
            title = T("settings.nav.hardware");
            subtitle = T("settings.page.hardware.sub");
        }
        else if (g.detail == Detail::Cpu)
        {
            title = T("settings.hardware.cpu");
            subtitle = F("%d %s · %s", g.sys.cpu_count, T("settings.hardware.cores"),
                         T("settings.hardware.cpuSub"));
        }
        else if (g.detail == Detail::Gpu)
        {
            title = T("settings.hardware.gpu");
            subtitle = F("%s · %s", g.sys.gpu_name[0] ? g.sys.gpu_name : "GPU",
                         T("settings.hardware.gpuSub"));
        }
        else if (g.detail == Detail::Npu)
        {
            title = T("settings.hardware.npu");
            subtitle = F("%s · %s", g.sys.npu_name[0] ? g.sys.npu_name : "NPU",
                         g.sys.npu_per_core ? T("settings.hardware.npuSub")
                                            : T("settings.hardware.gpuSub"));
        }
        else if (g.detail == Detail::Temp)
        {
            title = T("settings.hardware.temp");
            subtitle = T("settings.hardware.tempSub");
        }
        else
        {
            title = T("settings.hardware.storage");
            subtitle = T("settings.hardware.storageSub");
        }
    }
    else if (g.current == Page::Network)
    {
        title = T("settings.nav.network");
        subtitle = T("settings.page.network.sub");
    }
    else if (g.current == Page::Debug)
    {
        title = T("settings.nav.debug");
        subtitle = T("settings.page.debug.sub");
    }
    else
    {
        title = T("settings.nav.about");
        subtitle = T("settings.page.about.sub");
    }
    lv_label_set_text(g.title, title.c_str());
    lv_label_set_text(g.subtitle, subtitle.c_str());
    set_label(g.meta, meta_text());
}

/* -------------------------------------------------------------- sidebar */

void open_app_about()
{
    lv_obj_t *overlay = lv_obj_create(g.root);
    lv_obj_remove_style_all(overlay);
    lv_obj_add_flag(overlay, LV_OBJ_FLAG_IGNORE_LAYOUT);
    lv_obj_add_flag(overlay, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_pos(overlay, 0, 0);
    lv_obj_set_size(overlay, lv_pct(100), lv_pct(100));
    lv_obj_set_style_bg_color(overlay, lv_color_hex(0x05070a), 0);
    lv_obj_set_style_bg_opa(overlay, 180, 0);
    lv_obj_add_event_cb(overlay, [](lv_event_t *e) {
        lv_obj_delete(static_cast<lv_obj_t *>(lv_event_get_user_data(e)));
    }, LV_EVENT_CLICKED, overlay);

    const int width = std::min(lv_obj_get_width(g.root) - 40, 380);
    lv_obj_t *sheet = lv_obj_create(overlay);
    lv_obj_remove_style_all(sheet);
    lv_obj_set_size(sheet, width, LV_SIZE_CONTENT);
    lv_obj_center(sheet);
    lv_obj_set_style_bg_color(sheet, C(col_surface()), 0);
    lv_obj_set_style_bg_opa(sheet, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(sheet, 1, 0);
    lv_obj_set_style_border_color(sheet, C(col_border()), 0);
    lv_obj_set_style_radius(sheet, 14, 0);
    lv_obj_set_style_pad_all(sheet, 18, 0);
    flex_col(sheet, 10);
    lv_obj_add_flag(sheet, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(sheet, [](lv_event_t *e) { lv_event_stop_bubbling(e); },
                        LV_EVENT_CLICKED, nullptr);

    lv_obj_t *head = box(sheet);
    lv_obj_set_width(head, lv_pct(100));
    flex_row(head, 8);
    lv_obj_t *title = label(head, T("settings.about"), font_large(), col_text());
    lv_obj_set_flex_grow(title, 1);
    lv_obj_t *close = lv_button_create(head);
    lv_obj_remove_style_all(close);
    lv_obj_add_flag(close, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(close, 40, 40);
    lv_obj_set_style_radius(close, 999, 0);
    lv_obj_set_style_bg_color(close, C(col_surface2()), 0);
    lv_obj_set_style_bg_opa(close, LV_OPA_COVER, 0);
    lv_obj_center(label(close, "×", font_body(), col_text()));
    lv_obj_add_event_cb(close, [](lv_event_t *e) {
        lv_obj_delete(static_cast<lv_obj_t *>(lv_event_get_user_data(e)));
    }, LV_EVENT_CLICKED, overlay);

    label(sheet, T("settings.title"), font_large(), col_text());
    lv_obj_t *row = box(sheet);
    lv_obj_set_width(row, lv_pct(100));
    flex_row(row, 8);
    label(row, T("settings.about.version"), font_small(), col_dim());
    lv_obj_t *spacer = box(row);
    lv_obj_set_flex_grow(spacer, 1);
    label(row, F("v%s", LDESK_APP_VERSION).c_str(), font_mono(), col_text());

    lv_obj_t *done = solid_button(sheet, T("settings.close"), col_surface2(), col_text());
    lv_obj_set_width(done, lv_pct(100));
    lv_obj_set_height(done, 44);
    lv_obj_add_event_cb(done, [](lv_event_t *e) {
        lv_obj_delete(static_cast<lv_obj_t *>(lv_event_get_user_data(e)));
    }, LV_EVENT_CLICKED, overlay);
}

void render_sidebar()
{
    lv_obj_t *sb = box(g.root);
    g.sidebar = sb;
    lv_obj_set_size(sb, g.sidebar_w, lv_pct(100));
    lv_obj_set_style_bg_color(sb, C(col_surface()), 0);
    lv_obj_set_style_bg_opa(sb, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(sb, 1, 0);
    lv_obj_set_style_border_side(sb, LV_BORDER_SIDE_RIGHT, 0);
    lv_obj_set_style_border_color(sb, C(col_border()), 0);
    lv_obj_set_style_pad_all(sb, 0, 0);
    flex_col(sb, 0);

    lv_obj_t *head = box(sb);
    lv_obj_set_width(head, lv_pct(100));
    lv_obj_set_style_pad_left(head, 20, 0);
    lv_obj_set_style_pad_right(head, 20, 0);
    lv_obj_set_style_pad_top(head, 16, 0);
    lv_obj_set_style_pad_bottom(head, 12, 0);
    flex_col(head, 7);

    lv_obj_t *word = box(head);
    lv_obj_set_height(word, 15);
    flex_row(word, 7);
    lv_obj_t *mark = box(word);
    lv_obj_set_size(mark, 15, 15);
    lv_obj_set_style_bg_opa(mark, LV_OPA_TRANSP, 0);
    lv_obj_t *filled = box(mark);
    lv_obj_set_size(filled, 6, 6);
    lv_obj_set_pos(filled, 0, 0);
    lv_obj_set_style_bg_color(filled, C(col_accent()), 0);
    lv_obj_set_style_bg_opa(filled, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(filled, 2, 0);
    const lv_coord_t outline_pos[3][2] = {{9, 0}, {0, 9}, {9, 9}};
    for (const auto &pos : outline_pos)
    {
        lv_obj_t *sq = box(mark);
        lv_obj_set_size(sq, 6, 6);
        lv_obj_set_pos(sq, pos[0], pos[1]);
        lv_obj_set_style_bg_opa(sq, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(sq, 1, 0);
        lv_obj_set_style_border_color(sq, C(col_accent()), 0);
        lv_obj_set_style_radius(sq, 2, 0);
    }
    lv_obj_t *word_label = label(word, "LDESK", font_tiny(), col_dim());
    lv_obj_set_style_text_letter_space(word_label, 2, 0);

    lv_obj_t *title_row = box(head);
    lv_obj_set_width(title_row, lv_pct(100));
    flex_row(title_row, 8);
    lv_obj_t *title = label(title_row, T("settings.title"), font_large(), col_text());
    lv_obj_set_flex_grow(title, 1);
    lv_obj_set_width(title, 1);
    lv_obj_t *info = lv_button_create(title_row);
    lv_obj_remove_style_all(info);
    lv_obj_add_flag(info, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(info, 40, 40);
    lv_obj_set_style_radius(info, 999, 0);
    lv_obj_set_style_bg_color(info, C(col_surface2()), 0);
    lv_obj_set_style_bg_opa(info, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(info, 1, 0);
    lv_obj_set_style_border_color(info, C(col_border()), 0);
    lv_obj_t *info_label = label(info, "i", font_body(), col_text());
    lv_obj_center(info_label);
    lv_obj_add_event_cb(info, [](lv_event_t *) { open_app_about(); },
                        LV_EVENT_CLICKED, nullptr);

    lv_obj_t *nav = box(sb);
    lv_obj_set_width(nav, lv_pct(100));
    lv_obj_set_style_pad_left(nav, 10, 0);
    lv_obj_set_style_pad_right(nav, 10, 0);
    lv_obj_set_style_pad_top(nav, 2, 0);
    flex_col(nav, 1);

    for (const NavItem &item : kNav)
    {
        if (!nav_visible(item)) continue;
        const bool selected = g.current == item.page;
        lv_obj_t *btn = lv_button_create(nav);
        lv_obj_remove_style_all(btn);
        lv_obj_add_flag(btn, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_size(btn, lv_pct(100), g.nav_h);
        lv_obj_set_style_pad_left(btn, compact_px(10), 0);
        lv_obj_set_style_pad_right(btn, 12, 0);
        lv_obj_set_style_radius(btn, 9, 0);
        lv_obj_set_style_bg_color(btn, C(col_accent()), 0);
        lv_obj_set_style_bg_opa(btn, selected ? 33 : LV_OPA_TRANSP, 0);
        flex_row(btn, 11);
        icon_img(btn, nav_icon(item.page, selected));
        label(btn, T(item.key), font_body(), selected ? col_accent() : col_dim());
        if (selected)
        {
            lv_obj_t *bar_obj = box(btn);
            lv_obj_add_flag(bar_obj, LV_OBJ_FLAG_FLOATING);
            lv_obj_set_size(bar_obj, 3, 24);
            lv_obj_set_pos(bar_obj, -22, 10);
            lv_obj_set_style_bg_color(bar_obj, C(col_accent()), 0);
            lv_obj_set_style_bg_opa(bar_obj, LV_OPA_COVER, 0);
            lv_obj_set_style_radius(bar_obj, 3, 0);
        }
        lv_obj_add_event_cb(btn, nav_clicked, LV_EVENT_CLICKED,
                            (void *)(intptr_t)item.page);
    }
}

/* --------------------------------------------------------------- header */

void show_controls(bool show)
{
    if (g.controls == nullptr) return;
    if (show)
    {
        lv_obj_clear_flag(g.controls, LV_OBJ_FLAG_HIDDEN);
        if (g.meta != nullptr) lv_obj_add_flag(g.meta, LV_OBJ_FLAG_HIDDEN);
    }
    else
    {
        lv_obj_add_flag(g.controls, LV_OBJ_FLAG_HIDDEN);
        if (g.meta != nullptr) lv_obj_clear_flag(g.meta, LV_OBJ_FLAG_HIDDEN);
    }
}

void hover_timer_cb(lv_timer_t *)
{
    if (!g.has_mouse || g.controls == nullptr || g.root == nullptr)
    {
        return;
    }
    lv_indev_t *indev = nullptr;
    while ((indev = lv_indev_get_next(indev)) != nullptr)
    {
        if (lv_indev_get_type(indev) == LV_INDEV_TYPE_POINTER) break;
    }
    if (indev == nullptr) return;
    lv_point_t point = {};
    lv_indev_get_point(indev, &point);
    const int w = lv_obj_get_width(g.root);
    const bool inside = point.x >= w - 200 && point.y < g.header_h;
    const bool shown = !lv_obj_has_flag(g.controls, LV_OBJ_FLAG_HIDDEN);
    if (inside != shown) show_controls(inside);
}

lv_obj_t *circle_control(lv_obj_t *parent, int size)
{
    lv_obj_t *btn = lv_button_create(parent);
    lv_obj_remove_style_all(btn);
    lv_obj_add_flag(btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(btn, size, size);
    lv_obj_set_style_radius(btn, 999, 0);
    lv_obj_set_style_bg_color(btn, C(col_surface2()), 0);
    lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(btn, 1, 0);
    lv_obj_set_style_border_color(btn, C(col_border()), 0);
    return btn;
}

lv_obj_t *info_badge(lv_obj_t *parent, int size, uint32_t color)
{
    lv_obj_t *badge = box(parent);
    lv_obj_set_size(badge, size, size);
    lv_obj_set_style_radius(badge, 999, 0);
    lv_obj_set_style_border_width(badge, 1, 0);
    lv_obj_set_style_border_color(badge, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(badge, LV_OPA_TRANSP, 0);
    lv_obj_t *dot = box(badge);
    lv_obj_set_size(dot, 2, 2);
    lv_obj_set_style_radius(dot, 1, 0);
    lv_obj_set_style_bg_color(dot, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
    lv_obj_align(dot, LV_ALIGN_TOP_MID, 0, size * 22 / 100);
    lv_obj_t *stem = box(badge);
    lv_obj_set_size(stem, 2, size * 32 / 100);
    lv_obj_set_style_radius(stem, 1, 0);
    lv_obj_set_style_bg_color(stem, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(stem, LV_OPA_COVER, 0);
    lv_obj_align(stem, LV_ALIGN_CENTER, 0, size * 10 / 100);
    return badge;
}

const lv_font_t *window_glyph_font()
{
    const lv_font_t *full = ldesk_app_font_cjk(g.compact || g.wide ? 22 : 20);
    return full != nullptr ? full : font_body();
}

int control_size()
{
    return g.compact ? 48 : (g.wide ? 48 : 44);
}

lv_obj_t *window_button(lv_obj_t *parent, bool close, int size)
{
    lv_obj_t *btn = circle_control(parent, size);
    lv_obj_t *glyph = label(btn, close ? "×" : "−", window_glyph_font(),
                            col_text());
    lv_obj_center(glyph);
    lv_obj_add_event_cb(btn, close_clicked, LV_EVENT_CLICKED, nullptr);
    return btn;
}

void compact_item_clicked(lv_event_t *e);
void compact_back_clicked(lv_event_t *);

void render_header()
{
    lv_obj_t *hd = box(g.main);
    g.header = hd;
    const int header_h = g.header_h;
    const int header_pad = g.compact ? 14 : (g.wide ? 24 : 20);
    lv_obj_set_size(hd, lv_pct(100), header_h);
    lv_obj_set_style_pad_left(hd, header_pad, 0);
    lv_obj_set_style_pad_right(hd, header_pad, 0);
    lv_obj_set_style_border_width(hd, 1, 0);
    lv_obj_set_style_border_side(hd, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_color(hd, C(col_border()), 0);
    lv_obj_set_style_border_opa(hd, LV_OPA_60, 0);
    lv_obj_set_style_bg_color(hd, C(col_bg()), 0);
    lv_obj_set_style_bg_opa(hd, LV_OPA_COVER, 0);
    flex_row(hd, g.compact ? 8 : 12);

    /* 紧凑布局:页头左侧返回按钮,回到分类入口页 */
    if (g.compact && !g.compact_home)
    {
        lv_obj_t *back = lv_button_create(hd);
        lv_obj_remove_style_all(back);
        lv_obj_add_flag(back, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_size(back, 48, 48);
        lv_obj_set_style_radius(back, 999, 0);
        lv_obj_set_style_bg_color(back, C(col_surface2()), 0);
        lv_obj_set_style_bg_opa(back, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(back, 1, 0);
        lv_obj_set_style_border_color(back, C(col_border()), 0);
        lv_obj_t *back_icon = icon_img(back, dim_icon(&ic_chevronLeft_12_dim_dark,
                                                      &ic_chevronLeft_12_dim_light));
        lv_obj_center(back_icon);
        lv_obj_add_event_cb(back, compact_back_clicked, LV_EVENT_CLICKED, nullptr);
    }

    lv_obj_t *copy = box(hd);
    lv_obj_set_flex_grow(copy, 1);
    lv_obj_set_width(copy, 1);
    flex_col(copy, 4);
    g.title = label(copy, "", font_large(), col_text());
    g.subtitle = label(copy, "", font_small(), col_dim());
    lv_obj_set_width(g.subtitle, lv_pct(100));
    lv_label_set_long_mode(g.subtitle, LV_LABEL_LONG_DOT);

    if (g.compact)
    {
        lv_obj_t *right = box(hd);
        lv_obj_set_height(right, lv_pct(100));
        flex_row(right, 6);
        lv_obj_set_style_pad_all(right, 0, 0);

        lv_obj_t *info_btn = circle_control(right, 48);
        lv_obj_center(info_badge(info_btn, 22, col_text()));
        lv_obj_add_event_cb(info_btn, [](lv_event_t *) { open_app_about(); },
                            LV_EVENT_CLICKED, nullptr);

        g.meta = nullptr;
        if (g.has_mouse)
        {
            const int size = 48;
            g.controls = box(right);
            lv_obj_set_size(g.controls, size * 2 + 6, size);
            flex_row(g.controls, 6);
            window_button(g.controls, false, size);
            window_button(g.controls, true, size);
            show_controls(false);
        }
        update_header();
        return;
    }

    lv_obj_t *right = box(hd);
    lv_obj_set_size(right, 140, g.header_h);
    lv_obj_set_style_pad_all(right, 0, 0);

    g.meta = label(right, "", font_small(), col_dim());
    lv_obj_set_style_bg_color(g.meta, C(col_surface()), 0);
    lv_obj_set_style_bg_opa(g.meta, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(g.meta, 1, 0);
    lv_obj_set_style_border_color(g.meta, C(col_border()), 0);
    lv_obj_set_style_radius(g.meta, 999, 0);
    lv_obj_set_style_pad_left(g.meta, 9, 0);
    lv_obj_set_style_pad_right(g.meta, 9, 0);
    lv_obj_set_style_pad_top(g.meta, 3, 0);
    lv_obj_set_style_pad_bottom(g.meta, 3, 0);
    lv_obj_set_style_max_width(g.meta, g.wide ? 180 : 140, 0);
    lv_obj_align(g.meta, LV_ALIGN_RIGHT_MID, 0, 0);

    if (g.has_mouse)
    {
        const int size = control_size();
        g.controls = box(right);
        lv_obj_set_size(g.controls, size * 2 + 6, size);
        lv_obj_align(g.controls, LV_ALIGN_RIGHT_MID, 0, 0);
        flex_row(g.controls, 6);
        window_button(g.controls, false, size);
        window_button(g.controls, true, size);
        show_controls(false);
    }

    update_header();
}

/* ---------------------------------------------------------------- page */

/**
 * @brief 紧凑布局的分类入口页:两列卡片,图标 + 标题 + 副标题 + 箭头
 */
void render_compact_home()
{
    lv_obj_t *grid = box(g.page);
    lv_obj_set_width(grid, lv_pct(100));
    lv_obj_set_height(grid, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(grid, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(grid, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(grid, compact_px(9), 0);
    lv_obj_set_style_pad_column(grid, compact_px(9), 0);
    const int item_w = g.portrait
        ? (g.display_w - 2 * kCompactPadX)
        : (g.display_w - 2 * kCompactPadX - compact_px(9)) / 2;

    for (const NavItem &item : kNav)
    {
        if (!nav_visible(item)) continue;
        lv_obj_t *btn = lv_button_create(grid);
        lv_obj_remove_style_all(btn);
        lv_obj_add_flag(btn, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_size(btn, item_w, compact_px(64));
        lv_obj_set_style_radius(btn, compact_px(14), 0);
        lv_obj_set_style_bg_color(btn, C(col_surface()), 0);
        lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_opa(btn, LV_OPA_TRANSP, LV_STATE_PRESSED);
        lv_obj_set_style_bg_color(btn, C(col_surface2()), LV_STATE_PRESSED);
        lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, LV_STATE_PRESSED);
        lv_obj_set_style_border_width(btn, 1, 0);
        lv_obj_set_style_border_color(btn, C(col_border()), 0);
        lv_obj_set_style_pad_left(btn, compact_px(10), 0);
        lv_obj_set_style_pad_right(btn, compact_px(12), 0);
        flex_row(btn, compact_px(13));

        lv_obj_t *icon_box = box(btn);
        lv_obj_set_size(icon_box, compact_px(42), compact_px(42));
        lv_obj_set_style_radius(icon_box, compact_px(12), 0);
        lv_obj_set_style_bg_color(icon_box, C(col_accent()), 0);
        lv_obj_set_style_bg_opa(icon_box, 33, 0);
        lv_obj_t *icon = icon_img(icon_box, nav_icon(item.page, false));
        lv_obj_center(icon);

        lv_obj_t *copy = box(btn);
        lv_obj_set_flex_grow(copy, 1);
        lv_obj_set_width(copy, 1);
        flex_col(copy, 2);
        lv_obj_t *name = label(copy, T(item.key), font_body(), col_text());
        lv_obj_set_width(name, lv_pct(100));
        lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);
        const std::string sub_key = F("settings.page.%s.sub",
                                      item.key + (sizeof("settings.nav.") - 1));
        lv_obj_t *desc = label(copy, T(sub_key.c_str()), font_tiny(), col_dim());
        lv_obj_set_width(desc, lv_pct(100));
        lv_label_set_long_mode(desc, LV_LABEL_LONG_DOT);

        lv_obj_t *chevron = icon_img(btn, dim_icon(&ic_chevronRight_10_dim_dark,
                                                   &ic_chevronRight_10_dim_light));
        lv_obj_set_style_translate_x(chevron, compact_px(4), 0);

        lv_obj_add_event_cb(btn, compact_item_clicked, LV_EVENT_CLICKED,
                            (void *)(intptr_t)item.page);
    }
}

void compact_item_clicked(lv_event_t *e)
{
    const Page page = (Page)(intptr_t)lv_event_get_user_data(e);
    g.current = page;
    g.detail = Detail::None;
    g.compact_home = false;
    g.net_error.clear();
    if (page == Page::Network) g.net_stale = true;
    rebuild_all();
}

void compact_back_clicked(lv_event_t *)
{
    g.compact_home = true;
    g.detail = Detail::None;
    rebuild_all();
}

void render_page()
{
    g.bindings.clear();
    g.bright_slider = nullptr;
    g.bright_value = nullptr;
    if (g.compact && g.compact_home)
    {
        render_compact_home();
        return;
    }
    switch (g.current)
    {
        case Page::Display: render_display(); break;
        case Page::Theme: render_theme(); break;
        case Page::Wallpaper: render_wallpaper(); break;
        case Page::Language: render_language(); break;
        case Page::Hardware:
            if (g.detail == Detail::None) render_hardware();
            else render_hardware_detail();
            break;
        case Page::Network: render_network(); break;
        case Page::About: render_about(); break;
        case Page::Debug: render_debug(); break;
    }
}

/**
 * @brief 后台读取系统信息;已有加载在途时忽略本次请求
 * @param then 完成后在 UI 线程调用,为空时仅在关于/硬件页刷新界面
 */
void sys_load_async(std::function<void()> then)
{
    if (g.sys_loading) return;
    g.sys_loading = true;
    ldesk::async_run<ldesk_sysinfo_t>(
        []()
        {
            ldesk_sysinfo_t sys = {};
            ldesk_sysinfo_read(&sys);
            return sys;
        },
        [then](const ldesk_sysinfo_t &sys)
        {
            g.sys = sys;
            g.sys_loaded = true;
            g.sys_loading = false;
            if (then)
            {
                then();
            }
            else if (g.current == Page::About || g.current == Page::Hardware)
            {
                rebuild_all();
            }
        });
}

bool sys_ready()
{
    if (!g.sys_loaded && !g.sys_loading)
    {
        sys_load_async(nullptr);
    }
    return g.sys_loaded;
}

void start_hw_timer()
{
    if (g.hw_timer != nullptr)
    {
        lv_timer_delete(g.hw_timer);
        g.hw_timer = nullptr;
    }
    g.hw_timer = lv_timer_create(hw_timer_cb, 1200, nullptr);
}

void page_fade_cb(void *var, int32_t value)
{
    if (value < 0) value = 0;
    if (value > 255) value = 255;
    lv_obj_set_style_opa(static_cast<lv_obj_t *>(var), (lv_opa_t)value, 0);
}

void fade_in_page(lv_obj_t *page)
{
    if (page == nullptr) return;
    lv_obj_set_style_opa(page, LV_OPA_TRANSP, 0);
    lv_anim_t anim;
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, page);
    lv_anim_set_values(&anim, 0, 255);
    lv_anim_set_duration(&anim, 140);
    lv_anim_set_path_cb(&anim, lv_anim_path_ease_out);
    lv_anim_set_exec_cb(&anim, page_fade_cb);
    lv_anim_start(&anim);
}

void rebuild_all()
{
    fonts_init();
    if (g.hw_timer != nullptr)
    {
        lv_timer_delete(g.hw_timer);
        g.hw_timer = nullptr;
    }
    if (g.modal != nullptr)
    {
        close_modal();
    }
    if (g.root == nullptr) return;

    lv_obj_clean(g.root);
    lv_obj_set_style_bg_color(g.root, C(col_bg()), 0);
    lv_obj_set_style_bg_opa(g.root, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(g.root, 0, 0);
    lv_obj_set_style_border_width(g.root, 0, 0);
    flex_row(g.root, 0);

    g.sidebar = nullptr;
    g.main = nullptr;
    g.header = nullptr;
    g.page_scroll = nullptr;
    g.page = nullptr;
    g.title = nullptr;
    g.subtitle = nullptr;
    g.meta = nullptr;
    g.controls = nullptr;
    g.bright_slider = nullptr;
    g.bright_value = nullptr;
    g.net_error_label = nullptr;
    g.bindings.clear();

    if (!g.compact) render_sidebar();

    lv_obj_t *main = box(g.root);
    g.main = main;
    lv_obj_set_flex_grow(main, 1);
    lv_obj_set_height(main, lv_pct(100));
    lv_obj_set_width(main, 1);
    lv_obj_set_style_bg_color(main, C(col_bg()), 0);
    lv_obj_set_style_bg_opa(main, LV_OPA_COVER, 0);
    flex_col(main, 0);

    render_header();

    lv_obj_t *scroll = box(main);
    g.page_scroll = scroll;
    lv_obj_set_width(scroll, lv_pct(100));
    lv_obj_set_flex_grow(scroll, 1);
    lv_obj_set_style_bg_opa(scroll, LV_OPA_TRANSP, 0);
    const int pad_x = g.page_pad_x;
    lv_obj_set_style_pad_left(scroll, pad_x, 0);
    lv_obj_set_style_pad_right(scroll, pad_x, 0);
    lv_obj_set_style_pad_top(scroll, g.page_pad_y, 0);
    lv_obj_set_style_pad_bottom(scroll, g.page_pad_bottom, 0);
    lv_obj_add_flag(scroll, LV_OBJ_FLAG_SCROLLABLE);
    /* box() clears CLICKABLE; a scroll container must remain a hit-test
       target or dragging on blank page areas cannot start a scroll. */
    lv_obj_add_flag(scroll, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_scroll_dir(scroll, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(scroll, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_width(scroll, 6, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_color(scroll, C(col_border()), LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(scroll, LV_OPA_COVER, LV_PART_SCROLLBAR);
    lv_obj_set_style_radius(scroll, 6, LV_PART_SCROLLBAR);

    lv_obj_t *page = box(scroll);
    g.page = page;
    lv_obj_set_width(page, lv_pct(100));
    lv_obj_set_height(page, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(page, LV_OPA_TRANSP, 0);
    flex_col(page, kPageGap);
    lv_obj_update_layout(g.root);
    g.display_w = lv_obj_get_width(g.root);
    g.display_h = lv_obj_get_height(g.root);
    g.portrait = g.display_h > g.display_w;

    render_page();
    fade_in_page(g.page);
    update_header();
    if (g.current == Page::Hardware && !(g.compact && g.compact_home))
    {
        refresh_hw();
        start_hw_timer();
    }
    g_swipe.set_scrolls(g.page_scroll, nullptr);
}

/* ----------------------------------------------------------------- entry */

namespace
{
void swipe_back()
{
    if (g.modal != nullptr)
    {
        close_modal();
    }
    else if (g.detail != Detail::None)
    {
        g.detail = Detail::None;
        rebuild_all();
    }
    else if (g.compact && !g.compact_home)
    {
        g.compact_home = true;
        rebuild_all();
    }
    else
    {
        ldesk_app_request_home();
    }
}

void init_swipe()
{
    ldesk::SwipeGesture::Config cfg;
    cfg.root = g.root;
    cfg.width = g.display_w;
    cfg.height = g.display_h;
    cfg.icon_size = g.display_w < 600 ? 64 : 48;
    cfg.debug_font = font_small();
    cfg.backdrop_color = col_bg();
    cfg.dim_color = col_dim();
    cfg.debug_bg_color = col_surface2();
    cfg.on_back = [] { swipe_back(); };
    cfg.on_home = [] { ldesk_app_request_home(); };
    g_swipe.init(cfg);
    g_swipe.set_scrolls(g.page_scroll, nullptr);
}
} /* namespace */

extern "C" int ldesk_app_main(lv_obj_t *parent)
{
    if (parent == nullptr) return 1;
    fonts_init();
    g.root = parent;
    lv_obj_set_size(parent, lv_pct(100), lv_pct(100));
    lv_obj_set_style_pad_all(parent, 0, 0);
    lv_obj_set_style_border_width(parent, 0, 0);
    lv_obj_set_style_bg_color(parent, C(col_bg()), 0);
    lv_obj_set_style_bg_opa(parent, LV_OPA_COVER, 0);
    lv_obj_clear_flag(parent, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(parent, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START);

    g.current = Page::Display;
    g.detail = Detail::None;
    g.compact_home = true;
    g.has_mouse = getenv("LDESK_HAS_MOUSE") != nullptr &&
                  strcmp(getenv("LDESK_HAS_MOUSE"), "1") == 0;
    g.lang = lang_short();
    g.net_backend = getenv("LDESK_NETWORK_BACKEND") != nullptr
                        ? getenv("LDESK_NETWORK_BACKEND")
                        : "none";

    const char *wall = getenv("LDESK_WALLPAPER");
    g.wallpaper = wall != nullptr ? wall : config_get("ui.wallpaper", "");
    if (g.wallpaper.empty()) g.wallpaper = config_get("ui.wallpaper", "");

    const char *cw = getenv("LDESK_DISPLAY_WIDTH");
    const char *ch = getenv("LDESK_DISPLAY_HEIGHT");
    const char *cr = getenv("LDESK_DISPLAY_ROTATION");
    const char *cd = getenv("LDESK_DISPLAY_DEVICE");
    const char *cb = getenv("LDESK_DISPLAY_BACKEND");
    if (cw != nullptr) g.phys_w = atoi(cw);
    if (ch != nullptr) g.phys_h = atoi(ch);
    if (cr != nullptr) g.rotation = atoi(cr);
    if (cd != nullptr) g.connector = cd;
    if (cb != nullptr) g.display_backend = cb;
    g.saved_rotation = g.rotation;
    {
        const char *saved = ldesk_settings_get("display.rotation", "");
        if (saved[0] != '\0')
        {
            const int rotation = atoi(saved);
            if (rotation_valid(rotation)) g.saved_rotation = rotation;
        }
    }
    g.display_w = lv_obj_get_width(parent);
    g.display_h = lv_obj_get_height(parent);
    const ldesk::ScreenLayout layout =
        ldesk::screen_layout(g.display_w, g.display_h);
    g.compact = layout.small;
    g.portrait = layout.portrait;
    g.wide = !g.compact && g.display_w >= 1000;

    if (g.compact)
    {
        g.sidebar_w = 0;
        g.header_h = kCompactHeaderH;
        g.page_pad_x = kCompactPadX;
        g.page_pad_y = kCompactPadY;
        g.page_pad_bottom = kCompactPadBottom;
        g.nav_h = 44;
    }
    else if (g.wide)
    {
        g.sidebar_w = 260;
        g.header_h = 64;
        g.page_pad_x = 30;
        g.page_pad_y = 22;
        g.page_pad_bottom = 26;
        g.nav_h = 48;
    }
    else
    {
        g.sidebar_w = 200;
        g.header_h = 56;
        g.page_pad_x = 20;
        g.page_pad_y = 16;
        g.page_pad_bottom = 18;
        g.nav_h = 44;
    }

    net_async_reset();
    g.sys_loaded = false;
    g.sys_loading = false;
    scan_wallpapers();
    rebuild_all();
    init_swipe();
    /* 系统信息提前在后台加载,进入关于/硬件页时通常已就绪 */
    sys_load_async(nullptr);
    if (g.has_mouse)
    {
        g.hover_timer = lv_timer_create(hover_timer_cb, 100, nullptr);
    }
    return 0;
}

extern "C" void ldesk_app_deinit(void)
{
    ldesk::async_cancel_all();
    g_swipe.deinit();
    if (g.hw_timer != nullptr)
    {
        lv_timer_delete(g.hw_timer);
        g.hw_timer = nullptr;
    }
    if (g.hover_timer != nullptr)
    {
        lv_timer_delete(g.hover_timer);
        g.hover_timer = nullptr;
    }
    close_modal();
    g.root = nullptr;
    g.sidebar = nullptr;
    g.main = nullptr;
    g.header = nullptr;
    g.page_scroll = nullptr;
    g.page = nullptr;
    g.bindings.clear();
}

} /* namespace lds */
