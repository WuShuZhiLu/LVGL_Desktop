/**
 * @file    filemgr.cpp
 * @brief   ldesk file manager: physical-size aware phone/desktop layouts
 *
 * The layout follows the reviewed prototype in prototype/filemgr:
 *   - 3.5" / <5.5": phone layout, full-width list, drawer, full-screen preview
 *   - 7" / pointer: sidebar + table, compact rows, centred preview dialog
 *   - wide / >=1000px: sidebar + 4-column table, centred preview dialog
 * Places are discovered (home, XDG dirs, mounts), never hard-coded. Favourites
 * live below the fixed places and persist in ldesk settings.
 */
#include <ldesk/app.h>
#include <ldesk/async_task.h>
#include <ldesk/app_ui.h>
#include <ldesk/font.h>
#include <ldesk/i18n.h>
#include <ldesk/image.h>
#include <ldesk/settings.h>
#include <ldesk/swipe_gesture.h>
#include <ldesk/theme.h>

#include <lvgl.h>

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <climits>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <dirent.h>
#include <fcntl.h>
#include <memory>
#include <string>
#include <strings.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>
#include <vector>

extern "C"
{
extern const lv_font_t filemgr_mono_11;
extern const lv_font_t filemgr_cjk_11;
extern const lv_font_t filemgr_mono_14;
extern const lv_font_t filemgr_cjk_14;
extern const lv_font_t filemgr_cjk_16;
extern const lv_font_t filemgr_mono_20;
extern const lv_font_t filemgr_cjk_20;
extern const lv_font_t filemgr_cjk_22;
extern const lv_font_t filemgr_cjk_28;
}

