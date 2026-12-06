/**
 * @file    terminal.cpp
 * @brief   ldesk terminal: multi-tab command console
 */
#include <ldesk/app.h>
#include <ldesk/app_ui.h>
#include <ldesk/font.h>
#include <ldesk/i18n.h>
#include <ldesk/layout.h>
#include <ldesk/swipe_gesture.h>
#include <ldesk/theme.h>

#include <lvgl.h>

#include <algorithm>
#include <cerrno>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <string>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

#ifndef LDESK_APP_VERSION
#define LDESK_APP_VERSION "0.1.0"
#endif

extern "C"
{
extern const lv_font_t terminal_mono_14;
extern const lv_font_t terminal_cjk_14;
extern const lv_font_t terminal_mono_20;
extern const lv_font_t terminal_cjk_20;
extern const lv_font_t terminal_cjk_16;
extern const lv_font_t terminal_cjk_28;
}

namespace
{

constexpr size_t kMaxTranscript = 64 * 1024;

struct Metrics
{
    bool compact = false;
    bool wide = false;
    bool portrait = false;
    int rail_w = 220;
    int w = 800;
    int h = 480;
    int header_h = 84;
    int tab_h = 60;
    int input_h = 64;
    int keyboard_h = 230;
    int pad = 14;
    int button = 72;
    int radius = 16;
    const lv_font_t *ui = nullptr;
    const lv_font_t *small = nullptr;
    const lv_font_t *mono = nullptr;
    const lv_font_t *title = nullptr;
    const lv_font_t *keyboard = nullptr;
    const lv_font_t *symbol = nullptr;
    const lv_font_t *glyph = nullptr;
};

Metrics g_m;

struct Tab
{
    std::string cwd;
    std::string last_cwd;
    std::string transcript;
    std::string input;
    std::string live;
    bool running = false;
    bool eof = false;
    bool exited = false;
    int status = 0;
    pid_t pid = -1;
    int fd = -1;
};

std::vector<Tab> g_tabs;
int g_active = 0;
bool g_keyboard_visible = false;
bool g_has_keyboard = false;
ldesk::SwipeGesture g_swipe;
lv_font_t g_mono14;
lv_font_t g_mono20;
lv_font_t g_cjk14;
lv_font_t g_cjk16;
lv_font_t g_cjk20;
lv_font_t g_cjk28;

lv_obj_t *g_root = nullptr;
lv_obj_t *g_header = nullptr;
lv_obj_t *g_sidebar = nullptr;
lv_obj_t *g_tabbar = nullptr;
lv_obj_t *g_side_foot = nullptr;
lv_obj_t *g_side_meta = nullptr;
bool g_tabs_vertical = false;
lv_obj_t *g_content = nullptr;
lv_obj_t *g_card = nullptr;
lv_obj_t *g_output_scroll = nullptr;
lv_obj_t *g_output = nullptr;
lv_obj_t *g_welcome = nullptr;
lv_obj_t *g_input = nullptr;
lv_obj_t *g_meta = nullptr;
lv_obj_t *g_keyboard = nullptr;
lv_obj_t *g_kbd_button = nullptr;
lv_obj_t *g_kbd_label = nullptr;
lv_obj_t *g_win_controls = nullptr;
lv_obj_t *g_about = nullptr;
lv_timer_t *g_poll_timer = nullptr;
lv_timer_t *g_hover_timer = nullptr;
bool g_has_mouse = false;

const ldesk_theme_t *th()
{
    return ldesk_app_theme();
}

uint32_t c_bg() { return th()->bg; }
uint32_t c_surface() { return th()->surface; }
uint32_t c_surface2() { return th()->surface2; }
uint32_t c_text() { return th()->text; }
uint32_t c_dim() { return th()->text_dim; }
uint32_t c_accent() { return th()->accent; }
uint32_t c_border() { return th()->border; }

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
    lv_obj_set_style_text_color(obj, lv_color_hex(color), 0);
    lv_obj_set_style_text_line_space(obj, 0, 0);
    return obj;
}

std::string trim(const std::string &text)
{
    size_t begin = 0;
    while (begin < text.size() && isspace((unsigned char)text[begin])) begin++;
    size_t end = text.size();
    while (end > begin && isspace((unsigned char)text[end - 1])) end--;
    return text.substr(begin, end - begin);
}

std::string home_dir()
{
    const char *home = getenv("HOME");
    char resolved[PATH_MAX] = {};
    if (home != nullptr && realpath(home, resolved) != nullptr)
    {
        return resolved;
    }
    return "/";
}

std::string short_cwd(const std::string &cwd)
{
    const std::string home = home_dir();
    std::string text = cwd;
    if (text == home)
    {
        text = "~";
    }
    else if (text.rfind(home + "/", 0) == 0)
    {
        text = "~" + text.substr(home.size());
    }
    if (text.size() > 38)
    {
        text = "…" + text.substr(text.size() - 37);
    }
    return text;
}

std::string sanitize(std::string text)
{
    std::string out;
    out.reserve(text.size());
    for (size_t i = 0; i < text.size(); i++)
    {
        const unsigned char ch = (unsigned char)text[i];
        if (ch == '\r')
        {
            continue;
        }
        if (ch == 0x1b)
        {
            /* Drop CSI and two-byte escapes; the console is line oriented. */
            if (i + 1 < text.size() && text[i + 1] == '[')
            {
                i += 2;
                while (i < text.size())
                {
                    const char c = text[i];
                    if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                        c == '~')
                    {
                        break;
                    }
                    i++;
                }
            }
            else if (i + 1 < text.size())
            {
                i++;
            }
            continue;
        }
        out.push_back((char)ch);
    }
    return out;
}

void cap_transcript(std::string &text)
{
    if (text.size() <= kMaxTranscript) return;
    const size_t cut = text.size() - kMaxTranscript;
    const size_t newline = text.find('\n', cut);
    text.erase(0, newline == std::string::npos ? cut : newline + 1);
}

void append_text(Tab &tab, const std::string &text)
{
    tab.transcript += text;
    if (!tab.transcript.empty() && tab.transcript.back() != '\n')
    {
        tab.transcript += '\n';
    }
    cap_transcript(tab.transcript);
}

void append_welcome(Tab &tab)
{
    /* The welcome hint is a centered empty-state overlay, not transcript text. */
    tab.transcript.clear();
    tab.live.clear();
}

void scroll_output_to_bottom()
{
    if (g_output_scroll == nullptr) return;
    lv_obj_update_layout(g_output_scroll);
    lv_obj_scroll_to_y(g_output_scroll, LV_COORD_MAX, LV_ANIM_OFF);
}

