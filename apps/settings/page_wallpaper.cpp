#include "settings_internal.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

namespace lds
{

namespace
{

bool has_suffix(const std::string &text, const char *suffix)
{
    const size_t n = strlen(suffix);
    return text.size() >= n && text.compare(text.size() - n, n, suffix) == 0;
}

std::string lower_copy(const std::string &text)
{
    std::string out = text;
    for (char &c : out) c = (char)tolower((unsigned char)c);
    return out;
}

std::string with_suffix(const std::string &path, const char *suffix)
{
    const size_t dot = path.find_last_of('.');
    return (dot == std::string::npos ? path : path.substr(0, dot)) + suffix;
}

void read_image_size(const std::string &path, int *width, int *height)
{
    *width = 0;
    *height = 0;
    FILE *fp = fopen(path.c_str(), "rb");
    if (fp == nullptr) return;
    unsigned char buf[64] = {};
    const size_t n = fread(buf, 1, sizeof(buf), fp);
    if (n >= 24 && buf[0] == 0x89 && buf[1] == 'P' && buf[2] == 'N' && buf[3] == 'G')
    {
        *width = (buf[16] << 24) | (buf[17] << 16) | (buf[18] << 8) | buf[19];
        *height = (buf[20] << 24) | (buf[21] << 16) | (buf[22] << 8) | buf[23];
    }
    else if (n >= 4 && buf[0] == 0xff && buf[1] == 0xd8)
    {
        rewind(fp);
        int byte = 0;
        while ((byte = fgetc(fp)) != EOF)
        {
            if (byte != 0xff) continue;
            int marker = 0;
            do { marker = fgetc(fp); } while (marker == 0xff);
            if (marker == EOF) break;
            if (marker == 0xd8 || marker == 0xd9 ||
                (marker >= 0xd0 && marker <= 0xd7) || marker == 0x01)
            {
                continue;
            }
            const int hi = fgetc(fp);
            const int lo = fgetc(fp);
            if (hi == EOF || lo == EOF) break;
            const int len = (hi << 8) | lo;
            if ((marker == 0xc0 || marker == 0xc1 || marker == 0xc2 ||
                 marker == 0xc3 || marker == 0xc5 || marker == 0xc6 ||
                 marker == 0xc7 || marker == 0xc9 || marker == 0xca ||
                 marker == 0xcb || marker == 0xcd || marker == 0xce ||
                 marker == 0xcf) && len >= 7)
            {
                const int precision = fgetc(fp);
                const int h1 = fgetc(fp);
                const int h2 = fgetc(fp);
                const int w1 = fgetc(fp);
                const int w2 = fgetc(fp);
                (void)precision;
                if (h1 != EOF && h2 != EOF && w1 != EOF && w2 != EOF)
                {
                    *height = (h1 << 8) | h2;
                    *width = (w1 << 8) | w2;
                }
                break;
            }
            fseek(fp, len - 2, SEEK_CUR);
        }
    }
    fclose(fp);
}

} /* namespace */

void scan_wallpapers()
{
    g.wallpapers.clear();
    const char *env = getenv("LDESK_WALLPAPER_DIR");
    const std::string dir = env != nullptr && env[0] != '\0'
                                ? env
                                : "/opt/ldesk/wallpapers";
    DIR *d = opendir(dir.c_str());
    if (d == nullptr)
    {
        return;
    }
    std::vector<std::string> names;
    struct dirent *entry = nullptr;
    while ((entry = readdir(d)) != nullptr)
    {
        std::string name = entry->d_name;
        std::string lower = lower_copy(name);
        if (lower.size() < 5) continue;
        const size_t dot = lower.find_last_of('.');
        if (dot == std::string::npos) continue;
        if (lower.compare(dot, std::string::npos, ".jpg") != 0 &&
            lower.compare(dot, std::string::npos, ".jpeg") != 0 &&
            lower.compare(dot, std::string::npos, ".png") != 0)
        {
            continue;
        }
        const std::string stem = lower.substr(0, dot);
        if (has_suffix(stem, "-thumb") || has_suffix(stem, "-preview") ||
            has_suffix(stem, "-hero") || has_suffix(stem, "-theme"))
        {
            continue;
        }
        names.push_back(name);
    }
    closedir(d);
    std::sort(names.begin(), names.end());
    for (const std::string &name : names)
    {
        const size_t dot = name.find_last_of('.');
        const std::string stem = dot == std::string::npos ? name : name.substr(0, dot);
        Wallpaper w;
        w.stem = stem;
        w.path = dir + "/" + name;
        w.name = wallpaper_name(w.path);
        struct stat st = {};
        const std::string preview = dir + "/" + stem + "-preview.jpg";
        const std::string thumb = dir + "/" + stem + "-thumb.jpg";
        const std::string hero = dir + "/" + stem + "-hero.jpg";
        const std::string theme = dir + "/" + stem + "-theme.jpg";
        w.preview = stat(preview.c_str(), &st) == 0 ? preview : w.path;
        w.thumb = stat(thumb.c_str(), &st) == 0 ? thumb : w.preview;
        w.hero = stat(hero.c_str(), &st) == 0 ? hero : w.preview;
        w.theme = stat(theme.c_str(), &st) == 0 ? theme : w.preview;
        read_image_size(w.path, &w.width, &w.height);
        g.wallpapers.push_back(w);
    }
}

std::string wallpaper_aspect(const Wallpaper &w)
{
    if (w.width <= 0 || w.height <= 0) return "—";
    int a = w.width;
    int b = w.height;
    while (b != 0)
    {
        const int t = a % b;
        a = b;
        b = t;
    }
    return F("%d:%d", w.width / a, w.height / a);
}

void choose_wallpaper(const std::string &path)
{
    ldesk_app_settings_set("ui.wallpaper", path.c_str());
    g.wallpaper = path;
    /* Only the wallpaper page changes: keep the sidebar/header and scroll
       position stable, and make the preview feel instant. */
    if (g.current == Page::Wallpaper && g.page != nullptr)
    {
        lv_obj_clean(g.page);
        render_wallpaper();
        update_header();
    }
    else
    {
        rebuild_all();
    }
}

std::string extension_text(const std::string &path)
{
    const size_t dot = path.find_last_of('.');
    std::string ext = dot == std::string::npos ? "IMG" : path.substr(dot + 1);
    for (char &c : ext) c = (char)toupper((unsigned char)c);
    return ext;
}

void render_wallpaper()
{
    if (g.wallpaper.empty())
    {
        const char *env = getenv("LDESK_WALLPAPER");
        if (env != nullptr) g.wallpaper = env;
        if (g.wallpaper.empty()) g.wallpaper = config_get("ui.wallpaper", "");
    }
    const Wallpaper *selected = nullptr;
    for (const Wallpaper &w : g.wallpapers)
    {
        if (w.path == g.wallpaper)
        {
            selected = &w;
            break;
        }
    }
    if (selected == nullptr && !g.wallpapers.empty())
    {
        selected = &g.wallpapers.front();
    }
    const std::string selected_name = selected ? wallpaper_name(selected->path)
                                                : std::string();

    int page_w = lv_obj_get_width(g.page);
    if (page_w <= 0) page_w = 540;

    lv_obj_t *hero = box(g.page);
    lv_obj_set_size(hero, page_w, 168);
    lv_obj_set_style_bg_color(hero, lv_color_hex(0x0a0d11), 0);
    lv_obj_set_style_bg_opa(hero, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(hero, theme()->radius, 0);
    lv_obj_set_style_clip_corner(hero, true, 0);
    lv_obj_set_style_border_width(hero, 1, 0);
    lv_obj_set_style_border_color(hero, C(col_border()), 0);

    if (selected != nullptr)
    {
        lv_obj_t *img = photo(hero, selected->hero, page_w, 168);

        for (int i = 0; i < 24; i++)
        {
            lv_obj_t *shade = box(hero);
            lv_obj_set_size(shade, page_w, 4);
            lv_obj_add_flag(shade, LV_OBJ_FLAG_FLOATING);
            lv_obj_set_pos(shade, 0, 168 - 96 + i * 4);
            lv_obj_set_style_bg_color(shade, lv_color_hex(0x04070a), 0);
            lv_obj_set_style_bg_opa(shade, 4 + i * 7, 0);
        }

        lv_obj_t *badge = box(hero);
        lv_obj_set_height(badge, 21);
        lv_obj_set_style_bg_color(badge, lv_color_hex(0x0a0d12), 0);
        lv_obj_set_style_bg_opa(badge, 170, 0);
        lv_obj_set_style_border_width(badge, 1, 0);
        lv_obj_set_style_border_color(badge, lv_color_hex(0xffffff), 0);
        lv_obj_set_style_border_opa(badge, 40, 0);
        lv_obj_set_style_radius(badge, 999, 0);
        lv_obj_set_style_pad_left(badge, 8, 0);
        lv_obj_set_style_pad_right(badge, 8, 0);
        flex_row(badge, 4);
        icon_img(badge, &ic_image_11_white);
        label(badge, T("settings.wallpaper.current"), font_tiny(), 0xffffff);
        lv_obj_set_pos(badge, 10, 10);

        lv_obj_t *copy = box(hero);
        lv_obj_add_flag(copy, LV_OBJ_FLAG_FLOATING);
        lv_obj_set_pos(copy, 14, 168 - 11 - 36);
        flex_col(copy, 2);
        label(copy, selected_name.c_str(), font_body(), 0xffffff);
        lv_obj_t *meta = label(copy,
                               lds::F("%d × %d · %s", selected->width, selected->height,
                                 extension_text(selected->path).c_str()).c_str(),
                               font_mono_small(), 0xd6dbe2);
        lv_obj_set_style_text_letter_space(meta, 0, 0);
    }
    else
    {
        lv_obj_t *empty = label(hero, T("settings.wallpaper.current"),
                                font_small(), col_dim());
        lv_obj_center(empty);
    }

    lv_obj_t *head = box(g.page);
    lv_obj_set_width(head, lv_pct(100));
    lv_obj_set_height(head, 22);
    flex_row(head, 8);
    lv_obj_t *installed = section_label(head, T("settings.wallpaper.installed"));
    lv_obj_set_flex_grow(installed, 1);
    label(head, F("%d %s", (int)g.wallpapers.size(), T("settings.wallpaper.count")).c_str(),
          font_small(), col_dim());

    const int columns = g.portrait ? 2 : 4;
    const int thumb_gap = 10;
    const int thumb_w = (page_w - thumb_gap * (columns - 1)) / columns;
    lv_obj_t *grid = box(g.page);
    lv_obj_set_width(grid, lv_pct(100));
    lv_obj_set_flex_flow(grid, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(grid, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_row(grid, thumb_gap, 0);
    lv_obj_set_style_pad_column(grid, thumb_gap, 0);
    for (const Wallpaper &w : g.wallpapers)
    {
        const bool is_selected = selected != nullptr && w.path == selected->path;
        lv_obj_t *item = lv_button_create(grid);
        lv_obj_remove_style_all(item);
        lv_obj_add_flag(item, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_size(item, thumb_w, 84);
        lv_obj_set_style_bg_opa(item, LV_OPA_TRANSP, 0);
        lv_obj_set_style_pad_all(item, 0, 0);
        flex_col(item, 5);

        lv_obj_t *thumb = box(item);
        lv_obj_set_size(thumb, thumb_w, 64);
        lv_obj_set_style_bg_color(thumb, C(col_surface2()), 0);
        lv_obj_set_style_bg_opa(thumb, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(thumb, 7, 0);
        lv_obj_set_style_clip_corner(thumb, true, 0);
        lv_obj_set_style_border_width(thumb, is_selected ? 2 : 0, 0);
        lv_obj_set_style_border_color(thumb, C(col_accent()), 0);
        lv_obj_t *img = photo(thumb, w.thumb, thumb_w, 64);
        if (is_selected)
        {
            lv_obj_t *check = check_badge(thumb, 17);
            lv_obj_add_flag(check, LV_OBJ_FLAG_FLOATING);
            lv_obj_set_pos(check, thumb_w - 21, 43);
        }

        lv_obj_t *name_row = box(item);
        lv_obj_set_width(name_row, thumb_w);
        lv_obj_set_height(name_row, 15);
        flex_row(name_row, 4);
        lv_obj_t *name = label(name_row, wallpaper_name(w.path).c_str(), font_tiny(),
                               is_selected ? col_text() : col_dim());
        lv_obj_set_flex_grow(name, 1);
        lv_obj_set_width(name, 1);
        lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);
        label(name_row, wallpaper_aspect(w).c_str(), font_mono_small(), col_dim());

        lv_obj_add_event_cb(item, [](lv_event_t *e) {
            const std::string *path = static_cast<const std::string *>(lv_event_get_user_data(e));
            choose_wallpaper(*path);
        }, LV_EVENT_CLICKED, (void *)&w.path);
    }

    lv_obj_t *note = label(g.page, T("settings.wallpaper.note"), font_tiny(), col_dim());
    lv_obj_set_width(note, lv_pct(100));
    lv_label_set_long_mode(note, LV_LABEL_LONG_WRAP);
}

} /* namespace lds */
