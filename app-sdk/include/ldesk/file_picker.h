/**
 * @file    file_picker.h
 * @brief   Header-only file picker for ldesk apps (LVGL file explorer)
 */
#ifndef LDESK_FILE_PICKER_H
#define LDESK_FILE_PICKER_H

#include <lvgl.h>
#include <ldesk/app_ui.h>

#include <cctype>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <sys/stat.h>

namespace ldesk
{

enum class FilePickerKind
{
    Images,
    Media
};

class FilePicker
{
private:
    static const lv_font_t *font()
    {
        static lv_font_t combined = {};
        static bool ready = false;
        if (!ready)
        {
            const lv_font_t *base = ldesk_app_font_cjk(14);
            if (base != nullptr)
            {
                combined = *base;
                combined.fallback = &lv_font_montserrat_14;
            }
            ready = true;
        }
        return combined.fallback != nullptr ? &combined : &lv_font_montserrat_14;
    }

public:
    static void open(const std::string &start_dir, FilePickerKind kind,
                     std::function<void(const std::string &)> on_pick)
    {
        struct Ctx
        {
            lv_obj_t *overlay = nullptr;
            lv_obj_t *explorer = nullptr;
            FilePickerKind kind = FilePickerKind::Images;
            std::function<void(const std::string &)> on_pick;
        };

        Ctx *ctx = new Ctx();
        ctx->kind = kind;
        ctx->on_pick = std::move(on_pick);

        lv_obj_t *overlay = lv_obj_create(lv_layer_top());
        ctx->overlay = overlay;
        lv_obj_set_size(overlay, lv_pct(100), lv_pct(100));
        lv_obj_set_style_bg_color(overlay, lv_color_hex(0x05070a), 0);
        lv_obj_set_style_bg_opa(overlay, 190, 0);
        lv_obj_set_style_border_width(overlay, 0, 0);
        lv_obj_set_style_radius(overlay, 0, 0);
        lv_obj_set_style_pad_all(overlay, 0, 0);
        lv_obj_add_flag(overlay, LV_OBJ_FLAG_CLICKABLE);

        lv_obj_t *card = lv_obj_create(overlay);
        lv_obj_set_size(card, lv_pct(90), lv_pct(88));
        lv_obj_center(card);
        lv_obj_set_style_bg_color(card, lv_color_hex(0xffffff), 0);
        lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(card, 14, 0);
        lv_obj_set_style_border_width(card, 1, 0);
        lv_obj_set_style_border_color(card, lv_color_hex(0xd9dee6), 0);
        lv_obj_set_style_pad_all(card, 10, 0);
        lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_style_pad_row(card, 8, 0);
        lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(card, [](lv_event_t *e) {
            lv_event_stop_bubbling(e);
        }, LV_EVENT_CLICKED, nullptr);

        lv_obj_t *head = lv_obj_create(card);
        lv_obj_remove_style_all(head);
        lv_obj_set_width(head, lv_pct(100));
        lv_obj_set_height(head, 38);
        lv_obj_set_flex_flow(head, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(head, LV_FLEX_ALIGN_START,
                              LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(head, 8, 0);
        lv_obj_t *title = lv_label_create(head);
        lv_label_set_text(title, ldesk_app_tr(kind == FilePickerKind::Images
                                                   ? "picker.addImage"
                                                   : "picker.addMedia"));
        lv_obj_set_style_text_font(title, ldesk_app_font_cjk(18), 0);
        lv_obj_set_flex_grow(title, 1);
        lv_obj_t *close = lv_button_create(head);
        lv_obj_remove_style_all(close);
        lv_obj_set_size(close, 34, 34);
        lv_obj_set_style_radius(close, 999, 0);
        lv_obj_set_style_bg_color(close, lv_color_hex(0xe9edf3), 0);
        lv_obj_set_style_bg_opa(close, LV_OPA_COVER, 0);
        lv_obj_t *x = lv_label_create(close);
        lv_label_set_text(x, "×");
        lv_obj_set_style_text_font(x, ldesk_app_font_cjk(20), 0);
        lv_obj_center(x);
        lv_obj_add_event_cb(close, [](lv_event_t *e) {
            lv_obj_delete(static_cast<lv_obj_t *>(lv_event_get_user_data(e)));
        }, LV_EVENT_CLICKED, overlay);

        lv_obj_t *explorer = lv_file_explorer_create(card);
        ctx->explorer = explorer;
        lv_obj_set_width(explorer, lv_pct(100));
        lv_obj_set_flex_grow(explorer, 1);
        lv_obj_set_style_bg_color(explorer, lv_color_hex(0xf4f6f9), 0);
        lv_obj_set_style_bg_opa(explorer, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(explorer, 8, 0);
        lv_obj_set_style_border_width(explorer, 1, 0);
        lv_obj_set_style_border_color(explorer, lv_color_hex(0xd9dee6), 0);

        std::string start = start_dir.empty() ? "/" : start_dir;
        if (start.size() < 2 || start[0] != 'S' || start[1] != ':')
        {
            start = "S:" + start;
        }
        lv_file_explorer_open_dir(explorer, start.c_str());
        lv_obj_t *file_table = lv_file_explorer_get_file_table(explorer);
        if (file_table != nullptr)
        {
            lv_obj_set_style_text_font(file_table, font(), 0);
        }
        lv_obj_t *path_label = lv_file_explorer_get_path_label(explorer);
        if (path_label != nullptr)
        {
            lv_obj_set_style_text_font(path_label, font(), 0);
            std::string pretty = start;
            if (pretty.size() > 2 && pretty[0] == 'S' && pretty[1] == ':')
            {
                pretty = pretty.substr(2);
            }
            lv_label_set_text(path_label, pretty.c_str());
        }

        lv_obj_add_event_cb(explorer, [](lv_event_t *e) {
            lv_obj_t *fe = static_cast<lv_obj_t *>(lv_event_get_target(e));
            if (fe == nullptr) return;
            lv_obj_t *path_label = lv_file_explorer_get_path_label(fe);
            const char *cur = lv_file_explorer_get_current_path(fe);
            if (path_label == nullptr || cur == nullptr) return;
            std::string pretty(cur);
            if (pretty.size() > 2 && pretty[0] == 'S' && pretty[1] == ':')
            {
                pretty = pretty.substr(2);
            }
            lv_label_set_text(path_label, pretty.c_str());
        }, LV_EVENT_READY, nullptr);

        lv_obj_add_event_cb(overlay, [](lv_event_t *e) {
            Ctx *ctx = static_cast<Ctx *>(lv_event_get_user_data(e));
            if (ctx != nullptr) delete ctx;
        }, LV_EVENT_DELETE, ctx);

        lv_obj_add_event_cb(explorer, [](lv_event_t *e) {
            Ctx *ctx = static_cast<Ctx *>(lv_event_get_user_data(e));
            if (ctx == nullptr || ctx->explorer == nullptr) return;
            const char *cur = lv_file_explorer_get_current_path(ctx->explorer);
            const char *sel = lv_file_explorer_get_selected_file_name(ctx->explorer);
            if (cur == nullptr || sel == nullptr || sel[0] == '\0') return;
            std::string path(cur);
            if (path.empty() || path.back() != '/') path += '/';
            path += sel;
            if (path.size() > 2 && path[0] == 'S' && path[1] == ':')
            {
                path = path.substr(2);
            }

            struct stat st = {};
            if (stat(path.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) return;
            std::string ext;
            const size_t dot = path.find_last_of('.');
            if (dot != std::string::npos) ext = path.substr(dot + 1);
            for (char &c : ext) c = (char)tolower((unsigned char)c);

            bool ok = false;
            if (ctx->kind == FilePickerKind::Images)
            {
                ok = ext == "jpg" || ext == "jpeg" || ext == "png" ||
                     ext == "bmp" || ext == "webp";
            }
            else
            {
                ok = ext == "mp3" || ext == "flac" || ext == "wav" ||
                     ext == "ogg" || ext == "m4a" || ext == "aac" ||
                     ext == "opus" || ext == "wma" || ext == "mp4" ||
                     ext == "mkv" || ext == "avi" || ext == "mov" ||
                     ext == "webm" || ext == "ts" || ext == "m4v" ||
                     ext == "flv";
            }
            if (!ok) return;

            auto callback = ctx->on_pick;
            lv_obj_t *overlay = ctx->overlay;
            lv_obj_delete(overlay);
            if (callback) callback(path);
        }, LV_EVENT_VALUE_CHANGED, ctx);

        lv_obj_add_event_cb(overlay, [](lv_event_t *e) {
            if (lv_event_get_target(e) == lv_event_get_current_target(e))
            {
                lv_obj_delete(static_cast<lv_obj_t *>(lv_event_get_user_data(e)));
            }
        }, LV_EVENT_CLICKED, overlay);
    }
};

} /* namespace ldesk */

#endif /* LDESK_FILE_PICKER_H */
