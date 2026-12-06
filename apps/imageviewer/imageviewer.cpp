/**
 * @file    imageviewer.cpp
 * @brief   图片查看器:缩略图网格 + 全屏查看/缩放/切换
 */
#include <ldesk/app.h>
#include <ldesk/app_ui.h>
#include <ldesk/async_task.h>
#include <ldesk/file_picker.h>
#include <ldesk/image.h>
#include <ldesk/layout.h>
#include <ldesk/settings.h>
#include <ldesk/swipe_gesture.h>
#include <ldesk/theme.h>

#include <lvgl.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <memory>
#include <string>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

namespace
{

struct Item
{
    std::string name;
    std::string path;
};

struct Metrics
{
    bool compact = false;
    bool portrait = false;
    bool has_mouse = false;
    int w = 800;
    int h = 480;
    int header_h = 84;
    int pad = 14;
    int gap = 12;
    int button = 48;
    int columns = 3;
    int tile_w = 240;
    int tile_h = 150;
    int label_h = 30;
    int radius = 12;
};

struct State
{
    Metrics m;
    std::string home;
    std::string picker_dir;
    std::vector<Item> items;
    int generation = 0;
    bool viewer = false;
    int index = 0;
    int zoom = 1;
    int fit_scale = 256;
    int image_w = 0;
    int image_h = 0;
    lv_obj_t *root = nullptr;
    lv_obj_t *grid_scroll = nullptr;
    lv_obj_t *viewer_area = nullptr;
    lv_obj_t *viewer_img = nullptr;
    std::string viewer_src;
    lv_obj_t *viewer_title = nullptr;
    lv_obj_t *viewer_meta = nullptr;
    lv_obj_t *viewer_zoom_label = nullptr;
};

State g;
ldesk::SwipeGesture g_swipe;

const ldesk_theme_t *th() { return ldesk_app_theme(); }
uint32_t c_bg() { return th()->bg; }
uint32_t c_surface() { return th()->surface; }
uint32_t c_surface2() { return th()->surface2; }
uint32_t c_text() { return th()->text; }
uint32_t c_dim() { return th()->text_dim; }
uint32_t c_accent() { return th()->accent; }
uint32_t c_border() { return th()->border; }
const char *T(const char *key) { return ldesk_app_tr(key); }

const lv_font_t *font_at(int px)
{
    const lv_font_t *font = ldesk_app_font_cjk(px);
    return font != nullptr ? font : ldesk_app_font();
}

bool env_flag(const char *name)
{
    const char *value = getenv(name);
    return value != nullptr && strcmp(value, "1") == 0;
}

bool has_image_ext(const std::string &name)
{
    static const char *exts[] = {".jpg", ".jpeg", ".png", ".bmp", ".webp"};
    for (const char *ext : exts)
    {
        const size_t n = strlen(ext);
        if (name.size() > n &&
            strcasecmp(name.c_str() + name.size() - n, ext) == 0)
        {
            return true;
        }
    }
    return false;
}

std::string join_path(const std::string &dir, const std::string &name)
{
    if (dir.empty() || dir == "/") return "/" + name;
    return dir + "/" + name;
}

std::string parent_path(const std::string &path)
{
    const size_t slash = path.find_last_of('/');
    if (slash == std::string::npos || slash == 0) return "/";
    return path.substr(0, slash);
}

std::string base_name(const std::string &path)
{
    const size_t slash = path.find_last_of('/');
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

std::string home_dir()
{
    const char *home = getenv("HOME");
    return (home != nullptr && home[0] != '\0') ? home : "/home";
}

lv_obj_t *box(lv_obj_t *parent)
{
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(obj, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    return obj;
}

void flex_row(lv_obj_t *obj, int gap)
{
    lv_obj_set_flex_flow(obj, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(obj, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(obj, gap, 0);
}

void flex_col(lv_obj_t *obj, int gap)
{
    lv_obj_set_flex_flow(obj, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(obj, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_row(obj, gap, 0);
}

lv_obj_t *label(lv_obj_t *parent, const char *text, const lv_font_t *font,
                uint32_t color)
{
    lv_obj_t *obj = lv_label_create(parent);
    lv_label_set_text(obj, text != nullptr ? text : "");
    lv_obj_set_style_text_font(obj, font, 0);
    lv_obj_set_style_text_color(obj, lv_color_hex(color), 0);
    return obj;
}

lv_obj_t *circle_button(lv_obj_t *parent, int size)
{
    lv_obj_t *btn = lv_button_create(parent);
    lv_obj_remove_style_all(btn);
    lv_obj_add_flag(btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(btn, size, size);
    lv_obj_set_style_radius(btn, 999, 0);
    lv_obj_set_style_bg_color(btn, lv_color_hex(c_surface2()), 0);
    lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(btn, 1, 0);
    lv_obj_set_style_border_color(btn, lv_color_hex(c_border()), 0);
    return btn;
}

void symbol_button(lv_obj_t *btn, const char *symbol, uint32_t color)
{
    lv_obj_t *text = label(btn, symbol, &lv_font_montserrat_20, color);
    lv_obj_center(text);
}

void rebuild();
void open_index(int index);

void save_items()
{
    std::string text;
    for (const Item &item : g.items)
    {
        if (!text.empty()) text += '\n';
        text += item.path;
    }
    ldesk_app_settings_set("imageviewer.files", text.c_str());
}

void load_items()
{
    g.items.clear();
    const std::string text = ldesk_settings_get("imageviewer.files", "");
    size_t start = 0;
    while (start < text.size() && g.items.size() < 240)
    {
        size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        std::string path = text.substr(start, end - start);
        start = end + 1;
        if (path.empty()) continue;
        struct stat st = {};
        if (stat(path.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) continue;
        if (!has_image_ext(path)) continue;
        bool duplicate = false;
        for (const Item &item : g.items)
        {
            if (item.path == path)
            {
                duplicate = true;
                break;
            }
        }
        if (!duplicate) g.items.push_back({base_name(path), path});
    }
}

void add_item(const std::string &path, bool open)
{
    struct stat st = {};
    if (stat(path.c_str(), &st) != 0 || !S_ISREG(st.st_mode) ||
        !has_image_ext(path))
    {
        return;
    }
    int index = -1;
    for (size_t i = 0; i < g.items.size(); i++)
    {
        if (g.items[i].path == path)
        {
            index = (int)i;
            break;
        }
    }
    if (index < 0)
    {
        g.items.push_back({base_name(path), path});
        index = (int)g.items.size() - 1;
        save_items();
    }
    if (open)
    {
        open_index(index);
        rebuild();
    }
}

void open_picker()
{
    std::string dir = g.picker_dir;
    struct stat st = {};
    if (dir.empty() || stat(dir.c_str(), &st) != 0 || !S_ISDIR(st.st_mode))
    {
        dir = g.home;
    }
    ldesk::FilePicker::open(dir, ldesk::FilePickerKind::Images,
        [](const std::string &path) {
            g.picker_dir = parent_path(path);
            ldesk_app_settings_set("imageviewer.dir", g.picker_dir.c_str());
            add_item(path, true);
        });
}

void apply_zoom();

struct ThumbPayload
{
    int w = 0;
    int h = 0;
    std::vector<uint8_t> pixels;
};

void request_thumbnail(lv_obj_t *img, const std::string &path, int w, int h,
                       int generation)
{
    ldesk::async_run<ThumbPayload>(
        [path, w, h]() {
            ThumbPayload out;
            ldesk_raw_image_t raw = {};
            if (ldesk_image_cover(path.c_str(), w, h, &raw) == LDESK_OK &&
                raw.data != nullptr && raw.w > 0 && raw.h > 0)
            {
                out.w = raw.w;
                out.h = raw.h;
                out.pixels.assign(raw.data, raw.data + (size_t)raw.w * raw.h * 4);
            }
            return out;
        },
        [img, generation](const ThumbPayload &payload) {
            if (payload.pixels.empty() || !lv_obj_is_valid(img) ||
                generation != g.generation)
            {
                return;
            }
            struct ThumbDsc
            {
                lv_image_dsc_t dsc = {};
                std::vector<uint8_t> pixels;
            };
            auto *data = new ThumbDsc();
            data->pixels = payload.pixels;
            data->dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
            data->dsc.header.cf = LV_COLOR_FORMAT_ARGB8888;
            data->dsc.header.w = payload.w;
            data->dsc.header.h = payload.h;
            data->dsc.header.stride = payload.w * 4;
            data->dsc.data_size = data->pixels.size();
            data->dsc.data = data->pixels.data();
            lv_image_set_src(img, &data->dsc);
            lv_obj_add_event_cb(img, [](lv_event_t *e) {
                delete static_cast<ThumbDsc *>(lv_event_get_user_data(e));
            }, LV_EVENT_DELETE, data);
        });
}

void close_viewer()
{
    g.viewer = false;
    g.zoom = 1;
    g.viewer_area = nullptr;
    g.viewer_img = nullptr;
    g.viewer_title = nullptr;
    g.viewer_meta = nullptr;
    g.viewer_zoom_label = nullptr;
}

void open_index(int index)
{
    if (index < 0 || index >= (int)g.items.size()) return;
    g.viewer = true;
    g.index = index;
    g.zoom = 1;
}

void rebuild();

void go_back()
{
    if (g.viewer)
    {
        close_viewer();
        rebuild();
        return;
    }
    ldesk_app_request_home();
}

void viewer_step(int delta)
{
    if (g.items.empty()) return;
    g.index = (g.index + delta + (int)g.items.size()) % (int)g.items.size();
    g.zoom = 1;
    rebuild();
}

void viewer_zoom(int delta)
{
    const int next = std::clamp(g.zoom + delta, 1, 4);
    if (next == g.zoom) return;
    g.zoom = next;
    apply_zoom();
}

void build_header(lv_obj_t *root)
{
    const Metrics &m = g.m;
    lv_obj_t *header = box(root);
    lv_obj_set_size(header, m.w, m.header_h);
    lv_obj_set_pos(header, 0, 0);
    lv_obj_set_style_pad_left(header, m.pad, 0);
    lv_obj_set_style_pad_right(header, m.pad, 0);
    flex_row(header, 10);

    lv_obj_t *back = circle_button(header, m.button);
    symbol_button(back, LV_SYMBOL_LEFT, c_text());
    lv_obj_add_event_cb(back, [](lv_event_t *) { go_back(); },
                        LV_EVENT_CLICKED, nullptr);

    lv_obj_t *title_col = box(header);
    lv_obj_set_flex_grow(title_col, 1);
    lv_obj_set_width(title_col, 1);
    flex_col(title_col, 1);

    std::string title = T("imageviewer.title");
    std::string subtitle;
    if (g.viewer && g.index < (int)g.items.size())
    {
        title = g.items[g.index].name;
        char meta[64];
        snprintf(meta, sizeof(meta), "%d / %d", g.index + 1,
                 (int)g.items.size());
        subtitle = meta;
    }
    else
    {
        char count[64];
        snprintf(count, sizeof(count), T("imageviewer.count"), (int)g.items.size());
        subtitle = count;
    }
    lv_obj_t *title_label = label(title_col, title.c_str(), font_at(m.compact ? 22 : 20),
                                  c_text());
    lv_obj_set_width(title_label, lv_pct(100));
    lv_label_set_long_mode(title_label, LV_LABEL_LONG_DOT);
    lv_obj_t *sub = label(title_col, subtitle.c_str(), font_at(m.compact ? 14 : 13),
                          c_dim());
    lv_obj_set_width(sub, lv_pct(100));
    lv_label_set_long_mode(sub, LV_LABEL_LONG_DOT);
    if (g.viewer)
    {
        g.viewer_title = title_label;
        g.viewer_meta = sub;
    }

    lv_obj_t *actions = box(header);
    flex_row(actions, 6);

    if (!g.viewer)
    {
        lv_obj_t *add = circle_button(actions, m.button);
        symbol_button(add, LV_SYMBOL_PLUS, c_text());
        lv_obj_add_event_cb(add, [](lv_event_t *) { open_picker(); },
                            LV_EVENT_CLICKED, nullptr);
        lv_obj_t *refresh = circle_button(actions, m.button);
        symbol_button(refresh, LV_SYMBOL_REFRESH, c_text());
        lv_obj_add_event_cb(refresh, [](lv_event_t *) {
            load_items();
            rebuild();
        }, LV_EVENT_CLICKED, nullptr);
    }
}

void build_grid(lv_obj_t *root)
{
    const Metrics &m = g.m;
    lv_obj_t *scroll = lv_obj_create(root);
    lv_obj_set_size(scroll, m.w, m.h - m.header_h);
    lv_obj_set_pos(scroll, 0, m.header_h);
    lv_obj_set_style_pad_left(scroll, m.pad, 0);
    lv_obj_set_style_pad_right(scroll, m.pad, 0);
    lv_obj_set_style_pad_top(scroll, m.pad, 0);
    lv_obj_set_style_pad_bottom(scroll, m.pad, 0);
    lv_obj_set_style_pad_row(scroll, m.gap, 0);
    lv_obj_set_style_pad_column(scroll, m.gap, 0);
    lv_obj_set_style_bg_opa(scroll, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(scroll, 0, 0);
    lv_obj_set_flex_flow(scroll, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(scroll, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START);
    lv_obj_add_flag(scroll, LV_OBJ_FLAG_SCROLLABLE);
    g.grid_scroll = scroll;
    const int generation = ++g.generation;

    if (g.items.empty())
    {
        lv_obj_t *empty = box(scroll);
        lv_obj_set_size(empty, lv_pct(100), 160);
        lv_obj_set_flex_flow(empty, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(empty, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        label(empty, T("imageviewer.empty"), font_at(20), c_dim());
        label(empty, T("imageviewer.emptyHint"), font_at(14), c_dim());
        lv_obj_t *add = lv_button_create(empty);
        lv_obj_set_size(add, 160, 42);
        lv_obj_set_style_radius(add, 8, 0);
        lv_obj_set_style_bg_color(add, lv_color_hex(c_accent()), 0);
        lv_obj_set_style_bg_opa(add, LV_OPA_COVER, 0);
        lv_obj_t *txt = label(add, T("picker.addImage"), font_at(16), 0xffffff);
        lv_obj_center(txt);
        lv_obj_add_event_cb(add, [](lv_event_t *) { open_picker(); },
                            LV_EVENT_CLICKED, nullptr);
        return;
    }

    for (size_t i = 0; i < g.items.size(); i++)
    {
        const Item &item = g.items[i];
        lv_obj_t *tile = lv_button_create(scroll);
        lv_obj_remove_style_all(tile);
        lv_obj_add_flag(tile, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_size(tile, m.tile_w, m.tile_h + m.label_h);
        lv_obj_set_flex_flow(tile, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(tile, LV_FLEX_ALIGN_START,
                              LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_all(tile, 0, 0);
        lv_obj_set_style_pad_gap(tile, 4, 0);
        lv_obj_set_style_bg_opa(tile, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(tile, 0, 0);

        lv_obj_t *frame = box(tile);
        lv_obj_set_size(frame, m.tile_w, m.tile_h);
        lv_obj_set_style_radius(frame, m.radius, 0);
        lv_obj_set_style_bg_color(frame, lv_color_hex(c_surface()), 0);
        lv_obj_set_style_bg_opa(frame, LV_OPA_COVER, 0);
        lv_obj_set_style_clip_corner(frame, true, 0);
        lv_obj_add_flag(frame, LV_OBJ_FLAG_OVERFLOW_VISIBLE);

        lv_obj_t *img = lv_image_create(frame);
        lv_obj_set_size(img, m.tile_w, m.tile_h);
        lv_image_set_inner_align(img, LV_IMAGE_ALIGN_STRETCH);
        lv_obj_center(img);

        lv_obj_t *name = label(tile, item.name.c_str(),
                               font_at(m.compact ? 14 : 13), c_text());
        lv_obj_set_width(name, m.tile_w);
        lv_obj_set_style_text_align(name, LV_TEXT_ALIGN_CENTER, 0);
        lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);

        request_thumbnail(img, item.path, m.tile_w, m.tile_h, generation);
        lv_obj_add_event_cb(tile, [](lv_event_t *e) {
            open_index((int)(intptr_t)lv_event_get_user_data(e));
            rebuild();
        }, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    }
}

void apply_zoom()
{
    if (g.viewer_img == nullptr || !lv_obj_is_valid(g.viewer_img)) return;
    const Metrics &m = g.m;
    const int area_w = m.w;
    const int area_h = m.h - m.header_h - (m.compact ? 84 : 68);
    int scale = g.fit_scale * g.zoom;
    if (scale < 8) scale = 8;
    const int iw = g.image_w * scale / 256;
    const int ih = g.image_h * scale / 256;
    lv_image_set_scale(g.viewer_img, scale);
    lv_obj_set_size(g.viewer_img, std::max(1, iw), std::max(1, ih));
    if (scale <= g.fit_scale)
    {
        lv_obj_center(g.viewer_img);
    }
    else
    {
        lv_obj_set_pos(g.viewer_img, 0, 0);
        lv_obj_scroll_to(g.viewer_area,
                         std::max(0, (iw - area_w) / 2),
                         std::max(0, (ih - area_h) / 2), LV_ANIM_OFF);
    }
    if (g.viewer_zoom_label != nullptr)
    {
        char text[16];
        snprintf(text, sizeof(text), "%dx", g.zoom);
        lv_label_set_text(g.viewer_zoom_label, text);
    }
}

void build_viewer(lv_obj_t *root)
{
    const Metrics &m = g.m;
    if (g.index < 0 || g.index >= (int)g.items.size())
    {
        close_viewer();
        return;
    }
    const Item &item = g.items[g.index];

    lv_obj_t *area = lv_obj_create(root);
    lv_obj_set_size(area, m.w, m.h - m.header_h - (m.compact ? 84 : 68));
    lv_obj_set_pos(area, 0, m.header_h);
    lv_obj_set_style_bg_color(area, lv_color_hex(0x050607), 0);
    lv_obj_set_style_bg_opa(area, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(area, 0, 0);
    lv_obj_set_style_radius(area, 0, 0);
    lv_obj_set_style_pad_all(area, 0, 0);
    lv_obj_add_flag(area, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scrollbar_mode(area, LV_SCROLLBAR_MODE_OFF);
    g.viewer_area = area;

    lv_obj_t *img = lv_image_create(area);
    g.viewer_src = "S:" + item.path;
    lv_image_set_src(img, g.viewer_src.c_str());
    lv_obj_set_style_image_recolor_opa(img, LV_OPA_TRANSP, 0);
    g.viewer_img = img;

    lv_image_header_t header = {};
    int sw = 800;
    int sh = 480;
    if (lv_image_decoder_get_info(g.viewer_src.c_str(), &header) == LV_RESULT_OK)
    {
        if (header.w > 0) sw = (int)header.w;
        if (header.h > 0) sh = (int)header.h;
    }
    g.image_w = sw;
    g.image_h = sh;
    const int area_w = m.w - 20;
    const int area_h = m.h - m.header_h - (m.compact ? 84 : 68) - 20;
    g.fit_scale = std::min(area_w * 256 / std::max(1, sw),
                           area_h * 256 / std::max(1, sh));
    if (g.fit_scale < 1) g.fit_scale = 1;
    apply_zoom();

    lv_obj_t *controls = box(root);
    lv_obj_set_size(controls, m.w, m.compact ? 84 : 68);
    lv_obj_set_pos(controls, 0, m.h - (m.compact ? 84 : 68));
    lv_obj_set_style_bg_color(controls, lv_color_hex(c_surface()), 0);
    lv_obj_set_style_bg_opa(controls, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(controls, 1, 0);
    lv_obj_set_style_border_side(controls, LV_BORDER_SIDE_TOP, 0);
    lv_obj_set_style_border_color(controls, lv_color_hex(c_border()), 0);
    lv_obj_set_style_pad_all(controls, 10, 0);
    flex_row(controls, 10);
    lv_obj_set_flex_align(controls, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t *prev = circle_button(controls, m.button);
    symbol_button(prev, LV_SYMBOL_LEFT, c_text());
    lv_obj_add_event_cb(prev, [](lv_event_t *) { viewer_step(-1); },
                        LV_EVENT_CLICKED, nullptr);

    lv_obj_t *zoom_out = circle_button(controls, m.button);
    symbol_button(zoom_out, LV_SYMBOL_MINUS, c_text());
    lv_obj_add_event_cb(zoom_out, [](lv_event_t *) { viewer_zoom(-1); },
                        LV_EVENT_CLICKED, nullptr);

    g.viewer_zoom_label = label(controls, "1x", font_at(16), c_dim());
    lv_obj_set_width(g.viewer_zoom_label, 40);
    lv_obj_set_style_text_align(g.viewer_zoom_label, LV_TEXT_ALIGN_CENTER, 0);

    lv_obj_t *zoom_in = circle_button(controls, m.button);
    symbol_button(zoom_in, LV_SYMBOL_PLUS, c_text());
    lv_obj_add_event_cb(zoom_in, [](lv_event_t *) { viewer_zoom(1); },
                        LV_EVENT_CLICKED, nullptr);

    lv_obj_t *next = circle_button(controls, m.button);
    symbol_button(next, LV_SYMBOL_RIGHT, c_text());
    lv_obj_add_event_cb(next, [](lv_event_t *) { viewer_step(1); },
                        LV_EVENT_CLICKED, nullptr);

    lv_obj_add_event_cb(area, [](lv_event_t *e) {
        lv_indev_t *indev = lv_indev_active();
        if (indev == nullptr || g.zoom > 1) return;
        const lv_dir_t dir = lv_indev_get_gesture_dir(indev);
        if (dir == LV_DIR_LEFT) viewer_step(1);
        else if (dir == LV_DIR_RIGHT) viewer_step(-1);
    }, LV_EVENT_GESTURE, nullptr);
}

void rebuild()
{
    if (g.root == nullptr) return;
    if (g_swipe.active()) g_swipe.deinit();
    lv_obj_clean(g.root);
    g.grid_scroll = nullptr;
    g.viewer_area = nullptr;
    g.viewer_img = nullptr;
    g.viewer_title = nullptr;
    g.viewer_meta = nullptr;
    g.viewer_zoom_label = nullptr;

    build_header(g.root);
    if (g.viewer)
    {
        build_viewer(g.root);
    }
    else
    {
        build_grid(g.root);
    }

    ldesk::SwipeGesture::Config cfg;
    cfg.root = g.root;
    cfg.width = g.m.w;
    cfg.height = g.m.h;
    cfg.icon_size = g.m.compact ? 64 : 48;
    cfg.debug_font = font_at(14);
    cfg.backdrop_color = c_bg();
    cfg.dim_color = c_dim();
    cfg.debug_bg_color = c_surface2();
    cfg.can_start = [] { return true; };
    cfg.on_back = [] { go_back(); };
    cfg.on_home = [] { ldesk_app_request_home(); };
    g_swipe.init(cfg);
    g_swipe.set_scrolls(g.viewer ? g.viewer_area : g.grid_scroll, nullptr);
}

void init_metrics(int width, int height)
{
    Metrics &m = g.m;
    m.w = width;
    m.h = height;
    m.has_mouse = env_flag("LDESK_HAS_MOUSE");
    const ldesk::ScreenLayout layout = ldesk::screen_layout(width, height);
    m.compact = layout.small;
    m.portrait = layout.portrait;
    m.header_h = m.compact ? 84 : 56;
    m.pad = m.compact ? 14 : 18;
    m.gap = m.compact ? 12 : 14;
    m.button = m.compact ? 48 : 44;
    m.radius = m.compact ? 12 : 14;
    m.label_h = m.compact ? 30 : 28;

    m.columns = m.compact ? (m.portrait ? 2 : 3) : (width >= 1000 ? 4 : 3);
    const int usable = width - m.pad * 2 - m.gap * (m.columns - 1);
    m.tile_w = std::max(120, usable / m.columns);
    m.tile_h = std::max(90, m.tile_w * 9 / 16);
}

} /* namespace */

extern "C" int ldesk_app_main(lv_obj_t *parent)
{
    if (parent == nullptr) return 1;
    lv_obj_t *screen = lv_screen_active();
    const int w = (int)lv_obj_get_width(screen);
    const int h = (int)lv_obj_get_height(screen);
    init_metrics(w, h);

    g.home = home_dir();
    g.picker_dir = ldesk_settings_get("imageviewer.dir", "");
    if (g.picker_dir.empty())
    {
        g.picker_dir = g.home + "/Pictures";
    }
    g.generation++;
    load_items();
    const char *initial = getenv("LDESK_APP_FILE");
    if (initial != nullptr && initial[0] != '\0')
    {
        add_item(initial, false);
        for (size_t i = 0; i < g.items.size(); i++)
        {
            if (g.items[i].path == initial)
            {
                open_index((int)i);
                break;
            }
        }
    }

    g.root = lv_obj_create(parent);
    lv_obj_set_size(g.root, lv_pct(100), lv_pct(100));
    lv_obj_set_pos(g.root, 0, 0);
    lv_obj_set_style_pad_all(g.root, 0, 0);
    lv_obj_set_style_radius(g.root, 0, 0);
    lv_obj_set_style_border_width(g.root, 0, 0);
    lv_obj_set_style_bg_color(g.root, lv_color_hex(c_bg()), 0);
    lv_obj_set_style_bg_opa(g.root, LV_OPA_COVER, 0);
    lv_obj_clear_flag(g.root, LV_OBJ_FLAG_SCROLLABLE);

    rebuild();
    return 0;
}

extern "C" void ldesk_app_deinit(void)
{
    ldesk::async_cancel_all();
    g_swipe.deinit();
    g.root = nullptr;
    g.grid_scroll = nullptr;
    g.viewer_area = nullptr;
    g.viewer_img = nullptr;
    g.items.clear();
}
