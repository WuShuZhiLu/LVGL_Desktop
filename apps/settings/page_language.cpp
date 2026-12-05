#include "settings_internal.h"

namespace lds
{

void choose_language(bool zh)
{
    ldesk_app_settings_set("i18n.locale", zh ? "zh_CN" : "en_US");
    ldesk_i18n_set_locale(zh ? "zh_CN" : "en_US");
    g.lang = zh ? "zh" : "en";
    rebuild_all();
}

lv_obj_t *language_card(lv_obj_t *parent, bool zh, bool selected, int card_w)
{
    lv_obj_t *btn = lv_button_create(parent);
    lv_obj_remove_style_all(btn);
    lv_obj_add_flag(btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_flex_grow(btn, 1);
    if (g.portrait) lv_obj_set_width(btn, lv_pct(100));
    lv_obj_set_height(btn, 142);
    lv_obj_set_style_bg_color(btn, C(col_surface()), 0);
    lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(btn, selected ? 2 : 1, 0);
    lv_obj_set_style_border_color(btn, C(selected ? col_accent() : col_border()), 0);
    lv_obj_set_style_radius(btn, theme()->radius, 0);
    lv_obj_set_style_pad_left(btn, 16, 0);
    lv_obj_set_style_pad_right(btn, 16, 0);
    lv_obj_set_style_pad_top(btn, 15, 0);
    lv_obj_set_style_pad_bottom(btn, 10, 0);
    flex_col(btn, 0);

    label(btn, zh ? "简体中文" : "English", font_large(), col_text());
    lv_obj_t *sub = label(btn, T(zh ? "settings.language.zhSub"
                                     : "settings.language.enSub"),
                          font_tiny(), col_dim());
    lv_obj_set_style_pad_top(sub, 3, 0);

    lv_obj_t *sample = box(btn);
    lv_obj_set_width(sample, card_w - 34);
    lv_obj_set_height(sample, 21);
    lv_obj_add_flag(sample, LV_OBJ_FLAG_FLOATING);
    lv_obj_set_pos(sample, 0, 91);
    lv_obj_set_style_border_width(sample, 1, 0);
    lv_obj_set_style_border_side(sample, LV_BORDER_SIDE_TOP, 0);
    lv_obj_set_style_border_color(sample, C(col_border()), 0);
    lv_obj_set_style_border_opa(sample, LV_OPA_60, 0);
    lv_obj_set_style_pad_top(sample, 8, 0);
    lv_obj_t *sample_text = label(sample,
        T(zh ? "settings.language.zhSample" : "settings.language.enSample"),
        font_tiny(), col_dim());
    lv_obj_set_width(sample_text, lv_pct(100));
    lv_label_set_long_mode(sample_text, LV_LABEL_LONG_DOT);

    if (selected)
    {
        lv_obj_t *check = check_badge(btn, 19);
        lv_obj_add_flag(check, LV_OBJ_FLAG_FLOATING);
        lv_obj_align(check, LV_ALIGN_TOP_RIGHT, -12, 12);
    }

    lv_obj_add_event_cb(btn, [](lv_event_t *e) {
        choose_language((bool)(intptr_t)lv_event_get_user_data(e));
    }, LV_EVENT_CLICKED, (void *)(intptr_t)zh);
    return btn;
}

void render_language()
{
    int page_w = lv_obj_get_width(g.page);
    if (page_w <= 0) page_w = 540;
    const int card_w = g.portrait ? page_w : (page_w - 12) / 2;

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
    language_card(grid, true, lang_short() == "zh", card_w);
    language_card(grid, false, lang_short() == "en", card_w);

    lv_obj_t *info = card(g.page);
    lv_obj_set_style_pad_top(info, 4, 0);
    lv_obj_set_style_pad_bottom(info, 4, 0);
    lv_obj_t *r1 = data_row(info, T("settings.language.current"),
             T(ldesk_i18n_locale()[0] == 'z' ? "settings.language.currentZh"
                                             : "settings.language.currentEn"));
    lv_obj_set_height(r1, 35);
    lv_obj_t *r2 = data_row(info, T("settings.language.font"),
             T(ldesk_i18n_locale()[0] == 'z' ? "settings.language.fontZh"
                                             : "settings.language.fontEn"));
    lv_obj_set_height(r2, 35);
    lv_obj_t *r3 = data_row(info, T("settings.language.format"),
             T(ldesk_i18n_locale()[0] == 'z' ? "settings.language.zhFormat"
                                             : "settings.language.enFormat"), true);
    lv_obj_set_height(r3, 35);
    lv_obj_set_style_text_font(lv_obj_get_child(r1, 1), font_small(), 0);
    lv_obj_set_style_text_font(lv_obj_get_child(r2, 1), font_small(), 0);
    lv_obj_set_style_text_font(lv_obj_get_child(r3, 1), font_small(), 0);

    lv_obj_t *note = label(g.page, T("settings.language.note"), font_tiny(), col_dim());
    lv_obj_set_width(note, lv_pct(100));
    lv_label_set_long_mode(note, LV_LABEL_LONG_WRAP);
}

} /* namespace lds */