namespace
{

constexpr size_t kMaxEntries = 300;
constexpr const char *kFavoriteKey = "filemgr.favorites";

enum class Kind
{
    Home,
    Folder,
    Image,
    Download,
    Drive,
    Root,
    Favorite,
    File,
    Text
};

enum class Group
{
    Places,
    Devices,
    System,
    Favorites
};

enum class SortMode
{
    Name,
    Date,
    Size
};

enum class NameMode
{
    NewFolder,
    NewFile,
    Rename
};

enum class MenuAction
{
    CreateFolder,
    CreateFile,
    AddFavorite,
    RemoveFavorite,
    Refresh,
    Sort,
    ToggleHidden,
    CopyPath,
    Rename,
    Delete,
    OpenFile
};

struct Place
{
    std::string name;
    std::string path;
    Kind kind = Kind::Folder;
    Group group = Group::Places;
    bool builtin = true;
};

struct Entry
{
    std::string name;
    std::string path;
    bool dir = false;
    uint64_t size = 0;
    time_t mtime = 0;
    Kind kind = Kind::File;
    bool ok = true;
};

struct MenuItem
{
    MenuAction action;
    const char *label;
    Kind icon;
    const char *symbol;
    bool danger = false;
};

struct Metrics
{
    bool compact = false;
    bool wide = false;
    bool portrait = false;
    bool touch = true;
    bool has_mouse = false;
    bool has_keyboard = false;
    bool show_type = false;
    int w = 800;
    int h = 480;
    int header_h = 84;
    int row_h = 84;
    int icon = 42;
    int button = 72;
    int pad = 14;
    int radius = 16;
    int sidebar_w = 0;
    int place_h = 62;
    int table_head = 28;
    int small_px = 20;
    int ui_h = 38;
    int small_h = 26;
    const lv_font_t *ui = nullptr;
    const lv_font_t *small = nullptr;
    const lv_font_t *mono = nullptr;
    const lv_font_t *title = nullptr;
    const lv_font_t *keyboard = nullptr;
    const lv_font_t *symbol = nullptr;
};

struct State
{
    std::string home;
    std::string cwd;
    std::string error;
    std::string preview_name;
    std::vector<Entry> entries;
    std::vector<Place> places;
    std::vector<std::string> favorites;
    std::vector<std::string> history;
    std::vector<lv_obj_t *> rows;
    int history_index = 0;
    int selected = -1;
    int sort_mode = 0;
    bool truncated = false;
    bool root_mode = false;
    bool show_hidden = false;
    bool win_shown = false;
    Metrics m;
};

State g;

lv_font_t g_mono11;
lv_font_t g_mono14;
lv_font_t g_mono20;
lv_font_t g_cjk11;
lv_font_t g_cjk14;
lv_font_t g_cjk16;
lv_font_t g_cjk20;
lv_font_t g_cjk22;
lv_font_t g_cjk28;

/* UI roots */
lv_obj_t *g_root = nullptr;
lv_obj_t *g_sidebar = nullptr;
lv_obj_t *g_nav = nullptr;
lv_obj_t *g_nav_scroll = nullptr;
lv_obj_t *g_side_foot = nullptr;
lv_obj_t *g_root_card = nullptr;
lv_obj_t *g_root_card_title = nullptr;
lv_obj_t *g_root_card_sub = nullptr;
lv_obj_t *g_root_switch = nullptr;
lv_obj_t *g_main = nullptr;
lv_obj_t *g_header = nullptr;
lv_obj_t *g_breadcrumb = nullptr;
lv_obj_t *g_path_label = nullptr;
lv_obj_t *g_path_meta = nullptr;
lv_obj_t *g_count = nullptr;
lv_obj_t *g_root_chip = nullptr;
lv_obj_t *g_head_right = nullptr;
lv_obj_t *g_win_controls = nullptr;
lv_obj_t *g_back_btn = nullptr;
lv_obj_t *g_forward_btn = nullptr;
lv_obj_t *g_up_btn = nullptr;
lv_obj_t *g_list = nullptr;
lv_obj_t *g_list_scroll = nullptr;
lv_obj_t *g_table = nullptr;
lv_obj_t *g_table_scroll = nullptr;
lv_obj_t *g_fab = nullptr;
lv_obj_t *g_overlay = nullptr;
lv_obj_t *g_menu_overlay = nullptr;
lv_obj_t *g_name_input = nullptr;
lv_obj_t *g_name_error = nullptr;
lv_obj_t *g_toast = nullptr;
lv_timer_t *g_hover_timer = nullptr;
lv_timer_t *g_toast_timer = nullptr;
ldesk::SwipeGesture g_swipe;

NameMode g_name_mode = NameMode::NewFolder;
std::string g_rename_old;
int g_last_click_index = -1;
uint32_t g_last_click_tick = 0;

void navigate(const std::string &path, bool push);
void toast(const std::string &message);
void close_overlay();
void open_root_confirm();
void open_places_drawer();
void open_more_menu();
void open_create_menu();
void open_about_sheet();
void open_preview(const std::string &name);
void build_window_controls(lv_obj_t *parent, int size);
void rebuild_ui(bool keep_selected);
void refresh_all();
void update_row_styles();

const ldesk_theme_t *th() { return ldesk_app_theme(); }
uint32_t c_bg() { return th()->bg; }
uint32_t c_surface() { return th()->surface; }
uint32_t c_surface2() { return th()->surface2; }
uint32_t c_text() { return th()->text; }
uint32_t c_dim() { return th()->text_dim; }
uint32_t c_accent() { return th()->accent; }
uint32_t c_border() { return th()->border; }
uint32_t c_warning() { return th()->dark ? 0xff9f0a : 0xa95a00; }
uint32_t c_danger() { return th()->dark ? 0xff453a : 0xc62828; }

const char *T(const char *key) { return ldesk_app_tr(key); }

std::string F(const char *fmt, ...)
{
    char buf[512];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    return std::string(buf);
}

bool is_dir(const std::string &path)
{
    struct stat st = {};
    return !path.empty() && stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

bool path_exists(const std::string &path)
{
    struct stat st = {};
    return !path.empty() && stat(path.c_str(), &st) == 0;
}

std::string real_path(const std::string &path)
{
    char resolved[PATH_MAX] = {};
    if (!path.empty() && realpath(path.c_str(), resolved) != nullptr) return resolved;
    return {};
}

std::string join_path(const std::string &base, const std::string &name)
{
    if (base.empty()) return "/" + name;
    if (base == "/") return "/" + name;
    return base + "/" + name;
}

std::string parent_path(const std::string &path)
{
    if (path.empty() || path == "/") return "/";
    const size_t slash = path.find_last_of('/');
    if (slash == std::string::npos) return "/";
    if (slash == 0) return "/";
    return path.substr(0, slash);
}

std::string base_name(const std::string &path)
{
    if (path.empty() || path == "/") return "/";
    const size_t slash = path.find_last_of('/');
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

std::string trim(const std::string &text)
{
    size_t begin = 0;
    size_t end = text.size();
    while (begin < end && isspace((unsigned char)text[begin])) begin++;
    while (end > begin && isspace((unsigned char)text[end - 1])) end--;
    return text.substr(begin, end - begin);
}

std::string extension(const std::string &name)
{
    const size_t dot = name.find_last_of('.');
    if (dot == std::string::npos || dot == 0 || dot + 1 >= name.size()) return {};
    std::string ext = name.substr(dot + 1);
    for (char &c : ext) c = (char)tolower((unsigned char)c);
    return ext;
}

bool is_image_name(const std::string &name)
{
    const std::string ext = extension(name);
    return ext == "jpg" || ext == "jpeg" || ext == "png";
}

bool is_text_name(const std::string &name)
{
    static const char *exts[] = {
        "txt", "md", "ini", "conf", "cfg", "json", "xml", "csv", "log",
        "sh", "py", "c", "h", "cpp", "hpp", "js", "ts", "css", "html",
        "yaml", "yml", "toml", "service", "desktop"};
    const std::string ext = extension(name);
    for (const char *candidate : exts)
    {
        if (ext == candidate) return true;
    }
    return false;
}

std::string format_size(uint64_t bytes)
{
    if (bytes < 1024) return F("%llu B", (unsigned long long)bytes);
    if (bytes < 1024ULL * 1024ULL) return F("%.1f KB", (double)bytes / 1024.0);
    if (bytes < 1024ULL * 1024ULL * 1024ULL)
        return F("%.1f MB", (double)bytes / (1024.0 * 1024.0));
    return F("%.1f GB", (double)bytes / (1024.0 * 1024.0 * 1024.0));
}

std::string format_time(time_t value)
{
    struct tm tm_value = {};
    localtime_r(&value, &tm_value);
    char buf[32] = {};
    strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M", &tm_value);
    return buf;
}

std::string format_time_short(time_t value)
{
    struct tm tm_value = {};
    localtime_r(&value, &tm_value);
    char buf[32] = {};
    strftime(buf, sizeof(buf), "%m-%d %H:%M", &tm_value);
    return buf;
}

bool write_clipboard(const std::string &path)
{
    const char *runtime = getenv("XDG_RUNTIME_DIR");
    std::string target = runtime != nullptr && runtime[0] != '\0'
        ? std::string(runtime) + "/ldesk-clipboard"
        : std::string("/tmp/ldesk-clipboard");
    FILE *file = fopen(target.c_str(), "w");
    if (file == nullptr) return false;
    const bool ok = fputs(path.c_str(), file) >= 0;
    fclose(file);
    return ok;
}

std::string free_space(const std::string &path)
{
    struct statvfs vfs = {};
    if (statvfs(path.empty() ? "/" : path.c_str(), &vfs) != 0) return "—";
    return format_size((uint64_t)vfs.f_bavail * vfs.f_frsize);
}

std::string short_path(const std::string &path)
{
    if (path == g.home) return T("filemgr.home");
    if (g.home != "/" && path.rfind(g.home + "/", 0) == 0)
        return std::string("~") + path.substr(g.home.size());
    if (path == "/") return T("filemgr.root");
    return path;
}

/* --------------------------------------------------------------- UI helpers */

lv_obj_t *box(lv_obj_t *parent)
{
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(obj, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    return obj;
}

void flex_col(lv_obj_t *obj, int gap)
{
    lv_obj_set_flex_flow(obj, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(obj, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_row(obj, gap, 0);
}

void flex_row(lv_obj_t *obj, int gap)
{
    lv_obj_set_flex_flow(obj, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(obj, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(obj, gap, 0);
}

lv_obj_t *label(lv_obj_t *parent, const char *text, const lv_font_t *font, uint32_t color)
{
    lv_obj_t *obj = lv_label_create(parent);
    lv_label_set_text(obj, text != nullptr ? text : "");
    lv_obj_set_style_text_font(obj, font, 0);
    lv_obj_set_style_text_color(obj, lv_color_hex(color), 0);
    lv_obj_set_style_text_line_space(obj, 0, 0);
    return obj;
}

lv_obj_t *symbol_label(lv_obj_t *parent, const char *symbol, uint32_t color)
{
    return label(parent, symbol, g.m.symbol, color);
}

void stop_bubble(lv_event_t *e) { lv_event_stop_bubbling(e); }

lv_obj_t *icon_folder(lv_obj_t *parent, uint32_t color, int size);

void style_line(lv_obj_t *line, uint32_t color, int width)
{
    lv_obj_set_style_line_color(line, lv_color_hex(color), 0);
    lv_obj_set_style_line_width(line, width, 0);
    lv_obj_set_style_line_rounded(line, true, 0);
    lv_obj_set_style_line_opa(line, LV_OPA_COVER, 0);
}

void anim_opa_cb(void *var, int32_t value)
{
    lv_obj_set_style_opa(static_cast<lv_obj_t *>(var),
                         (lv_opa_t)std::clamp(value, 0, 255), 0);
}

void anim_translate_x_cb(void *var, int32_t value)
{
    lv_obj_set_style_translate_x(static_cast<lv_obj_t *>(var), value, 0);
}

void anim_translate_y_cb(void *var, int32_t value)
{
    lv_obj_set_style_translate_y(static_cast<lv_obj_t *>(var), value, 0);
}

void anim_scale_cb(void *var, int32_t value)
{
    lv_obj_set_style_transform_scale(static_cast<lv_obj_t *>(var), value, 0);
}

void start_anim(lv_obj_t *obj, lv_anim_exec_xcb_t exec, int32_t from,
                int32_t to, uint32_t duration)
{
    lv_anim_t anim;
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, obj);
    lv_anim_set_values(&anim, from, to);
    lv_anim_set_duration(&anim, duration);
    lv_anim_set_path_cb(&anim, lv_anim_path_ease_out);
    lv_anim_set_exec_cb(&anim, exec);
    lv_anim_start(&anim);
}

void animate_in(lv_obj_t *obj, int dx, int dy, bool scale)
{
    if (obj == nullptr) return;
    lv_obj_set_style_opa(obj, LV_OPA_TRANSP, 0);
    start_anim(obj, anim_opa_cb, 0, 255, 150);
    if (dx != 0)
    {
        lv_obj_set_style_translate_x(obj, dx, 0);
        start_anim(obj, anim_translate_x_cb, dx, 0, 180);
    }
    if (dy != 0)
    {
        lv_obj_set_style_translate_y(obj, dy, 0);
        start_anim(obj, anim_translate_y_cb, dy, 0, 180);
    }
    if (scale)
    {
        lv_obj_update_layout(obj);
        lv_obj_set_style_transform_pivot_x(obj, lv_obj_get_width(obj) / 2, 0);
        lv_obj_set_style_transform_pivot_y(obj, lv_obj_get_height(obj) / 2, 0);
        lv_obj_set_style_transform_scale(obj, 245, 0);
        start_anim(obj, anim_scale_cb, 245, 256, 160);
    }
}

void build_empty_state(lv_obj_t *parent)
{
    lv_obj_t *wrap = box(parent);
    lv_obj_set_size(wrap, lv_pct(100), g.m.compact ? 320 : 260);
    flex_col(wrap, 12);
    lv_obj_set_flex_align(wrap, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    icon_folder(wrap, c_dim(), g.m.compact ? 64 : 48);
    lv_obj_t *text = label(wrap, T("filemgr.empty"), g.m.ui, c_dim());
    lv_obj_set_style_text_align(text, LV_TEXT_ALIGN_CENTER, 0);
}

lv_obj_t *line_points(lv_obj_t *parent, const lv_point_precise_t *points, uint32_t count,
                      uint32_t color, int width)
{
    lv_obj_t *line = lv_line_create(parent);
    auto *copy = static_cast<lv_point_precise_t *>(lv_malloc(sizeof(lv_point_precise_t) * count));
    if (copy == nullptr)
    {
        lv_obj_delete(line);
        return nullptr;
    }
    memcpy(copy, points, sizeof(lv_point_precise_t) * count);
    lv_line_set_points(line, copy, count);
    lv_obj_add_event_cb(line, [](lv_event_t *e) { lv_free(lv_event_get_user_data(e)); },
                        LV_EVENT_DELETE, copy);
    style_line(line, color, width);
    return line;
}

lv_obj_t *icon_home(lv_obj_t *parent, uint32_t color, int size)
{
    lv_obj_t *icon = box(parent);
    lv_obj_set_size(icon, size, size);
    const lv_value_precise_t h = size / 2;
    const lv_value_precise_t e = size - 1;
    lv_point_precise_t roof[] = {{1, h}, {h, 1}, {e, h}};
    lv_point_precise_t wall[] = {{3, h}, {3, e}, {e - 2, e}, {e - 2, h}};
    line_points(icon, roof, 3, color, 2);
    line_points(icon, wall, 4, color, 2);
    return icon;
}

lv_obj_t *icon_download(lv_obj_t *parent, uint32_t color, int size)
{
    lv_obj_t *icon = box(parent);
    lv_obj_set_size(icon, size, size);
    lv_point_precise_t stem[] = {{size / 2, 2}, {size / 2, size - 4}};
    lv_point_precise_t head[] = {{size / 2 - 4, size - 8}, {size / 2, size - 4},
                                 {size / 2 + 4, size - 8}};
    lv_point_precise_t tray[] = {{3, size - 2}, {size - 3, size - 2}};
    line_points(icon, stem, 2, color, 2);
    line_points(icon, head, 3, color, 2);
    line_points(icon, tray, 2, color, 2);
    return icon;
}

lv_obj_t *icon_drive(lv_obj_t *parent, uint32_t color, int size)
{
    lv_obj_t *icon = box(parent);
    lv_obj_set_size(icon, size, size);
    lv_obj_t *body = box(icon);
    lv_obj_set_size(body, size - 2, size - 7);
    lv_obj_set_pos(body, 1, 5);
    lv_obj_set_style_bg_opa(body, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(body, 2, 0);
    lv_obj_set_style_border_color(body, lv_color_hex(color), 0);
    lv_obj_set_style_radius(body, 3, 0);
    lv_obj_t *slot = box(body);
    lv_obj_set_size(slot, 6, 2);
    lv_obj_set_style_bg_color(slot, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(slot, LV_OPA_COVER, 0);
    lv_obj_align(slot, LV_ALIGN_RIGHT_MID, -5, 0);
    return icon;
}

lv_obj_t *icon_folder(lv_obj_t *parent, uint32_t color, int size)
{
    lv_obj_t *icon = box(parent);
    lv_obj_set_size(icon, size, size);
    const int body_h = size * 2 / 3;
    lv_obj_t *body = box(icon);
    lv_obj_set_size(body, size, body_h);
    lv_obj_set_pos(body, 0, size - body_h);
    lv_obj_set_style_bg_color(body, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(body, 28, 0);
    lv_obj_set_style_border_width(body, 1, 0);
    lv_obj_set_style_border_color(body, lv_color_hex(color), 0);
    lv_obj_set_style_radius(body, 3, 0);
    lv_obj_t *tab = box(icon);
    lv_obj_set_size(tab, size * 5 / 12, size / 5);
    lv_obj_set_pos(tab, 1, size - body_h - size / 5 + 1);
    lv_obj_set_style_bg_color(tab, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(tab, 28, 0);
    lv_obj_set_style_border_width(tab, 1, 0);
    lv_obj_set_style_border_color(tab, lv_color_hex(color), 0);
    lv_obj_set_style_radius(tab, 2, 0);
    return icon;
}

lv_obj_t *icon_file(lv_obj_t *parent, uint32_t color, int size, Kind kind)
{
    lv_obj_t *icon = box(parent);
    lv_obj_set_size(icon, size, size);
    lv_obj_t *page = box(icon);
    lv_obj_set_size(page, size - 6, size - 2);
    lv_obj_set_pos(page, 3, 1);
    lv_obj_set_style_bg_opa(page, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(page, 1, 0);
    lv_obj_set_style_border_color(page, lv_color_hex(color), 0);
    lv_obj_set_style_radius(page, 2, 0);
    if (kind == Kind::Image)
    {
        lv_obj_t *dot = box(page);
        lv_obj_set_size(dot, 4, 4);
        lv_obj_set_pos(dot, 4, 4);
        lv_obj_set_style_radius(dot, 999, 0);
        lv_obj_set_style_bg_color(dot, lv_color_hex(c_accent()), 0);
        lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
        lv_point_precise_t hill[] = {{3, size - 7}, {size / 2, 9}, {size - 5, size - 7}};
        line_points(page, hill, 3, c_accent(), 1);
    }
    else
    {
        for (int i = 0; i < 3; i++)
        {
            lv_obj_t *line = box(page);
            lv_obj_set_size(line, size - 14 - (i == 2 ? 5 : 0), 2);
            lv_obj_set_pos(line, 4, 7 + i * 6);
            lv_obj_set_style_bg_color(line, lv_color_hex(color), 0);
            lv_obj_set_style_bg_opa(line, 130, 0);
            lv_obj_set_style_radius(line, 1, 0);
        }
    }
    return icon;
}

lv_obj_t *icon_chevron(lv_obj_t *parent, uint32_t color, int size, bool left)
{
    lv_obj_t *icon = box(parent);
    lv_obj_set_size(icon, size, size);
    const int x1 = left ? size - 4 : 4;
    const int x2 = left ? 4 : size - 4;
    lv_point_precise_t points[] = {{x1, 3}, {x2, size / 2}, {x1, size - 3}};
    line_points(icon, points, 3, color, 2);
    return icon;
}

lv_obj_t *icon_menu(lv_obj_t *parent, uint32_t color, int size)
{
    lv_obj_t *icon = box(parent);
    lv_obj_set_size(icon, size, size);
    const int inset = size / 5;
    const int lw = std::max(2, size / 15);
    for (int i = 0; i < 3; i++)
    {
        const int y = size * (3 + i * 2) / 10;
        lv_point_precise_t line[] = {{inset, y}, {size - inset, y}};
        line_points(icon, line, 2, color, lw);
    }
    return icon;
}

lv_obj_t *icon_info(lv_obj_t *parent, uint32_t color, int size)
{
    lv_obj_t *icon = box(parent);
    lv_obj_set_size(icon, size, size);
    const int lw = std::max(1, size / 16);
    lv_obj_t *ring = box(icon);
    lv_obj_set_size(ring, size, size);
    lv_obj_set_style_bg_opa(ring, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(ring, lw + 1, 0);
    lv_obj_set_style_border_color(ring, lv_color_hex(color), 0);
    lv_obj_set_style_radius(ring, 999, 0);
    const int dot = std::max(2, size / 8);
    lv_obj_t *dot_obj = box(icon);
    lv_obj_set_size(dot_obj, dot, dot);
    lv_obj_set_pos(dot_obj, (size - dot) / 2, size * 28 / 100);
    lv_obj_set_style_bg_color(dot_obj, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(dot_obj, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(dot_obj, 999, 0);
    const int stem_w = std::max(2, size / 10);
    const int stem_h = std::max(3, size * 30 / 100);
    lv_obj_t *stem = box(icon);
    lv_obj_set_size(stem, stem_w, stem_h);
    lv_obj_set_pos(stem, (size - stem_w) / 2, size * 44 / 100);
    lv_obj_set_style_bg_color(stem, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(stem, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(stem, 999, 0);
    return icon;
}

lv_obj_t *icon_more(lv_obj_t *parent, uint32_t color, int size)
{
    lv_obj_t *icon = box(parent);
    lv_obj_set_size(icon, size, size);
    const int dot = std::max(3, size / 7);
    const int gap = size / 3;
    for (int i = -1; i <= 1; i++)
    {
        lv_obj_t *d = box(icon);
        lv_obj_set_size(d, dot, dot);
        lv_obj_set_pos(d, size / 2 + i * gap - dot / 2, (size - dot) / 2);
        lv_obj_set_style_bg_color(d, lv_color_hex(color), 0);
        lv_obj_set_style_bg_opa(d, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(d, 999, 0);
    }
    return icon;
}

lv_obj_t *icon_close(lv_obj_t *parent, uint32_t color, int size)
{
    lv_obj_t *icon = box(parent);
    lv_obj_set_size(icon, size, size);
    const int inset = size * 27 / 100;
    const int lw = std::max(2, size / 14);
    lv_point_precise_t a[] = {{inset, inset}, {size - inset, size - inset}};
    lv_point_precise_t b[] = {{size - inset, inset}, {inset, size - inset}};
    line_points(icon, a, 2, color, lw);
    line_points(icon, b, 2, color, lw);
    return icon;
}

lv_obj_t *icon_plus(lv_obj_t *parent, uint32_t color, int size)
{
    lv_obj_t *icon = box(parent);
    lv_obj_set_size(icon, size, size);
    const int inset = size / 5;
    const int c = size / 2;
    const int lw = std::max(2, size / 14);
    lv_point_precise_t h[] = {{inset, c}, {size - inset, c}};
    lv_point_precise_t v[] = {{c, inset}, {c, size - inset}};
    line_points(icon, h, 2, color, lw);
    line_points(icon, v, 2, color, lw);
    return icon;
}

lv_obj_t *icon_sort(lv_obj_t *parent, uint32_t color, int size)
{
    lv_obj_t *icon = box(parent);
    lv_obj_set_size(icon, size, size);
    const int x = size * 16 / 100;
    const int lw = std::max(2, size / 15);
    const int ys[3] = {size * 28 / 100, size * 50 / 100, size * 72 / 100};
    const int lens[3] = {size * 55 / 100, size * 40 / 100, size * 25 / 100};
    for (int i = 0; i < 3; i++)
    {
        lv_point_precise_t line[] = {{x, ys[i]}, {x + lens[i], ys[i]}};
        line_points(icon, line, 2, color, lw);
    }
    const int ax = size * 76 / 100;
    const int top = size * 60 / 100;
    const int bottom = size * 84 / 100;
    const int wing = size * 10 / 100;
    lv_point_precise_t stem[] = {{ax, top}, {ax, bottom}};
    lv_point_precise_t head[] = {{ax - wing, bottom - wing},
                                 {ax, bottom}, {ax + wing, bottom - wing}};
    line_points(icon, stem, 2, color, lw);
    line_points(icon, head, 3, color, lw);
    return icon;
}

lv_obj_t *icon_eye(lv_obj_t *parent, uint32_t color, int size)
{
    lv_obj_t *icon = box(parent);
    lv_obj_set_size(icon, size, size);
    const int lw = std::max(2, size / 15);
    const int c = size / 2;
    const int rx = size * 40 / 100;
    const int ry = size * 24 / 100;
    lv_point_precise_t pts[25];
    for (int i = 0; i < 24; i++)
    {
        const float a = 6.2831853f * (float)i / 24.0f;
        pts[i].x = c + (lv_value_precise_t)(std::cos(a) * rx);
        pts[i].y = c + (lv_value_precise_t)(std::sin(a) * ry);
    }
    pts[24] = pts[0];
    line_points(icon, pts, 25, color, lw);
    const int pupil = std::max(4, size / 5);
    lv_obj_t *ring = box(icon);
    lv_obj_set_size(ring, pupil, pupil);
    lv_obj_set_pos(ring, c - pupil / 2, c - pupil / 2);
    lv_obj_set_style_bg_opa(ring, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(ring, lw, 0);
    lv_obj_set_style_border_color(ring, lv_color_hex(color), 0);
    lv_obj_set_style_radius(ring, 999, 0);
    return icon;
}

lv_obj_t *icon_copy(lv_obj_t *parent, uint32_t color, int size)
{
    lv_obj_t *icon = box(parent);
    lv_obj_set_size(icon, size, size);
    const int lw = std::max(1, size / 15);
    const int box_size = size * 46 / 100;
    for (int i = 0; i < 2; i++)
    {
        lv_obj_t *part = box(icon);
        lv_obj_set_size(part, box_size, box_size);
        lv_obj_set_pos(part, size * (18 + i * 18) / 100,
                       size * (18 + i * 18) / 100);
        lv_obj_set_style_bg_opa(part, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(part, lw + 1, 0);
        lv_obj_set_style_border_color(part, lv_color_hex(color), 0);
        lv_obj_set_style_radius(part, 2, 0);
    }
    return icon;
}

lv_obj_t *icon_edit(lv_obj_t *parent, uint32_t color, int size)
{
    lv_obj_t *icon = box(parent);
    lv_obj_set_size(icon, size, size);
    const int lw = std::max(2, size / 15);
    lv_point_precise_t body[] = {{size * 22 / 100, size * 78 / 100},
                                 {size * 74 / 100, size * 26 / 100}};
    lv_point_precise_t tip[] = {{size * 66 / 100, size * 20 / 100},
                                {size * 78 / 100, size * 32 / 100}};
    line_points(icon, body, 2, color, lw);
    line_points(icon, tip, 2, color, lw);
    return icon;
}

lv_obj_t *icon_trash(lv_obj_t *parent, uint32_t color, int size)
{
    lv_obj_t *icon = box(parent);
    lv_obj_set_size(icon, size, size);
    const int lw = std::max(2, size / 15);
    lv_point_precise_t lid[] = {{size * 25 / 100, size * 28 / 100},
                                {size * 75 / 100, size * 28 / 100}};
    lv_point_precise_t left[] = {{size * 33 / 100, size * 31 / 100},
                                 {size * 37 / 100, size * 78 / 100}};
    lv_point_precise_t right[] = {{size * 67 / 100, size * 31 / 100},
                                  {size * 63 / 100, size * 78 / 100}};
    lv_point_precise_t base[] = {{size * 37 / 100, size * 78 / 100},
                                 {size * 63 / 100, size * 78 / 100}};
    lv_point_precise_t handle[] = {{size * 42 / 100, size * 28 / 100},
                                   {size * 42 / 100, size * 21 / 100},
                                   {size * 58 / 100, size * 21 / 100},
                                   {size * 58 / 100, size * 28 / 100}};
    line_points(icon, lid, 2, color, lw);
    line_points(icon, left, 2, color, lw);
    line_points(icon, right, 2, color, lw);
    line_points(icon, base, 2, color, lw);
    line_points(icon, handle, 4, color, lw);
    return icon;
}

lv_obj_t *icon_folder_plus(lv_obj_t *parent, uint32_t color, int size)
{
    lv_obj_t *folder = icon_folder(parent, color, size);
    lv_obj_t *plus = icon_plus(folder, color, size * 40 / 100);
    lv_obj_set_pos(plus, size * 56 / 100, size * 56 / 100);
    return folder;
}

lv_obj_t *icon_file_plus(lv_obj_t *parent, uint32_t color, int size)
{
    lv_obj_t *file = icon_file(parent, color, size, Kind::File);
    lv_obj_t *plus = icon_plus(file, color, size * 40 / 100);
    lv_obj_set_pos(plus, size * 56 / 100, size * 56 / 100);
    return file;
}

lv_obj_t *icon_arrow_up(lv_obj_t *parent, uint32_t color, int size)
{
    lv_obj_t *icon = box(parent);
    lv_obj_set_size(icon, size, size);
    lv_point_precise_t stem[] = {{size / 2, size - 3}, {size / 2, 3}};
    lv_point_precise_t head[] = {{size / 2 - 4, 7}, {size / 2, 3}, {size / 2 + 4, 7}};
    line_points(icon, stem, 2, color, 2);
    line_points(icon, head, 3, color, 2);
    return icon;
}

lv_obj_t *icon_refresh(lv_obj_t *parent, uint32_t color, int size)
{
    lv_obj_t *icon = box(parent);
    lv_obj_set_size(icon, size, size);
    const int count = 24;
    lv_point_precise_t points[count + 1] = {};
    const float cx = size / 2.0f;
    const float cy = size / 2.0f;
    const float radius = std::max(3.0f, size / 2.0f - 2.0f);
    const float pi = 3.14159265f;
    for (int i = 0; i <= count; i++)
    {
        const float angle = (-55.0f + 290.0f * i / count) * pi / 180.0f;
        points[i].x = cx + std::cos(angle) * radius;
        points[i].y = cy + std::sin(angle) * radius;
    }
    line_points(icon, points, count + 1, color, 2);
    const float angle = (-55.0f + 290.0f) * pi / 180.0f;
    const float tx = -std::sin(angle);
    const float ty = std::cos(angle);
    const float nx = std::cos(angle);
    const float ny = std::sin(angle);
    const float tip_x = cx + nx * radius;
    const float tip_y = cy + ny * radius;
    lv_point_precise_t head[] = {
        {tip_x - tx * 5 + nx * 3, tip_y - ty * 5 + ny * 3},
        {tip_x, tip_y},
        {tip_x - tx * 5 - nx * 3, tip_y - ty * 5 - ny * 3}};
    line_points(icon, head, 3, color, 2);
    return icon;
}

lv_obj_t *icon_root(lv_obj_t *parent, uint32_t color, int size)
{
    lv_obj_t *icon = box(parent);
    lv_obj_set_size(icon, size, size);
    lv_point_precise_t shield[] = {{size / 2, 2}, {size - 3, 5}, {size - 3, size / 2},
                                   {size / 2, size - 2}, {3, size / 2}, {3, 5},
                                   {size / 2, 2}};
    line_points(icon, shield, 7, color, 2);
    lv_point_precise_t slash[] = {{size / 3, size / 3}, {size * 2 / 3, size * 2 / 3}};
    line_points(icon, slash, 2, color, 2);
    return icon;
}

lv_obj_t *icon_lock(lv_obj_t *parent, uint32_t color, int size)
{
    lv_obj_t *icon = box(parent);
    lv_obj_set_size(icon, size, size);
    lv_obj_t *body = box(icon);
    lv_obj_set_size(body, size - 4, size / 2);
    lv_obj_set_pos(body, 2, size / 2);
    lv_obj_set_style_border_width(body, 2, 0);
    lv_obj_set_style_border_color(body, lv_color_hex(color), 0);
    lv_obj_set_style_radius(body, 2, 0);
    lv_point_precise_t shackle[] = {{size / 4, size / 2}, {size / 4, size / 3},
                                    {size * 3 / 4, size / 3}, {size * 3 / 4, size / 2}};
    line_points(icon, shackle, 4, color, 2);
    return icon;
}

lv_obj_t *icon_star(lv_obj_t *parent, uint32_t color, int size, bool filled)
{
    lv_obj_t *star = label(parent, filled ? "★" : "☆", g.m.ui, color);
    lv_obj_set_style_text_line_space(star, 0, 0);
    (void)size;
    return star;
}

lv_obj_t *place_icon(lv_obj_t *parent, Kind kind, uint32_t color, int size)
{
    switch (kind)
    {
        case Kind::Home: return icon_home(parent, color, size);
        case Kind::Download: return icon_download(parent, color, size);
        case Kind::Drive: return icon_drive(parent, color, size);
        case Kind::Root: return icon_root(parent, color, size);
        case Kind::Favorite: return icon_star(parent, color, size, false);
        case Kind::Image: return icon_file(parent, color, size, Kind::Image);
        case Kind::Text: return icon_file(parent, color, size, Kind::Text);
        case Kind::Folder:
        default: return icon_folder(parent, color, size);
    }
}

lv_obj_t *entry_icon(lv_obj_t *parent, const Entry &entry, int size)
{
    if (entry.dir) return icon_folder(parent, c_accent(), size);
    if (entry.kind == Kind::Image) return icon_file(parent, c_dim(), size, Kind::Image);
    if (entry.kind == Kind::Text) return icon_file(parent, c_dim(), size, Kind::Text);
    return icon_file(parent, c_dim(), size, Kind::File);
}

std::string kind_name(const Entry &entry)
{
    if (entry.dir) return T("filemgr.folder");
    if (entry.kind == Kind::Image) return T("filemgr.image");
    if (entry.kind == Kind::Text) return T("filemgr.text");
    return T("filemgr.file");
}

lv_obj_t *circle_button(lv_obj_t *parent, int size, bool accent)
{
    lv_obj_t *btn = lv_button_create(parent);
    lv_obj_remove_style_all(btn);
    lv_obj_add_flag(btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(btn, size, size);
    lv_obj_set_style_radius(btn, 999, 0);
    lv_obj_set_style_bg_color(btn, lv_color_hex(accent ? c_accent() : c_surface2()), 0);
    lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, 0);
    return btn;
}

lv_obj_t *info_button(lv_obj_t *parent, int size)
{
    lv_obj_t *btn = circle_button(parent, size, false);
    lv_obj_center(icon_info(btn, c_text(), size * 42 / 100));
    lv_obj_add_event_cb(btn, [](lv_event_t *) { open_about_sheet(); },
                        LV_EVENT_CLICKED, nullptr);
    return btn;
}

lv_obj_t *text_button(lv_obj_t *parent, const char *text, uint32_t bg, uint32_t fg,
                      int width, int height, const lv_font_t *font)
{
    lv_obj_t *btn = lv_button_create(parent);
    lv_obj_remove_style_all(btn);
    lv_obj_add_flag(btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(btn, width, height);
    lv_obj_set_style_radius(btn, 8, 0);
    lv_obj_set_style_bg_color(btn, lv_color_hex(bg), 0);
    lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, 0);
    lv_obj_t *lbl = label(btn, text, font, fg);
    lv_obj_center(lbl);
    return btn;
}

void free_string_event(lv_event_t *e)
{
    delete static_cast<std::string *>(lv_event_get_user_data(e));
}

void add_path_click(lv_obj_t *obj, const std::string &path)
{
    auto *copy = new std::string(path);
    lv_obj_add_event_cb(obj, [](lv_event_t *e) {
        const std::string *p = static_cast<const std::string *>(lv_event_get_user_data(e));
        navigate(*p, true);
    }, LV_EVENT_CLICKED, copy);
    lv_obj_add_event_cb(obj, free_string_event, LV_EVENT_DELETE, copy);
}

/* --------------------------------------------------------------- metrics */

bool env_flag(const char *name)
{
    const char *value = getenv(name);
    return value != nullptr && strcmp(value, "1") == 0;
}

void pick_fonts(int tier)
{
    auto install_cjk = [](lv_font_t &dst, const lv_font_t &src, int size,
                          bool use_full) {
        dst = src;
        const lv_font_t *full = use_full ? ldesk_app_font_cjk(size) : nullptr;
        if (full != nullptr) dst.fallback = full;
    };
    install_cjk(g_cjk11, filemgr_cjk_11, 11, false);
    install_cjk(g_cjk14, filemgr_cjk_14, 14, tier <= 1);
    install_cjk(g_cjk16, filemgr_cjk_16, 16, tier == 0);
    install_cjk(g_cjk20, filemgr_cjk_20, 20, tier >= 1);
    install_cjk(g_cjk22, filemgr_cjk_22, 22, tier == 1);
    install_cjk(g_cjk28, filemgr_cjk_28, 28, true);

    g_mono11 = filemgr_mono_11;
    g_mono11.fallback = &g_cjk11;
    g_mono14 = filemgr_mono_14;
    g_mono14.fallback = &g_cjk14;
    g_mono20 = filemgr_mono_20;
    g_mono20.fallback = &g_cjk20;

    if (tier >= 2)
    {
        g.m.ui = &g_cjk28;
        g.m.title = &g_cjk28;
        g.m.small = &g_cjk20;
        g.m.mono = &g_mono20;
        g.m.keyboard = &lv_font_montserrat_28;
        g.m.symbol = &lv_font_montserrat_28;
        g.m.small_px = 20;
    }
    else if (tier == 1)
    {
        g.m.ui = &g_cjk22;
        g.m.title = &g_cjk28;
        g.m.small = &g_cjk14;
        g.m.mono = &g_mono14;
        g.m.keyboard = &lv_font_montserrat_20;
        g.m.symbol = &lv_font_montserrat_20;
        g.m.small_px = 14;
    }
    else
    {
        g.m.ui = &g_cjk16;
        g.m.title = &g_cjk28;
        g.m.small = &g_cjk14;
        g.m.mono = &g_mono14;
        g.m.keyboard = &lv_font_montserrat_14;
        g.m.symbol = &lv_font_montserrat_14;
        g.m.small_px = 14;
    }
    g.m.ui_h = lv_font_get_line_height(g.m.ui);
    g.m.small_h = lv_font_get_line_height(g.m.small);
}

void init_metrics(int width, int height)
{
    g.m.w = width;
    g.m.h = height;
    g.m.has_mouse = env_flag("LDESK_HAS_MOUSE");
    g.m.has_keyboard = env_flag("LDESK_HAS_KEYBOARD");

    const char *diag_env = getenv("LDESK_DISPLAY_DIAGONAL_IN");
    const double diagonal = diag_env != nullptr ? atof(diag_env) : 0.0;
    const bool small_panel = diagonal > 0.0 && diagonal < 5.5;
    const bool large_panel = diagonal >= 6.5;
    const bool portrait = height > width;
    const bool pointer = g.m.has_mouse || g.m.has_keyboard;
    const bool desktop_fits = width >= 760 && height >= 440;
    const bool large_canvas = (long)width * height >= 800 * 600;
    bool desktop = desktop_fits && !small_panel &&
                   (large_panel || pointer || (diagonal <= 0.0 && large_canvas));
    if (diagonal <= 0.0 && !pointer && !large_canvas) desktop = false;
    /* A portrait tablet reads better as a single-column list than as a
       squeezed sidebar + table. */
    if (portrait && width < 1000) desktop = false;

    const double ppi = diagonal > 0.0
        ? std::sqrt((double)width * width + (double)height * height) / diagonal
        : 143.0;
    int tier = 0;
    if (ppi >= 200.0) tier = 2;
    else if (ppi >= 170.0) tier = 1;
    pick_fonts(tier);

    g.m.compact = !desktop;
    g.m.wide = !g.m.compact && width >= 1000;
    g.m.portrait = portrait;
    g.m.touch = !pointer;
    g.m.show_type = g.m.wide;
    if (!g.m.compact && g.m.touch && g.m.small_px < 20)
        g.m.keyboard = &lv_font_montserrat_20;

    if (g.m.compact)
    {
        g.m.header_h = 84;
        g.m.row_h = 84;
        g.m.icon = 34;
        g.m.button = 72;
        g.m.pad = 14;
        g.m.radius = 16;
        g.m.place_h = 64;
        g.m.table_head = 0;
        g.m.sidebar_w = 0;
    }
    else
    {
        g.m.header_h = g.m.wide ? 64 : 56;
        g.m.row_h = g.m.wide ? 52 : (g.m.touch ? 52 : 40);
        g.m.icon = g.m.wide ? 36 : (g.m.touch ? 26 : 21);
        g.m.button = g.m.wide ? 48 : (g.m.touch ? 44 : 32);
        g.m.pad = g.m.wide ? 24 : 20;
        g.m.radius = g.m.wide ? 14 : 12;
        g.m.sidebar_w = g.m.wide ? 280 : 212;
        g.m.place_h = g.m.wide ? 60 : (g.m.touch ? 48 : 44);
        g.m.table_head = g.m.wide ? 40 : 28;
    }
}

/* --------------------------------------------------------------- home/places */

int header_icon_px(int button)
{
    return std::max(14, button * 42 / 100);
}

std::string resolve_home()
{
    const char *configured = getenv("LDESK_USER_HOME");
    if (configured != nullptr && is_dir(configured)) return real_path(configured);

    const char *sudo_user = getenv("SUDO_USER");
    if (sudo_user != nullptr && sudo_user[0] != '\0' && strcmp(sudo_user, "root") != 0)
    {
        const std::string candidate = std::string("/home/") + sudo_user;
        if (is_dir(candidate)) return real_path(candidate);
    }

    const char *env_home = getenv("HOME");
    if (env_home != nullptr && is_dir(env_home) && strcmp(env_home, "/root") != 0)
        return real_path(env_home);

    DIR *dir = opendir("/home");
    if (dir != nullptr)
    {
        struct dirent *item = nullptr;
        while ((item = readdir(dir)) != nullptr)
        {
            const std::string name = item->d_name;
            if (name.empty() || name[0] == '.' || name == "lost+found") continue;
            const std::string candidate = "/home/" + name;
            struct stat st = {};
            if (stat(candidate.c_str(), &st) == 0 && S_ISDIR(st.st_mode))
            {
                closedir(dir);
                return real_path(candidate);
            }
        }
        closedir(dir);
    }

    if (env_home != nullptr && is_dir(env_home)) return real_path(env_home);
    return "/";
}

void add_place(const std::string &name, const std::string &path, Kind kind, Group group,
               bool builtin)
{
    for (const Place &old : g.places)
    {
        if (old.path == path) return;
    }
    g.places.push_back({name, path, kind, group, builtin});
}

void add_device_places()
{
    FILE *mounts = fopen("/proc/mounts", "r");
    if (mounts == nullptr) return;
    char line[1024];
    int count = 0;
    while (fgets(line, sizeof(line), mounts) != nullptr && count < 6)
    {
        char device[256] = {};
        char mount[512] = {};
        char fs[64] = {};
        if (sscanf(line, "%255s %511s %63s", device, mount, fs) != 3) continue;
        if (strncmp(device, "/dev/", 5) != 0) continue;
        const std::string path = mount;
        if (path.rfind("/media/", 0) != 0 && path.rfind("/run/media/", 0) != 0)
            continue;
        if (!is_dir(path)) continue;
        const std::string name = base_name(path);
        if (name.empty() || name == "/") continue;
        bool duplicate = false;
        for (const Place &old : g.places) duplicate = duplicate || old.path == path;
        if (duplicate) continue;
        add_place(name, real_path(path), Kind::Drive, Group::Devices, true);
        count++;
    }
    fclose(mounts);
}

bool is_builtin_path(const std::string &path)
{
    for (const Place &place : g.places)
    {
        if (place.group != Group::Favorites && place.path == path) return true;
    }
    return false;
}

bool is_fixed_path(const std::string &path)
{
    return path == g.home || path == "/" || is_builtin_path(path);
}

void build_fixed_places()
{
    g.places.clear();
    add_place(T("filemgr.home"), g.home, Kind::Home, Group::Places, true);
    add_device_places();
    add_place(T("filemgr.root"), "/", Kind::Root, Group::System, true);
}

void save_favorites()
{
    std::string joined;
    for (const std::string &path : g.favorites)
    {
        if (!joined.empty()) joined += "|";
        joined += path;
    }
    ldesk_app_settings_set(kFavoriteKey, joined.c_str());
}

bool is_user_scope(const std::string &path);

void load_favorites()
{
    g.favorites.clear();
    build_fixed_places();
    const char *raw = ldesk_settings_get(kFavoriteKey, "");
    std::string text = raw != nullptr ? raw : "";
    size_t begin = 0;
    while (begin <= text.size())
    {
        const size_t end = text.find('|', begin);
        const std::string part = text.substr(begin, end == std::string::npos ? std::string::npos : end - begin);
        if (!part.empty())
        {
            const std::string resolved = real_path(part);
            if (!resolved.empty() && is_dir(resolved) && is_user_scope(resolved) &&
                !is_fixed_path(resolved))
            {
                bool duplicate = false;
                for (const std::string &old : g.favorites) duplicate = duplicate || old == resolved;
                if (!duplicate) g.favorites.push_back(resolved);
            }
        }
        if (end == std::string::npos) break;
        begin = end + 1;
    }
}

void rebuild_places()
{
    build_fixed_places();
    for (const std::string &path : g.favorites)
    {
        if (!is_dir(path) || !is_user_scope(path) || is_fixed_path(path)) continue;
        add_place(base_name(path), path, Kind::Favorite, Group::Favorites, false);
    }
}

bool is_user_scope(const std::string &path)
{
    if (path == g.home || path.rfind(g.home + "/", 0) == 0) return true;
    for (const Place &place : g.places)
    {
        if (place.group != Group::Devices) continue;
        if (path == place.path || path.rfind(place.path + "/", 0) == 0) return true;
    }
    return false;
}

bool is_user_path(const std::string &path)
{
    return g.root_mode || is_user_scope(path);
}

bool add_favorite(const std::string &path)
{
    if (!is_user_scope(path) || is_fixed_path(path) || !is_dir(path)) return false;
    for (const std::string &old : g.favorites) if (old == path) return true;
    g.favorites.insert(g.favorites.begin(), path);
    rebuild_places();
    save_favorites();
    return true;
}

bool remove_favorite(const std::string &path)
{
    auto it = std::find(g.favorites.begin(), g.favorites.end(), path);
    if (it == g.favorites.end()) return false;
    g.favorites.erase(it);
    rebuild_places();
    save_favorites();
    return true;
}

bool is_favorite(const std::string &path)
{
    return std::find(g.favorites.begin(), g.favorites.end(), path) != g.favorites.end();
}

/* --------------------------------------------------------------- entries */

int count_visible_children(const std::string &path)
{
    DIR *dir = opendir(path.c_str());
    if (dir == nullptr) return 0;
    int count = 0;
    struct dirent *item = nullptr;
    while ((item = readdir(dir)) != nullptr)
    {
        const char *name = item->d_name;
        if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) continue;
        if (!g.show_hidden && name[0] == '.') continue;
        count++;
    }
    closedir(dir);
    return count;
}

void load_entries()
{
    g.entries.clear();
    g.truncated = false;
    g.error.clear();
    DIR *dir = opendir(g.cwd.c_str());
    if (dir == nullptr)
    {
        g.error = T("filemgr.unavailable");
        return;
    }
    struct dirent *item = nullptr;
    while ((item = readdir(dir)) != nullptr)
    {
        const std::string name = item->d_name;
        if (name == "." || name == "..") continue;
        if (!g.show_hidden && !name.empty() && name[0] == '.') continue;
        if (g.entries.size() >= kMaxEntries)
        {
            g.truncated = true;
            break;
        }
        Entry entry;
        entry.name = name;
        entry.path = join_path(g.cwd, name);
        struct stat st = {};
        if (stat(entry.path.c_str(), &st) == 0)
        {
            entry.dir = S_ISDIR(st.st_mode);
            entry.size = (uint64_t)st.st_size;
            entry.mtime = st.st_mtime;
        }
        else
        {
            entry.ok = false;
        }
        entry.kind = entry.dir ? Kind::Folder
            : is_image_name(name) ? Kind::Image
            : is_text_name(name) ? Kind::Text : Kind::File;
        g.entries.push_back(entry);
    }
    closedir(dir);

    const int mode = g.sort_mode;
    std::sort(g.entries.begin(), g.entries.end(), [mode](const Entry &a, const Entry &b) {
        if (a.dir != b.dir) return a.dir;
        if (mode == 1 && a.mtime != b.mtime) return a.mtime > b.mtime;
        if (mode == 2 && a.size != b.size) return a.size > b.size;
        return strcasecmp(a.name.c_str(), b.name.c_str()) < 0;
    });
    g.selected = -1;
}

int find_entry(const std::string &name)
{
    for (size_t i = 0; i < g.entries.size(); i++)
    {
        if (g.entries[i].name == name) return (int)i;
    }
    return -1;
}

/* --------------------------------------------------------------- navigation */

void rebuild_ui(bool keep_selected);
void refresh_all();
void update_row_styles();
void close_overlay();
void open_root_confirm();
void open_preview_menu();
void open_preview(const std::string &name);
bool is_fixed_path(const std::string &path);
bool is_favorite(const std::string &path);
void toast(const std::string &message);

void navigate(const std::string &path, bool push)
{
    const std::string resolved = real_path(path);
    if (resolved.empty() || !is_dir(resolved))
    {
        toast(T("filemgr.unavailable"));
        return;
    }
    if (!is_user_path(resolved))
    {
        toast(T("filemgr.unavailable"));
        return;
    }
    if (resolved == g.cwd)
    {
        close_overlay();
        return;
    }
    close_overlay();
    g.cwd = resolved;
    g.preview_name.clear();
    g.selected = -1;
    load_entries();
    if (push)
    {
        g.history.resize(g.history_index + 1);
        if (g.history.empty() || g.history.back() != resolved)
            g.history.push_back(resolved);
        g.history_index = (int)g.history.size() - 1;
    }
    rebuild_ui(false);
}

void history_back()
{
    if (g.history_index <= 0)
    {
        if (g.m.compact) ldesk_app_request_close();
        return;
    }
    g.history_index--;
    g.cwd = g.history[g.history_index];
    g.preview_name.clear();
    g.selected = -1;
    close_overlay();
    load_entries();
    rebuild_ui(false);
}

void history_forward()
{
    if (g.history_index >= (int)g.history.size() - 1) return;
    g.history_index++;
    g.cwd = g.history[g.history_index];
    g.preview_name.clear();
    g.selected = -1;
    close_overlay();
    load_entries();
    rebuild_ui(false);
}

bool can_go_up()
{
    const std::string parent = parent_path(g.cwd);
    return parent != g.cwd && is_user_path(parent);
}

void go_up()
{
    if (!can_go_up()) return;
    navigate(parent_path(g.cwd), true);
}

std::string pretty_path()
{
    return short_path(g.cwd);
}

void refresh_root_card();

/* --------------------------------------------------------------- header */

void update_root_chip()
{
    if (g_root_chip != nullptr)
    {
        if (g.root_mode) lv_obj_clear_flag(g_root_chip, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(g_root_chip, LV_OBJ_FLAG_HIDDEN);
    }
}

void refresh_header()
{
    if (g.m.compact)
    {
        if (g_path_label != nullptr) lv_label_set_text(g_path_label, short_path(g.cwd).c_str());
        if (g_path_meta != nullptr)
        {
            const std::string meta = F("%s  ·  %s %s", F(T("filemgr.items"), (int)g.entries.size()).c_str(),
                                       T("filemgr.free"), free_space(g.cwd).c_str());
            lv_label_set_text(g_path_meta, meta.c_str());
        }
    }
    else
    {
        if (g_breadcrumb != nullptr)
        {
            lv_obj_clean(g_breadcrumb);
            std::vector<std::pair<std::string, std::string>> crumbs;
            std::string path = g.cwd;
            if (path == g.home)
            {
                crumbs.push_back({T("filemgr.home"), g.home});
            }
            else
            {
                std::vector<std::string> parts;
                std::string current = g.cwd;
                while (current != "/" && !current.empty())
                {
                    parts.push_back(current);
                    current = parent_path(current);
                }
                if (g.cwd.rfind(g.home + "/", 0) == 0)
                {
                    crumbs.push_back({T("filemgr.home"), g.home});
                    const std::string rest = g.cwd.substr(g.home.size() + 1);
                    size_t begin = 0;
                    while (begin <= rest.size())
                    {
                        const size_t slash = rest.find('/', begin);
                        const std::string part = rest.substr(begin, slash == std::string::npos ? std::string::npos : slash - begin);
                        if (!part.empty())
                        {
                            std::string p = g.home;
                            for (const auto &crumb : crumbs)
                            {
                                if (crumb.second != g.home) p = crumb.second;
                            }
                            p = join_path(p, part);
                            crumbs.push_back({part, p});
                        }
                        if (slash == std::string::npos) break;
                        begin = slash + 1;
                    }
                }
                else
                {
                    crumbs.push_back({"/", "/"});
                    const std::string rest = g.cwd == "/" ? "" : g.cwd.substr(1);
                    std::string p = "/";
                    size_t begin = 0;
                    while (begin <= rest.size())
                    {
                        const size_t slash = rest.find('/', begin);
                        const std::string part = rest.substr(begin, slash == std::string::npos ? std::string::npos : slash - begin);
                        if (!part.empty())
                        {
                            p = join_path(p, part);
                            crumbs.push_back({part, p});
                        }
                        if (slash == std::string::npos) break;
                        begin = slash + 1;
                    }
                }
            }
            for (size_t i = 0; i < crumbs.size(); i++)
            {
                if (i > 0)
                {
                    label(g_breadcrumb, "/", g.m.small, c_dim());
                }
                lv_obj_t *crumb = lv_button_create(g_breadcrumb);
                lv_obj_remove_style_all(crumb);
                lv_obj_add_flag(crumb, LV_OBJ_FLAG_CLICKABLE);
                lv_obj_set_height(crumb, g.m.ui_h + 8);
                lv_obj_set_style_pad_left(crumb, 5, 0);
                lv_obj_set_style_pad_right(crumb, 5, 0);
                lv_obj_set_style_radius(crumb, 6, 0);
                lv_obj_set_style_bg_color(crumb, lv_color_hex(c_surface2()), 0);
                lv_obj_set_style_bg_opa(crumb, LV_OPA_TRANSP, 0);
                lv_obj_set_style_bg_opa(crumb, 60, LV_STATE_PRESSED);
                label(crumb, crumbs[i].first.c_str(), g.m.ui,
                      i + 1 == crumbs.size() ? c_text() : c_dim());
                add_path_click(crumb, crumbs[i].second);
            }
        }
        if (g_count != nullptr)
            lv_label_set_text(g_count, F(T("filemgr.items"), (int)g.entries.size()).c_str());
        if (g_back_btn != nullptr)
            lv_obj_set_style_opa(g_back_btn, g.history_index > 0 ? LV_OPA_COVER : 90, 0);
        if (g_forward_btn != nullptr)
            lv_obj_set_style_opa(g_forward_btn,
                                 g.history_index + 1 < (int)g.history.size() ? LV_OPA_COVER : 90, 0);
        if (g_up_btn != nullptr)
            lv_obj_set_style_opa(g_up_btn, can_go_up() ? LV_OPA_COVER : 90, 0);
    }
    update_root_chip();
    refresh_root_card();
}

/* --------------------------------------------------------------- navigation UI */

void refresh_root_card()
{
    if (g_root_card_title == nullptr) return;
    lv_label_set_text(g_root_card_title, T("filemgr.rootMode"));
    lv_label_set_text(g_root_card_sub, g.root_mode ? T("filemgr.rootModeOn") : T("filemgr.rootModeOff"));
    lv_obj_set_style_text_color(g_root_card_sub, lv_color_hex(g.root_mode ? c_accent() : c_dim()), 0);
    if (g_root_switch != nullptr)
    {
        lv_obj_set_style_bg_color(g_root_switch,
            lv_color_hex(g.root_mode ? c_accent() : c_border()), 0);
        lv_obj_t *knob = lv_obj_get_child(g_root_switch, 0);
        if (knob != nullptr)
        {
            lv_obj_align(knob, g.root_mode ? LV_ALIGN_RIGHT_MID : LV_ALIGN_LEFT_MID,
                         g.root_mode ? -3 : 3, 0);
        }
    }
}

void build_root_card(lv_obj_t *parent)
{
    g_root_card = lv_button_create(parent);
    lv_obj_remove_style_all(g_root_card);
    lv_obj_add_flag(g_root_card, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_width(g_root_card, lv_pct(100));
    lv_obj_set_height(g_root_card, g.m.compact ? 60 : 54);
    lv_obj_set_style_pad_left(g_root_card, 12, 0);
    lv_obj_set_style_pad_right(g_root_card, 12, 0);
    lv_obj_set_style_radius(g_root_card, g.m.compact ? 12 : 10, 0);
    lv_obj_set_style_bg_color(g_root_card, lv_color_hex(c_surface2()), 0);
    lv_obj_set_style_bg_opa(g_root_card, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(g_root_card, 1, 0);
    lv_obj_set_style_border_color(g_root_card, lv_color_hex(c_border()), 0);
    flex_row(g_root_card, 10);

    lv_obj_t *copy = box(g_root_card);
    lv_obj_set_flex_grow(copy, 1);
    lv_obj_set_width(copy, 1);
    flex_col(copy, 1);
    g_root_card_title = label(copy, T("filemgr.rootMode"), g.m.small, c_text());
    g_root_card_sub = label(copy, "", g.m.small, c_dim());
    lv_obj_set_width(g_root_card_sub, lv_pct(100));
    lv_label_set_long_mode(g_root_card_sub, LV_LABEL_LONG_DOT);
    if (!g.m.compact) lv_obj_add_flag(g_root_card_sub, LV_OBJ_FLAG_HIDDEN);

    g_root_switch = box(g_root_card);
    lv_obj_set_size(g_root_switch, g.m.compact ? 54 : 42, g.m.compact ? 30 : 24);
    lv_obj_set_style_radius(g_root_switch, 999, 0);
    lv_obj_set_style_bg_opa(g_root_switch, LV_OPA_COVER, 0);
    lv_obj_t *knob = box(g_root_switch);
    lv_obj_set_size(knob, g.m.compact ? 24 : 18, g.m.compact ? 24 : 18);
    lv_obj_set_style_radius(knob, 999, 0);
    lv_obj_set_style_bg_color(knob, lv_color_hex(0xffffff), 0);
    lv_obj_set_style_bg_opa(knob, LV_OPA_COVER, 0);

    lv_obj_add_event_cb(g_root_card, [](lv_event_t *) {
        if (g.root_mode) {
            g.root_mode = false;
            if (!is_user_path(g.cwd)) {
                g.cwd = g.home;
                load_entries();
            }
            g.history.clear();
            g.history.push_back(g.cwd);
            g.history_index = 0;
            rebuild_places();
            rebuild_ui(true);
            toast(T("filemgr.toastRootOff"));
        } else {
            open_root_confirm();
        }
    }, LV_EVENT_CLICKED, nullptr);
    refresh_root_card();
}

void build_sidebar()
{
    g_sidebar = box(g_root);
    lv_obj_set_size(g_sidebar, g.m.sidebar_w, lv_pct(100));
    lv_obj_set_style_bg_color(g_sidebar, lv_color_hex(c_surface()), 0);
    lv_obj_set_style_bg_opa(g_sidebar, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(g_sidebar, 1, 0);
    lv_obj_set_style_border_side(g_sidebar, LV_BORDER_SIDE_RIGHT, 0);
    lv_obj_set_style_border_color(g_sidebar, lv_color_hex(c_border()), 0);
    lv_obj_set_style_pad_all(g_sidebar, 0, 0);
    flex_col(g_sidebar, 0);

    lv_obj_t *brand = box(g_sidebar);
    lv_obj_set_width(brand, lv_pct(100));
    lv_obj_set_style_pad_left(brand, 20, 0);
    lv_obj_set_style_pad_right(brand, 20, 0);
    lv_obj_set_style_pad_top(brand, 16, 0);
    lv_obj_set_style_pad_bottom(brand, 10, 0);
    flex_col(brand, 6);
    lv_obj_t *word = box(brand);
    lv_obj_set_height(word, g.m.small_h);
    flex_row(word, 6);
    lv_obj_t *mark = box(word);
    lv_obj_set_size(mark, g.m.compact ? 15 : 14, g.m.compact ? 15 : 14);
    lv_obj_t *filled = box(mark);
    lv_obj_set_size(filled, 6, 6);
    lv_obj_set_style_bg_color(filled, lv_color_hex(c_accent()), 0);
    lv_obj_set_style_bg_opa(filled, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(filled, 2, 0);
    const lv_coord_t pos[3][2] = {{9, 0}, {0, 9}, {9, 9}};
    for (const auto &p : pos)
    {
        lv_obj_t *sq = box(mark);
        lv_obj_set_size(sq, 6, 6);
        lv_obj_set_pos(sq, p[0], p[1]);
        lv_obj_set_style_bg_opa(sq, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(sq, 1, 0);
        lv_obj_set_style_border_color(sq, lv_color_hex(c_accent()), 0);
        lv_obj_set_style_radius(sq, 2, 0);
    }
    lv_obj_t *wordmark = label(word, "LDESK", g.m.mono, c_dim());
    lv_obj_set_style_text_letter_space(wordmark, 2, 0);
    label(brand, T("filemgr.title"), g.m.title, c_text());

    g_nav_scroll = box(g_sidebar);
    lv_obj_set_width(g_nav_scroll, lv_pct(100));
    lv_obj_set_flex_grow(g_nav_scroll, 1);
    lv_obj_add_flag(g_nav_scroll, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(g_nav_scroll, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(g_nav_scroll, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_style_pad_left(g_nav_scroll, 10, 0);
    lv_obj_set_style_pad_right(g_nav_scroll, 10, 0);
    lv_obj_set_style_pad_bottom(g_nav_scroll, 8, 0);
    flex_col(g_nav_scroll, 2);
    g_nav = g_nav_scroll;

    g_side_foot = box(g_sidebar);
    lv_obj_set_width(g_side_foot, lv_pct(100));
    lv_obj_set_style_pad_left(g_side_foot, 12, 0);
    lv_obj_set_style_pad_right(g_side_foot, 12, 0);
    lv_obj_set_style_pad_top(g_side_foot, 10, 0);
    lv_obj_set_style_pad_bottom(g_side_foot, 12, 0);
    lv_obj_set_style_border_width(g_side_foot, 1, 0);
    lv_obj_set_style_border_side(g_side_foot, LV_BORDER_SIDE_TOP, 0);
    lv_obj_set_style_border_color(g_side_foot, lv_color_hex(c_border()), 0);
    lv_obj_set_style_border_opa(g_side_foot, LV_OPA_60, 0);
    flex_col(g_side_foot, 8);
    build_root_card(g_side_foot);
    lv_obj_t *free = box(g_side_foot);
    lv_obj_set_width(free, lv_pct(100));
    flex_row(free, 6);
    label(free, T("filemgr.free"), g.m.small, c_dim());
    lv_obj_t *free_value = label(free, free_space(g.home).c_str(), g.m.small, c_dim());
    lv_obj_set_flex_grow(free_value, 1);
    lv_obj_set_style_text_align(free_value, LV_TEXT_ALIGN_RIGHT, 0);
}

void build_compact_header()
{
    g_header = box(g_root);
    lv_obj_set_size(g_header, lv_pct(100), g.m.header_h);
    lv_obj_set_style_pad_left(g_header, g.m.pad, 0);
    lv_obj_set_style_pad_right(g_header, 0, 0);
    flex_row(g_header, 10);

    lv_obj_t *back = circle_button(g_header, g.m.button, false);
    lv_obj_t *back_icon = icon_chevron(back, c_text(), header_icon_px(g.m.button), true);
    lv_obj_center(back_icon);
    lv_obj_add_event_cb(back, [](lv_event_t *) { history_back(); }, LV_EVENT_CLICKED, nullptr);

    lv_obj_t *path_block = box(g_header);
    lv_obj_set_flex_grow(path_block, 1);
    lv_obj_set_width(path_block, 1);
    flex_col(path_block, 1);
    lv_obj_t *line = box(path_block);
    lv_obj_set_width(line, lv_pct(100));
    flex_row(line, 8);
    g_path_label = label(line, "", g.m.ui, c_text());
    lv_obj_set_flex_grow(g_path_label, 1);
    lv_obj_set_width(g_path_label, 1);
    lv_label_set_long_mode(g_path_label, LV_LABEL_LONG_DOT);
    g_root_chip = label(line, T("filemgr.rootOn"), g.m.small, c_accent());
    lv_obj_set_style_pad_left(g_root_chip, 8, 0);
    lv_obj_set_style_pad_right(g_root_chip, 8, 0);
    lv_obj_set_style_pad_top(g_root_chip, 2, 0);
    lv_obj_set_style_pad_bottom(g_root_chip, 2, 0);
    lv_obj_set_style_border_width(g_root_chip, 1, 0);
    lv_obj_set_style_border_color(g_root_chip, lv_color_hex(c_accent()), 0);
    lv_obj_set_style_radius(g_root_chip, 999, 0);
    lv_obj_add_flag(g_root_chip, LV_OBJ_FLAG_HIDDEN);
    g_path_meta = label(path_block, "", g.m.compact ? &g_cjk16 : g.m.small, c_dim());
    lv_obj_set_width(g_path_meta, lv_pct(100));
    lv_label_set_long_mode(g_path_meta, LV_LABEL_LONG_DOT);

    g_head_right = box(g_header);
    lv_obj_set_height(g_head_right, lv_pct(100));
    lv_obj_set_style_pad_right(g_head_right, g.m.pad, 0);
    flex_row(g_head_right, 6);

    lv_obj_t *places = circle_button(g_head_right, g.m.button, false);
    lv_obj_center(icon_menu(places, c_text(), g.m.button * 42 / 100));
    lv_obj_add_event_cb(places, [](lv_event_t *) { open_places_drawer(); }, LV_EVENT_CLICKED, nullptr);

    info_button(g_head_right, g.m.button);

    lv_obj_t *more = circle_button(g_head_right, g.m.button, false);
    lv_obj_center(icon_more(more, c_text(), g.m.button * 42 / 100));
    lv_obj_add_event_cb(more, [](lv_event_t *) { open_more_menu(); }, LV_EVENT_CLICKED, nullptr);

    if (g.m.has_mouse) build_window_controls(g_head_right, 28);
}

void build_desktop_header()
{
    g_header = box(g_main);
    lv_obj_set_size(g_header, lv_pct(100), g.m.header_h);
    lv_obj_set_style_pad_left(g_header, g.m.pad, 0);
    lv_obj_set_style_pad_right(g_header, 0, 0);
    flex_row(g_header, g.m.wide ? 10 : 8);

    g_back_btn = circle_button(g_header, g.m.button, false);
    lv_obj_center(icon_chevron(g_back_btn, c_text(), header_icon_px(g.m.button), true));
    lv_obj_add_event_cb(g_back_btn, [](lv_event_t *) { history_back(); }, LV_EVENT_CLICKED, nullptr);

    g_forward_btn = circle_button(g_header, g.m.button, false);
    lv_obj_center(icon_chevron(g_forward_btn, c_text(), header_icon_px(g.m.button), false));
    lv_obj_add_event_cb(g_forward_btn, [](lv_event_t *) { history_forward(); }, LV_EVENT_CLICKED, nullptr);

    g_up_btn = circle_button(g_header, g.m.button, false);
    lv_obj_center(icon_arrow_up(g_up_btn, c_text(), header_icon_px(g.m.button)));
    lv_obj_add_event_cb(g_up_btn, [](lv_event_t *) { go_up(); }, LV_EVENT_CLICKED, nullptr);

    g_breadcrumb = box(g_header);
    lv_obj_set_flex_grow(g_breadcrumb, 1);
    lv_obj_set_width(g_breadcrumb, 1);
    lv_obj_add_flag(g_breadcrumb, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(g_breadcrumb, LV_DIR_HOR);
    lv_obj_set_scrollbar_mode(g_breadcrumb, LV_SCROLLBAR_MODE_OFF);
    flex_row(g_breadcrumb, 4);

    g_root_chip = label(g_header, T("filemgr.rootOn"), g.m.small, c_accent());
    lv_obj_set_style_pad_left(g_root_chip, 8, 0);
    lv_obj_set_style_pad_right(g_root_chip, 8, 0);
    lv_obj_set_style_pad_top(g_root_chip, 2, 0);
    lv_obj_set_style_pad_bottom(g_root_chip, 2, 0);
    lv_obj_set_style_border_width(g_root_chip, 1, 0);
    lv_obj_set_style_border_color(g_root_chip, lv_color_hex(c_accent()), 0);
    lv_obj_set_style_radius(g_root_chip, 999, 0);
    lv_obj_add_flag(g_root_chip, LV_OBJ_FLAG_HIDDEN);

    g_head_right = box(g_header);
    lv_obj_set_height(g_head_right, lv_pct(100));
    lv_obj_set_style_pad_right(g_head_right, g.m.pad, 0);
    flex_row(g_head_right, 6);

    g_count = label(g_head_right, "", g.m.small, c_dim());
    lv_obj_set_style_pad_left(g_count, 9, 0);
    lv_obj_set_style_pad_right(g_count, 9, 0);
    lv_obj_set_style_pad_top(g_count, 3, 0);
    lv_obj_set_style_pad_bottom(g_count, 3, 0);
    lv_obj_set_style_border_width(g_count, 1, 0);
    lv_obj_set_style_border_color(g_count, lv_color_hex(c_border()), 0);
    lv_obj_set_style_radius(g_count, 999, 0);

    lv_obj_t *refresh = circle_button(g_head_right, g.m.button, false);
    lv_obj_center(icon_refresh(refresh, c_text(), header_icon_px(g.m.button)));
    lv_obj_add_event_cb(refresh, [](lv_event_t *) {
        load_entries();
        rebuild_ui(true);
        toast(T("filemgr.refresh"));
    }, LV_EVENT_CLICKED, nullptr);

    lv_obj_t *add = circle_button(g_head_right, g.m.button, false);
    lv_obj_center(icon_plus(add, c_accent(), g.m.button * 42 / 100));
    lv_obj_add_event_cb(add, [](lv_event_t *) { open_create_menu(); }, LV_EVENT_CLICKED, nullptr);

    info_button(g_head_right, g.m.button);

    lv_obj_t *more = circle_button(g_head_right, g.m.button, false);
    lv_obj_center(icon_more(more, c_text(), g.m.button * 42 / 100));
    lv_obj_add_event_cb(more, [](lv_event_t *) { open_more_menu(); }, LV_EVENT_CLICKED, nullptr);

    if (g.m.has_mouse) build_window_controls(g_head_right, g.m.wide ? 40 : 28);
}

void build_compact_content()
{
    lv_obj_t *content = box(g_root);
    lv_obj_set_flex_grow(content, 1);
    lv_obj_set_width(content, lv_pct(100));
    lv_obj_set_style_pad_left(content, g.m.pad, 0);
    lv_obj_set_style_pad_right(content, g.m.pad, 0);
    lv_obj_set_style_pad_bottom(content, g.m.pad, 0);
    lv_obj_set_style_pad_top(content, 4, 0);
    flex_col(content, 0);
    g_list = lv_obj_create(content);
    lv_obj_remove_style_all(g_list);
    lv_obj_set_width(g_list, lv_pct(100));
    lv_obj_set_flex_grow(g_list, 1);
    lv_obj_set_style_bg_color(g_list, lv_color_hex(c_surface()), 0);
    lv_obj_set_style_bg_opa(g_list, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(g_list, 1, 0);
    lv_obj_set_style_border_color(g_list, lv_color_hex(c_border()), 0);
    lv_obj_set_style_radius(g_list, g.m.radius, 0);
    lv_obj_set_style_pad_all(g_list, 4, 0);
    lv_obj_set_style_pad_bottom(g_list, 92, 0);
    lv_obj_add_flag(g_list, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(g_list, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(g_list, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_width(g_list, 5, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_color(g_list, lv_color_hex(c_border()), LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(g_list, LV_OPA_COVER, LV_PART_SCROLLBAR);
    flex_col(g_list, 0);
    g_list_scroll = g_list;
    lv_obj_add_event_cb(g_list, [](lv_event_t *) {
        if (g.selected >= 0)
        {
            g.selected = -1;
            update_row_styles();
        }
    }, LV_EVENT_SCROLL_BEGIN, nullptr);

    g_fab = circle_button(g_root, g.m.button + 8, true);
    lv_obj_add_flag(g_fab, LV_OBJ_FLAG_IGNORE_LAYOUT);
    lv_obj_set_pos(g_fab, g.m.w - g.m.pad - g.m.button - 14,
                   g.m.h - g.m.pad - g.m.button - 14);
    lv_obj_set_style_shadow_width(g_fab, 18, 0);
    lv_obj_set_style_shadow_opa(g_fab, 50, 0);
    lv_obj_set_style_shadow_color(g_fab, lv_color_hex(0x000000), 0);
    lv_obj_center(icon_plus(g_fab, 0xffffff, (g.m.button + 8) * 42 / 100));
    lv_obj_add_event_cb(g_fab, [](lv_event_t *) { open_create_menu(); }, LV_EVENT_CLICKED, nullptr);
}

void build_desktop_main()
{
    g_main = box(g_root);
    lv_obj_set_flex_grow(g_main, 1);
    lv_obj_set_width(g_main, 1);
    lv_obj_set_height(g_main, lv_pct(100));
    flex_col(g_main, 0);

    build_desktop_header();

    lv_obj_t *content = box(g_main);
    lv_obj_set_flex_grow(content, 1);
    lv_obj_set_width(content, lv_pct(100));
    lv_obj_set_style_pad_left(content, g.m.pad, 0);
    lv_obj_set_style_pad_right(content, g.m.pad, 0);
    lv_obj_set_style_pad_bottom(content, g.m.pad, 0);
    flex_col(content, 0);

    g_table = lv_obj_create(content);
    lv_obj_remove_style_all(g_table);
    lv_obj_set_width(g_table, lv_pct(100));
    lv_obj_set_flex_grow(g_table, 1);
    lv_obj_set_style_bg_color(g_table, lv_color_hex(c_surface()), 0);
    lv_obj_set_style_bg_opa(g_table, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(g_table, 1, 0);
    lv_obj_set_style_border_color(g_table, lv_color_hex(c_border()), 0);
    lv_obj_set_style_radius(g_table, g.m.radius, 0);
    lv_obj_set_style_pad_all(g_table, 0, 0);
    flex_col(g_table, 0);

    lv_obj_t *head = box(g_table);
    lv_obj_set_width(head, lv_pct(100));
    lv_obj_set_height(head, g.m.table_head);
    lv_obj_set_style_pad_left(head, 14, 0);
    lv_obj_set_style_pad_right(head, 14, 0);
    lv_obj_set_style_border_width(head, 1, 0);
    lv_obj_set_style_border_side(head, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_color(head, lv_color_hex(c_border()), 0);
    flex_row(head, 10);
    lv_obj_t *name = label(head, T("filemgr.name"), g.m.small, c_dim());
    lv_obj_set_flex_grow(name, 1);
    lv_obj_set_width(name, 1);
    lv_obj_t *date = label(head, T("filemgr.modified"), g.m.small, c_dim());
    lv_obj_set_width(date, (lv_coord_t)(g.m.small_px * 7.4));
    lv_obj_set_style_text_align(date, LV_TEXT_ALIGN_RIGHT, 0);
    if (g.m.show_type)
    {
        lv_obj_t *type = label(head, T("filemgr.type"), g.m.small, c_dim());
        lv_obj_set_width(type, (lv_coord_t)(g.m.small_px * 5.2));
    }
    lv_obj_t *size = label(head, T("filemgr.size"), g.m.small, c_dim());
    lv_obj_set_width(size, (lv_coord_t)(g.m.small_px * 5.2));
    lv_obj_set_style_text_align(size, LV_TEXT_ALIGN_RIGHT, 0);

    g_table_scroll = lv_obj_create(g_table);
    lv_obj_remove_style_all(g_table_scroll);
    lv_obj_set_width(g_table_scroll, lv_pct(100));
    lv_obj_set_flex_grow(g_table_scroll, 1);
    lv_obj_add_flag(g_table_scroll, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(g_table_scroll, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(g_table_scroll, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_width(g_table_scroll, 6, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_color(g_table_scroll, lv_color_hex(c_border()), LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(g_table_scroll, LV_OPA_COVER, LV_PART_SCROLLBAR);
    flex_col(g_table_scroll, 0);
}

/* --------------------------------------------------------------- place rows */

void open_places_drawer();
void open_more_menu();
void open_create_menu();
void open_about_sheet();
void build_window_controls(lv_obj_t *parent, int size);
void open_root_confirm();

void build_places_into(lv_obj_t *parent, bool show_sub)
{
    static const Group order[] = {Group::Places, Group::Devices, Group::System, Group::Favorites};
    for (Group group : order)
    {
        bool any = false;
        for (const Place &place : g.places) any = any || place.group == group;
        if (!any) continue;

        const char *label_key = group == Group::Places ? "filemgr.places"
            : group == Group::Devices ? "filemgr.devices"
            : group == Group::System ? "filemgr.system" : "filemgr.favorites";
        lv_obj_t *section = label(parent, T(label_key), g.m.small, c_dim());
        lv_obj_set_style_pad_left(section, 10, 0);
        lv_obj_set_style_pad_top(section, g.m.compact ? 2 : 10, 0);
        lv_obj_set_style_pad_bottom(section, g.m.compact ? 0 : 1, 0);

        for (size_t i = 0; i < g.places.size(); i++)
        {
            const Place &place = g.places[i];
            if (place.group != group) continue;
            const bool selected = place.path == g.cwd;
            const bool locked = place.group == Group::System && !g.root_mode;
            lv_obj_t *btn = lv_button_create(parent);
            lv_obj_remove_style_all(btn);
            lv_obj_add_flag(btn, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_set_width(btn, lv_pct(100));
            lv_obj_set_height(btn, g.m.place_h);
            lv_obj_set_style_pad_left(btn, 12, 0);
            lv_obj_set_style_pad_right(btn, 10, 0);
            lv_obj_set_style_radius(btn, 9, 0);
            lv_obj_set_style_bg_color(btn, lv_color_hex(c_accent()), 0);
            lv_obj_set_style_bg_opa(btn, selected ? 33 : LV_OPA_TRANSP, 0);
            if (g.m.has_mouse)
                lv_obj_set_style_bg_opa(btn, 40, LV_STATE_HOVERED);
            if (selected)
            {
                lv_obj_t *mark = box(btn);
                lv_obj_add_flag(mark, LV_OBJ_FLAG_FLOATING);
                lv_obj_add_flag(mark, LV_OBJ_FLAG_IGNORE_LAYOUT);
                lv_obj_set_size(mark, 3, std::max(10, g.m.place_h * 64 / 100));
                lv_obj_set_pos(mark, -10, g.m.place_h * 18 / 100);
                lv_obj_set_style_bg_color(mark, lv_color_hex(c_accent()), 0);
                lv_obj_set_style_bg_opa(mark, LV_OPA_COVER, 0);
                lv_obj_set_style_radius(mark, 3, 0);
            }
            flex_row(btn, 10);
            place_icon(btn, place.kind, selected ? c_accent() : c_dim(),
                       g.m.compact ? 28 : (g.m.wide ? 28 : 19));
            lv_obj_t *copy = box(btn);
            lv_obj_set_flex_grow(copy, 1);
            lv_obj_set_width(copy, 1);
            flex_col(copy, 0);
            label(copy, place.name.c_str(), g.m.ui, selected ? c_accent() : c_text());
            if (show_sub)
            {
                std::string sub = locked ? T("filemgr.rootLocked") : place.path;
                if (!locked)
                {
                    if (place.path == g.home) sub = "~";
                    else if (g.home != "/" && place.path.rfind(g.home + "/", 0) == 0)
                        sub = "~" + place.path.substr(g.home.size());
                }
                lv_obj_t *sub_label = label(copy, sub.c_str(),
                                            g.m.compact ? &g_cjk16 : g.m.small, c_dim());
                lv_obj_set_width(sub_label, lv_pct(100));
                lv_label_set_long_mode(sub_label, LV_LABEL_LONG_DOT);
            }
            if (locked)
            {
                icon_lock(btn, c_dim(), g.m.compact ? 19 : 15);
            }
            lv_obj_add_event_cb(btn, [](lv_event_t *e) {
                const int index = (int)(intptr_t)lv_event_get_user_data(e);
                if (index < 0 || index >= (int)g.places.size()) return;
                const Place &place = g.places[index];
                if (place.group == Group::System && !g.root_mode)
                {
                    open_root_confirm();
                    return;
                }
                close_overlay();
                navigate(place.path, true);
            }, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        }
    }
}

void refresh_sidebar()
{
    if (g_nav == nullptr) return;
    lv_obj_clean(g_nav);
    build_places_into(g_nav, g.m.compact);
}

/* --------------------------------------------------------------- rows */

void add_row_selection_bar(lv_obj_t *row, int row_h)
{
    lv_obj_t *bar = box(row);
    lv_obj_add_flag(bar, LV_OBJ_FLAG_FLOATING);
    lv_obj_add_flag(bar, LV_OBJ_FLAG_IGNORE_LAYOUT);
    lv_obj_add_flag(bar, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_size(bar, 3, std::max(10, row_h * 76 / 100));
    lv_obj_set_pos(bar, 0, row_h * 12 / 100);
    lv_obj_set_style_bg_color(bar, lv_color_hex(c_accent()), 0);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(bar, 3, 0);
    lv_obj_set_user_data(row, bar);
}

void update_row_styles()
{
    for (size_t i = 0; i < g.rows.size(); i++)
    {
        lv_obj_t *row = g.rows[i];
        const bool selected = (int)i == g.selected;
        lv_obj_set_style_bg_opa(row, selected ? 26 : LV_OPA_TRANSP, 0);
        auto *bar = static_cast<lv_obj_t *>(lv_obj_get_user_data(row));
        if (bar != nullptr)
        {
            if (selected) lv_obj_clear_flag(bar, LV_OBJ_FLAG_HIDDEN);
            else lv_obj_add_flag(bar, LV_OBJ_FLAG_HIDDEN);
        }
    }
}

void row_clicked(int index)
{
    if (index < 0 || index >= (int)g.entries.size()) return;
    const Entry &entry = g.entries[index];
    if (entry.dir)
    {
        if (!g.m.has_mouse)
        {
            navigate(entry.path, true);
            return;
        }
        const uint32_t now = lv_tick_get();
        if (g_last_click_index == index && now - g_last_click_tick < 450)
        {
            g_last_click_index = -1;
            navigate(entry.path, true);
            return;
        }
        g_last_click_index = index;
        g_last_click_tick = now;
        g.selected = index;
        update_row_styles();
        return;
    }
    open_preview(entry.name);
}

void add_compact_row(const Entry &entry, int index)
{
    lv_obj_t *row = lv_button_create(g_list_scroll);
    lv_obj_remove_style_all(row);
    lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_width(row, lv_pct(100));
    lv_obj_set_height(row, g.m.row_h);
    lv_obj_set_style_pad_left(row, 16, 0);
    lv_obj_set_style_pad_right(row, 16, 0);
    lv_obj_set_style_radius(row, 8, 0);
    lv_obj_set_style_bg_color(row, lv_color_hex(c_accent()), 0);
    lv_obj_set_style_bg_opa(row, (int)g.rows.size() == g.selected ? 26 : LV_OPA_TRANSP, 0);
    if (g.m.has_mouse)
        lv_obj_set_style_bg_opa(row, 30, LV_STATE_HOVERED);
    add_row_selection_bar(row, g.m.row_h);
    lv_obj_set_style_border_width(row, 1, 0);
    lv_obj_set_style_border_side(row, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_color(row, lv_color_hex(c_border()), 0);
    lv_obj_set_style_border_opa(row, LV_OPA_50, 0);
    flex_row(row, 14);
    entry_icon(row, entry, g.m.icon);
    lv_obj_t *copy = box(row);
    lv_obj_set_flex_grow(copy, 1);
    lv_obj_set_width(copy, 1);
    flex_col(copy, 1);
    lv_obj_t *name = label(copy, entry.name.c_str(), g.m.ui, c_text());
    lv_obj_set_width(name, lv_pct(100));
    lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);
    std::string meta;
    if (entry.dir)
    {
        const int child_count = count_visible_children(entry.path);
        meta = F("%s · %s", T("filemgr.folder"),
                 F(T("filemgr.items"), child_count).c_str());
    }
    else
    {
        meta = F("%s · %s", format_size(entry.size).c_str(),
                 format_time_short(entry.mtime).c_str());
    }
    lv_obj_t *meta_label = label(copy, meta.c_str(), g.m.small, c_dim());
    lv_obj_set_width(meta_label, lv_pct(100));
    lv_label_set_long_mode(meta_label, LV_LABEL_LONG_DOT);
    if (entry.dir) icon_chevron(row, c_dim(), 18, false);
    g.rows.push_back(row);
    lv_obj_add_event_cb(row, [](lv_event_t *e) {
        row_clicked((int)(intptr_t)lv_event_get_user_data(e));
    }, LV_EVENT_CLICKED, (void *)(intptr_t)index);
}

void add_table_row(const Entry &entry, int index)
{
    lv_obj_t *row = lv_button_create(g_table_scroll);
    lv_obj_remove_style_all(row);
    lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_width(row, lv_pct(100));
    lv_obj_set_height(row, g.m.row_h);
    lv_obj_set_style_pad_left(row, 14, 0);
    lv_obj_set_style_pad_right(row, 14, 0);
    lv_obj_set_style_bg_color(row, lv_color_hex(c_accent()), 0);
    lv_obj_set_style_bg_opa(row, (int)g.rows.size() == g.selected ? 26 : LV_OPA_TRANSP, 0);
    if (g.m.has_mouse)
        lv_obj_set_style_bg_opa(row, 30, LV_STATE_HOVERED);
    add_row_selection_bar(row, g.m.row_h);
    lv_obj_set_style_border_width(row, 1, 0);
    lv_obj_set_style_border_side(row, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_color(row, lv_color_hex(c_border()), 0);
    lv_obj_set_style_border_opa(row, LV_OPA_50, 0);
    flex_row(row, 10);

    lv_obj_t *name_cell = box(row);
    lv_obj_set_flex_grow(name_cell, 1);
    lv_obj_set_width(name_cell, 1);
    flex_row(name_cell, 10);
    entry_icon(name_cell, entry, g.m.icon);
    lv_obj_t *name = label(name_cell, entry.name.c_str(), g.m.ui, c_text());
    lv_obj_set_flex_grow(name, 1);
    lv_obj_set_width(name, 1);
    lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);

    lv_obj_t *date = label(row, format_time_short(entry.mtime).c_str(), g.m.mono, c_dim());
    lv_obj_set_width(date, (lv_coord_t)(g.m.small_px * 7.4));
    lv_obj_set_style_text_align(date, LV_TEXT_ALIGN_RIGHT, 0);
    if (g.m.show_type)
    {
        lv_obj_t *type = label(row, kind_name(entry).c_str(), g.m.small, c_dim());
        lv_obj_set_width(type, (lv_coord_t)(g.m.small_px * 5.2));
    }
    const std::string size = entry.dir ? std::string("—") : format_size(entry.size);
    lv_obj_t *size_label = label(row, size.c_str(), g.m.mono, c_dim());
    lv_obj_set_width(size_label, (lv_coord_t)(g.m.small_px * 5.2));
    lv_obj_set_style_text_align(size_label, LV_TEXT_ALIGN_RIGHT, 0);

    g.rows.push_back(row);
    lv_obj_add_event_cb(row, [](lv_event_t *e) {
        row_clicked((int)(intptr_t)lv_event_get_user_data(e));
    }, LV_EVENT_CLICKED, (void *)(intptr_t)index);
}

void refresh_list()
{
    if (g_list_scroll == nullptr) return;
    lv_obj_clean(g_list_scroll);
    g.rows.clear();
    if (!g.error.empty())
    {
        lv_obj_t *error = label(g_list_scroll, g.error.c_str(), g.m.ui, c_warning());
        lv_obj_set_width(error, lv_pct(100));
        lv_obj_set_style_text_align(error, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_center(error);
        return;
    }
    if (g.entries.empty())
    {
        build_empty_state(g_list_scroll);
        return;
    }
    for (size_t i = 0; i < g.entries.size(); i++) add_compact_row(g.entries[i], (int)i);
    if (g.truncated)
    {
        lv_obj_t *note = label(g_list_scroll, T("filemgr.truncated"), g.m.mono, c_dim());
        lv_obj_set_width(note, lv_pct(100));
        lv_obj_set_style_text_align(note, LV_TEXT_ALIGN_CENTER, 0);
    }
}

void refresh_table()
{
    if (g_table_scroll == nullptr) return;
    lv_obj_clean(g_table_scroll);
    g.rows.clear();
    if (!g.error.empty())
    {
        lv_obj_t *error = label(g_table_scroll, g.error.c_str(), g.m.ui, c_warning());
        lv_obj_set_width(error, lv_pct(100));
        lv_obj_set_style_text_align(error, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_center(error);
        return;
    }
    if (g.entries.empty())
    {
        build_empty_state(g_table_scroll);
        return;
    }
    for (size_t i = 0; i < g.entries.size(); i++) add_table_row(g.entries[i], (int)i);
}

void refresh_all()
{
    refresh_sidebar();
    refresh_header();
    if (g.m.compact) refresh_list();
    else refresh_table();
}

void reset_ui_pointers()
{
    g_sidebar = nullptr;
    g_nav = nullptr;
    g_nav_scroll = nullptr;
    g_side_foot = nullptr;
    g_root_card = nullptr;
    g_root_card_title = nullptr;
    g_root_card_sub = nullptr;
    g_root_switch = nullptr;
    g_main = nullptr;
    g_header = nullptr;
    g_breadcrumb = nullptr;
    g_path_label = nullptr;
    g_path_meta = nullptr;
    g_count = nullptr;
    g_root_chip = nullptr;
    g_head_right = nullptr;
    g_win_controls = nullptr;
    g_back_btn = nullptr;
    g_forward_btn = nullptr;
    g_up_btn = nullptr;
    g_list = nullptr;
    g_list_scroll = nullptr;
    g_table = nullptr;
    g_table_scroll = nullptr;
    g_fab = nullptr;
    g_overlay = nullptr;
    g_menu_overlay = nullptr;
    g_name_input = nullptr;
    g_name_error = nullptr;
    g.rows.clear();
}

void rebuild_ui(bool keep_selected)
{
    std::string selected_name;
    if (keep_selected && g.selected >= 0 && g.selected < (int)g.entries.size())
        selected_name = g.entries[g.selected].name;

    close_overlay();
    lv_obj_clean(g_root);
    reset_ui_pointers();
    lv_obj_set_size(g_root, lv_pct(100), lv_pct(100));
    lv_obj_set_style_pad_all(g_root, 0, 0);
    lv_obj_set_style_bg_color(g_root, lv_color_hex(c_bg()), 0);
    lv_obj_set_style_bg_opa(g_root, LV_OPA_COVER, 0);
    lv_obj_clear_flag(g_root, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_flow(g_root, g.m.compact ? LV_FLEX_FLOW_COLUMN : LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(g_root, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);

    if (g.m.compact)
    {
        build_compact_header();
        build_compact_content();
    }
    else
    {
        build_sidebar();
        build_desktop_main();
    }
    refresh_all();
    g.selected = selected_name.empty() ? -1 : find_entry(selected_name);
    update_row_styles();
    g_swipe.set_scrolls(g_list_scroll, g_table_scroll);
}

/* --------------------------------------------------------------- window controls / toast */

lv_obj_t *g_toast_label = nullptr;

void toast(const std::string &message)
{
    if (g_toast == nullptr)
    {
        g_toast = lv_label_create(lv_layer_top());
        lv_obj_set_style_bg_color(g_toast, lv_color_hex(c_surface2()), 0);
        lv_obj_set_style_bg_opa(g_toast, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(g_toast, 1, 0);
        lv_obj_set_style_border_color(g_toast, lv_color_hex(c_border()), 0);
        lv_obj_set_style_radius(g_toast, 999, 0);
        lv_obj_set_style_pad_left(g_toast, 16, 0);
        lv_obj_set_style_pad_right(g_toast, 16, 0);
        lv_obj_set_style_pad_top(g_toast, 8, 0);
        lv_obj_set_style_pad_bottom(g_toast, 8, 0);
        lv_obj_set_style_text_font(g_toast, g.m.small, 0);
        lv_obj_set_style_text_color(g_toast, lv_color_hex(c_text()), 0);
        lv_obj_set_style_text_align(g_toast, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_max_width(g_toast, g.m.w - 40, 0);
        lv_label_set_long_mode(g_toast, LV_LABEL_LONG_CLIP);
        g_toast_label = g_toast;
        lv_obj_align(g_toast, LV_ALIGN_BOTTOM_MID, 0, -18);
    }
    if (g_toast_label != nullptr) lv_label_set_text(g_toast_label, message.c_str());
    const bool was_hidden = lv_obj_has_flag(g_toast, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(g_toast, LV_OBJ_FLAG_HIDDEN);
    lv_obj_align(g_toast, LV_ALIGN_BOTTOM_MID, 0, -18);
    if (was_hidden)
    {
        lv_obj_set_style_opa(g_toast, LV_OPA_TRANSP, 0);
        start_anim(g_toast, anim_opa_cb, 0, 255, 140);
    }
    if (g_toast_timer != nullptr) lv_timer_reset(g_toast_timer);
}

void toast_timer_cb(lv_timer_t *)
{
    if (g_toast != nullptr) lv_obj_add_flag(g_toast, LV_OBJ_FLAG_HIDDEN);
}

void hover_timer_cb(lv_timer_t *)
{
    if (!g.m.has_mouse || g_win_controls == nullptr || g_overlay != nullptr)
    {
        if (g_win_controls != nullptr) lv_obj_add_flag(g_win_controls, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    lv_indev_t *indev = nullptr;
    for (lv_indev_t *it = lv_indev_get_next(nullptr); it != nullptr; it = lv_indev_get_next(it))
    {
        if (lv_indev_get_type(it) == LV_INDEV_TYPE_POINTER)
        {
            indev = it;
            break;
        }
    }
    if (indev == nullptr)
    {
        lv_obj_add_flag(g_win_controls, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    lv_point_t point = {};
    lv_indev_get_point(indev, &point);
    const bool inside = point.x >= g.m.w - 150 && point.y < g.m.header_h;
    const bool shown = !lv_obj_has_flag(g_win_controls, LV_OBJ_FLAG_HIDDEN);
    if (inside == shown) return;
    if (inside) lv_obj_clear_flag(g_win_controls, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(g_win_controls, LV_OBJ_FLAG_HIDDEN);
}

void build_window_controls(lv_obj_t *parent, int size)
{
    g_win_controls = box(parent);
    lv_obj_set_height(g_win_controls, lv_pct(100));
    flex_row(g_win_controls, 6);
    lv_obj_add_flag(g_win_controls, LV_OBJ_FLAG_HIDDEN);

    auto make_button = [&](bool close) {
        lv_obj_t *btn = circle_button(g_win_controls, size, false);
        lv_obj_set_style_border_width(btn, 1, 0);
        lv_obj_set_style_border_color(btn, lv_color_hex(c_border()), 0);
        if (close)
        {
            lv_obj_center(icon_close(btn, c_text(), size * 42 / 100));
        }
        else
        {
            lv_obj_t *bar = box(btn);
            lv_obj_set_size(bar, size / 2, 2);
            lv_obj_set_style_bg_color(bar, lv_color_hex(c_text()), 0);
            lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
            lv_obj_set_style_radius(bar, 1, 0);
            lv_obj_center(bar);
        }
        lv_obj_add_event_cb(btn, [](lv_event_t *) { ldesk_app_request_close(); },
                            LV_EVENT_CLICKED, nullptr);
    };
    make_button(false);
    make_button(true);
}

/* --------------------------------------------------------------- overlays */

lv_obj_t *overlay_root(bool dark)
{
    lv_obj_t *overlay = box(g_root);
    lv_obj_add_flag(overlay, LV_OBJ_FLAG_IGNORE_LAYOUT);
    lv_obj_set_pos(overlay, 0, 0);
    lv_obj_set_size(overlay, lv_pct(100), lv_pct(100));
    lv_obj_set_style_bg_color(overlay, lv_color_hex(0x05070a), 0);
    lv_obj_set_style_bg_opa(overlay, dark ? 180 : LV_OPA_TRANSP, 0);
    lv_obj_add_flag(overlay, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_move_foreground(overlay);
    return overlay;
}

void close_menu_overlay()
{
    if (g_menu_overlay != nullptr)
    {
        lv_obj_delete(g_menu_overlay);
        g_menu_overlay = nullptr;
    }
}

void close_overlay()
{
    close_menu_overlay();
    if (g_overlay != nullptr)
    {
        lv_obj_delete(g_overlay);
        g_overlay = nullptr;
    }
    g_name_input = nullptr;
    g_name_error = nullptr;
    if (g.m.compact)
    {
        g_nav = nullptr;
        g_root_card = nullptr;
        g_root_card_title = nullptr;
        g_root_card_sub = nullptr;
        g_root_switch = nullptr;
    }
}

void close_overlay_cb(lv_event_t *)
{
    close_overlay();
}

void add_sheet_stop(lv_obj_t *obj)
{
    lv_obj_add_flag(obj, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(obj, stop_bubble, LV_EVENT_CLICKED, nullptr);
}

/* --------------------------------------------------------------- preview image/text */

/**
 * @brief 图片预览:先返回按原图比例定尺寸的空对象,后台解码完成后填充
 * @return 读不到图片头时返回 nullptr
 */
lv_obj_t *image_preview(lv_obj_t *parent, const std::string &path, int max_w, int max_h)
{
    if (max_w < 10 || max_h < 10) return nullptr;
    lv_image_header_t hdr = {};
    const std::string source = "S:" + path;
    if (lv_image_decoder_get_info(source.c_str(), &hdr) != LV_RESULT_OK ||
        hdr.w <= 0 || hdr.h <= 0)
    {
        return nullptr;
    }
    const double scale = std::min(1.0, std::min((double)max_w / hdr.w, (double)max_h / hdr.h));
    const int width = std::max(1, (int)(hdr.w * scale));
    const int height = std::max(1, (int)(hdr.h * scale));

    lv_obj_t *img = lv_image_create(parent);
    lv_obj_set_size(img, width, height);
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
            if (ldesk_image_cover(path.c_str(), width, height, &raw) != LDESK_OK ||
                raw.data == nullptr)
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
        [img, alive](lv_image_dsc_t *dsc)
        {
            if (dsc == nullptr) return;
            if (!*alive)
            {
                delete dsc;
                return;
            }
            lv_image_set_src(img, dsc);
            lv_obj_add_event_cb(img, [](lv_event_t *e) {
                delete static_cast<lv_image_dsc_t *>(lv_event_get_user_data(e));
            }, LV_EVENT_DELETE, dsc);
        });
    return img;
}

bool looks_binary(const char *buf, size_t size)
{
    size_t control = 0;
    for (size_t i = 0; i < size; i++)
    {
        const unsigned char c = (unsigned char)buf[i];
        if (c == 0) return true;
        if (c < 0x09 || (c > 0x0d && c < 0x20)) control++;
    }
    return size > 0 && control * 20 > size;
}

void preview_unsupported(lv_obj_t *body, const Entry &entry, bool empty)
{
    lv_obj_t *wrap = box(body);
    lv_obj_set_size(wrap, lv_pct(100), lv_pct(100));
    flex_col(wrap, 10);
    lv_obj_set_flex_align(wrap, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    icon_file(wrap, c_dim(), g.m.compact ? 72 : 88, Kind::File);
    label(wrap, empty ? T("filemgr.emptyFile") : T("filemgr.cannotPreview"), g.m.ui, c_text());
    label(wrap, F("%s · %s", kind_name(entry).c_str(), format_size(entry.size).c_str()).c_str(),
          g.m.small, c_dim());
    lv_obj_t *open = text_button(wrap, T("filemgr.open"), c_accent(), 0xffffff,
                                 g.m.compact ? 140 : 110, g.m.compact ? 54 : 42, g.m.small);
    lv_obj_add_event_cb(open, [](lv_event_t *) { toast(T("filemgr.openHint")); },
                        LV_EVENT_CLICKED, nullptr);
}

void preview_body(lv_obj_t *body, const Entry &entry, int max_w, int max_h)
{
    if (entry.kind == Kind::Image)
    {
        lv_obj_t *img = image_preview(body, entry.path, max_w, max_h);
        if (img != nullptr)
        {
            lv_obj_center(img);
            return;
        }
    }
    if (entry.kind == Kind::Text)
    {
        FILE *file = fopen(entry.path.c_str(), "rb");
        if (file != nullptr)
        {
            char buf[8193] = {};
            const size_t got = fread(buf, 1, sizeof(buf) - 1, file);
            fclose(file);
            buf[got] = '\0';
            if (got == 0)
            {
                preview_unsupported(body, entry, true);
                return;
            }
            if (!looks_binary(buf, got))
            {
                lv_obj_t *text = label(body, buf, g.m.mono, c_text());
                lv_obj_set_width(text, lv_pct(100));
                lv_label_set_long_mode(text, LV_LABEL_LONG_WRAP);
                lv_obj_set_style_text_line_space(text, 2, 0);
                lv_obj_set_style_pad_all(text, 12, 0);
                lv_obj_set_style_bg_color(text, lv_color_hex(c_surface()), 0);
                lv_obj_set_style_bg_opa(text, LV_OPA_COVER, 0);
                lv_obj_set_style_radius(text, 8, 0);
                return;
            }
        }
    }
    preview_unsupported(body, entry, false);
}

/* --------------------------------------------------------------- preview */

std::vector<Entry *> preview_entries()
{
    std::vector<Entry *> out;
    for (Entry &entry : g.entries)
    {
        if (!entry.dir) out.push_back(&entry);
    }
    return out;
}

int preview_index()
{
    auto list = preview_entries();
    for (size_t i = 0; i < list.size(); i++)
    {
        if (list[i]->name == g.preview_name) return (int)i;
    }
    return 0;
}

void preview_key_cb(lv_event_t *e)
{
    const uint32_t key = lv_event_get_key(e);
    if (key == LV_KEY_ESC)
    {
        close_overlay();
    }
    else if (key == LV_KEY_LEFT || key == LV_KEY_UP)
    {
        auto list = preview_entries();
        int index = preview_index();
        if (index > 0)
        {
            close_overlay();
            g.preview_name = list[index - 1]->name;
            g.selected = find_entry(g.preview_name);
            open_preview(g.preview_name);
        }
    }
    else if (key == LV_KEY_RIGHT || key == LV_KEY_DOWN)
    {
        auto list = preview_entries();
        int index = preview_index();
        if (index + 1 < (int)list.size())
        {
            close_overlay();
            g.preview_name = list[index + 1]->name;
            g.selected = find_entry(g.preview_name);
            open_preview(g.preview_name);
        }
    }
    else if (key == LV_KEY_ENTER)
    {
        toast(T("filemgr.openHint"));
    }
}

void add_info_row(lv_obj_t *parent, const char *key, const std::string &value, bool mono)
{
    lv_obj_t *row = box(parent);
    lv_obj_set_width(row, lv_pct(100));
    lv_obj_set_height(row, g.m.small_h + 8);
    flex_row(row, 8);
    lv_obj_t *k = label(row, key, g.m.small, c_dim());
    lv_obj_set_width(k, (lv_coord_t)(g.m.small_px * 5.2));
    lv_obj_t *v = label(row, value.c_str(), mono ? g.m.mono : g.m.small, c_text());
    lv_obj_set_flex_grow(v, 1);
    lv_obj_set_style_text_align(v, LV_TEXT_ALIGN_RIGHT, 0);
    lv_label_set_long_mode(v, LV_LABEL_LONG_DOT);
}

void open_preview(const std::string &name)
{
    const int index = find_entry(name);
    if (index < 0 || g.entries[index].dir) return;
    close_overlay();
    g.preview_name = name;
    g.selected = index;
    update_row_styles();
    const Entry &entry = g.entries[index];

    lv_obj_t *overlay = overlay_root(false);
    g_overlay = overlay;
    lv_obj_add_event_cb(overlay, close_overlay_cb, LV_EVENT_CLICKED, nullptr);

    if (g.m.compact)
    {
        lv_obj_set_style_bg_color(overlay, lv_color_hex(c_bg()), 0);
        lv_obj_set_style_bg_opa(overlay, LV_OPA_COVER, 0);
        lv_obj_t *page = box(overlay);
        lv_obj_set_size(page, lv_pct(100), lv_pct(100));
        lv_obj_set_style_bg_color(page, lv_color_hex(c_bg()), 0);
        lv_obj_set_style_bg_opa(page, LV_OPA_COVER, 0);
        flex_col(page, 0);
        add_sheet_stop(page);
        animate_in(page, 0, 0, false);

        lv_obj_t *head = box(page);
        lv_obj_set_size(head, lv_pct(100), g.m.header_h);
        lv_obj_set_style_pad_left(head, g.m.pad, 0);
        lv_obj_set_style_pad_right(head, g.m.pad, 0);
        flex_row(head, 10);
        lv_obj_t *back = circle_button(head, g.m.button, false);
        lv_obj_center(icon_chevron(back, c_text(), header_icon_px(g.m.button), true));
        lv_obj_add_event_cb(back, close_overlay_cb, LV_EVENT_CLICKED, nullptr);
        lv_obj_t *title = label(head, entry.name.c_str(), g.m.ui, c_text());
        lv_obj_set_flex_grow(title, 1);
        lv_obj_set_width(title, 1);
        lv_label_set_long_mode(title, LV_LABEL_LONG_DOT);
        lv_obj_t *more = circle_button(head, g.m.button, false);
        lv_obj_center(icon_more(more, c_text(), g.m.button * 42 / 100));
        lv_obj_add_event_cb(more, [](lv_event_t *) { open_preview_menu(); }, LV_EVENT_CLICKED, nullptr);

        lv_obj_t *body = lv_obj_create(page);
        lv_obj_remove_style_all(body);
        lv_obj_set_width(body, lv_pct(100));
        lv_obj_set_flex_grow(body, 1);
        lv_obj_set_style_pad_left(body, g.m.pad, 0);
        lv_obj_set_style_pad_right(body, g.m.pad, 0);
        lv_obj_set_style_pad_top(body, 4, 0);
        lv_obj_add_flag(body, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_scroll_dir(body, LV_DIR_VER);
        lv_obj_set_scrollbar_mode(body, LV_SCROLLBAR_MODE_AUTO);
        preview_body(body, entry, g.m.w - g.m.pad * 2, g.m.h - g.m.header_h - 190);

        lv_obj_t *info = lv_obj_create(page);
        lv_obj_remove_style_all(info);
        lv_obj_set_width(info, lv_pct(100));
        lv_obj_set_height(info, 4 * (g.m.small_h + 8) + 20);
        lv_obj_set_style_pad_all(info, 10, 0);
        lv_obj_set_style_pad_left(info, g.m.pad, 0);
        lv_obj_set_style_pad_right(info, g.m.pad, 0);
        lv_obj_set_style_border_width(info, 1, 0);
        lv_obj_set_style_border_side(info, LV_BORDER_SIDE_TOP, 0);
        lv_obj_set_style_border_color(info, lv_color_hex(c_border()), 0);
        flex_col(info, 0);
        add_info_row(info, T("filemgr.type"), kind_name(entry), false);
        add_info_row(info, T("filemgr.size"), entry.dir ? "—" : format_size(entry.size), true);
        add_info_row(info, T("filemgr.modified"), format_time(entry.mtime), true);
        add_info_row(info, T("filemgr.path"), short_path(g.cwd), false);

        lv_group_t *group = lv_group_get_default();
        if (group != nullptr)
        {
            lv_obj_add_flag(page, LV_OBJ_FLAG_CLICKABLE);
            lv_group_add_obj(group, page);
            lv_group_focus_obj(page);
            lv_obj_add_event_cb(page, preview_key_cb, LV_EVENT_KEY, nullptr);
        }
        return;
    }

    lv_obj_set_style_bg_opa(overlay, 170, 0);
    const int dialog_w = std::min(900, (int)(g.m.w * 0.92));
    const int dialog_h = std::min(620, (int)(g.m.h * 0.88));
    lv_obj_t *dialog = lv_obj_create(overlay);
    lv_obj_remove_style_all(dialog);
    lv_obj_set_size(dialog, dialog_w, dialog_h);
    lv_obj_center(dialog);
    lv_obj_set_style_bg_color(dialog, lv_color_hex(c_surface()), 0);
    lv_obj_set_style_bg_opa(dialog, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(dialog, 1, 0);
    lv_obj_set_style_border_color(dialog, lv_color_hex(c_border()), 0);
    lv_obj_set_style_radius(dialog, 18, 0);
    lv_obj_set_style_shadow_width(dialog, 60, 0);
    lv_obj_set_style_shadow_opa(dialog, 60, 0);
    flex_col(dialog, 0);
    add_sheet_stop(dialog);
    animate_in(dialog, 0, 0, false);

    lv_obj_t *head = box(dialog);
    lv_obj_set_size(head, lv_pct(100), g.m.wide ? 78 : 66);
    lv_obj_set_style_pad_left(head, 18, 0);
    lv_obj_set_style_pad_right(head, 14, 0);
    lv_obj_set_style_border_width(head, 1, 0);
    lv_obj_set_style_border_side(head, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_color(head, lv_color_hex(c_border()), 0);
    flex_row(head, 12);
    entry_icon(head, entry, g.m.wide ? 36 : 28);
    lv_obj_t *copy = box(head);
    lv_obj_set_flex_grow(copy, 1);
    lv_obj_set_width(copy, 1);
    flex_col(copy, 1);
    lv_obj_t *title = label(copy, entry.name.c_str(), g.m.ui, c_text());
    lv_obj_set_width(title, lv_pct(100));
    lv_label_set_long_mode(title, LV_LABEL_LONG_DOT);
    label(copy, F("%s · %s · %s", kind_name(entry).c_str(), format_size(entry.size).c_str(),
                  format_time(entry.mtime).c_str()).c_str(), g.m.small, c_dim());
    lv_obj_t *open = text_button(head, T("filemgr.open"), c_surface(), c_text(),
                                 g.m.wide ? 88 : 64, g.m.wide ? 52 : 38, g.m.small);
    lv_obj_set_style_border_width(open, 1, 0);
    lv_obj_set_style_border_color(open, lv_color_hex(c_border()), 0);
    lv_obj_add_event_cb(open, [](lv_event_t *) { toast(T("filemgr.openHint")); },
                        LV_EVENT_CLICKED, nullptr);
    lv_obj_t *more = circle_button(head, g.m.wide ? 48 : 34, false);
    lv_obj_center(icon_more(more, c_text(), (g.m.wide ? 48 : 34) * 42 / 100));
    lv_obj_add_event_cb(more, [](lv_event_t *) { open_preview_menu(); }, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *close = circle_button(head, g.m.wide ? 48 : 34, false);
    lv_obj_center(icon_close(close, c_text(), (g.m.wide ? 48 : 34) * 42 / 100));
    lv_obj_add_event_cb(close, close_overlay_cb, LV_EVENT_CLICKED, nullptr);

    lv_obj_t *body = lv_obj_create(dialog);
    lv_obj_remove_style_all(body);
    lv_obj_set_width(body, lv_pct(100));
    lv_obj_set_flex_grow(body, 1);
    lv_obj_set_style_pad_all(body, 16, 0);
    lv_obj_add_flag(body, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(body, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(body, LV_SCROLLBAR_MODE_AUTO);
    preview_body(body, entry, dialog_w - 48, dialog_h - (g.m.wide ? 78 : 66) - 64);

    lv_obj_t *foot = box(dialog);
    lv_obj_set_size(foot, lv_pct(100), g.m.wide ? 54 : 44);
    lv_obj_set_style_pad_left(foot, 18, 0);
    lv_obj_set_style_pad_right(foot, 14, 0);
    lv_obj_set_style_border_width(foot, 1, 0);
    lv_obj_set_style_border_side(foot, LV_BORDER_SIDE_TOP, 0);
    lv_obj_set_style_border_color(foot, lv_color_hex(c_border()), 0);
    flex_row(foot, 10);
    lv_obj_t *hint = label(foot, g.m.touch ? T("filemgr.previewHintTouch") : T("filemgr.previewHint"),
                           g.m.small, c_dim());
    lv_obj_set_flex_grow(hint, 1);
    lv_obj_set_width(hint, 1);
    lv_label_set_long_mode(hint, LV_LABEL_LONG_DOT);
    auto list = preview_entries();
    const int index_now = preview_index();
    label(foot, F("%d / %d", index_now + 1, (int)list.size()).c_str(), g.m.mono, c_dim());
    lv_obj_t *prev = circle_button(foot, g.m.wide ? 44 : 32, false);
    lv_obj_center(icon_chevron(prev, c_text(), (g.m.wide ? 44 : 32) / 2, true));
    lv_obj_set_style_opa(prev, index_now > 0 ? LV_OPA_COVER : 60, 0);
    lv_obj_add_event_cb(prev, [](lv_event_t *) {
        close_overlay();
        auto list = preview_entries();
        int index = preview_index();
        if (index > 0)
        {
            g.preview_name = list[index - 1]->name;
            g.selected = find_entry(g.preview_name);
            open_preview(g.preview_name);
        }
    }, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *next = circle_button(foot, g.m.wide ? 44 : 32, false);
    lv_obj_center(icon_chevron(next, c_text(), (g.m.wide ? 44 : 32) / 2, false));
    lv_obj_set_style_opa(next, index_now + 1 < (int)list.size() ? LV_OPA_COVER : 60, 0);
    lv_obj_add_event_cb(next, [](lv_event_t *) {
        close_overlay();
        auto list = preview_entries();
        int index = preview_index();
        if (index + 1 < (int)list.size())
        {
            g.preview_name = list[index + 1]->name;
            g.selected = find_entry(g.preview_name);
            open_preview(g.preview_name);
        }
    }, LV_EVENT_CLICKED, nullptr);

    lv_group_t *group = lv_group_get_default();
    if (group != nullptr)
    {
        lv_obj_add_flag(dialog, LV_OBJ_FLAG_CLICKABLE);
        lv_group_add_obj(group, dialog);
        lv_group_focus_obj(dialog);
        lv_obj_add_event_cb(dialog, preview_key_cb, LV_EVENT_KEY, nullptr);
    }
}

/* --------------------------------------------------------------- menus */

void open_places_drawer()
{
    close_overlay();
    lv_obj_t *overlay = overlay_root(true);
    g_overlay = overlay;
    lv_obj_add_event_cb(overlay, close_overlay_cb, LV_EVENT_CLICKED, nullptr);

    lv_obj_t *drawer = box(overlay);
    lv_obj_set_size(drawer, std::min(360, (int)(g.m.w * 0.55)), lv_pct(100));
    lv_obj_set_pos(drawer, 0, 0);
    lv_obj_set_style_bg_color(drawer, lv_color_hex(c_surface()), 0);
    lv_obj_set_style_bg_opa(drawer, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(drawer, 1, 0);
    lv_obj_set_style_border_side(drawer, LV_BORDER_SIDE_RIGHT, 0);
    lv_obj_set_style_border_color(drawer, lv_color_hex(c_border()), 0);
    flex_col(drawer, 0);
    add_sheet_stop(drawer);

    lv_obj_t *head = box(drawer);
    lv_obj_set_size(head, lv_pct(100), 84);
    lv_obj_set_style_pad_left(head, 16, 0);
    lv_obj_set_style_pad_right(head, 12, 0);
    flex_row(head, 8);
    label(head, T("filemgr.title"), g.m.ui, c_text());
    lv_obj_t *spacer = box(head);
    lv_obj_set_flex_grow(spacer, 1);
    lv_obj_t *close = circle_button(head, 58, false);
    lv_obj_center(icon_close(close, c_text(), header_icon_px(58)));
    lv_obj_add_event_cb(close, close_overlay_cb, LV_EVENT_CLICKED, nullptr);

    g_nav_scroll = box(drawer);
    lv_obj_set_width(g_nav_scroll, lv_pct(100));
    lv_obj_set_flex_grow(g_nav_scroll, 1);
    lv_obj_add_flag(g_nav_scroll, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(g_nav_scroll, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(g_nav_scroll, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_style_pad_left(g_nav_scroll, 8, 0);
    lv_obj_set_style_pad_right(g_nav_scroll, 8, 0);
    lv_obj_set_style_pad_bottom(g_nav_scroll, 8, 0);
    flex_col(g_nav_scroll, 1);
    g_nav = g_nav_scroll;
    build_places_into(g_nav, true);

    g_side_foot = box(drawer);
    lv_obj_set_width(g_side_foot, lv_pct(100));
    lv_obj_set_style_pad_left(g_side_foot, 14, 0);
    lv_obj_set_style_pad_right(g_side_foot, 14, 0);
    lv_obj_set_style_pad_top(g_side_foot, 8, 0);
    lv_obj_set_style_pad_bottom(g_side_foot, 10, 0);
    lv_obj_set_style_border_width(g_side_foot, 1, 0);
    lv_obj_set_style_border_side(g_side_foot, LV_BORDER_SIDE_TOP, 0);
    lv_obj_set_style_border_color(g_side_foot, lv_color_hex(c_border()), 0);
    lv_obj_set_style_border_opa(g_side_foot, LV_OPA_60, 0);
    flex_col(g_side_foot, 6);
    build_root_card(g_side_foot);
    lv_obj_t *free = box(g_side_foot);
    lv_obj_set_width(free, lv_pct(100));
    flex_row(free, 6);
    label(free, T("filemgr.free"), g.m.small, c_dim());
    lv_obj_t *free_value = label(free, free_space(g.home).c_str(), g.m.small, c_dim());
    lv_obj_set_flex_grow(free_value, 1);
    lv_obj_set_style_text_align(free_value, LV_TEXT_ALIGN_RIGHT, 0);
    animate_in(drawer, -24, 0, false);
}

void open_name_sheet(NameMode mode);
void open_delete_confirm(const std::string &name);

void handle_menu_action(MenuAction action)
{
    switch (action)
    {
        case MenuAction::CreateFolder:
            close_overlay();
            open_name_sheet(NameMode::NewFolder);
            break;
        case MenuAction::CreateFile:
            close_overlay();
            open_name_sheet(NameMode::NewFile);
            break;
        case MenuAction::AddFavorite:
        {
            const std::string path = g.cwd;
            close_overlay();
            if (add_favorite(path)) toast(T("filemgr.favoriteAdded"));
            rebuild_places();
            rebuild_ui(true);
            break;
        }
        case MenuAction::RemoveFavorite:
        {
            const std::string path = g.cwd;
            close_overlay();
            if (remove_favorite(path)) toast(T("filemgr.favoriteRemoved"));
            rebuild_places();
            rebuild_ui(true);
            break;
        }
        case MenuAction::Refresh:
            close_overlay();
            load_entries();
            rebuild_ui(true);
            toast(T("filemgr.refresh"));
            break;
        case MenuAction::Sort:
            close_overlay();
            g.sort_mode = (g.sort_mode + 1) % 3;
            load_entries();
            rebuild_ui(true);
            toast(g.sort_mode == 0 ? T("filemgr.sortName")
                  : g.sort_mode == 1 ? T("filemgr.sortDate") : T("filemgr.sortSize"));
            break;
        case MenuAction::ToggleHidden:
            close_overlay();
            g.show_hidden = !g.show_hidden;
            ldesk_app_settings_set("filemgr.show_hidden", g.show_hidden ? "1" : "0");
            load_entries();
            rebuild_ui(true);
            toast(T(g.show_hidden ? "filemgr.hiddenOn" : "filemgr.hiddenOff"));
            break;
        case MenuAction::CopyPath:
        {
            std::string path = g.cwd;
            if (!g.preview_name.empty())
            {
                path = join_path(g.cwd, g.preview_name);
            }
            else if (g.selected >= 0 && g.selected < (int)g.entries.size())
            {
                path = g.entries[g.selected].path;
            }
            close_overlay();
            toast(write_clipboard(path) ? T("filemgr.copied")
                                        : T("filemgr.copyFailed"));
            break;
        }
        case MenuAction::Rename:
        {
            const std::string old = g.preview_name;
            close_menu_overlay();
            close_overlay();
            g_rename_old = old;
            g.preview_name = old;
            open_name_sheet(NameMode::Rename);
            break;
        }
        case MenuAction::Delete:
        {
            const std::string name = g.preview_name;
            close_menu_overlay();
            close_overlay();
            open_delete_confirm(name);
            break;
        }
        case MenuAction::OpenFile:
            close_overlay();
            toast(T("filemgr.openHint"));
            break;
    }
}

void open_menu(const std::vector<MenuItem> &items, bool above_preview, const char *title)
{
    close_menu_overlay();
    if (!above_preview) close_overlay();

    lv_obj_t *overlay = overlay_root(g.m.compact || g.m.touch);
    if (above_preview)
    {
        g_menu_overlay = overlay;
        lv_obj_set_style_bg_opa(overlay, 110, 0);
        lv_obj_add_event_cb(overlay, [](lv_event_t *) { close_menu_overlay(); },
                            LV_EVENT_CLICKED, nullptr);
    }
    else
    {
        g_overlay = overlay;
        lv_obj_add_event_cb(overlay, close_overlay_cb, LV_EVENT_CLICKED, nullptr);
    }

    const bool touch_sheet = g.m.compact || g.m.touch;
    if (touch_sheet)
    {
        lv_obj_t *sheet = lv_obj_create(overlay);
        lv_obj_remove_style_all(sheet);
        lv_obj_set_width(sheet, lv_pct(100));
        lv_obj_set_style_max_width(sheet, g.m.compact ? 820 : 560, 0);
        lv_obj_set_height(sheet, LV_SIZE_CONTENT);
        lv_obj_align(sheet, LV_ALIGN_BOTTOM_MID, 0, 0);
        lv_obj_set_style_bg_color(sheet, lv_color_hex(c_surface()), 0);
        lv_obj_set_style_bg_opa(sheet, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(sheet, 1, 0);
        lv_obj_set_style_border_color(sheet, lv_color_hex(c_border()), 0);
        lv_obj_set_style_radius(sheet, 22, 0);
        lv_obj_set_style_pad_all(sheet, 12, 0);
        flex_col(sheet, 4);
        add_sheet_stop(sheet);

        lv_obj_t *handle_row = box(sheet);
        lv_obj_set_width(handle_row, lv_pct(100));
        flex_row(handle_row, 0);
        lv_obj_set_flex_align(handle_row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        lv_obj_t *handle = box(handle_row);
        lv_obj_set_size(handle, 38, 4);
        lv_obj_set_style_bg_color(handle, lv_color_hex(c_border()), 0);
        lv_obj_set_style_bg_opa(handle, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(handle, 999, 0);
        label(sheet, T(title), g.m.small, c_dim());

        const int row_h = g.m.compact ? 64 : 58;
        for (const MenuItem &item : items)
        {
            lv_obj_t *row = lv_button_create(sheet);
            lv_obj_remove_style_all(row);
            lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_set_width(row, lv_pct(100));
            lv_obj_set_height(row, row_h);
            lv_obj_set_style_pad_left(row, 14, 0);
            lv_obj_set_style_pad_right(row, 14, 0);
            lv_obj_set_style_radius(row, 10, 0);
            lv_obj_set_style_bg_color(row, lv_color_hex(c_surface2()), 0);
            lv_obj_set_style_bg_opa(row, LV_OPA_COVER, LV_STATE_HOVERED);
            flex_row(row, 14);
            const uint32_t icon_color = item.danger ? c_danger() : c_dim();
            const int icon_size = g.m.compact ? 28 : 22;
            switch (item.action)
            {
                case MenuAction::Refresh:
                    icon_refresh(row, icon_color, icon_size);
                    break;
                case MenuAction::Sort:
                    icon_sort(row, icon_color, icon_size);
                    break;
                case MenuAction::ToggleHidden:
                    icon_eye(row, icon_color, icon_size);
                    break;
                case MenuAction::CopyPath:
                    icon_copy(row, icon_color, icon_size);
                    break;
                case MenuAction::Rename:
                    icon_edit(row, icon_color, icon_size);
                    break;
                case MenuAction::Delete:
                    icon_trash(row, icon_color, icon_size);
                    break;
                case MenuAction::CreateFolder:
                    icon_folder_plus(row, icon_color, icon_size);
                    break;
                case MenuAction::CreateFile:
                    icon_file_plus(row, icon_color, icon_size);
                    break;
                default:
                    place_icon(row, item.icon, icon_color, icon_size);
                    break;
            }
            lv_obj_t *text = label(row, T(item.label), g.m.ui,
                                   item.danger ? c_danger() : c_text());
            lv_obj_set_flex_grow(text, 1);
            lv_obj_set_width(text, 1);
            lv_label_set_long_mode(text, LV_LABEL_LONG_DOT);
            lv_obj_add_event_cb(row, [](lv_event_t *e) {
                const MenuAction action = (MenuAction)(intptr_t)lv_event_get_user_data(e);
                handle_menu_action(action);
            }, LV_EVENT_CLICKED, (void *)(intptr_t)item.action);
        }

        lv_obj_t *cancel = text_button(sheet, T("filemgr.cancel"), c_surface2(), c_text(),
                                       g.m.compact ? 260 : 200,
                                       g.m.compact ? 54 : 50, g.m.ui);
        lv_obj_set_width(cancel, lv_pct(100));
        lv_obj_add_event_cb(cancel, [](lv_event_t *) {
            if (g_menu_overlay != nullptr) close_menu_overlay();
            else close_overlay();
        }, LV_EVENT_CLICKED, nullptr);
        animate_in(sheet, 0, 18, false);
        return;
    }

    const int menu_w = g.m.wide ? 300 : 240;
    lv_obj_t *menu = lv_obj_create(overlay);
    lv_obj_remove_style_all(menu);
    lv_obj_set_size(menu, menu_w, LV_SIZE_CONTENT);
    lv_obj_set_pos(menu, g.m.w - g.m.pad - menu_w, g.m.header_h + 4);
    lv_obj_set_style_bg_color(menu, lv_color_hex(c_surface()), 0);
    lv_obj_set_style_bg_opa(menu, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(menu, 1, 0);
    lv_obj_set_style_border_color(menu, lv_color_hex(c_border()), 0);
    lv_obj_set_style_radius(menu, 10, 0);
    lv_obj_set_style_pad_all(menu, 5, 0);
    lv_obj_set_style_shadow_width(menu, 30, 0);
    lv_obj_set_style_shadow_opa(menu, 50, 0);
    flex_col(menu, 2);
    add_sheet_stop(menu);

    const int row_h = std::max(36, g.m.ui_h + 12);
    for (const MenuItem &item : items)
    {
        lv_obj_t *row = lv_button_create(menu);
        lv_obj_remove_style_all(row);
        lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_width(row, lv_pct(100));
        lv_obj_set_height(row, row_h);
        lv_obj_set_style_pad_left(row, 10, 0);
        lv_obj_set_style_pad_right(row, 10, 0);
        lv_obj_set_style_radius(row, 7, 0);
        lv_obj_set_style_bg_color(row, lv_color_hex(c_surface2()), 0);
        lv_obj_set_style_bg_opa(row, LV_OPA_COVER, LV_STATE_HOVERED);
        flex_row(row, 10);
        if (item.action == MenuAction::Refresh)
        {
            icon_refresh(row, item.danger ? c_danger() : c_dim(), g.m.wide ? 28 : 19);
        }
        else if (item.symbol != nullptr)
        {
            label(row, item.symbol, g.m.symbol, item.danger ? c_danger() : c_dim());
        }
        else
        {
            place_icon(row, item.icon, item.danger ? c_danger() : c_dim(), g.m.wide ? 28 : 19);
        }
        lv_obj_t *text = label(row, T(item.label), g.m.ui,
                               item.danger ? c_danger() : c_text());
        lv_obj_set_flex_grow(text, 1);
        lv_obj_set_width(text, 1);
        lv_label_set_long_mode(text, LV_LABEL_LONG_DOT);
        lv_obj_add_event_cb(row, [](lv_event_t *e) {
            const MenuAction action = (MenuAction)(intptr_t)lv_event_get_user_data(e);
            handle_menu_action(action);
        }, LV_EVENT_CLICKED, (void *)(intptr_t)item.action);
    }
}

void open_create_menu()
{
    std::vector<MenuItem> items = {
        {MenuAction::CreateFolder, "filemgr.newFolder", Kind::Folder, nullptr, false},
        {MenuAction::CreateFile, "filemgr.newFile", Kind::File, nullptr, false},
    };
    open_menu(items, false, "filemgr.newAction");
}

void open_more_menu()
{
    std::vector<MenuItem> items;
    if (!is_fixed_path(g.cwd) && is_user_scope(g.cwd) && is_dir(g.cwd))
    {
        if (is_favorite(g.cwd))
            items.push_back({MenuAction::RemoveFavorite, "filemgr.removeFavorite",
                             Kind::Favorite, nullptr, false});
        else
            items.push_back({MenuAction::AddFavorite, "filemgr.addFavorite",
                             Kind::Favorite, nullptr, false});
    }
    items.push_back({MenuAction::Refresh, "filemgr.refresh", Kind::File, LV_SYMBOL_REFRESH, false});
    items.push_back({MenuAction::Sort, "filemgr.sortBy", Kind::File, LV_SYMBOL_LIST, false});
    items.push_back({MenuAction::ToggleHidden,
                     g.show_hidden ? "filemgr.hideHidden" : "filemgr.showHidden",
                     Kind::File,
                     g.show_hidden ? LV_SYMBOL_EYE_CLOSE : LV_SYMBOL_EYE_OPEN,
                     false});
    items.push_back({MenuAction::CopyPath, "filemgr.copyPath", Kind::File, LV_SYMBOL_COPY, false});
    open_menu(items, false, "filemgr.moreActions");
}

void open_preview_menu()
{
    std::vector<MenuItem> items = {
        {MenuAction::Rename, "filemgr.rename", Kind::File, LV_SYMBOL_EDIT, false},
        {MenuAction::CopyPath, "filemgr.copyPath", Kind::File, LV_SYMBOL_COPY, false},
        {MenuAction::Delete, "filemgr.delete", Kind::File, LV_SYMBOL_TRASH, true},
    };
    open_menu(items, true, "filemgr.moreActions");
}

/* --------------------------------------------------------------- name / confirm sheets */

lv_obj_t *centered_sheet(lv_obj_t *overlay, int width, int height)
{
    lv_obj_t *sheet = lv_obj_create(overlay);
    lv_obj_remove_style_all(sheet);
    lv_obj_set_size(sheet, width, height);
    lv_obj_center(sheet);
    lv_obj_set_style_bg_color(sheet, lv_color_hex(c_surface()), 0);
    lv_obj_set_style_bg_opa(sheet, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(sheet, 1, 0);
    lv_obj_set_style_border_color(sheet, lv_color_hex(c_border()), 0);
    lv_obj_set_style_radius(sheet, g.m.compact ? 18 : 14, 0);
    lv_obj_set_style_pad_all(sheet, g.m.compact ? 16 : 18, 0);
    lv_obj_set_style_shadow_width(sheet, 40, 0);
    lv_obj_set_style_shadow_opa(sheet, 50, 0);
    flex_col(sheet, 8);
    add_sheet_stop(sheet);
    animate_in(sheet, 0, 0, false);
    return sheet;
}

int sheet_button_width()
{
    return std::max(96, (int)(g.m.small_px * 5.8));
}

int sheet_button_height()
{
    return std::max(44, g.m.ui_h + 16);
}

void submit_name_sheet()
{
    if (g_name_input == nullptr) return;
    const std::string name = trim(lv_textarea_get_text(g_name_input));
    auto fail = [&](const std::string &message) {
        if (g_name_error != nullptr)
        {
            lv_label_set_text(g_name_error, message.c_str());
            lv_obj_clear_flag(g_name_error, LV_OBJ_FLAG_HIDDEN);
        }
    };
    if (name.empty())
    {
        fail(T("filemgr.nameRequired"));
        return;
    }
    if (name == "." || name == ".." || name.find('/') != std::string::npos)
    {
        fail(T("filemgr.nameInvalid"));
        return;
    }
    for (const Entry &entry : g.entries)
    {
        if (entry.name == name && !(g_name_mode == NameMode::Rename && entry.name == g_rename_old))
        {
            fail(T("filemgr.fileExists"));
            return;
        }
    }

    const std::string target = join_path(g.cwd, name);
    if (g_name_mode == NameMode::Rename)
    {
        const std::string source = join_path(g.cwd, g_rename_old);
        if (rename(source.c_str(), target.c_str()) != 0)
        {
            fail(F("%s: %s", T("filemgr.renameFailed"), strerror(errno)));
            return;
        }
    }
    else if (g_name_mode == NameMode::NewFolder)
    {
        if (mkdir(target.c_str(), 0755) != 0)
        {
            fail(F("%s: %s", T("filemgr.createFailed"), strerror(errno)));
            return;
        }
    }
    else
    {
        const int fd = open(target.c_str(), O_CREAT | O_EXCL | O_WRONLY, 0644);
        if (fd < 0)
        {
            fail(F("%s: %s", T("filemgr.createFailed"), strerror(errno)));
            return;
        }
        close(fd);
    }

    const NameMode mode = g_name_mode;
    close_overlay();
    load_entries();
    g.preview_name.clear();
    g.selected = find_entry(name);
    rebuild_ui(false);
    if (mode == NameMode::Rename) toast(T("filemgr.renamed"));
    else if (mode == NameMode::NewFile) toast(T("filemgr.fileCreated"));
    else toast(T("filemgr.folderCreated"));
}

void open_name_sheet(NameMode mode)
{
    close_overlay();
    g_name_mode = mode;
    if (mode == NameMode::Rename && g.preview_name.empty()) return;

    lv_obj_t *overlay = overlay_root(true);
    g_overlay = overlay;
    lv_obj_add_event_cb(overlay, close_overlay_cb, LV_EVENT_CLICKED, nullptr);

    const bool with_keyboard = !g.m.has_keyboard;
    const int width = g.m.compact ? std::min(g.m.w - 28, 740) : 520;
    const int height = with_keyboard
        ? (g.m.compact ? std::min(g.m.h - 8, 470) : std::min(g.m.h - 16, 440))
        : (g.m.compact ? std::min(g.m.h - 16, 300) : 240);
    lv_obj_t *sheet = centered_sheet(overlay, width, height);

    lv_obj_t *head = box(sheet);
    lv_obj_set_width(head, lv_pct(100));
    flex_row(head, 8);
    const char *title = mode == NameMode::Rename ? T("filemgr.rename")
        : mode == NameMode::NewFile ? T("filemgr.newFile") : T("filemgr.newFolder");
    lv_obj_t *title_label = label(head, title, g.m.ui, c_text());
    lv_obj_set_flex_grow(title_label, 1);
    lv_obj_t *close = circle_button(head, g.m.compact ? 46 : 32, false);
    lv_obj_center(icon_close(close, c_text(), header_icon_px(g.m.compact ? 46 : 32)));
    lv_obj_add_event_cb(close, close_overlay_cb, LV_EVENT_CLICKED, nullptr);

    g_name_input = lv_textarea_create(sheet);
    lv_obj_set_width(g_name_input, lv_pct(100));
    lv_obj_set_height(g_name_input, std::max(48, g.m.ui_h + 22));
    lv_textarea_set_one_line(g_name_input, true);
    lv_textarea_set_max_length(g_name_input, 120);
    const char *placeholder = mode == NameMode::NewFile ? T("filemgr.fileNamePlaceholder")
        : mode == NameMode::Rename ? T("filemgr.fileName") : T("filemgr.folderName");
    lv_textarea_set_placeholder_text(g_name_input, placeholder);
    lv_obj_set_style_bg_color(g_name_input, lv_color_hex(c_surface2()), 0);
    lv_obj_set_style_text_color(g_name_input, lv_color_hex(c_text()), 0);
    lv_obj_set_style_text_font(g_name_input, g.m.ui, 0);
    lv_obj_set_style_border_width(g_name_input, 1, 0);
    lv_obj_set_style_border_color(g_name_input, lv_color_hex(c_border()), 0);
    lv_obj_set_style_radius(g_name_input, 8, 0);
    lv_obj_set_style_pad_left(g_name_input, 12, 0);

    if (mode == NameMode::Rename)
    {
        lv_textarea_set_text(g_name_input, g_rename_old.c_str());
    }

    g_name_error = label(sheet, "", g.m.small, c_warning());
    lv_obj_set_width(g_name_error, lv_pct(100));
    lv_label_set_long_mode(g_name_error, LV_LABEL_LONG_WRAP);
    lv_obj_add_flag(g_name_error, LV_OBJ_FLAG_HIDDEN);

    if (with_keyboard)
    {
        lv_obj_t *keyboard = lv_keyboard_create(sheet);
        lv_obj_set_width(keyboard, lv_pct(100));
        lv_obj_set_height(keyboard, g.m.compact ? 230 : 210);
        lv_keyboard_set_textarea(keyboard, g_name_input);
        lv_keyboard_set_mode(keyboard, LV_KEYBOARD_MODE_TEXT_LOWER);
        lv_obj_set_style_bg_color(keyboard, lv_color_hex(c_surface()), 0);
        lv_obj_set_style_text_font(keyboard, g.m.keyboard, 0);
        lv_obj_set_style_text_color(keyboard, lv_color_hex(c_text()), 0);
        lv_obj_set_style_radius(keyboard, 8, 0);
        lv_obj_set_style_bg_color(keyboard, lv_color_hex(c_surface2()), LV_PART_ITEMS);
        lv_obj_set_style_bg_opa(keyboard, LV_OPA_COVER, LV_PART_ITEMS);
        lv_obj_set_style_text_color(keyboard, lv_color_hex(c_text()), LV_PART_ITEMS);
        lv_obj_set_style_text_font(keyboard, g.m.keyboard, LV_PART_ITEMS);
        lv_obj_set_style_radius(keyboard, 7, LV_PART_ITEMS);
        lv_obj_set_style_border_width(keyboard, 0, LV_PART_ITEMS);
        lv_obj_set_style_bg_color(keyboard, lv_color_hex(c_surface2()),
                                  (lv_style_selector_t)(LV_PART_ITEMS | LV_STATE_CHECKED));
        lv_obj_set_style_text_color(keyboard, lv_color_hex(c_text()),
                                    (lv_style_selector_t)(LV_PART_ITEMS | LV_STATE_CHECKED));
        lv_obj_set_style_bg_color(keyboard, lv_color_hex(c_accent()),
                                  (lv_style_selector_t)(LV_PART_ITEMS | LV_STATE_PRESSED));
        lv_obj_set_style_text_color(keyboard, lv_color_hex(0xffffff),
                                    (lv_style_selector_t)(LV_PART_ITEMS | LV_STATE_PRESSED));
    }
    else
    {
        lv_group_t *group = lv_group_get_default();
        if (group != nullptr) lv_group_focus_obj(g_name_input);
        lv_obj_t *hint = label(sheet, T("filemgr.hardwareHint"), g.m.small, c_dim());
        lv_obj_set_width(hint, lv_pct(100));
        lv_label_set_long_mode(hint, LV_LABEL_LONG_WRAP);
    }
    if (mode == NameMode::NewFile && !with_keyboard)
    {
        lv_obj_t *hint = label(sheet, T("filemgr.fileNameHint"), g.m.small, c_dim());
        lv_obj_set_width(hint, lv_pct(100));
        lv_label_set_long_mode(hint, LV_LABEL_LONG_WRAP);
    }

    lv_obj_t *actions = box(sheet);
    lv_obj_set_width(actions, lv_pct(100));
    lv_obj_set_flex_grow(actions, 0);
    flex_row(actions, 8);
    lv_obj_set_flex_align(actions, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_t *spacer = box(actions);
    lv_obj_set_flex_grow(spacer, 1);
    const int bw = sheet_button_width();
    const int bh = sheet_button_height();
    lv_obj_t *cancel = text_button(actions, T("filemgr.cancel"), c_surface2(), c_text(), bw, bh, g.m.small);
    lv_obj_add_event_cb(cancel, close_overlay_cb, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *ok = text_button(actions, mode == NameMode::Rename ? T("filemgr.rename") : T("filemgr.create"),
                               c_accent(), 0xffffff, bw, bh, g.m.small);
    lv_obj_add_event_cb(ok, [](lv_event_t *) { submit_name_sheet(); }, LV_EVENT_CLICKED, nullptr);
    lv_obj_add_event_cb(g_name_input, [](lv_event_t *) { submit_name_sheet(); }, LV_EVENT_READY, nullptr);
}

void open_root_confirm()
{
    close_overlay();
    lv_obj_t *overlay = overlay_root(true);
    g_overlay = overlay;
    lv_obj_add_event_cb(overlay, close_overlay_cb, LV_EVENT_CLICKED, nullptr);
    const int w = std::min(g.m.w - 40, 640);
    lv_obj_t *sheet = centered_sheet(overlay, w, LV_SIZE_CONTENT);
    lv_obj_set_height(sheet, LV_SIZE_CONTENT);

    lv_obj_t *head = box(sheet);
    lv_obj_set_width(head, lv_pct(100));
    flex_row(head, 8);
    lv_obj_t *title = label(head, T("filemgr.rootConfirmTitle"), g.m.ui, c_text());
    lv_obj_set_flex_grow(title, 1);
    lv_obj_t *close = circle_button(head, g.m.compact ? 46 : 32, false);
    lv_obj_center(icon_close(close, c_text(), header_icon_px(g.m.compact ? 46 : 32)));
    lv_obj_add_event_cb(close, close_overlay_cb, LV_EVENT_CLICKED, nullptr);

    lv_obj_t *body = label(sheet, T("filemgr.rootConfirmBody"), g.m.small, c_dim());
    lv_obj_set_width(body, lv_pct(100));
    lv_label_set_long_mode(body, LV_LABEL_LONG_WRAP);

    lv_obj_t *actions = box(sheet);
    lv_obj_set_width(actions, lv_pct(100));
    flex_row(actions, 8);
    lv_obj_set_flex_align(actions, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_t *spacer = box(actions);
    lv_obj_set_flex_grow(spacer, 1);
    const int bh = sheet_button_height();
    const int bw = std::max(sheet_button_width(), (int)(g.m.small_px * 10.5));
    lv_obj_t *cancel = text_button(actions, T("filemgr.cancel"), c_surface2(), c_text(),
                                   bw, bh, g.m.small);
    lv_obj_add_event_cb(cancel, close_overlay_cb, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *ok = text_button(actions, T("filemgr.rootConfirmAction"), c_accent(), 0xffffff,
                               bw, bh, g.m.small);
    lv_obj_add_event_cb(ok, [](lv_event_t *) {
        g.root_mode = true;
        close_overlay();
        rebuild_places();
        if (g.cwd == "/") rebuild_ui(true);
        else navigate("/", true);
        toast(T("filemgr.toastRoot"));
    }, LV_EVENT_CLICKED, nullptr);
}

void open_delete_confirm(const std::string &name)
{
    if (name.empty()) return;
    close_overlay();
    lv_obj_t *overlay = overlay_root(true);
    g_overlay = overlay;
    lv_obj_add_event_cb(overlay, close_overlay_cb, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *sheet = centered_sheet(overlay, std::min(g.m.w - 40, 520), LV_SIZE_CONTENT);
    lv_obj_set_height(sheet, LV_SIZE_CONTENT);

    lv_obj_t *head = box(sheet);
    lv_obj_set_width(head, lv_pct(100));
    flex_row(head, 8);
    lv_obj_t *title = label(head, T("filemgr.deleteTitle"), g.m.ui, c_text());
    lv_obj_set_flex_grow(title, 1);
    lv_obj_t *close = circle_button(head, g.m.compact ? 46 : 32, false);
    lv_obj_center(icon_close(close, c_text(), header_icon_px(g.m.compact ? 46 : 32)));
    lv_obj_add_event_cb(close, close_overlay_cb, LV_EVENT_CLICKED, nullptr);

    lv_obj_t *body = label(sheet,
        F("%s %s", T("filemgr.deleteBody"), name.c_str()).c_str(), g.m.small, c_dim());
    lv_obj_set_width(body, lv_pct(100));
    lv_label_set_long_mode(body, LV_LABEL_LONG_WRAP);

    lv_obj_t *actions = box(sheet);
    lv_obj_set_width(actions, lv_pct(100));
    flex_row(actions, 8);
    lv_obj_set_flex_align(actions, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_t *spacer = box(actions);
    lv_obj_set_flex_grow(spacer, 1);
    const int bh = sheet_button_height();
    lv_obj_t *cancel = text_button(actions, T("filemgr.cancel"), c_surface2(), c_text(),
                                   sheet_button_width(), bh, g.m.small);
    lv_obj_add_event_cb(cancel, close_overlay_cb, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *ok = text_button(actions, T("filemgr.delete"), c_danger(), 0xffffff,
                               sheet_button_width(), bh, g.m.small);
    auto *delete_name = new std::string(name);
    lv_obj_add_event_cb(ok, [](lv_event_t *e) {
        const std::string *name_ptr = static_cast<const std::string *>(lv_event_get_user_data(e));
        const std::string path = join_path(g.cwd, *name_ptr);
        if (unlink(path.c_str()) != 0)
        {
            toast(F("%s: %s", T("filemgr.deleteFailed"), strerror(errno)));
        }
        else
        {
            close_overlay();
            load_entries();
            g.preview_name.clear();
            g.selected = -1;
            rebuild_ui(false);
            toast(T("filemgr.deleted"));
        }
    }, LV_EVENT_CLICKED, delete_name);
    lv_obj_add_event_cb(ok, free_string_event, LV_EVENT_DELETE, delete_name);
}

void open_about_sheet()
{
    close_overlay();
    lv_obj_t *overlay = overlay_root(true);
    g_overlay = overlay;
    lv_obj_add_event_cb(overlay, close_overlay_cb, LV_EVENT_CLICKED, nullptr);

    lv_obj_t *sheet = centered_sheet(overlay, std::min(g.m.w - 40, 380), LV_SIZE_CONTENT);
    lv_obj_set_height(sheet, LV_SIZE_CONTENT);

    lv_obj_t *head = box(sheet);
    lv_obj_set_width(head, lv_pct(100));
    flex_row(head, 8);
    lv_obj_t *title = label(head, T("filemgr.about"), g.m.ui, c_text());
    lv_obj_set_flex_grow(title, 1);
    lv_obj_t *close = circle_button(head, g.m.compact ? 46 : 32, false);
    lv_obj_center(icon_close(close, c_text(), header_icon_px(g.m.compact ? 46 : 32)));
    lv_obj_add_event_cb(close, close_overlay_cb, LV_EVENT_CLICKED, nullptr);

    label(sheet, T("filemgr.title"), g.m.title, c_text());
    lv_obj_t *row = box(sheet);
    lv_obj_set_width(row, lv_pct(100));
    flex_row(row, 8);
    label(row, T("filemgr.version"), g.m.small, c_dim());
    lv_obj_t *spacer = box(row);
    lv_obj_set_flex_grow(spacer, 1);
    label(row, F("v%s", LDESK_APP_VERSION).c_str(), g.m.mono, c_text());
    lv_obj_set_style_pad_bottom(row, 6, 0);

    lv_obj_t *done = text_button(sheet, T("filemgr.windowClose"), c_surface2(),
                                 c_text(), lv_pct(100),
                                 g.m.compact ? 56 : 44, g.m.small);
    lv_obj_add_event_cb(done, close_overlay_cb, LV_EVENT_CLICKED, nullptr);
}

void init_swipe(int width, int height)
{
    ldesk::SwipeGesture::Config cfg;
    cfg.root = g_root;
    cfg.width = width;
    cfg.height = height;
    cfg.icon_size = g.m.compact ? 64 : 48;
    cfg.debug_font = g.m.small;
    cfg.backdrop_color = c_bg();
    cfg.dim_color = c_dim();
    cfg.debug_bg_color = c_surface2();
    cfg.can_start = [] { return g_overlay == nullptr; };
    cfg.on_back = [] { history_back(); };
    cfg.on_home = [] { ldesk_app_request_close(); };
    g_swipe.init(cfg);
}

void app_init(lv_obj_t *parent)
{
    fprintf(stderr, "filemgr: init start %dx%d\n",
            (int)lv_display_get_horizontal_resolution(lv_obj_get_display(parent)),
            (int)lv_display_get_vertical_resolution(lv_obj_get_display(parent)));
    g_root = parent;
    lv_display_t *disp = lv_obj_get_display(parent);
    const int width = lv_display_get_horizontal_resolution(disp);
    const int height = lv_display_get_vertical_resolution(disp);
    init_metrics(width, height);
    fprintf(stderr, "filemgr: metrics compact=%d has_mouse=%d has_keyboard=%d\n",
            (int)g.m.compact, (int)g.m.has_mouse, (int)g.m.has_keyboard);
    init_swipe(width, height);

    g.home = resolve_home();
    fprintf(stderr, "filemgr: home=%s\n", g.home.c_str());
    g.show_hidden = strcmp(ldesk_settings_get("filemgr.show_hidden", "0"), "1") == 0;
    load_favorites();
    rebuild_places();
    g.cwd = g.home;
    g.history.clear();
    g.history.push_back(g.home);
    g.history_index = 0;
    load_entries();
    fprintf(stderr, "filemgr: entries=%zu places=%zu\n",
            g.entries.size(), g.places.size());
    rebuild_ui(false);
    fprintf(stderr, "filemgr: ui ready\n");

    g_toast_timer = lv_timer_create(toast_timer_cb, 1800, nullptr);
    if (g.m.has_mouse) g_hover_timer = lv_timer_create(hover_timer_cb, 50, nullptr);
    fprintf(stderr, "filemgr: init done\n");
}

} /* namespace */

extern "C" int ldesk_app_main(lv_obj_t *parent)
{
    if (parent == nullptr) return 1;
    app_init(parent);
    return 0;
}

extern "C" void ldesk_app_deinit(void)
{
    ldesk::async_cancel_all();
    g_swipe.deinit();
    if (g_hover_timer != nullptr)
    {
        lv_timer_delete(g_hover_timer);
        g_hover_timer = nullptr;
    }
    if (g_toast_timer != nullptr)
    {
        lv_timer_delete(g_toast_timer);
        g_toast_timer = nullptr;
    }
    close_overlay();
    if (g_toast != nullptr)
    {
        lv_obj_delete(g_toast);
        g_toast = nullptr;
        g_toast_label = nullptr;
    }
    g.rows.clear();
    g.entries.clear();
    g.places.clear();
    g.favorites.clear();
    g.history.clear();
    g_root = nullptr;
}
