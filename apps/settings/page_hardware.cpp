#include "settings_internal.h"

#include <algorithm>

namespace lds
{

float clampf(float v, float lo, float hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

int percent_i(float v)
{
    return (int)clampf(v, 0.0f, 100.0f);
}

int max_cpu_freq()
{
    int result = 0;
    for (int i = 0; i < g.sys.cpu_count; i++)
    {
        if ((int)g.sys.cpu_freq_mhz[i] > result) result = (int)g.sys.cpu_freq_mhz[i];
    }
    return result;
}

int max_temp_limit()
{
    int result = 0;
    for (int i = 0; i < g.sys.temp_count; i++)
    {
        if (g.sys.temps[i].limit_c > result) result = g.sys.temps[i].limit_c;
    }
    return result;
}

int max_temp_value()
{
    int result = -1000;
    for (int i = 0; i < g.sys.temp_count; i++)
    {
        if (g.sys.temps[i].temp_c > result) result = g.sys.temps[i].temp_c;
    }
    return result == -1000 ? 0 : result;
}

const ldesk_storage_t *root_storage()
{
    for (int i = 0; i < g.sys.storage_count; i++)
    {
        if (strcmp(g.sys.storage[i].mount, "/") == 0)
        {
            return &g.sys.storage[i];
        }
    }
    return g.sys.storage_count > 0 ? &g.sys.storage[0] : nullptr;
}

std::string usage_text(const ldesk_storage_t &s)
{
    if (!s.used_valid || s.total_bytes == 0)
    {
        return "—";
    }
    return F("%.1f / %.1f GB", (double)s.used_bytes / (1024.0 * 1024.0 * 1024.0),
             (double)s.total_bytes / (1024.0 * 1024.0 * 1024.0));
}

std::string freq_ghz(int mhz)
{
    return mhz > 0 ? F("%.2f GHz", (double)mhz / 1000.0) : std::string();
}

std::string temp_sub_text()
{
    if (g.sys.temp_count == 0) return T("settings.hardware.noTemps");
    const int limit = max_temp_limit();
    if (limit > 0)
    {
        return F("%s · %s %d°C", T("settings.hardware.hottest"),
                 T("settings.hardware.limit"), limit);
    }
    return T("settings.hardware.hottest");
}

void add_binding(BindKind kind, int index, lv_obj_t *label_obj, lv_obj_t *bar_obj)
{
    g.bindings.push_back({kind, index, label_obj, bar_obj});
}

lv_obj_t *more_hint(lv_obj_t *parent, const char *text)
{
    lv_obj_t *hint = box(parent);
    flex_row(hint, 2);
    label(hint, text, font_tiny(), col_dim());
    icon_img(hint, dim_icon(&ic_chevronRight_10_dim_dark,
                            &ic_chevronRight_10_dim_light));
    return hint;
}

lv_obj_t *metric_card(lv_obj_t *parent, Detail detail, const char *title,
                      const std::string &value, const char *unit,
                      const std::string &sub, const char *hint,
                      BindKind kind, bool warm, int bar_value, int bar_max)
{
    lv_obj_t *card_obj = lv_button_create(parent);
    lv_obj_remove_style_all(card_obj);
    lv_obj_add_flag(card_obj, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_flex_grow(card_obj, 1);
    lv_obj_set_height(card_obj, g.compact ? 112 : (g.portrait ? 106 : 90));
    lv_obj_set_style_bg_color(card_obj, C(col_surface()), 0);
    lv_obj_set_style_bg_opa(card_obj, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(card_obj, 1, 0);
    lv_obj_set_style_border_color(card_obj, C(col_border()), 0);
    lv_obj_set_style_radius(card_obj, theme()->radius, 0);
    lv_obj_set_style_pad_left(card_obj, 14, 0);
    lv_obj_set_style_pad_right(card_obj, 14, 0);
    lv_obj_set_style_pad_top(card_obj, 6, 0);
    lv_obj_set_style_pad_bottom(card_obj, 6, 0);
    flex_col(card_obj, 0);

    lv_obj_t *head = box(card_obj);
    lv_obj_set_width(head, lv_pct(100));
    flex_row(head, 6);
    lv_obj_t *name = section_label(head, title);
    lv_obj_set_flex_grow(name, 1);
    more_hint(head, hint);

    lv_obj_t *value_row = box(card_obj);
    lv_obj_set_width(value_row, lv_pct(100));
    lv_obj_set_style_pad_top(value_row, 2, 0);
    flex_row(value_row, 2);
    lv_obj_set_flex_align(value_row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END,
                          LV_FLEX_ALIGN_END);
    lv_obj_t *value_label = label(value_row, value.c_str(), font_num_large(),
                                  warm ? col_warning() : col_text());
    if (value != "—")
    {
        lv_obj_t *unit_label = label(value_row, unit, font_tiny(), col_dim());
        lv_obj_set_style_pad_bottom(unit_label, 3, 0);
    }

    lv_obj_t *sub_label = label(card_obj, sub.c_str(), font_small(), col_dim());
    lv_obj_set_width(sub_label, lv_pct(100));
    lv_label_set_long_mode(sub_label, LV_LABEL_LONG_DOT);
    lv_obj_set_style_pad_top(sub_label, 2, 0);

    lv_obj_t *bar_obj = bar(card_obj, bar_value,
                            bar_max > 0 ? bar_max : 100,
                            warm ? col_warning() : col_accent());
    lv_obj_add_flag(bar_obj, LV_OBJ_FLAG_FLOATING);
    lv_obj_set_size(bar_obj, lv_pct(100), 3);
    lv_obj_align(bar_obj, LV_ALIGN_BOTTOM_MID, 0, 0);
    style_bar(bar_obj, warm ? col_warning() : col_accent());
    lv_obj_set_height(bar_obj, 3);

    add_binding(kind, 0, value_label, bar_obj);
    lv_obj_add_event_cb(card_obj, [](lv_event_t *e) {
        g.detail = (Detail)(intptr_t)lv_event_get_user_data(e);
        rebuild_all();
    }, LV_EVENT_CLICKED, (void *)(intptr_t)detail);
    return card_obj;
}

void memory_card(lv_obj_t *parent)
{
    const uint64_t ram_total = g.sys.mem_total_kb;
    const uint64_t ram_used = g.sys.mem_total_kb > g.sys.mem_available_kb
                                  ? g.sys.mem_total_kb - g.sys.mem_available_kb
                                  : 0;
    const uint64_t swap_total = g.sys.swap_total_kb;
    const uint64_t swap_used = g.sys.swap_used_kb;
    const uint64_t pool_total = ram_total + swap_total;
    const uint64_t pool_used = ram_used + swap_used;
    const int ram_pct = pool_total ? (int)((double)ram_used * 100.0 / (double)pool_total) : 0;
    const int swap_pct = pool_total ? (int)((double)swap_used * 100.0 / (double)pool_total) : 0;

    lv_obj_t *mem = card(parent);
    lv_obj_set_flex_grow(mem, 1);
    lv_obj_set_height(mem, g.compact ? 128 : 115);
    lv_obj_set_style_pad_left(mem, 15, 0);
    lv_obj_set_style_pad_right(mem, 15, 0);
    lv_obj_set_style_pad_top(mem, 11, 0);
    lv_obj_set_style_pad_bottom(mem, 12, 0);
    flex_col(mem, 7);

    lv_obj_t *top = box(mem);
    lv_obj_set_width(top, lv_pct(100));
    flex_row(top, 7);
    icon_img(top, dim_icon(&ic_memory_14_dim_dark, &ic_memory_14_dim_light));
    label(top, T("settings.hardware.mem"), font_small(), col_dim());
    lv_obj_t *tag = pill(top, swap_total > 0 ? "RAM + Swap" : "RAM",
                         col_surface2(), col_dim(), 15);
    lv_obj_set_style_pad_left(tag, 5, 0);
    lv_obj_set_style_pad_right(tag, 5, 0);
    lv_obj_set_flex_grow(tag, 0);
    lv_obj_t *spacer = box(top);
    lv_obj_set_flex_grow(spacer, 1);
    lv_obj_t *pool_label = label(top,
        F("%.1f / %.1f GB", (double)pool_used / 1048576.0,
          (double)pool_total / 1048576.0).c_str(),
        font_mono_small(), col_dim());
    add_binding(BindKind::MemPoolLabel, 0, pool_label, nullptr);

    lv_obj_t *track = box(mem);
    lv_obj_set_width(track, lv_pct(100));
    lv_obj_set_height(track, 5);
    lv_obj_set_style_bg_color(track, C(col_surface2()), 0);
    lv_obj_set_style_bg_opa(track, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(track, 5, 0);
    lv_obj_set_style_clip_corner(track, true, 0);
    flex_row(track, 0);
    lv_obj_t *ram_seg = segment(track, col_accent(), ram_pct);
    lv_obj_set_style_radius(ram_seg, 0, 0);
    add_binding(BindKind::MemRamSeg, 0, nullptr, ram_seg);
    if (swap_total > 0)
    {
        lv_obj_t *swap_seg = segment(track, col_warning(), swap_pct);
        lv_obj_set_style_radius(swap_seg, 0, 0);
        add_binding(BindKind::MemSwapSeg, 0, nullptr, swap_seg);
    }

    lv_obj_t *legend = box(mem);
    lv_obj_set_width(legend, lv_pct(100));
    flex_row(legend, 8);
    lv_obj_t *ram_dot = box(legend);
    lv_obj_set_size(ram_dot, 4, 4);
    lv_obj_set_style_radius(ram_dot, 999, 0);
    lv_obj_set_style_bg_color(ram_dot, C(col_accent()), 0);
    lv_obj_set_style_bg_opa(ram_dot, LV_OPA_COVER, 0);
    lv_obj_t *ram_label = label(legend,
        F("RAM %.1f / %.1f", (double)ram_used / 1048576.0,
          (double)ram_total / 1048576.0).c_str(),
        font_mono_small(), col_dim());
    lv_obj_set_flex_grow(ram_label, 1);
    add_binding(BindKind::MemRamLabel, 0, ram_label, nullptr);
    lv_obj_t *swap_dot = box(legend);
    lv_obj_set_size(swap_dot, 4, 4);
    lv_obj_set_style_radius(swap_dot, 999, 0);
    lv_obj_set_style_bg_color(swap_dot, C(col_warning()), 0);
    lv_obj_set_style_bg_opa(swap_dot, LV_OPA_COVER, 0);
    lv_obj_t *swap_label = label(legend,
        swap_total > 0
            ? F("Swap %.1f / %.1f", (double)swap_used / 1048576.0,
                (double)swap_total / 1048576.0).c_str()
            : T("settings.hardware.swapOff"),
        font_mono_small(), col_dim());
    add_binding(BindKind::MemSwapLabel, 0, swap_label, nullptr);

    lv_obj_t *sub = box(mem);
    lv_obj_set_width(sub, lv_pct(100));
    flex_row(sub, 8);
    lv_obj_t *cached = label(sub,
        F("%s %.1f GB", T("settings.hardware.cached"),
          (double)g.sys.mem_cached_kb / 1048576.0).c_str(),
        font_tiny(), col_dim());
    lv_obj_set_flex_grow(cached, 1);
    add_binding(BindKind::MemCachedLabel, 0, cached, nullptr);
    lv_obj_t *free_label = label(sub,
        F("%s %.1f GB", T("settings.hardware.free"),
          (double)g.sys.mem_available_kb / 1048576.0).c_str(),
        font_tiny(), col_dim());
    add_binding(BindKind::MemFreeLabel, 0, free_label, nullptr);
}

lv_obj_t *all_storage_button(lv_obj_t *parent)
{
    lv_obj_t *btn = lv_button_create(parent);
    lv_obj_remove_style_all(btn);
    lv_obj_add_flag(btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_height(btn, 20);
    flex_row(btn, 2);
    lv_obj_t *text = label(btn, T("settings.hardware.allStorage"),
                           font_tiny(), col_accent());
    lv_obj_set_style_text_letter_space(text, 0, 0);
    icon_img(btn, accent_icon(&ic_chevronRight_10_accent_dark,
                              &ic_chevronRight_10_accent_light));
    lv_obj_add_event_cb(btn, [](lv_event_t *) {
        g.detail = Detail::Storage;
        rebuild_all();
    }, LV_EVENT_CLICKED, nullptr);
    return btn;
}

void storage_card(lv_obj_t *parent, const ldesk_storage_t *s)
{
    lv_obj_t *storage = card(parent);
    lv_obj_set_flex_grow(storage, 1);
    lv_obj_set_height(storage, g.compact ? 128 : 115);
    lv_obj_set_style_pad_left(storage, 15, 0);
    lv_obj_set_style_pad_right(storage, 15, 0);
    lv_obj_set_style_pad_top(storage, 10, 0);
    lv_obj_set_style_pad_bottom(storage, 9, 0);
    flex_col(storage, 6);

    lv_obj_t *head = box(storage);
    lv_obj_set_width(head, lv_pct(100));
    flex_row(head, 6);
    lv_obj_t *title = section_label(head, T("settings.hardware.storage"));
    lv_obj_set_flex_grow(title, 1);
    all_storage_button(head);

    if (s == nullptr)
    {
        label(storage, T("settings.hardware.noStorage"), font_tiny(), col_warning());
        return;
    }

    lv_obj_t *root = box(storage);
    lv_obj_set_width(root, lv_pct(100));
    flex_row(root, 6);
    lv_obj_t *kind = pill(root, s->kind[0] ? s->kind : "BLK", col_surface2(),
                          col_dim(), 15);
    lv_obj_set_style_pad_left(kind, 5, 0);
    lv_obj_set_style_pad_right(kind, 5, 0);
    lv_obj_t *name = label(root, s->name[0] ? s->name : s->dev, font_tiny(), col_text());
    lv_obj_set_flex_grow(name, 1);
    lv_obj_set_width(name, 1);
    lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);
    label(root, usage_text(*s).c_str(), font_mono_small(), col_dim());

    const std::string mount = s->mount[0] ? s->mount : T("settings.hardware.unmounted");
    lv_obj_t *sub = label(storage,
        F("%s · %s · %s", s->dev, mount.c_str(), s->fs[0] ? s->fs : "—").c_str(),
        font_mono_small(), col_dim());
    lv_obj_set_width(sub, lv_pct(100));
    lv_label_set_long_mode(sub, LV_LABEL_LONG_DOT);

    lv_obj_t *bar_obj = bar(storage,
        percent_i(s->total_bytes ? (float)s->used_bytes * 100.0f / (float)s->total_bytes : 0),
        100, col_accent());
    lv_obj_set_style_pad_top(bar_obj, 1, 0);
    lv_obj_set_height(bar_obj, 3);
    style_bar(bar_obj, col_accent());
    lv_obj_set_height(bar_obj, 3);
}

void render_hardware()
{
    if (!sys_ready())
    {
        label(card(g.page), T("settings.common.loading"), font_body(), col_dim());
        return;
    }
    lv_obj_t *grid = box(g.page);
    lv_obj_set_width(grid, lv_pct(100));
    flex_col(grid, 12);

    const int cpu_freq = max_cpu_freq();
    std::string cpu_sub = g.sys.cpu_count > 0
        ? F("%d %s%s", g.sys.cpu_count, T("settings.hardware.cores"),
            cpu_freq > 0 ? (" · " + freq_ghz(cpu_freq)).c_str() : "")
        : "—";
    std::string gpu_sub;
    const bool gpu_name_real = g.sys.gpu_name[0] != '\0' &&
                               strcmp(g.sys.gpu_name, "GPU") != 0;
    if (gpu_name_real && g.sys.gpu_freq_mhz > 0)
        gpu_sub = F("%s · %s", g.sys.gpu_name, freq_ghz(g.sys.gpu_freq_mhz).c_str());
    else if (gpu_name_real) gpu_sub = g.sys.gpu_name;
    else if (g.sys.gpu_freq_mhz > 0) gpu_sub = freq_ghz(g.sys.gpu_freq_mhz);
    else gpu_sub = "—";
    std::string npu_sub;
    const bool npu_name_real = g.sys.npu_name[0] != '\0' &&
                               strcmp(g.sys.npu_name, "NPU") != 0;
    if (npu_name_real && g.sys.npu_freq_mhz > 0)
        npu_sub = F("%s · %s", g.sys.npu_name, freq_ghz(g.sys.npu_freq_mhz).c_str());
    else if (npu_name_real) npu_sub = g.sys.npu_name;
    else if (g.sys.npu_freq_mhz > 0) npu_sub = freq_ghz(g.sys.npu_freq_mhz);
    else npu_sub = "—";

    struct MetricSpec
    {
        Detail detail;
        const char *title;
        std::string value;
        const char *unit;
        std::string sub;
        const char *hint;
        BindKind kind;
        bool warm;
        int bar_value;
        int bar_max;
    };
    const std::vector<MetricSpec> specs = {
        {Detail::Cpu, T("settings.hardware.cpu"),
         g.sys.cpu_count > 0 ? F("%.0f", g.sys.cpu_total) : "—", "%",
         cpu_sub, T("settings.hardware.perCore"), BindKind::CpuTotal, false,
         percent_i(g.sys.cpu_total), 100},
        {Detail::Gpu, T("settings.hardware.gpu"),
         g.sys.gpu_valid ? F("%.0f", g.sys.gpu_usage) : "—", "%",
         gpu_sub, T("settings.hardware.details"), BindKind::GpuTotal, false,
         g.sys.gpu_valid ? percent_i(g.sys.gpu_usage) : 0, 100},
        {Detail::Npu, T("settings.hardware.npu"),
         g.sys.npu_valid ? F("%.0f", g.sys.npu_total) : "—", "%",
         npu_sub, g.sys.npu_per_core ? T("settings.hardware.perCore")
                                     : T("settings.hardware.details"),
         BindKind::NpuTotal, false,
         g.sys.npu_valid ? percent_i(g.sys.npu_total) : 0, 100},
        {Detail::Temp, T("settings.hardware.temp"),
         g.sys.temp_count > 0 ? F("%d", max_temp_value()) : "—", "°C",
         temp_sub_text(), T("settings.hardware.sensors"), BindKind::TempTotal,
         true, g.sys.temp_count > 0 ? max_temp_value() : 0,
         max_temp_limit() > 0 ? max_temp_limit() : 100},
    };

    const int per_row = g.portrait ? 1 : 2;
    for (size_t i = 0; i < specs.size(); i += per_row)
    {
        lv_obj_t *line = box(grid);
        lv_obj_set_width(line, lv_pct(100));
        flex_row(line, 12);
        for (int j = 0; j < per_row && i + (size_t)j < specs.size(); j++)
        {
            const MetricSpec &s = specs[i + (size_t)j];
            metric_card(line, s.detail, s.title, s.value, s.unit, s.sub, s.hint,
                        s.kind, s.warm, s.bar_value, s.bar_max);
        }
    }

    if (g.portrait)
    {
        lv_obj_t *mem_line = box(g.page);
        lv_obj_set_width(mem_line, lv_pct(100));
        flex_row(mem_line, 0);
        memory_card(mem_line);

        lv_obj_t *storage_line = box(g.page);
        lv_obj_set_width(storage_line, lv_pct(100));
        flex_row(storage_line, 0);
        storage_card(storage_line, root_storage());
    }
    else
    {
        lv_obj_t *lower = box(g.page);
        lv_obj_set_width(lower, lv_pct(100));
        flex_row(lower, 12);
        memory_card(lower);
        storage_card(lower, root_storage());
    }

    lv_obj_t *note = label(g.page, T("settings.hardware.note"), font_tiny(), col_dim());
    lv_obj_set_width(note, lv_pct(100));
    lv_label_set_long_mode(note, LV_LABEL_LONG_WRAP);
}

/* ------------------------------------------------------------- details */

void detail_back(lv_event_t *)
{
    g.detail = Detail::None;
    rebuild_all();
}

lv_obj_t *back_chip(lv_obj_t *parent)
{
    lv_obj_t *btn = lv_button_create(parent);
    lv_obj_remove_style_all(btn);
    lv_obj_add_flag(btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_height(btn, 26);
    lv_obj_set_style_bg_color(btn, C(col_surface()), 0);
    lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(btn, 1, 0);
    lv_obj_set_style_border_color(btn, C(col_border()), 0);
    lv_obj_set_style_radius(btn, 7, 0);
    lv_obj_set_style_pad_left(btn, 9, 0);
    lv_obj_set_style_pad_right(btn, 9, 0);
    flex_row(btn, 5);
    icon_img(btn, dim_icon(&ic_chevronLeft_12_dim_dark, &ic_chevronLeft_12_dim_light));
    label(btn, T("settings.hardware.back"), font_tiny(), col_dim());
    lv_obj_add_event_cb(btn, detail_back, LV_EVENT_CLICKED, nullptr);
    return btn;
}

lv_obj_t *total_card(lv_obj_t *parent, const char *label_text, const std::string &value,
                     const char *unit, const std::string &sub, BindKind kind,
                     int bar_value, int bar_max, bool warm)
{
    lv_obj_t *card_obj = card(parent);
    lv_obj_set_style_pad_left(card_obj, 16, 0);
    lv_obj_set_style_pad_right(card_obj, 16, 0);
    lv_obj_set_style_pad_top(card_obj, 11, 0);
    lv_obj_set_style_pad_bottom(card_obj, 12, 0);
    flex_col(card_obj, 4);
    section_label(card_obj, label_text);
    lv_obj_t *value_row = box(card_obj);
    flex_row(value_row, 2);
    lv_obj_set_flex_align(value_row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END,
                          LV_FLEX_ALIGN_END);
    lv_obj_t *value_label = label(value_row, value.c_str(), font_num_large(),
                                  warm ? col_warning() : col_text());
    if (value != "—")
    {
        lv_obj_t *unit_label = label(value_row, unit, font_tiny(), col_dim());
        lv_obj_set_style_pad_bottom(unit_label, 3, 0);
    }
    label(card_obj, sub.c_str(), font_tiny(), col_dim());
    lv_obj_t *bar_obj = bar(card_obj, bar_value, bar_max,
                            warm ? col_warning() : col_accent());
    add_binding(kind, 0, value_label, bar_obj);
    return card_obj;
}

lv_obj_t *core_row(lv_obj_t *parent, int index, bool cpu)
{
    lv_obj_t *row = box(parent);
    lv_obj_set_width(row, lv_pct(100));
    lv_obj_set_height(row, 31);
    lv_obj_set_style_border_width(row, 1, 0);
    lv_obj_set_style_border_side(row, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_color(row, C(col_border()), 0);
    lv_obj_set_style_border_opa(row, LV_OPA_60, 0);
    flex_row(row, 6);
    lv_obj_t *name = label(row, F("C%d", index).c_str(), font_mono(), col_text());
    lv_obj_set_width(name, 24);
    const unsigned freq = cpu ? (index < g.sys.cpu_count ? g.sys.cpu_freq_mhz[index] : 0)
                              : (index < g.sys.npu_cores ? g.sys.npu_freq_mhz : 0);
    lv_obj_t *freq_label = label(row, freq > 0 ? F("%u MHz", freq).c_str() : "—",
                                 font_mono_small(), col_dim());
    lv_obj_set_width(freq_label, 64);
    lv_obj_t *bar_obj = bar(row, 0, 100, col_accent());
    lv_obj_set_flex_grow(bar_obj, 1);
    lv_obj_set_width(bar_obj, 1);
    lv_obj_t *pct = label(row, "—", font_mono_small(), col_dim());
    lv_obj_set_width(pct, 38);
    lv_obj_set_style_text_align(pct, LV_TEXT_ALIGN_RIGHT, 0);
    add_binding(cpu ? BindKind::CpuCore : BindKind::NpuCore, index, pct, bar_obj);
    return row;
}

void core_grid(lv_obj_t *parent, bool cpu)
{
    const int count = cpu ? g.sys.cpu_count : g.sys.npu_cores;
    lv_obj_t *c = card(parent);
    lv_obj_set_style_pad_left(c, 16, 0);
    lv_obj_set_style_pad_right(c, 16, 0);
    lv_obj_set_style_pad_top(c, 8, 0);
    lv_obj_set_style_pad_bottom(c, 6, 0);
    lv_obj_t *cols = box(c);
    lv_obj_set_width(cols, lv_pct(100));
    flex_row(cols, 18);
    lv_obj_t *left = box(cols);
    lv_obj_set_flex_grow(left, 1);
    lv_obj_set_width(left, 1);
    flex_col(left, 0);
    lv_obj_t *right = box(cols);
    lv_obj_set_flex_grow(right, 1);
    lv_obj_set_width(right, 1);
    flex_col(right, 0);
    for (int i = 0; i < count; i++)
    {
        core_row(i < (count + 1) / 2 ? left : right, i, cpu);
    }
}

void render_hardware_detail()
{
    back_chip(g.page);
    if (!sys_ready())
    {
        label(card(g.page), T("settings.common.loading"), font_body(), col_dim());
        return;
    }

    if (g.detail == Detail::Cpu)
    {
        total_card(g.page, T("settings.hardware.total"),
                   g.sys.cpu_count > 0 ? F("%.0f", g.sys.cpu_total) : "—", "%",
                   g.sys.cpu_count > 0
                       ? F("%d %s%s", g.sys.cpu_count, T("settings.hardware.coresOnline"),
                           max_cpu_freq() > 0 ? (" · " + freq_ghz(max_cpu_freq())).c_str() : "")
                       : "—",
                   BindKind::CpuTotal, percent_i(g.sys.cpu_total), 100, false);
        core_grid(g.page, true);
        label(g.page, T("settings.hardware.note"), font_tiny(), col_dim());
    }
    else if (g.detail == Detail::Gpu)
    {
        total_card(g.page, T("settings.hardware.total"),
                   g.sys.gpu_valid ? F("%.0f", g.sys.gpu_usage) : "—", "%",
                   g.sys.gpu_name[0] ? g.sys.gpu_name : "—",
                   BindKind::GpuTotal, g.sys.gpu_valid ? percent_i(g.sys.gpu_usage) : 0,
                   100, false);
        label(g.page, T("settings.hardware.gpuNote"), font_tiny(), col_dim());
    }
    else if (g.detail == Detail::Npu)
    {
        total_card(g.page, T("settings.hardware.total"),
                   g.sys.npu_valid ? F("%.0f", g.sys.npu_total) : "—", "%",
                   g.sys.npu_name[0] ? g.sys.npu_name : "—",
                   BindKind::NpuTotal, g.sys.npu_valid ? percent_i(g.sys.npu_total) : 0,
                   100, false);
        if (g.sys.npu_per_core) core_grid(g.page, false);
        label(g.page, T("settings.hardware.npuNote"), font_tiny(), col_dim());
    }
    else if (g.detail == Detail::Temp)
    {
        const int limit = max_temp_limit();
        if (g.sys.temp_count == 0)
        {
            lv_obj_t *c = card(g.page);
            label(c, T("settings.hardware.noTemps"), font_small(), col_dim());
        }
        else
        {
            total_card(g.page, T("settings.hardware.maxTemp"),
                       F("%d", max_temp_value()), "°C", temp_sub_text(),
                       BindKind::TempTotal, max_temp_value(),
                       limit > 0 ? limit : 100, true);
            lv_obj_t *c = card(g.page);
            lv_obj_set_style_pad_left(c, 16, 0);
            lv_obj_set_style_pad_right(c, 16, 0);
            lv_obj_set_style_pad_top(c, 8, 0);
            lv_obj_set_style_pad_bottom(c, 6, 0);
            lv_obj_t *cols = box(c);
            lv_obj_set_width(cols, lv_pct(100));
            flex_row(cols, 18);
            lv_obj_t *left = box(cols);
            lv_obj_set_flex_grow(left, 1);
            lv_obj_set_width(left, 1);
            flex_col(left, 0);
            lv_obj_t *right = box(cols);
            lv_obj_set_flex_grow(right, 1);
            lv_obj_set_width(right, 1);
            flex_col(right, 0);
            for (int i = 0; i < g.sys.temp_count; i++)
            {
                lv_obj_t *row = box(i < (g.sys.temp_count + 1) / 2 ? left : right);
                lv_obj_set_width(row, lv_pct(100));
                lv_obj_set_height(row, 34);
                lv_obj_set_style_border_width(row, 1, 0);
                lv_obj_set_style_border_side(row, LV_BORDER_SIDE_BOTTOM, 0);
                lv_obj_set_style_border_color(row, C(col_border()), 0);
                lv_obj_set_style_border_opa(row, LV_OPA_60, 0);
                flex_row(row, 6);
                lv_obj_t *name = label(row, g.sys.temps[i].name, font_mono_small(),
                                       col_text());
                lv_obj_set_width(name, 52);
                lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);
                const int zone_limit = g.sys.temps[i].limit_c;
                lv_obj_t *lim = label(row,
                    zone_limit > 0 ? F("%d°C", zone_limit).c_str() : "—",
                    font_mono_small(), col_dim());
                lv_obj_set_width(lim, 36);
                lv_obj_t *bar_obj = bar(row, g.sys.temps[i].temp_c,
                                        zone_limit > 0 ? zone_limit : 100,
                                        g.sys.temps[i].temp_c >= 75 ? col_warning()
                                                                    : col_accent());
                lv_obj_set_flex_grow(bar_obj, 1);
                lv_obj_set_width(bar_obj, 1);
                lv_obj_t *pct = label(row, F("%d°C", g.sys.temps[i].temp_c).c_str(),
                                      font_mono_small(),
                                      g.sys.temps[i].temp_c >= 75 ? col_warning()
                                                                  : col_dim());
                lv_obj_set_width(pct, 42);
                lv_obj_set_style_text_align(pct, LV_TEXT_ALIGN_RIGHT, 0);
                add_binding(BindKind::TempZone, i, pct, bar_obj);
            }
        }
        label(g.page, T("settings.hardware.tempNote"), font_tiny(), col_dim());
    }
    else
    {
        lv_obj_t *c = card(g.page);
        lv_obj_set_style_pad_left(c, 16, 0);
        lv_obj_set_style_pad_right(c, 16, 0);
        lv_obj_set_style_pad_top(c, 3, 0);
        lv_obj_set_style_pad_bottom(c, 3, 0);
        if (g.sys.storage_count == 0)
        {
            label(c, T("settings.hardware.noStorage"), font_small(), col_dim());
        }
        else
        {
            for (int i = 0; i < g.sys.storage_count; i++)
            {
                const ldesk_storage_t &s = g.sys.storage[i];
                lv_obj_t *row = box(c);
                lv_obj_set_width(row, lv_pct(100));
                lv_obj_set_style_pad_top(row, 9, 0);
                lv_obj_set_style_pad_bottom(row, 10, 0);
                lv_obj_set_style_border_width(row, 1, 0);
                lv_obj_set_style_border_side(row, LV_BORDER_SIDE_BOTTOM, 0);
                lv_obj_set_style_border_color(row, C(col_border()), 0);
                lv_obj_set_style_border_opa(row, LV_OPA_60, 0);
                flex_col(row, 4);

                lv_obj_t *top = box(row);
                lv_obj_set_width(top, lv_pct(100));
                flex_row(top, 8);
                lv_obj_t *badge = box(top);
                lv_obj_set_size(badge, 30, 30);
                lv_obj_set_style_bg_color(badge, C(col_surface2()), 0);
                lv_obj_set_style_bg_opa(badge, LV_OPA_COVER, 0);
                lv_obj_set_style_radius(badge, 8, 0);
                lv_obj_t *kind = label(badge, s.kind[0] ? s.kind : "BLK",
                                       font_mono_small(), col_dim());
                lv_obj_center(kind);

                lv_obj_t *info = box(top);
                lv_obj_set_flex_grow(info, 1);
                lv_obj_set_width(info, 1);
                flex_col(info, 1);
                lv_obj_t *name = label(info, s.name[0] ? s.name : s.dev,
                                       font_small(), col_text());
                lv_obj_set_width(name, lv_pct(100));
                lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);
                const std::string mount = s.mount[0] ? s.mount
                                                     : T("settings.hardware.unmounted");
                lv_obj_t *path = label(info,
                    F("%s · %s · %s", s.dev, mount.c_str(),
                      s.fs[0] ? s.fs : "—").c_str(),
                    font_mono_small(), col_dim());
                lv_obj_set_width(path, lv_pct(100));
                lv_label_set_long_mode(path, LV_LABEL_LONG_DOT);

                lv_obj_t *usage = label(top, usage_text(s).c_str(),
                                        font_mono_small(), col_dim());
                lv_obj_set_style_pad_top(usage, 2, 0);

                lv_obj_t *bar_obj = bar(row,
                    percent_i(s.total_bytes ? (float)s.used_bytes * 100.0f /
                                                  (float)s.total_bytes : 0),
                    100, col_accent());
                lv_obj_set_height(bar_obj, 3);
                style_bar(bar_obj, col_accent());
                lv_obj_set_height(bar_obj, 3);
            }
        }
        label(g.page, T("settings.hardware.storageNote"), font_tiny(), col_dim());
    }
}

void refresh_hw_apply();

/**
 * @brief 后台读取系统信息后刷新硬件页
 */
void refresh_hw()
{
    if (g.current != Page::Hardware) return;
    sys_load_async(refresh_hw_apply);
}

/**
 * @brief 用已加载的系统信息刷新硬件页的实时数据
 */
void refresh_hw_apply()
{
    if (g.current != Page::Hardware) return;
    const uint64_t ram_total = g.sys.mem_total_kb;
    const uint64_t ram_used = g.sys.mem_total_kb > g.sys.mem_available_kb
                                  ? g.sys.mem_total_kb - g.sys.mem_available_kb
                                  : 0;
    const uint64_t swap_total = g.sys.swap_total_kb;
    const uint64_t swap_used = g.sys.swap_used_kb;
    const uint64_t pool_total = ram_total + swap_total;
    const uint64_t pool_used = ram_used + swap_used;
    const int ram_pct = pool_total ? (int)((double)ram_used * 100.0 / (double)pool_total) : 0;
    const int swap_pct = pool_total ? (int)((double)swap_used * 100.0 / (double)pool_total) : 0;

    for (const Binding &b : g.bindings)
    {
        switch (b.kind)
        {
            case BindKind::CpuTotal:
                set_label(b.label, g.sys.cpu_count > 0 ? F("%.0f", g.sys.cpu_total) : "—");
                if (b.bar) lv_bar_set_value(b.bar, percent_i(g.sys.cpu_total), LV_ANIM_OFF);
                break;
            case BindKind::GpuTotal:
                set_label(b.label, g.sys.gpu_valid ? F("%.0f", g.sys.gpu_usage) : "—");
                if (b.bar) lv_bar_set_value(b.bar, g.sys.gpu_valid ? percent_i(g.sys.gpu_usage) : 0, LV_ANIM_OFF);
                break;
            case BindKind::NpuTotal:
                set_label(b.label, g.sys.npu_valid ? F("%.0f", g.sys.npu_total) : "—");
                if (b.bar) lv_bar_set_value(b.bar, g.sys.npu_valid ? percent_i(g.sys.npu_total) : 0, LV_ANIM_OFF);
                break;
            case BindKind::TempTotal:
                set_label(b.label, g.sys.temp_count ? F("%d", max_temp_value()) : "—");
                if (b.bar) lv_bar_set_value(b.bar, g.sys.temp_count ? max_temp_value() : 0, LV_ANIM_OFF);
                break;
            case BindKind::CpuCore:
                if (b.index < g.sys.cpu_count)
                {
                    set_label(b.label, F("%.0f%%", g.sys.cpu_usage[b.index]));
                    if (b.bar) lv_bar_set_value(b.bar, percent_i(g.sys.cpu_usage[b.index]), LV_ANIM_OFF);
                }
                break;
            case BindKind::NpuCore:
                if (b.index < g.sys.npu_cores)
                {
                    set_label(b.label, F("%.0f%%", g.sys.npu_usage[b.index]));
                    if (b.bar) lv_bar_set_value(b.bar, percent_i(g.sys.npu_usage[b.index]), LV_ANIM_OFF);
                }
                break;
            case BindKind::TempZone:
                if (b.index < g.sys.temp_count)
                {
                    set_label(b.label, F("%d°C", g.sys.temps[b.index].temp_c));
                    if (b.bar) lv_bar_set_value(b.bar, g.sys.temps[b.index].temp_c, LV_ANIM_OFF);
                }
                break;
            case BindKind::MemPoolLabel:
                set_label(b.label, F("%.1f / %.1f GB", (double)pool_used / 1048576.0,
                                     (double)pool_total / 1048576.0));
                break;
            case BindKind::MemRamLabel:
                set_label(b.label, F("RAM %.1f / %.1f", (double)ram_used / 1048576.0,
                                     (double)ram_total / 1048576.0));
                break;
            case BindKind::MemSwapLabel:
                set_label(b.label, swap_total ? F("Swap %.1f / %.1f",
                                                 (double)swap_used / 1048576.0,
                                                 (double)swap_total / 1048576.0)
                                              : T("settings.hardware.swapOff"));
                break;
            case BindKind::MemCachedLabel:
                set_label(b.label, F("%s %.1f GB", T("settings.hardware.cached"),
                                     (double)g.sys.mem_cached_kb / 1048576.0));
                break;
            case BindKind::MemFreeLabel:
                set_label(b.label, F("%s %.1f GB", T("settings.hardware.free"),
                                     (double)g.sys.mem_available_kb / 1048576.0));
                break;
            case BindKind::MemRamSeg:
                if (b.bar) lv_obj_set_width(b.bar, lv_pct(ram_pct));
                break;
            case BindKind::MemSwapSeg:
                if (b.bar) lv_obj_set_width(b.bar, lv_pct(swap_pct));
                break;
        }
    }
}

void hw_timer_cb(lv_timer_t *)
{
    refresh_hw();
}

} /* namespace lds */