void refresh_output()
{
    if (g_output == nullptr || g_tabs.empty()) return;
    const Tab &tab = g_tabs[g_active];
    std::string text = tab.transcript;
    if (!tab.live.empty())
    {
        text += tab.live;
    }
    lv_label_set_text(g_output, text.c_str());
    if (g_welcome != nullptr)
    {
        if (text.empty()) lv_obj_clear_flag(g_welcome, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(g_welcome, LV_OBJ_FLAG_HIDDEN);
    }
    scroll_output_to_bottom();
}

std::string clip_left(const std::string &text, size_t max_chars)
{
    if (text.size() <= max_chars) return text;
    size_t pos = text.size();
    size_t count = 0;
    while (pos > 0 && count + 1 < max_chars)
    {
        pos--;
        while (pos > 0 && ((unsigned char)text[pos] & 0xC0) == 0x80) pos--;
        count++;
    }
    return "…" + text.substr(pos);
}

std::string meta_cwd(const std::string &cwd)
{
    std::string text = short_cwd(cwd);
    return clip_left(text, g_m.portrait ? 14 : 22);
}

std::string active_meta()
{
    if (g_tabs.empty()) return "sh";
    const Tab &tab = g_tabs[g_active];
    if (tab.running) return F("%s · %s", T("terminal.running"),
                              meta_cwd(tab.cwd).c_str());
    return F("sh · %s", meta_cwd(tab.cwd).c_str());
}

void refresh_meta()
{
    if (g_meta != nullptr)
    {
        lv_label_set_text(g_meta, active_meta().c_str());
    }
    if (g_side_meta != nullptr)
    {
        lv_label_set_text(g_side_meta, active_meta().c_str());
    }
}

void refresh_tabs();

void update_layout_after_keyboard()
{
    if (g_card == nullptr) return;
    lv_obj_update_layout(g_root);
    refresh_output();
}

void set_input_text(const std::string &text)
{
    if (g_input == nullptr) return;
    lv_textarea_set_text(g_input, text.c_str());
    lv_textarea_set_cursor_pos(g_input, LV_TEXTAREA_CURSOR_LAST);
}

std::string input_text()
{
    if (g_input == nullptr) return {};
    return lv_textarea_get_text(g_input);
}

bool env_flag(const char *name)
{
    const char *value = getenv(name);
    return value != nullptr && strcmp(value, "1") == 0;
}

void init_metrics(int width, int height)
{
    g_m.w = width;
    g_m.h = height;

    const ldesk::ScreenLayout layout = ldesk::screen_layout(width, height);
    g_m.compact = layout.small;
    g_m.portrait = layout.portrait;
    g_m.wide = !g_m.compact && width >= 1000;

    /* Font density follows the logical resolution; input devices do not
       change the layout. */
    const int tier = g_m.compact ? 2 : width >= 1200 ? 2 : width >= 1000 ? 1 : 0;

    auto install_cjk = [](lv_font_t &dst, const lv_font_t &src, int size,
                          bool use_full) {
        dst = src;
        const lv_font_t *full = use_full ? ldesk_app_font_cjk(size) : nullptr;
        if (full != nullptr) dst.fallback = full;
    };
    install_cjk(g_cjk14, terminal_cjk_14, 14, tier <= 1);
    install_cjk(g_cjk16, terminal_cjk_16, 16, tier == 0);
    install_cjk(g_cjk20, terminal_cjk_20, 20, tier >= 1);
    install_cjk(g_cjk28, terminal_cjk_28, 28, true);

    g_mono14 = terminal_mono_14;
    g_mono14.fallback = &g_cjk14;
    g_mono20 = terminal_mono_20;
    g_mono20.fallback = &g_cjk20;

    if (tier >= 2)
    {
        g_m.ui = &g_cjk28;
        g_m.small = &g_cjk20;
        g_m.mono = &g_mono20;
        g_m.title = &g_cjk28;
        g_m.keyboard = &lv_font_montserrat_28;
        g_m.symbol = &lv_font_montserrat_28;
    }
    else if (tier == 1)
    {
        g_m.ui = &g_cjk20;
        g_m.small = &g_cjk14;
        g_m.mono = &g_mono20;
        g_m.title = &g_cjk28;
        g_m.keyboard = &lv_font_montserrat_20;
        g_m.symbol = &lv_font_montserrat_20;
    }
    else
    {
        g_m.ui = &g_cjk16;
        g_m.small = &g_cjk14;
        g_m.mono = &g_mono14;
        g_m.title = &g_cjk28;
        g_m.keyboard = &lv_font_montserrat_14;
        g_m.symbol = &lv_font_montserrat_14;
    }

    if (g_m.compact)
    {
        g_m.header_h = 84;
        g_m.tab_h = 60;
        g_m.input_h = 64;
        g_m.keyboard_h = 200;
        g_m.pad = 14;
        g_m.button = 48;
        g_m.radius = 16;
        g_m.glyph = &g_cjk20;
    }
    else
    {
        g_m.header_h = g_m.wide ? 64 : 56;
        g_m.tab_h = g_m.wide ? 44 : 40;
        g_m.input_h = g_m.wide ? 56 : 52;
        g_m.keyboard_h = 210;
        g_m.pad = g_m.wide ? 24 : 20;
        g_m.button = g_m.wide ? 48 : 44;
        g_m.radius = g_m.wide ? 14 : 12;
        g_m.glyph = &g_cjk20;
        g_m.rail_w = g_m.wide ? 260 : (g_m.portrait && width < 900 ? 180 : 200);
    }
}

void switch_tab(int index)
{
    if (index < 0 || index >= (int)g_tabs.size()) return;
    if (!g_tabs.empty())
    {
        g_tabs[g_active].input = input_text();
    }
    g_active = index;
    set_input_text(g_tabs[g_active].input);
    refresh_tabs();
    refresh_output();
    refresh_meta();
}

void show_keyboard(bool show)
{
    if (g_keyboard == nullptr) return;
    g_keyboard_visible = show;
    if (g_tabbar != nullptr)
    {
        if (show && g_m.compact) lv_obj_add_flag(g_tabbar, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_clear_flag(g_tabbar, LV_OBJ_FLAG_HIDDEN);
    }
    if (show)
    {
        lv_obj_clear_flag(g_keyboard, LV_OBJ_FLAG_HIDDEN);
        if (g_kbd_label != nullptr) lv_label_set_text(g_kbd_label, T("terminal.keyboardHide"));
        lv_keyboard_set_textarea(g_keyboard, g_input);
        lv_obj_add_state(g_input, LV_STATE_FOCUSED);
    }
    else
    {
        lv_obj_add_flag(g_keyboard, LV_OBJ_FLAG_HIDDEN);
        if (g_kbd_label != nullptr) lv_label_set_text(g_kbd_label, T("terminal.keyboard"));
        lv_obj_clear_state(g_input, LV_STATE_FOCUSED);
    }
    update_layout_after_keyboard();
}

void close_tab(int index)
{
    if (index < 0 || index >= (int)g_tabs.size() || g_tabs.size() <= 1) return;
    Tab &tab = g_tabs[index];
    if (tab.fd >= 0)
    {
        close(tab.fd);
        tab.fd = -1;
    }
    if (tab.pid > 0)
    {
        kill(tab.pid, SIGKILL);
        int status = 0;
        waitpid(tab.pid, &status, 0);
        tab.pid = -1;
    }
    g_tabs.erase(g_tabs.begin() + index);
    if (index < g_active) g_active--;
    if (g_active >= (int)g_tabs.size()) g_active = (int)g_tabs.size() - 1;
    if (g_active < 0) g_active = 0;
    set_input_text(g_tabs[g_active].input);
    refresh_tabs();
    refresh_output();
    refresh_meta();
}

void new_tab()
{
    if (g_tabs.size() >= 4) return;
    g_tabs[g_active].input = input_text();
    Tab tab;
    tab.cwd = home_dir();
    tab.last_cwd = tab.cwd;
    append_welcome(tab);
    g_tabs.push_back(tab);
    g_active = (int)g_tabs.size() - 1;
    set_input_text("");
    refresh_tabs();
    refresh_output();
    refresh_meta();
}

void tab_clicked(lv_event_t *e)
{
    switch_tab((int)(intptr_t)lv_event_get_user_data(e));
}

void tab_close_clicked(lv_event_t *e)
{
    lv_event_stop_bubbling(e);
    close_tab((int)(intptr_t)lv_event_get_user_data(e));
}

void refresh_tabs()
{
    if (g_tabbar == nullptr) return;
    lv_obj_clean(g_tabbar);

    if (g_tabs_vertical)
    {
        const bool can_add = g_tabs.size() < 4;
        for (size_t i = 0; i < g_tabs.size(); i++)
        {
            const bool selected = (int)i == g_active;
            lv_obj_t *btn = lv_button_create(g_tabbar);
            lv_obj_remove_style_all(btn);
            lv_obj_add_flag(btn, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_set_width(btn, lv_pct(100));
            lv_obj_set_height(btn, g_m.wide ? 58 : 52);
            lv_obj_set_style_radius(btn, 8, 0);
            lv_obj_set_style_pad_left(btn, 14, 0);
            lv_obj_set_style_pad_right(btn, 8, 0);
            lv_obj_set_style_bg_color(btn, lv_color_hex(c_accent()), 0);
            lv_obj_set_style_bg_opa(btn, selected ? 30 : 0, 0);
            lv_obj_set_style_border_width(btn, selected ? 3 : 0, 0);
            lv_obj_set_style_border_side(btn, LV_BORDER_SIDE_LEFT, 0);
            lv_obj_set_style_border_color(btn, lv_color_hex(c_accent()), 0);
            flex_row(btn, 8);

            lv_obj_t *texts = box(btn);
            lv_obj_set_flex_grow(texts, 1);
            lv_obj_set_height(texts, lv_pct(100));
            flex_col(texts, 2);
            lv_obj_set_flex_align(texts, LV_FLEX_ALIGN_CENTER,
                                  LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
            lv_obj_set_style_pad_right(texts, g_tabs.size() > 1 ? 22 : 0, 0);
            lv_obj_t *name = label(texts, F("%s %d", T("terminal.tab"), (int)i + 1).c_str(),
                                   g_m.small, selected ? c_accent() : c_text());
            lv_obj_set_width(name, lv_pct(100));
            lv_obj_set_height(name, g_m.small->line_height);
            lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);
            lv_obj_t *cwd = label(texts, short_cwd(g_tabs[i].cwd).c_str(),
                                  g_m.mono, c_dim());
            lv_obj_set_width(cwd, lv_pct(100));
            lv_obj_set_height(cwd, g_m.mono->line_height);
            lv_label_set_long_mode(cwd, LV_LABEL_LONG_DOT);

            if (g_tabs.size() > 1)
            {
                lv_obj_t *close = lv_button_create(btn);
                lv_obj_remove_style_all(close);
                lv_obj_add_flag(close, LV_OBJ_FLAG_CLICKABLE);
                lv_obj_add_flag(close, LV_OBJ_FLAG_IGNORE_LAYOUT);
                lv_obj_set_size(close, 24, 24);
                lv_obj_set_style_radius(close, 6, 0);
                lv_obj_set_style_bg_color(close, lv_color_hex(c_surface2()), 0);
                lv_obj_set_style_bg_opa(close, 160, LV_STATE_HOVERED);
                lv_obj_align(close, LV_ALIGN_RIGHT_MID, -6, 0);
                lv_obj_t *x = label(close, "×", g_m.small, c_dim());
                lv_obj_center(x);
                lv_obj_add_event_cb(close, tab_close_clicked, LV_EVENT_CLICKED,
                                    (void *)(intptr_t)i);
            }
            lv_obj_add_event_cb(btn, tab_clicked, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        }

        if (g_side_foot != nullptr)
        {
            lv_obj_clean(g_side_foot);
            lv_obj_t *add = lv_button_create(g_side_foot);
            lv_obj_remove_style_all(add);
            lv_obj_add_flag(add, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_set_width(add, lv_pct(100));
            lv_obj_set_height(add, g_m.wide ? 40 : 36);
            lv_obj_set_style_radius(add, 8, 0);
            lv_obj_set_style_bg_color(add, lv_color_hex(c_surface2()), 0);
            lv_obj_set_style_bg_opa(add, can_add ? LV_OPA_COVER : 80, 0);
            flex_row(add, 8);
            lv_obj_t *plus = label(add, "+", g_m.ui,
                                   can_add ? c_accent() : c_dim());
            lv_obj_t *add_label = label(add, T("terminal.newTab"),
                                        g_m.small, can_add ? c_accent() : c_dim());
            lv_obj_set_flex_grow(add_label, 1);
            if (can_add)
            {
                lv_obj_add_event_cb(add, [](lv_event_t *) { new_tab(); },
                                    LV_EVENT_CLICKED, nullptr);
            }
            g_side_meta = label(g_side_foot, active_meta().c_str(), g_m.mono, c_dim());
            lv_obj_set_width(g_side_meta, lv_pct(100));
            lv_obj_set_height(g_side_meta, g_m.mono->line_height);
            lv_label_set_long_mode(g_side_meta, LV_LABEL_LONG_DOT);
        }
        return;
    }

    for (size_t i = 0; i < g_tabs.size(); i++)
    {
        const bool selected = (int)i == g_active;
        lv_obj_t *btn = lv_button_create(g_tabbar);
        lv_obj_remove_style_all(btn);
        lv_obj_add_flag(btn, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_height(btn, g_m.compact ? 48 : (g_m.wide ? 36 : 30));
        lv_obj_set_width(btn, LV_SIZE_CONTENT);
        lv_obj_set_style_pad_left(btn, g_m.compact ? 14 : 10, 0);
        lv_obj_set_style_pad_right(btn, g_m.compact ? 10 : 8, 0);
        lv_obj_set_style_radius(btn, g_m.compact ? 10 : 8, 0);
        lv_obj_set_style_bg_color(btn, lv_color_hex(c_accent()), 0);
        lv_obj_set_style_bg_opa(btn, selected ? 33 : 0, 0);
        flex_row(btn, 5);
        lv_obj_t *name = label(btn, F("%s %d", T("terminal.tab"), (int)i + 1).c_str(),
                               g_m.small, selected ? c_accent() : c_dim());
        lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);
        if (g_tabs.size() > 1)
        {
            lv_obj_t *close = lv_button_create(btn);
            lv_obj_remove_style_all(close);
            lv_obj_add_flag(close, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_set_size(close, g_m.compact ? 28 : 18,
                            g_m.compact ? 28 : 18);
            lv_obj_set_style_radius(close, g_m.compact ? 7 : 5, 0);
            lv_obj_set_style_bg_color(close, lv_color_hex(c_surface2()), 0);
            lv_obj_set_style_bg_opa(close, selected ? 180 : 0, 0);
            lv_obj_t *x = label(close, "×", g_m.small, c_dim());
            lv_obj_center(x);
            lv_obj_add_event_cb(close, tab_close_clicked, LV_EVENT_CLICKED,
                                (void *)(intptr_t)i);
        }
        lv_obj_add_event_cb(btn, tab_clicked, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    }
    lv_obj_t *add = lv_button_create(g_tabbar);
    lv_obj_remove_style_all(add);
    lv_obj_add_flag(add, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(add, g_m.compact ? 48 : (g_m.wide ? 36 : 30),
                    g_m.compact ? 48 : (g_m.wide ? 36 : 30));
    lv_obj_set_style_radius(add, 8, 0);
    lv_obj_set_style_bg_color(add, lv_color_hex(c_surface2()), 0);
    lv_obj_set_style_bg_opa(add, g_tabs.size() < 4 ? 255 : 80, 0);
    lv_obj_t *plus = label(add, "+", g_m.small, g_tabs.size() < 4 ? c_accent() : c_dim());
    lv_obj_center(plus);
    if (g_tabs.size() < 4)
    {
        lv_obj_add_event_cb(add, [](lv_event_t *) { new_tab(); },
                            LV_EVENT_CLICKED, nullptr);
    }
    else
    {
        lv_obj_add_event_cb(add, [](lv_event_t *) {}, LV_EVENT_CLICKED, nullptr);
    }
}

bool change_directory(Tab &tab, const std::string &argument)
{
    std::string target = trim(argument);
    if (target.empty())
    {
        target = home_dir();
    }
    else if (target == "-")
    {
        target = tab.last_cwd.empty() ? home_dir() : tab.last_cwd;
    }
    else if (target[0] == '~' && (target.size() == 1 || target[1] == '/'))
    {
        target = home_dir() + target.substr(1);
    }
    if (!target.empty() && target[0] != '/')
    {
        target = tab.cwd + "/" + target;
    }
    char resolved[PATH_MAX] = {};
    if (realpath(target.c_str(), resolved) == nullptr)
    {
        append_text(tab, F("cd: %s: %s", target.c_str(), strerror(errno)));
        return false;
    }
    struct stat st = {};
    if (stat(resolved, &st) != 0 || !S_ISDIR(st.st_mode))
    {
        append_text(tab, F("cd: %s: not a directory", target.c_str()));
        return false;
    }
    tab.last_cwd = tab.cwd;
    tab.cwd = resolved;
    return true;
}

void finish_tab_run(Tab &tab)
{
    if (tab.fd >= 0)
    {
        close(tab.fd);
        tab.fd = -1;
    }
    tab.running = false;
    std::string tail = sanitize(tab.live);
    tab.live.clear();
    if (!tail.empty())
    {
        tab.transcript += tail;
        if (tab.transcript.back() != '\n') tab.transcript += '\n';
    }
    if (tab.status != 0)
    {
        tab.transcript += F("[exit %d]\n", tab.status);
    }
    tab.transcript += "\n";
    cap_transcript(tab.transcript);
    if (!g_tabs.empty() && &tab == &g_tabs[g_active])
    {
        refresh_output();
        refresh_meta();
    }
}

void start_command(Tab &tab, const std::string &command)
{
    append_text(tab, "$ " + command);
    cap_transcript(tab.transcript);

    const std::string verb = command == "cd" ? "cd" :
                             command.rfind("cd ", 0) == 0 ? "cd" : "";
    if (verb == "cd")
    {
        change_directory(tab, command.size() > 2 ? command.substr(3) : "");
        refresh_output();
        refresh_meta();
        refresh_tabs();
        return;
    }
    if (command == "clear" || command == "cls")
    {
        tab.transcript.clear();
        tab.live.clear();
        refresh_output();
        return;
    }
    if (command == "exit" || command == "logout")
    {
        ldesk_app_request_close();
        return;
    }

    int pipefd[2] = {-1, -1};
    if (pipe(pipefd) != 0)
    {
        append_text(tab, F("pipe: %s", strerror(errno)));
        return;
    }
    const pid_t pid = fork();
    if (pid < 0)
    {
        close(pipefd[0]);
        close(pipefd[1]);
        append_text(tab, F("fork: %s", strerror(errno)));
        return;
    }
    if (pid == 0)
    {
        close(pipefd[0]);
        if (chdir(tab.cwd.c_str()) != 0) _exit(127);
        const int devnull = open("/dev/null", O_RDONLY);
        if (devnull >= 0)
        {
            dup2(devnull, STDIN_FILENO);
            close(devnull);
        }
        dup2(pipefd[1], STDOUT_FILENO);
        dup2(pipefd[1], STDERR_FILENO);
        close(pipefd[1]);
        execl("/bin/sh", "sh", "-c", command.c_str(), (char *)nullptr);
        _exit(127);
    }
    close(pipefd[1]);
    fcntl(pipefd[0], F_SETFL, O_NONBLOCK);
    tab.pid = pid;
    tab.fd = pipefd[0];
    tab.running = true;
    tab.eof = false;
    tab.exited = false;
    tab.status = 0;
    tab.live.clear();
    refresh_output();
    refresh_meta();
}

void execute_input()
{
    if (g_tabs.empty() || g_tabs[g_active].running) return;
    std::string command = trim(input_text());
    if (command.empty()) return;
    lv_textarea_set_text(g_input, "");
    start_command(g_tabs[g_active], command);
    refresh_tabs();
}

void input_ready(lv_event_t *)
{
    execute_input();
}

void focus_input()
{
    lv_group_t *group = lv_group_get_default();
    if (group != nullptr && g_input != nullptr)
    {
        if (lv_obj_get_group(g_input) != group) lv_group_add_obj(group, g_input);
        lv_group_focus_obj(g_input);
    }
}

void input_clicked(lv_event_t *)
{
    focus_input();
    /* Compact touch devices should always offer the on-screen keyboard; a
       reported hardware keyboard may be a power/consumer-control device. */
    if (g_m.compact || !g_has_keyboard)
    {
        show_keyboard(true);
    }
}

void keyboard_ready(lv_event_t *)
{
    execute_input();
}

void keyboard_cancel(lv_event_t *)
{
    show_keyboard(false);
}

void poll_timer_cb(lv_timer_t *)
{
    bool active_changed = false;
    for (size_t i = 0; i < g_tabs.size(); i++)
    {
        Tab &tab = g_tabs[i];
        if (!tab.running) continue;

        char buf[4096];
        while (tab.fd >= 0)
        {
            const ssize_t got = read(tab.fd, buf, sizeof(buf));
            if (got > 0)
            {
                tab.live.append(buf, (size_t)got);
                if (tab.live.size() > kMaxTranscript)
                {
                    tab.live.erase(0, tab.live.size() - kMaxTranscript);
                }
                active_changed = active_changed || (int)i == g_active;
                continue;
            }
            if (got == 0) tab.eof = true;
            if (got < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) break;
            if (got < 0) tab.eof = true;
            break;
        }

        if (!tab.exited && tab.pid > 0)
        {
            int status = 0;
            const pid_t result = waitpid(tab.pid, &status, WNOHANG);
            if (result == tab.pid)
            {
                tab.exited = true;
                tab.pid = -1;
                tab.status = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
            }
        }
        if (tab.exited && tab.eof)
        {
            finish_tab_run(tab);
            active_changed = active_changed || (int)i == g_active;
        }
    }
    if (active_changed)
    {
        refresh_output();
        refresh_meta();
    }
}

void close_about()
{
    if (g_about != nullptr)
    {
        lv_obj_delete(g_about);
        g_about = nullptr;
    }
}

void swipe_back()
{
    if (g_about != nullptr)
    {
        close_about();
        return;
    }
    if (g_keyboard_visible)
    {
        show_keyboard(false);
        return;
    }
    ldesk_app_request_close();
}

void init_swipe()
{
    ldesk::SwipeGesture::Config cfg;
    cfg.root = g_root;
    cfg.width = g_m.w;
    cfg.height = g_m.h;
    cfg.icon_size = g_m.compact ? 64 : 48;
    cfg.debug_font = g_m.small;
    cfg.backdrop_color = c_bg();
    cfg.dim_color = c_dim();
    cfg.debug_bg_color = c_surface2();
    cfg.on_back = [] { swipe_back(); };
    cfg.on_home = [] { ldesk_app_request_close(); };
    g_swipe.init(cfg);
    g_swipe.set_scrolls(g_output_scroll, nullptr);
}

lv_obj_t *make_mark(lv_obj_t *parent)
{
    const int size = g_m.compact ? 28 : 18;
    const int cell = g_m.compact ? 11 : 7;
    const int gap = g_m.compact ? 17 : 11;
    lv_obj_t *mark = box(parent);
    lv_obj_set_size(mark, size, size);
    lv_obj_set_style_bg_opa(mark, LV_OPA_TRANSP, 0);
    lv_obj_t *filled = box(mark);
    lv_obj_set_size(filled, cell, cell);
    lv_obj_set_pos(filled, 0, 0);
    lv_obj_set_style_bg_color(filled, lv_color_hex(c_accent()), 0);
    lv_obj_set_style_bg_opa(filled, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(filled, 2, 0);
    const lv_coord_t pos[3][2] = {{(lv_coord_t)gap, 0}, {0, (lv_coord_t)gap},
                                  {(lv_coord_t)gap, (lv_coord_t)gap}};
    for (const auto &p : pos)
    {
        lv_obj_t *sq = box(mark);
        lv_obj_set_size(sq, cell, cell);
        lv_obj_set_pos(sq, p[0], p[1]);
        lv_obj_set_style_bg_opa(sq, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(sq, 1, 0);
        lv_obj_set_style_border_color(sq, lv_color_hex(c_accent()), 0);
        lv_obj_set_style_radius(sq, 2, 0);
    }
    return mark;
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

lv_obj_t *circle_button(lv_obj_t *parent, int size)
{
    lv_obj_t *btn = lv_button_create(parent);
    lv_obj_remove_style_all(btn);
    lv_obj_add_flag(btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(btn, size, size);
    lv_obj_set_style_radius(btn, 999, 0);
    lv_obj_set_style_bg_color(btn, lv_color_hex(c_surface2()), 0);
    lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, 0);
    return btn;
}

void close_about_cb(lv_event_t *)
{
    close_about();
}

void open_about()
{
    if (g_about != nullptr) return;
    if (g_keyboard_visible) show_keyboard(false);

    g_about = lv_obj_create(g_root);
    lv_obj_remove_style_all(g_about);
    lv_obj_add_flag(g_about, LV_OBJ_FLAG_IGNORE_LAYOUT);
    lv_obj_set_pos(g_about, 0, 0);
    lv_obj_set_size(g_about, lv_pct(100), lv_pct(100));
    lv_obj_set_style_bg_color(g_about, lv_color_hex(0x05070a), 0);
    lv_obj_set_style_bg_opa(g_about, 180, 0);
    lv_obj_add_flag(g_about, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(g_about, close_about_cb, LV_EVENT_CLICKED, nullptr);

    lv_obj_t *sheet = lv_obj_create(g_about);
    lv_obj_remove_style_all(sheet);
    lv_obj_set_size(sheet, std::min(g_m.w - 40, 380), LV_SIZE_CONTENT);
    lv_obj_center(sheet);
    lv_obj_set_style_bg_color(sheet, lv_color_hex(c_surface()), 0);
    lv_obj_set_style_bg_opa(sheet, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(sheet, 1, 0);
    lv_obj_set_style_border_color(sheet, lv_color_hex(c_border()), 0);
    lv_obj_set_style_radius(sheet, g_m.radius, 0);
    lv_obj_set_style_pad_all(sheet, 18, 0);
    flex_col(sheet, 10);
    lv_obj_add_flag(sheet, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(sheet, [](lv_event_t *e) { lv_event_stop_bubbling(e); },
                        LV_EVENT_CLICKED, nullptr);

    lv_obj_t *head = box(sheet);
    lv_obj_set_width(head, lv_pct(100));
    flex_row(head, 8);
    lv_obj_t *title = label(head, T("terminal.about"), g_m.ui, c_text());
    lv_obj_set_flex_grow(title, 1);
    lv_obj_t *close = circle_button(head, g_m.compact ? 46 : 32);
    lv_obj_center(label(close, LV_SYMBOL_CLOSE, g_m.symbol, c_text()));
    lv_obj_add_event_cb(close, close_about_cb, LV_EVENT_CLICKED, nullptr);

    label(sheet, T("terminal.title"), g_m.title, c_text());
    lv_obj_t *row = box(sheet);
    lv_obj_set_width(row, lv_pct(100));
    flex_row(row, 8);
    label(row, T("terminal.version"), g_m.small, c_dim());
    lv_obj_t *spacer = box(row);
    lv_obj_set_flex_grow(spacer, 1);
    label(row, F("v%s", LDESK_APP_VERSION).c_str(), g_m.mono, c_text());
    lv_obj_set_style_pad_bottom(row, 6, 0);

    lv_obj_t *done = lv_button_create(sheet);
    lv_obj_remove_style_all(done);
    lv_obj_add_flag(done, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_width(done, lv_pct(100));
    lv_obj_set_height(done, g_m.compact ? 56 : 44);
    lv_obj_set_style_bg_color(done, lv_color_hex(c_surface2()), 0);
    lv_obj_set_style_bg_opa(done, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(done, 8, 0);
    lv_obj_center(label(done, T("terminal.close"), g_m.small, c_text()));
    lv_obj_add_event_cb(done, close_about_cb, LV_EVENT_CLICKED, nullptr);
}

void hover_timer_cb(lv_timer_t *)
{
    if (!g_has_mouse || g_win_controls == nullptr)
    {
        if (g_win_controls != nullptr) lv_obj_add_flag(g_win_controls, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    lv_indev_t *indev = nullptr;
    for (lv_indev_t *it = lv_indev_get_next(nullptr); it != nullptr;
         it = lv_indev_get_next(it))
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
    const bool inside = point.x >= g_m.w - 200 && point.y < g_m.header_h;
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
        lv_obj_t *btn = circle_button(g_win_controls, size);
        lv_obj_set_style_border_width(btn, 1, 0);
        lv_obj_set_style_border_color(btn, lv_color_hex(c_border()), 0);
        lv_obj_t *glyph = label(btn, close ? "×" : "−", g_m.glyph, c_text());
        lv_obj_center(glyph);
        lv_obj_add_event_cb(btn, [](lv_event_t *) { ldesk_app_request_close(); },
                            LV_EVENT_CLICKED, nullptr);
    };
    make_button(false);
    make_button(true);
}

void build_header()
{
    g_header = box(g_root);
    lv_obj_set_size(g_header, lv_pct(100), g_m.header_h);
    const int header_pad = (g_m.compact && g_m.portrait) ? 10 : g_m.pad;
    lv_obj_set_style_pad_left(g_header, header_pad, 0);
    lv_obj_set_style_pad_right(g_header, header_pad, 0);
    flex_row(g_header, (g_m.compact && g_m.portrait) ? 8 : (g_m.compact ? 12 : 10));
    make_mark(g_header);
    label(g_header, T("terminal.title"), g_m.title, c_text());
    lv_obj_t *spacer = box(g_header);
    lv_obj_set_flex_grow(spacer, 1);

    g_meta = label(g_header, "", g_m.mono, c_dim());
    lv_obj_set_style_bg_color(g_meta, lv_color_hex(c_surface()), 0);
    lv_obj_set_style_bg_opa(g_meta, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(g_meta, 1, 0);
    lv_obj_set_style_border_color(g_meta, lv_color_hex(c_border()), 0);
    lv_obj_set_style_radius(g_meta, 999, 0);
    lv_obj_set_style_pad_left(g_meta, 9, 0);
    lv_obj_set_style_pad_right(g_meta, 9, 0);
    lv_obj_set_style_pad_top(g_meta, 3, 0);
    lv_obj_set_style_pad_bottom(g_meta, 3, 0);
    lv_obj_set_style_max_width(g_meta, 320, 0);

    lv_obj_t *info = circle_button(g_header, g_m.button);
    lv_obj_center(info_badge(info, 22, c_text()));
    lv_obj_add_event_cb(info, [](lv_event_t *) { open_about(); },
                        LV_EVENT_CLICKED, nullptr);

    if (g_has_mouse) build_window_controls(g_header, g_m.button);
}

void build_tabs(lv_obj_t *parent, bool vertical)
{
    g_tabs_vertical = vertical;
    if (vertical)
    {
        g_sidebar = box(parent);
        lv_obj_set_size(g_sidebar, g_m.rail_w, lv_pct(100));
        lv_obj_set_style_bg_color(g_sidebar, lv_color_hex(c_surface()), 0);
        lv_obj_set_style_bg_opa(g_sidebar, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(g_sidebar, 1, 0);
        lv_obj_set_style_border_side(g_sidebar, LV_BORDER_SIDE_RIGHT, 0);
        lv_obj_set_style_border_color(g_sidebar, lv_color_hex(c_border()), 0);
        flex_col(g_sidebar, 0);

        lv_obj_t *label_sessions = label(g_sidebar, T("terminal.tab"),
                                         g_m.small, c_dim());
        lv_obj_set_style_pad_left(label_sessions, 16, 0);
        lv_obj_set_style_pad_top(label_sessions, 12, 0);
        lv_obj_set_style_pad_bottom(label_sessions, 8, 0);

        g_tabbar = box(g_sidebar);
        lv_obj_set_width(g_tabbar, lv_pct(100));
        lv_obj_set_flex_grow(g_tabbar, 1);
        lv_obj_add_flag(g_tabbar, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_scroll_dir(g_tabbar, LV_DIR_VER);
        lv_obj_set_scrollbar_mode(g_tabbar, LV_SCROLLBAR_MODE_OFF);
        lv_obj_set_style_pad_left(g_tabbar, 10, 0);
        lv_obj_set_style_pad_right(g_tabbar, 10, 0);
        lv_obj_set_style_pad_bottom(g_tabbar, 10, 0);
        flex_col(g_tabbar, 4);

        g_side_foot = box(g_sidebar);
        lv_obj_set_width(g_side_foot, lv_pct(100));
        lv_obj_set_style_pad_left(g_side_foot, 12, 0);
        lv_obj_set_style_pad_right(g_side_foot, 12, 0);
        lv_obj_set_style_pad_top(g_side_foot, 10, 0);
        lv_obj_set_style_pad_bottom(g_side_foot, 10, 0);
        lv_obj_set_style_pad_row(g_side_foot, 8, 0);
        lv_obj_set_style_border_width(g_side_foot, 1, 0);
        lv_obj_set_style_border_side(g_side_foot, LV_BORDER_SIDE_TOP, 0);
        lv_obj_set_style_border_color(g_side_foot, lv_color_hex(c_border()), 0);
        lv_obj_set_style_border_opa(g_side_foot, LV_OPA_60, 0);
        flex_col(g_side_foot, 8);
        refresh_tabs();
        refresh_meta();
        return;
    }

    g_tabbar = box(parent);
    lv_obj_set_width(g_tabbar, lv_pct(100));
    lv_obj_set_height(g_tabbar, g_m.tab_h);
    lv_obj_set_style_pad_left(g_tabbar, g_m.pad, 0);
    lv_obj_set_style_pad_right(g_tabbar, g_m.pad, 0);
    lv_obj_set_style_pad_bottom(g_tabbar, g_m.compact ? 10 : 6, 0);
    flex_row(g_tabbar, g_m.compact ? 8 : 6);
    refresh_tabs();
}

void build_content(lv_obj_t *parent, bool vertical)
{
    g_content = box(parent);
    lv_obj_set_flex_grow(g_content, 1);
    lv_obj_set_width(g_content, vertical ? 0 : lv_pct(100));
    if (vertical) lv_obj_set_height(g_content, lv_pct(100));
    lv_obj_set_style_pad_left(g_content, g_m.pad, 0);
    lv_obj_set_style_pad_right(g_content, g_m.pad, 0);
    lv_obj_set_style_pad_bottom(g_content, g_m.compact ? 12 : 12, 0);
    flex_col(g_content, 8);

    g_card = lv_obj_create(g_content);
    lv_obj_remove_style_all(g_card);
    lv_obj_set_width(g_card, lv_pct(100));
    lv_obj_set_flex_grow(g_card, 1);
    lv_obj_set_style_bg_color(g_card, lv_color_hex(c_surface()), 0);
    lv_obj_set_style_bg_opa(g_card, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(g_card, 1, 0);
    lv_obj_set_style_border_color(g_card, lv_color_hex(c_border()), 0);
    lv_obj_set_style_radius(g_card, g_m.radius, 0);
    lv_obj_set_style_clip_corner(g_card, true, 0);
    flex_col(g_card, 0);

    g_output_scroll = lv_obj_create(g_card);
    lv_obj_remove_style_all(g_output_scroll);
    lv_obj_set_width(g_output_scroll, lv_pct(100));
    lv_obj_set_flex_grow(g_output_scroll, 1);
    lv_obj_add_flag(g_output_scroll, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(g_output_scroll, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(g_output_scroll, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_pad_left(g_output_scroll, g_m.compact ? 16 : 14, 0);
    lv_obj_set_style_pad_right(g_output_scroll, g_m.compact ? 12 : 10, 0);
    lv_obj_set_style_pad_top(g_output_scroll, g_m.compact ? 14 : 10, 0);
    lv_obj_set_style_pad_bottom(g_output_scroll, 6, 0);
    lv_obj_set_style_width(g_output_scroll, 6, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_color(g_output_scroll, lv_color_hex(c_border()), LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(g_output_scroll, LV_OPA_COVER, LV_PART_SCROLLBAR);
    lv_obj_set_style_radius(g_output_scroll, 6, LV_PART_SCROLLBAR);

    g_output = label(g_output_scroll, "", g_m.mono, c_text());
    lv_obj_set_width(g_output, lv_pct(100));
    lv_label_set_long_mode(g_output, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_line_space(g_output, g_m.compact ? 4 : 2, 0);

    g_welcome = label(g_card, T("terminal.welcome"), g_m.small, c_dim());
    lv_obj_add_flag(g_welcome, LV_OBJ_FLAG_IGNORE_LAYOUT);
    lv_obj_set_width(g_welcome, lv_pct(82));
    lv_label_set_long_mode(g_welcome, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(g_welcome, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(g_welcome, LV_ALIGN_CENTER, 0, -6);

    lv_obj_t *input_row = box(g_card);
    lv_obj_set_width(input_row, lv_pct(100));
    lv_obj_set_height(input_row, g_m.input_h);
    lv_obj_set_style_border_width(input_row, 1, 0);
    lv_obj_set_style_border_side(input_row, LV_BORDER_SIDE_TOP, 0);
    lv_obj_set_style_border_color(input_row, lv_color_hex(c_border()), 0);
    lv_obj_set_style_pad_left(input_row, g_m.compact ? 16 : 12, 0);
    lv_obj_set_style_pad_right(input_row, g_m.compact ? 12 : 10, 0);
    flex_row(input_row, 8);
    lv_obj_add_flag(input_row, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(input_row, input_clicked, LV_EVENT_CLICKED, nullptr);
    label(input_row, "$", g_m.mono, c_accent());

    g_input = lv_textarea_create(input_row);
    lv_obj_set_flex_grow(g_input, 1);
    lv_obj_set_width(g_input, 1);
    lv_textarea_set_one_line(g_input, true);
    lv_obj_set_height(g_input, g_m.mono->line_height + 2);
    lv_textarea_set_placeholder_text(g_input, (std::string(" ") + T("terminal.placeholder")).c_str());
    lv_obj_set_style_bg_opa(g_input, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(g_input, 0, 0);
    lv_obj_set_style_pad_all(g_input, 0, 0);
    lv_obj_set_style_text_font(g_input, g_m.mono, 0);
    lv_obj_set_style_text_color(g_input, lv_color_hex(c_text()), 0);
    lv_obj_set_style_text_color(g_input, lv_color_hex(c_dim()), LV_PART_TEXTAREA_PLACEHOLDER);
    lv_obj_set_style_border_width(g_input, 0, LV_STATE_FOCUSED);
    lv_obj_set_style_border_width(g_input, 0, LV_STATE_FOCUS_KEY);
    lv_obj_set_style_outline_width(g_input, 0, LV_STATE_FOCUSED);
    lv_obj_set_style_outline_width(g_input, 0, LV_STATE_FOCUS_KEY);
    lv_obj_set_style_bg_color(g_input, lv_color_hex(c_accent()), LV_PART_CURSOR);
    lv_obj_set_style_bg_opa(g_input, LV_OPA_COVER, LV_PART_CURSOR);
    lv_obj_add_event_cb(g_input, input_ready, LV_EVENT_READY, nullptr);
    lv_obj_add_event_cb(g_input, input_clicked, LV_EVENT_CLICKED, nullptr);
    if (!g_m.compact) focus_input();

    lv_obj_t *kbd_btn = lv_button_create(input_row);
    lv_obj_remove_style_all(kbd_btn);
    lv_obj_add_flag(kbd_btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_height(kbd_btn, g_m.compact ? 48 : 28);
    lv_obj_set_style_pad_left(kbd_btn, g_m.compact ? 12 : 7, 0);
    lv_obj_set_style_pad_right(kbd_btn, g_m.compact ? 12 : 7, 0);
    lv_obj_set_style_radius(kbd_btn, g_m.compact ? 8 : 6, 0);
    lv_obj_set_style_bg_opa(kbd_btn, 0, 0);
    g_kbd_label = label(kbd_btn, T("terminal.keyboard"), g_m.small, c_dim());
    lv_obj_center(g_kbd_label);
    lv_obj_add_event_cb(kbd_btn, [](lv_event_t *) { show_keyboard(!g_keyboard_visible); },
                        LV_EVENT_CLICKED, nullptr);
    g_kbd_button = kbd_btn;

    lv_obj_t *run = lv_button_create(input_row);
    lv_obj_remove_style_all(run);
    lv_obj_add_flag(run, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_height(run, g_m.compact ? 48 : 28);
    lv_obj_set_style_pad_left(run, g_m.compact ? 16 : 9, 0);
    lv_obj_set_style_pad_right(run, g_m.compact ? 16 : 9, 0);
    lv_obj_set_style_radius(run, g_m.compact ? 8 : 6, 0);
    lv_obj_set_style_bg_color(run, lv_color_hex(c_accent()), 0);
    lv_obj_set_style_bg_opa(run, LV_OPA_COVER, 0);
    lv_obj_t *run_label = label(run, T("terminal.send"), g_m.small, 0xffffff);
    lv_obj_center(run_label);
    lv_obj_add_event_cb(run, [](lv_event_t *) { execute_input(); },
                        LV_EVENT_CLICKED, nullptr);

    g_keyboard = lv_keyboard_create(g_content);
    lv_obj_set_width(g_keyboard, lv_pct(100));
    lv_obj_set_height(g_keyboard, g_m.keyboard_h);
    lv_obj_add_flag(g_keyboard, LV_OBJ_FLAG_HIDDEN);
    lv_keyboard_set_textarea(g_keyboard, g_input);
    lv_keyboard_set_mode(g_keyboard, LV_KEYBOARD_MODE_TEXT_LOWER);
    lv_obj_set_style_bg_color(g_keyboard, lv_color_hex(c_surface2()), 0);
    lv_obj_set_style_text_font(g_keyboard, g_m.keyboard, 0);
    lv_obj_set_style_text_color(g_keyboard, lv_color_hex(c_text()), 0);
    lv_obj_set_style_radius(g_keyboard, g_m.radius, 0);
    lv_obj_set_style_border_width(g_keyboard, 1, 0);
    lv_obj_set_style_border_color(g_keyboard, lv_color_hex(c_border()), 0);
    lv_obj_set_style_bg_color(g_keyboard, lv_color_hex(c_surface()),
                              LV_PART_ITEMS);
    lv_obj_set_style_bg_opa(g_keyboard, LV_OPA_COVER, LV_PART_ITEMS);
    lv_obj_set_style_text_color(g_keyboard, lv_color_hex(c_text()),
                                LV_PART_ITEMS);
    lv_obj_set_style_text_font(g_keyboard, g_m.keyboard,
                               LV_PART_ITEMS);
    lv_obj_set_style_radius(g_keyboard, g_m.compact ? 8 : 6, LV_PART_ITEMS);
    lv_obj_set_style_border_width(g_keyboard, 0, LV_PART_ITEMS);
    lv_obj_set_style_bg_color(g_keyboard, lv_color_hex(c_accent()),
                              (lv_style_selector_t)(LV_PART_ITEMS | LV_STATE_PRESSED));
    lv_obj_set_style_text_color(g_keyboard, lv_color_hex(0xffffff),
                                (lv_style_selector_t)(LV_PART_ITEMS | LV_STATE_PRESSED));
    lv_obj_add_event_cb(g_keyboard, keyboard_ready, LV_EVENT_READY, nullptr);
    lv_obj_add_event_cb(g_keyboard, keyboard_cancel, LV_EVENT_CANCEL, nullptr);
}

void build_ui()
{
    lv_obj_set_style_bg_color(g_root, lv_color_hex(c_bg()), 0);
    lv_obj_set_style_bg_opa(g_root, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(g_root, 0, 0);
    lv_obj_set_style_border_width(g_root, 0, 0);
    flex_col(g_root, 0);

    build_header();
    if (g_m.compact)
    {
        build_tabs(g_root, false);
        build_content(g_root, false);
    }
    else
    {
        lv_obj_t *body = box(g_root);
        lv_obj_set_width(body, lv_pct(100));
        lv_obj_set_flex_grow(body, 1);
        flex_row(body, 0);
        build_tabs(body, true);
        build_content(body, true);
    }
    refresh_output();
    refresh_meta();
}

} /* namespace */

extern "C" int ldesk_app_main(lv_obj_t *parent)
{
    if (parent == nullptr) return 1;
    g_root = parent;
    lv_obj_set_size(parent, lv_pct(100), lv_pct(100));
    lv_obj_clear_flag(parent, LV_OBJ_FLAG_SCROLLABLE);

    g_has_keyboard = getenv("LDESK_HAS_KEYBOARD") != nullptr &&
                     strcmp(getenv("LDESK_HAS_KEYBOARD"), "1") == 0;
    g_has_mouse = getenv("LDESK_HAS_MOUSE") != nullptr &&
                  strcmp(getenv("LDESK_HAS_MOUSE"), "1") == 0;

    lv_obj_update_layout(parent);
    int width = lv_obj_get_width(parent);
    int height = lv_obj_get_height(parent);
    if (width <= 0) width = lv_display_get_horizontal_resolution(nullptr);
    if (height <= 0) height = lv_display_get_vertical_resolution(nullptr);
    init_metrics(width, height);

    Tab first;
    first.cwd = home_dir();
    first.last_cwd = first.cwd;
    append_welcome(first);
    g_tabs.push_back(first);
    g_active = 0;

    build_ui();
    init_swipe();
    g_poll_timer = lv_timer_create(poll_timer_cb, 60, nullptr);
    if (g_has_mouse) g_hover_timer = lv_timer_create(hover_timer_cb, 50, nullptr);

    const char *autorun = getenv("LDESK_TERM_AUTORUN");
    if (autorun != nullptr && autorun[0] != '\0')
    {
        start_command(g_tabs[g_active], autorun);
    }
    return 0;
}

extern "C" void ldesk_app_deinit(void)
{
    g_swipe.deinit();
    if (g_poll_timer != nullptr)
    {
        lv_timer_delete(g_poll_timer);
        g_poll_timer = nullptr;
    }
    if (g_hover_timer != nullptr)
    {
        lv_timer_delete(g_hover_timer);
        g_hover_timer = nullptr;
    }
    for (Tab &tab : g_tabs)
    {
        if (tab.fd >= 0)
        {
            close(tab.fd);
            tab.fd = -1;
        }
        if (tab.pid > 0)
        {
            kill(tab.pid, SIGKILL);
            int status = 0;
            waitpid(tab.pid, &status, 0);
            tab.pid = -1;
        }
    }
    g_tabs.clear();
    g_about = nullptr;
    g_root = nullptr;
    g_output = nullptr;
    g_welcome = nullptr;
    g_sidebar = nullptr;
    g_side_foot = nullptr;
    g_side_meta = nullptr;
    g_tabs_vertical = false;
    g_input = nullptr;
    g_keyboard = nullptr;
}
