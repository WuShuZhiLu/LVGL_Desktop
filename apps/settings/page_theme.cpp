#include "settings_internal.h"

#include <sys/stat.h>

namespace lds
{

struct ThemePreview
{
    uint32_t bg;
    uint32_t surface;
    uint32_t surface2;
    uint32_t text;
    uint32_t dim;
    uint32_t accent;
    uint32_t border;
};

ThemePreview preview_colors(bool light)
{
    if (light)
    {
        return {0xf2f4f8, 0xffffff, 0xe6eaf0, 0x14181e, 0x5c6674, 0x0a6cff, 0xc8d0dc};
    }
    return {0x0b0d10, 0x14181e, 0x1e242d, 0xf2f4f7, 0x9aa3b0, 0x0a84ff, 0x2a313b};
}

std::string preview_wallpaper_path()
{
    if (g.wallpaper.empty()) return std::string();
    const size_t dot = g.wallpaper.find_last_of('.');
    if (dot == std::string::npos) return g.wallpaper;
    const std::string theme = g.wallpaper.substr(0, dot) + "-theme.jpg";
    struct stat st = {};
    if (stat(theme.c_str(), &st) == 0) return theme;
    return g.wallpaper;
}

void mini_bar(lv_obj_t *parent, int width_pct, int height, uint32_t color,
              int opa)
{
    lv_obj_t *line = box(parent);
    lv_obj_set_height(line, height);
    if (width_pct > 0) lv_obj_set_width(line, lv_pct(width_pct));
    else lv_obj_set_width(line, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_color(line, C(color), 0);
    lv_obj_set_style_bg_opa(line, (lv_opa_t)opa, 0);
    lv_obj_set_style_radius(line, 2, 0);
}

void theme_mini(lv_obj_t *parent, const ThemePreview &p, int width)
{
    lv_obj_t *preview = box(parent);
    lv_obj_set_size(preview, width, 208);
    lv_obj_set_style_radius(preview, 9, 0);
    lv_obj_set_style_clip_corner(preview, true, 0);
    lv_obj_set_style_bg_color(preview, C(p.bg), 0);
    lv_obj_set_style_bg_opa(preview, LV_OPA_COVER, 0);

    const std::string bg = preview_wallpaper_path();
    if (!bg.empty())
    {
        lv_obj_t *img = photo(preview, bg, width, 208);
        if (img != nullptr)
        {
            lv_obj_t *shade = box(preview);
            lv_obj_set_size(shade, width, 208);
            lv_obj_set_pos(shade, 0, 0);
            lv_obj_set_style_bg_color(shade, lv_color_hex(0x05070a), 0);
            lv_obj_set_style_bg_opa(shade, 45, 0);
        }
    }

    lv_obj_t *status = box(preview);
    lv_obj_set_size(status, width, 16);
    lv_obj_set_pos(status, 0, 0);
    lv_obj_set_style_bg_color(status, C(p.surface), 0);
    lv_obj_set_style_bg_opa(status, 210, 0);
    lv_obj_set_style_pad_left(status, 8, 0);
    lv_obj_set_style_pad_right(status, 8, 0);
    flex_row(status, 0);
    lv_obj_set_flex_align(status, LV_FLEX_ALIGN_SPACE_BETWEEN,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    mini_bar(status, 0, 3, p.dim, 140);
    lv_obj_set_width(lv_obj_get_child(status, 0), 18);
    mini_bar(status, 0, 3, p.dim, 140);
    lv_obj_set_width(lv_obj_get_child(status, 1), 28);

    const int app_w = width - 34;
    const int app_h = 149;
    lv_obj_t *app = box(preview);
    lv_obj_set_size(app, app_w, app_h);
    lv_obj_set_pos(app, 17, 28);
    lv_obj_set_style_bg_color(app, C(p.bg), 0);
    lv_obj_set_style_bg_opa(app, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(app, 1, 0);
    lv_obj_set_style_border_color(app, C(p.border), 0);
    lv_obj_set_style_radius(app, 7, 0);
    lv_obj_set_style_clip_corner(app, true, 0);

    lv_obj_t *side = box(app);
    lv_obj_set_size(side, 51, lv_pct(100));
    lv_obj_set_pos(side, 0, 0);
    lv_obj_set_style_bg_color(side, C(p.surface), 0);
    lv_obj_set_style_bg_opa(side, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(side, 1, 0);
    lv_obj_set_style_border_side(side, LV_BORDER_SIDE_RIGHT, 0);
    lv_obj_set_style_border_color(side, C(p.border), 0);
    lv_obj_set_style_pad_left(side, 6, 0);
    lv_obj_set_style_pad_right(side, 6, 0);
    lv_obj_set_style_pad_top(side, 8, 0);
    flex_col(side, 7);
    lv_obj_t *side_mark = box(side);
    lv_obj_set_size(side_mark, 13, 13);
    lv_obj_set_style_bg_color(side_mark, C(p.accent), 0);
    lv_obj_set_style_bg_opa(side_mark, 235, 0);
    lv_obj_set_style_radius(side_mark, 4, 0);
    const int widths[6] = {78, 64, 72, 58, 68, 52};
    for (int i = 0; i < 6; i++)
    {
        mini_bar(side, widths[i], 3,
                 i == 0 ? p.accent : p.dim, i == 0 ? 210 : 110);
    }

    lv_obj_t *main = box(app);
    lv_obj_set_size(main, app_w - 51, app_h);
    lv_obj_set_pos(main, 51, 0);
    lv_obj_set_style_pad_left(main, 10, 0);
    lv_obj_set_style_pad_right(main, 10, 0);
    lv_obj_set_style_pad_top(main, 9, 0);
    flex_col(main, 6);
    lv_obj_t *title = box(main);
    lv_obj_set_width(title, lv_pct(42));
    lv_obj_set_height(title, 6);
    lv_obj_set_style_bg_color(title, C(p.text), 0);
    lv_obj_set_style_bg_opa(title, 210, 0);
    lv_obj_set_style_radius(title, 2, 0);
    mini_bar(main, 100, 3, p.dim, 72);
    mini_bar(main, 65, 3, p.dim, 72);
    mini_bar(main, 100, 3, p.dim, 72);

    lv_obj_t *block = box(main);
    lv_obj_set_width(block, lv_pct(100));
    lv_obj_set_height(block, 34);
    lv_obj_set_style_bg_color(block, C(p.surface), 0);
    lv_obj_set_style_bg_opa(block, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(block, 1, 0);
    lv_obj_set_style_border_color(block, C(p.border), 0);
    lv_obj_set_style_radius(block, 4, 0);
    lv_obj_t *block_label = box(block);
    lv_obj_set_size(block_label, 40, 3);
    lv_obj_set_pos(block_label, 7, 8);
    lv_obj_set_style_bg_color(block_label, C(p.text), 0);
    lv_obj_set_style_bg_opa(block_label, 115, 0);
    lv_obj_set_style_radius(block_label, 2, 0);
    lv_obj_t *track = box(block);
    lv_obj_set_size(track, lv_pct(88), 3);
    lv_obj_set_pos(track, 7, 24);
    lv_obj_set_style_bg_color(track, C(p.border), 0);
    lv_obj_set_style_bg_opa(track, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(track, 2, 0);
    lv_obj_t *fill = box(track);
    lv_obj_set_size(fill, lv_pct(64), 3);
    lv_obj_set_style_bg_color(fill, C(p.accent), 0);
    lv_obj_set_style_bg_opa(fill, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(fill, 2, 0);
    lv_obj_t *knob = box(track);
    lv_obj_set_size(knob, 9, 9);
    lv_obj_add_flag(knob, LV_OBJ_FLAG_FLOATING);
    lv_obj_set_pos(knob, 0, -3);
    lv_obj_set_style_bg_color(knob, C(p.accent), 0);
    lv_obj_set_style_bg_opa(knob, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(knob, 999, 0);

    lv_obj_t *dock = box(preview);
    lv_obj_set_size(dock, 120, 19);
    lv_obj_align(dock, LV_ALIGN_BOTTOM_MID, 0, -7);
    lv_obj_set_style_bg_color(dock, C(p.surface), 0);
    lv_obj_set_style_bg_opa(dock, 205, 0);
    lv_obj_set_style_border_width(dock, 1, 0);
    lv_obj_set_style_border_color(dock, C(p.border), 0);
    lv_obj_set_style_radius(dock, 7, 0);
    lv_obj_set_style_pad_left(dock, 9, 0);
    lv_obj_set_style_pad_right(dock, 9, 0);
    flex_row(dock, 7);
    lv_obj_set_flex_align(dock, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    for (int i = 0; i < 3; i++)
    {
        lv_obj_t *dot = box(dock);
        lv_obj_set_size(dot, 12, 12);
        lv_obj_set_style_bg_color(dot, C(i == 0 ? p.accent : p.surface2), 0);
        lv_obj_set_style_bg_opa(dot, i == 0 ? 230 : 180, 0);
        lv_obj_set_style_radius(dot, 3, 0);
    }
}

void choose_theme(bool light)
{
    ldesk_app_settings_set("theme.mode", light ? "light" : "dark");
    ldesk_theme_load(nullptr);
    rebuild_all();
}

lv_obj_t *theme_card(lv_obj_t *parent, bool light, bool selected, int preview_w)
{
    const ThemePreview p = preview_colors(light);
    lv_obj_t *btn = lv_button_create(parent);
    lv_obj_remove_style_all(btn);
    lv_obj_add_flag(btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_flex_grow(btn, 1);
    lv_obj_set_height(btn, 250);
    lv_obj_set_style_bg_color(btn, C(col_surface()), 0);
    lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(btn, 1, 0);
    lv_obj_set_style_border_color(btn, C(selected ? col_accent() : col_border()), 0);
    lv_obj_set_style_outline_width(btn, selected ? 1 : 0, 0);
    lv_obj_set_style_outline_color(btn, C(col_accent()), 0);
    lv_obj_set_style_radius(btn, theme()->radius, 0);
    lv_obj_set_style_pad_all(btn, 7, 0);
    flex_col(btn, 0);

    theme_mini(btn, p, preview_w);
    if (selected)
    {
        lv_obj_t *check = check_badge(btn, 21);
        lv_obj_add_flag(check, LV_OBJ_FLAG_FLOATING);
        lv_obj_set_pos(check, preview_w - 35, 14);
    }

    lv_obj_t *foot = box(btn);
    lv_obj_set_width(foot, lv_pct(100));
    lv_obj_set_height(foot, 28);
    lv_obj_set_style_pad_left(foot, 6, 0);
    lv_obj_set_style_pad_right(foot, 6, 0);
    lv_obj_set_style_pad_top(foot, 8, 0);
    flex_row(foot, 9);
    lv_obj_t *radio = box(foot);
    lv_obj_set_size(radio, 15, 15);
    lv_obj_set_style_radius(radio, 999, 0);
    lv_obj_set_style_bg_opa(radio, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(radio, 2, 0);
    lv_obj_set_style_border_color(radio, C(selected ? col_accent() : col_border()), 0);
    if (selected)
    {
        lv_obj_t *dot = box(radio);
        lv_obj_set_size(dot, 7, 7);
        lv_obj_set_style_bg_color(radio, C(col_accent()), 0);
        lv_obj_set_style_bg_opa(radio, LV_OPA_TRANSP, 0);
        lv_obj_set_style_bg_color(dot, C(col_accent()), 0);
        lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(dot, 999, 0);
        lv_obj_center(dot);
    }
    label(foot, T(light ? "settings.theme.light" : "settings.theme.dark"),
          font_body(), col_text());
    lv_obj_t *desc = label(foot,
                           T(light ? "settings.theme.lightDesc" : "settings.theme.darkDesc"),
                           font_tiny(), col_dim());
    lv_obj_set_flex_grow(desc, 1);
    lv_obj_set_style_text_align(desc, LV_TEXT_ALIGN_RIGHT, 0);

    lv_obj_add_event_cb(btn, [](lv_event_t *e) {
        choose_theme((bool)(intptr_t)lv_event_get_user_data(e));
    }, LV_EVENT_CLICKED, (void *)(intptr_t)light);
    return btn;
}

void render_theme()
{
    int page_w = lv_obj_get_width(g.page);
    if (page_w <= 0) page_w = 540;
    const int card_w = g.portrait ? page_w : (page_w - 12) / 2;
    const int preview_w = card_w - 16;

    lv_obj_t *grid = box(g.page);
    lv_obj_set_width(grid, lv_pct(100));
    if (g.portrait)
    {
        flex_col(grid, 12);
    }
    else
    {
        flex_row(grid, 12);
    }
    theme_card(grid, false, theme()->dark != 0, preview_w);
    theme_card(grid, true, theme()->dark == 0, preview_w);

    lv_obj_t *note = label(g.page, T("settings.theme.note"), font_tiny(), col_dim());
    lv_obj_set_width(note, lv_pct(100));
    lv_label_set_long_mode(note, LV_LABEL_LONG_WRAP);
}

} /* namespace lds */
