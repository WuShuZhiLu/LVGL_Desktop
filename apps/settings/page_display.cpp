#include "settings_internal.h"

namespace lds
{

void brightness_changed(lv_event_t *e)
{
    lv_obj_t *slider = static_cast<lv_obj_t *>(lv_event_get_target(e));
    const int value = (int)lv_slider_get_value(slider);
    set_label(g.bright_value, F("%d", value));
    ldesk_backlight_set(value);
}

void brightness_released(lv_event_t *e)
{
    lv_obj_t *slider = static_cast<lv_obj_t *>(lv_event_get_target(e));
    const int value = (int)lv_slider_get_value(slider);
    ldesk_app_settings_set("display.brightness", F("%d", value).c_str());
}

std::string display_backend_text()
{
    if (g.display_backend.empty()) return "—";
    std::string backend = g.display_backend;
    for (char &c : backend) c = (char)toupper((unsigned char)c);
    if (backend == "DRM") return "DRM / KMS";
    if (backend == "FBDEV") return "FBDEV";
    return backend;
}

void brightness_card()
{
    lv_obj_t *c = card(g.page);
    lv_obj_set_style_pad_top(c, 12, 0);
    lv_obj_set_style_pad_bottom(c, 11, 0);
    flex_col(c, 5);

    lv_obj_t *top = box(c);
    lv_obj_set_width(top, lv_pct(100));
    flex_row(top, 16);

    lv_obj_t *blue = box(top);
    lv_obj_set_flex_grow(blue, 1);
    lv_obj_set_width(blue, 1);
    flex_col(blue, 2);
    lv_obj_t *name_row = box(blue);
    flex_row(name_row, 8);
    icon_img(name_row, dim_icon(&ic_sun_17_dim_dark, &ic_sun_17_dim_light));
    label(name_row, T("settings.display.brightness"), font_body(), col_text());
    label(blue, T("settings.display.brightness.sub"), font_tiny(), col_dim());

    lv_obj_t *value_row = box(top);
    flex_row(value_row, 3);
    g.bright_value = label(value_row, "", font_num_large(), col_text());
    lv_obj_t *percent = label(value_row, "%", font_small(), col_dim());
    lv_obj_set_style_pad_bottom(percent, 4, 0);

    int brightness = ldesk_backlight_get();
    if (brightness < 0) brightness = 65;
    set_label(g.bright_value, F("%d", brightness));

    g.bright_slider = lv_slider_create(c);
    lv_obj_set_width(g.bright_slider, lv_pct(100));
    lv_obj_set_height(g.bright_slider, 4);
    lv_obj_set_ext_click_area(g.bright_slider, 14);
    lv_slider_set_range(g.bright_slider, 5, 100);
    lv_slider_set_value(g.bright_slider, brightness, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(g.bright_slider, C(col_surface2()), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(g.bright_slider, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(g.bright_slider, 3, LV_PART_MAIN);
    lv_obj_set_style_bg_color(g.bright_slider, C(col_accent()), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(g.bright_slider, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_radius(g.bright_slider, 3, LV_PART_INDICATOR);
    lv_obj_set_style_width(g.bright_slider, 17, LV_PART_KNOB);
    lv_obj_set_style_height(g.bright_slider, 17, LV_PART_KNOB);
    lv_obj_set_style_bg_color(g.bright_slider, C(col_accent()), LV_PART_KNOB);
    lv_obj_set_style_bg_opa(g.bright_slider, LV_OPA_COVER, LV_PART_KNOB);
    lv_obj_set_style_border_width(g.bright_slider, 3, LV_PART_KNOB);
    lv_obj_set_style_border_color(g.bright_slider, C(col_surface()), LV_PART_KNOB);
    lv_obj_set_style_radius(g.bright_slider, 999, LV_PART_KNOB);
    lv_obj_set_style_pad_all(g.bright_slider, 0, LV_PART_KNOB);
    lv_obj_add_event_cb(g.bright_slider, brightness_changed,
                        LV_EVENT_VALUE_CHANGED, nullptr);
    lv_obj_add_event_cb(g.bright_slider, brightness_released,
                        LV_EVENT_RELEASED, nullptr);

    lv_obj_t *ends = box(c);
    lv_obj_set_width(ends, lv_pct(100));
    flex_row(ends, 0);
    lv_obj_t *low = label(ends, "5", font_mono_small(), col_dim());
    lv_obj_set_flex_grow(low, 1);
    label(ends, "100", font_mono_small(), col_dim());
}

void orientation_pick(lv_event_t *e)
{
    const int rotation = (int)(intptr_t)lv_event_get_user_data(e);
    if (!rotation_valid(rotation)) return;
    g.saved_rotation = rotation;
    ldesk_app_settings_set("display.rotation", F("%d", rotation).c_str());
    rebuild_all();
}

/**
 * @brief 方向选择:竖屏/横屏四个角度,保存后返回桌面自动重启
 */
void orientation_card()
{
    lv_obj_t *c = card(g.page);
    lv_obj_set_style_pad_top(c, g.compact ? compact_px(13) : 13, 0);
    lv_obj_set_style_pad_bottom(c, g.compact ? compact_px(13) : 13, 0);
    flex_col(c, g.compact ? compact_px(8) : 8);

    lv_obj_t *head = box(c);
    lv_obj_set_width(head, lv_pct(100));
    flex_row(head, 8);
    lv_obj_t *title = section_label(head, T("settings.display.orientation"));
    lv_obj_set_flex_grow(title, 1);
    label(head, F("%s %d°", T("settings.display.current"), g.rotation).c_str(),
          font_mono_small(), col_dim());

    lv_obj_t *sub = label(c, T("settings.display.orientation.sub"),
                          font_tiny(), col_dim());
    lv_obj_set_width(sub, lv_pct(100));
    lv_label_set_long_mode(sub, LV_LABEL_LONG_WRAP);

    lv_obj_t *grid = box(c);
    lv_obj_set_width(grid, lv_pct(100));
    lv_obj_set_flex_flow(grid, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(grid, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_row(grid, g.compact ? compact_px(7) : 7, 0);
    lv_obj_set_style_pad_column(grid, 8, 0);

    const int rotations[4] = {0, 90, 180, 270};
    for (int rotation : rotations)
    {
        const bool selected = g.saved_rotation == rotation;
        lv_obj_t *btn = lv_button_create(grid);
        lv_obj_remove_style_all(btn);
        lv_obj_add_flag(btn, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_width(btn, lv_pct(g.compact && g.portrait ? 47 : 23));
        lv_obj_set_height(btn, g.compact ? compact_px(44) : 44);
        lv_obj_set_style_bg_color(btn,
            C(selected ? col_accent() : col_surface2()), 0);
        lv_obj_set_style_bg_opa(btn, selected ? 28 : 120, 0);
        lv_obj_set_style_border_width(btn, selected ? 2 : 1, 0);
        lv_obj_set_style_border_color(btn,
            C(selected ? col_accent() : col_border()), 0);
        lv_obj_set_style_radius(btn, g.compact ? compact_px(9) : 9, 0);
        lv_obj_set_style_pad_all(btn, 0, 0);
        lv_obj_set_flex_flow(btn, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(btn, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_row(btn, 1, 0);
        label(btn, T(rotation_landscape(rotation)
                         ? "settings.display.landscape"
                         : "settings.display.portrait"),
              font_small(), selected ? col_accent() : col_text());
        label(btn, F("%d°", rotation).c_str(), font_tiny(),
              selected ? col_accent() : col_dim());
        lv_obj_add_event_cb(btn, orientation_pick, LV_EVENT_CLICKED,
                            (void *)(intptr_t)rotation);
    }

    if (rotation_pending())
    {
        lv_obj_t *pending = label(c, T("settings.display.pending"),
                                  font_tiny(), col_accent());
        lv_obj_set_width(pending, lv_pct(100));
        lv_label_set_long_mode(pending, LV_LABEL_LONG_WRAP);
        lv_obj_t *apply = solid_button(c, T("settings.display.apply"),
                                       col_accent(), 0xffffff);
        lv_obj_set_width(apply, lv_pct(100));
        lv_obj_set_height(apply, g.compact ? compact_px(38) : 38);
        lv_obj_add_event_cb(apply, [](lv_event_t *) {
            ldesk_app_request_close();
        }, LV_EVENT_CLICKED, nullptr);
    }
}

void rotation_diagram(lv_obj_t *parent)
{
    lv_obj_t *d = box(parent);
    lv_obj_set_size(d, 190, 166);
    lv_obj_set_style_border_width(d, 1, 0);
    lv_obj_set_style_border_side(d, LV_BORDER_SIDE_LEFT, 0);
    lv_obj_set_style_border_color(d, C(col_border()), 0);
    lv_obj_set_style_border_opa(d, LV_OPA_60, 0);
    lv_obj_set_style_pad_left(d, 18, 0);
    lv_obj_set_style_pad_top(d, 2, 0);

    const bool landscape = rotation_landscape(g.saved_rotation);
    const int logical_w = landscape ? 66 : 40;
    const int logical_h = landscape ? 40 : 66;
    const int logical_y = landscape ? 43 : 30;

    lv_obj_t *phys_lbl = label(d, T("settings.display.physicalShort"), font_tiny(), col_dim());
    lv_obj_set_pos(phys_lbl, 4, 0);
    lv_obj_t *phys = box(d);
    lv_obj_set_size(phys, 40, 86);
    lv_obj_set_pos(phys, 4, 23);
    lv_obj_set_style_bg_color(phys, C(col_accent()), 0);
    lv_obj_set_style_bg_opa(phys, 26, 0);
    lv_obj_set_style_border_width(phys, 1, 0);
    lv_obj_set_style_border_color(phys, C(col_accent()), 0);
    lv_obj_set_style_radius(phys, 3, 0);
    lv_obj_t *phys_value = label(d, F("%d × %d", g.phys_w, g.phys_h).c_str(),
                                 font_mono_small(), col_dim());
    lv_obj_set_pos(phys_value, 1, 114);

    lv_obj_t *log_lbl = label(d, T("settings.display.logicalShort"), font_tiny(), col_dim());
    lv_obj_set_pos(log_lbl, 104, 0);
    lv_obj_t *logical = box(d);
    lv_obj_set_size(logical, logical_w, logical_h);
    lv_obj_set_pos(logical, 104, logical_y);
    lv_obj_set_style_bg_color(logical, C(col_surface2()), 0);
    lv_obj_set_style_bg_opa(logical, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(logical, 1, 0);
    lv_obj_set_style_border_color(logical, C(col_border()), 0);
    lv_obj_set_style_radius(logical, 3, 0);
    lv_obj_t *log_value = label(d, F("%d × %d", rotation_target_w(),
                                     rotation_target_h()).c_str(),
                                font_mono_small(), col_dim());
    lv_obj_set_pos(log_value, 104, logical_y + logical_h + 6);

    lv_obj_t *deg = label(d, F("%d°", g.saved_rotation).c_str(),
                          font_mono_small(), col_accent());
    lv_obj_set_pos(deg, 70, 23);

    lv_obj_t *arc = lv_arc_create(d);
    lv_obj_set_size(arc, 24, 24);
    lv_obj_set_pos(arc, 74, 40);
    lv_obj_remove_flag(arc, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_opa(arc, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(arc, 0, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(arc, LV_OPA_TRANSP, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(arc, C(col_accent()), LV_PART_INDICATOR);
    lv_obj_set_style_arc_width(arc, 2, LV_PART_INDICATOR);
    lv_obj_set_style_arc_opa(arc, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(arc, LV_OPA_TRANSP, LV_PART_KNOB);
    lv_obj_set_style_border_width(arc, 0, LV_PART_KNOB);
    lv_obj_set_style_pad_all(arc, 0, LV_PART_KNOB);
    lv_arc_set_bg_angles(arc, 0, 0);
    lv_arc_set_angles(arc, 270, 350);
}

void render_display()
{
    const bool backlight = ldesk_backlight_available() != 0;
    if (backlight)
    {
        brightness_card();
    }

    orientation_card();

    lv_obj_t *screen = card(g.page);
    lv_obj_set_style_pad_top(screen, 14, 0);
    lv_obj_set_style_pad_bottom(screen, 14, 0);
    flex_col(screen, 6);

    lv_obj_t *head = box(screen);
    lv_obj_set_width(head, lv_pct(100));
    flex_row(head, 8);
    lv_obj_t *section = section_label(head, T("settings.display.screenInfo"));
    lv_obj_set_flex_grow(section, 1);
    lv_obj_t *ro = label(head, T("settings.readonly"), font_mono_small(), col_dim());
    lv_obj_set_style_text_letter_space(ro, 0, 0);

    lv_obj_t *body = box(screen);
    lv_obj_set_width(body, lv_pct(100));
    lv_obj_set_height(body, 166);
    flex_row(body, 18);

    lv_obj_t *rows = box(body);
    lv_obj_set_flex_grow(rows, 1);
    lv_obj_set_width(rows, 1);
    flex_col(rows, 0);
    data_row(rows, T("settings.display.logical"),
             F("%d × %d", g.display_w, g.display_h));
    data_row(rows, T("settings.display.physical"),
             F("%d × %d", g.phys_w, g.phys_h));
    lv_obj_t *rot = box(rows);
    lv_obj_set_width(rot, lv_pct(100));
    lv_obj_set_height(rot, 31);
    lv_obj_set_style_border_width(rot, 1, 0);
    lv_obj_set_style_border_side(rot, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_color(rot, C(col_border()), 0);
    lv_obj_set_style_border_opa(rot, LV_OPA_60, 0);
    flex_row(rot, 0);
    lv_obj_t *rot_key = label(rot, T("settings.display.rotation"),
                              font_small(), col_dim());
    lv_obj_set_flex_grow(rot_key, 1);
    std::string rotation_text = F("%d°", g.rotation);
    if (rotation_pending()) rotation_text += F(" → %d°", g.saved_rotation);
    label(rot, rotation_text.c_str(), font_mono(), col_text());
    lv_obj_t *rot_dir = label(rot, T("settings.display.clockwise"),
                              font_tiny(), col_dim());
    lv_obj_set_style_pad_left(rot_dir, 6, 0);
    data_row(rows, T("settings.display.connector"),
             g.connector.empty() ? "—" : g.connector);
    data_row(rows, T("settings.display.backend"), display_backend_text(), true);

    rotation_diagram(body);

    lv_obj_t *note = label(g.page,
        T(backlight ? "settings.display.note" : "settings.display.noteNoBacklight"),
        font_tiny(), col_dim());
    lv_obj_set_width(note, lv_pct(100));
    lv_label_set_long_mode(note, LV_LABEL_LONG_WRAP);
}

} /* namespace lds */
