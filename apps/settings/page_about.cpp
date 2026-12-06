#include "settings_internal.h"

namespace lds
{

std::string upper_ascii(const char *text)
{
    std::string out = text != nullptr ? text : "";
    for (char &c : out)
    {
        if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
    }
    return out;
}

lv_obj_t *about_cell(lv_obj_t *parent, const char *key, const std::string &value,
                     bool last)
{
    lv_obj_t *cell = box(parent);
    lv_obj_set_flex_grow(cell, 1);
    lv_obj_set_width(cell, 1);
    lv_obj_set_height(cell, g.compact ? 54 : 40);
    lv_obj_set_style_pad_top(cell, g.compact ? 6 : 5, 0);
    lv_obj_set_style_pad_bottom(cell, g.compact ? 5 : 4, 0);
    lv_obj_set_style_pad_right(cell, 8, 0);
    lv_obj_set_style_border_width(cell, 1, 0);
    lv_obj_set_style_border_side(cell, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_color(cell, C(col_border()), 0);
    lv_obj_set_style_border_opa(cell, LV_OPA_60, 0);
    if (last) lv_obj_set_style_border_width(cell, 0, 0);
    flex_col(cell, 2);
    lv_obj_t *key_label = label(cell, upper_ascii(key).c_str(),
                                g.compact ? font_small() : font_tiny(), col_dim());
    lv_obj_set_style_text_letter_space(key_label, g.compact ? 0 : 1, 0);
    lv_obj_t *value_label = label(cell, value.c_str(), font_body(), col_text());
    lv_obj_set_width(value_label, lv_pct(100));
    lv_label_set_long_mode(value_label, LV_LABEL_LONG_DOT);
    return cell;
}

void about_grid(lv_obj_t *parent, const std::vector<std::pair<std::string, std::string>> &cells)
{
    const size_t columns = g.portrait ? 1 : 2;
    for (size_t i = 0; i < cells.size(); i += columns)
    {
        const bool last = i + columns >= cells.size();
        lv_obj_t *row = box(parent);
        lv_obj_set_width(row, lv_pct(100));
        flex_row(row, columns == 1 ? 0 : 24);
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START,
                              LV_FLEX_ALIGN_START);
        for (size_t j = 0; j < columns && i + j < cells.size(); j++)
        {
            about_cell(row, cells[i + j].first.c_str(), cells[i + j].second,
                       last);
        }
        if (columns > 1 && i + 1 >= cells.size())
        {
            lv_obj_t *spacer = box(row);
            lv_obj_set_flex_grow(spacer, 1);
            lv_obj_set_width(spacer, 1);
        }
    }
}

std::string sys_text(const char *value)
{
    return value != nullptr && value[0] != '\0' ? std::string(value) : "—";
}

std::string system_version()
{
    const char *value = getenv("LDESK_SYSTEM_VERSION");
    return value != nullptr && value[0] != '\0' ? std::string(value)
                                                  : LDESK_APP_VERSION;
}

lv_obj_t *brand_mark(lv_obj_t *parent, int size)
{
    lv_obj_t *mark = box(parent);
    lv_obj_set_size(mark, size, size);
    lv_obj_set_style_bg_color(mark, C(col_surface2()), 0);
    lv_obj_set_style_bg_opa(mark, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(mark, 1, 0);
    lv_obj_set_style_border_color(mark, C(col_border()), 0);
    lv_obj_set_style_radius(mark, 13, 0);
    const int unit = size * 12 / 46;
    const int gap = size * 3 / 46;
    const int total = unit * 2 + gap;
    const int origin_x = (size - total) / 2;
    const int origin_y = (size - total) / 2;
    lv_obj_t *filled = box(mark);
    lv_obj_set_size(filled, unit, unit);
    lv_obj_set_pos(filled, origin_x, origin_y);
    lv_obj_set_style_bg_color(filled, C(col_accent()), 0);
    lv_obj_set_style_bg_opa(filled, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(filled, 2, 0);
    const lv_coord_t pos[3][2] = {{origin_x + unit + gap, origin_y},
                                  {origin_x, origin_y + unit + gap},
                                  {origin_x + unit + gap, origin_y + unit + gap}};
    for (const auto &p : pos)
    {
        lv_obj_t *sq = box(mark);
        lv_obj_set_size(sq, unit, unit);
        lv_obj_set_pos(sq, p[0], p[1]);
        lv_obj_set_style_bg_opa(sq, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(sq, 1, 0);
        lv_obj_set_style_border_color(sq, C(col_accent()), 0);
        lv_obj_set_style_radius(sq, 2, 0);
    }
    return mark;
}

void render_about()
{
    if (!sys_ready())
    {
        label(card(g.page), T("settings.common.loading"), font_body(), col_dim());
        return;
    }
    lv_obj_t *merged = card(g.page);
    lv_obj_set_style_pad_all(merged, 0, 0);
    lv_obj_set_style_pad_bottom(merged, 6, 0);
    lv_obj_t *hero = box(merged);
    lv_obj_set_width(hero, lv_pct(100));
    lv_obj_set_style_pad_left(hero, 16, 0);
    lv_obj_set_style_pad_right(hero, 16, 0);
    lv_obj_set_style_pad_top(hero, 13, 0);
    lv_obj_set_style_pad_bottom(hero, 10, 0);
    flex_row(hero, 13);
    brand_mark(hero, 46);
    lv_obj_t *hero_copy = box(hero);
    lv_obj_set_flex_grow(hero_copy, 1);
    lv_obj_set_width(hero_copy, 1);
    flex_col(hero_copy, 3);
    label(hero_copy, "ldesk", font_large(), col_text());
    lv_obj_t *tag = label(hero_copy, T("settings.about.tagline"),
                          g.compact ? font_small() : font_tiny(), col_dim());
    lv_obj_set_width(tag, lv_pct(100));
    lv_label_set_long_mode(tag, LV_LABEL_LONG_DOT);
    lv_obj_t *version = box(hero);
    flex_col(version, 4);
    lv_obj_t *ver = label(version, F("v%s", system_version().c_str()).c_str(),
                          g.compact ? font_body() : font_mono(), col_text());
    lv_obj_set_style_text_align(ver, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_t *ver_label = label(version, T("settings.about.version"),
                                g.compact ? font_small() : font_tiny(), col_dim());
    lv_obj_set_style_text_align(ver_label, LV_TEXT_ALIGN_RIGHT, 0);

    lv_obj_t *ldesk_grid = box(merged);
    lv_obj_set_width(ldesk_grid, lv_pct(100));
    lv_obj_set_style_pad_left(ldesk_grid, 16, 0);
    lv_obj_set_style_pad_right(ldesk_grid, 16, 0);
    flex_col(ldesk_grid, 0);
    about_grid(ldesk_grid, {
        {T("settings.about.abi"), F("%d", LDESK_RUNTIME_ABI)},
        {T("settings.about.build"), __DATE__},
        {T("settings.about.uptime"), upload_time()},
        {T("settings.about.theme"), theme_label_text()},
        {T("settings.about.language"), T(ldesk_i18n_locale()[0] == 'z'
                                             ? "settings.language.currentZh"
                                             : "settings.language.currentEn")},
        {T("settings.about.wallpaper"), wallpaper_name(g.wallpaper)},
    });

    lv_obj_t *system = card(g.page);
    lv_obj_set_style_pad_top(system, 11, 0);
    lv_obj_set_style_pad_bottom(system, 7, 0);
    lv_obj_t *system_head = section_label(system, T("settings.about.system"));
    lv_obj_set_style_pad_bottom(system_head, 2, 0);
    about_grid(system, {
        {T("settings.about.os"), sys_text(g.sys.os)},
        {T("settings.about.kernel"), sys_text(g.sys.kernel)},
        {T("settings.about.arch"), sys_text(g.sys.arch)},
        {T("settings.about.soc"), sys_text(g.sys.soc)},
        {T("settings.about.board"), sys_text(g.sys.board)},
        {T("settings.about.ram"), g.sys.mem_total_kb ? F("%.1f GB", (double)g.sys.mem_total_kb / 1048576.0) : "—"},
    });

    lv_obj_t *foot = box(g.page);
    lv_obj_set_width(foot, lv_pct(100));
    flex_row(foot, 8);
    lv_obj_t *config = label(foot,
                             F("%s %s", T("settings.about.config"), LDESK_SETTINGS_PATH).c_str(),
                             g.compact ? font_tiny() : font_mono_small(), col_dim());
    lv_obj_set_flex_grow(config, 1);
    lv_obj_set_width(config, 1);
    lv_label_set_long_mode(config, LV_LABEL_LONG_DOT);
    label(foot, T("settings.about.license"),
          g.compact ? font_tiny() : font_mono_small(), col_dim());
}

} /* namespace lds */
