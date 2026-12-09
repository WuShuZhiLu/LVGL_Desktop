/**
 * @file    sim_app.cpp
 * @brief   主机端验证 app-host 渲染路径:深色底 + 插件 UI,输出 PNG 自查
 */
#include <ldesk/util/png_writer.h>
#include <ldesk/settings.h>
#include <ldesk/i18n.h>
#include <ldesk/theme.h>
#include <ldesk/ui/font.h>

#include <lvgl.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <execinfo.h>
#include <signal.h>
#include <deque>
#include <functional>
#include <string>
#include <unistd.h>
#include <vector>

extern "C" const char *ldesk_app_tr(const char *key) { return ldesk_i18n_tr(key); }
extern "C" const ldesk_theme_t *ldesk_app_theme(void) { return ldesk_theme_current(); }
extern "C" const lv_font_t *ldesk_app_font(void) { return ldesk_ui_font(); }
extern "C" const lv_font_t *ldesk_app_font_large(void) { return ldesk_ui_font_large(); }
extern "C" ldesk_status_t ldesk_app_settings_set(const char *key, const char *value)
{
    return ldesk_settings_set(key, value);
}

extern "C" lv_obj_t *ldesk_app_image_create(lv_obj_t *parent, const char *path)
{
    if (parent == nullptr || path == nullptr)
    {
        return nullptr;
    }
    auto *source = new std::string(std::string("S:") + path);
    lv_obj_t *img = lv_image_create(parent);
    if (img == nullptr)
    {
        delete source;
        return nullptr;
    }
    lv_image_set_src(img, source->c_str());
    lv_obj_set_size(img, 120, 120);
    lv_image_set_align(img, LV_IMAGE_ALIGN_STRETCH);
    lv_obj_add_event_cb(img, [](lv_event_t *e) {
        delete static_cast<std::string *>(lv_event_get_user_data(e));
    }, LV_EVENT_DELETE, source);
    return img;
}

extern "C" void ldesk_app_request_close(void)
{
    printf("sim_app: close requested\n");
}

extern "C" void ldesk_app_request_home(void)
{
    /* Host app tests have no supervisor, so "home" is the same observable
       action as close. */
    printf("sim_app: close requested\n");
}

extern "C" void ldesk_app_open_file(const char *app_id, const char *path)
{
    printf("sim_app: open %s (%s)\n", app_id != nullptr ? app_id : "?",
           path != nullptr ? path : "?");
}

namespace
{

void abort_backtrace(int)
{
    void *frames[64];
    const int n = backtrace(frames, 64);
    backtrace_symbols_fd(frames, n, 2);
    _exit(1);
}

int g_width = 800;
int g_height = 480;

std::vector<uint8_t> g_frame;
lv_indev_t *g_indev = nullptr;
int16_t g_pointer_x = 0;
int16_t g_pointer_y = 0;
lv_indev_state_t g_pointer_state = LV_INDEV_STATE_RELEASED;

std::deque<uint32_t> g_keys;
uint32_t g_key = 0;
lv_indev_state_t g_key_state = LV_INDEV_STATE_RELEASED;
bool g_key_release_pending = false;

void indev_read(lv_indev_t *, lv_indev_data_t *data)
{
    data->point.x = g_pointer_x;
    data->point.y = g_pointer_y;
    data->state = g_pointer_state;
}

void key_read(lv_indev_t *, lv_indev_data_t *data)
{
    if (g_key_release_pending)
    {
        data->key = g_key;
        data->state = LV_INDEV_STATE_RELEASED;
        g_key_release_pending = false;
        g_key_state = LV_INDEV_STATE_RELEASED;
        return;
    }
    if (!g_keys.empty())
    {
        g_key = g_keys.front();
        g_keys.pop_front();
        data->key = g_key;
        data->state = LV_INDEV_STATE_PRESSED;
        g_key_state = LV_INDEV_STATE_PRESSED;
        g_key_release_pending = true;
        return;
    }
    data->key = g_key;
    data->state = LV_INDEV_STATE_RELEASED;
    g_key_state = LV_INDEV_STATE_RELEASED;
}

uint32_t tick_ms()
{
    using namespace std::chrono;
    return (uint32_t)duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

void flush_cb(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map)
{
    const int32_t w = lv_area_get_width(area);
    const int32_t h = lv_area_get_height(area);
    for (int32_t row = 0; row < h; row++)
    {
        const uint8_t *src = px_map + (size_t)row * w * 4;
        uint8_t *dst = g_frame.data() + ((size_t)(area->y1 + row) * g_width + area->x1) * 4;
        for (int32_t col = 0; col < w; col++)
        {
            dst[col * 4 + 0] = src[col * 4 + 2];
            dst[col * 4 + 1] = src[col * 4 + 1];
            dst[col * 4 + 2] = src[col * 4 + 0];
            dst[col * 4 + 3] = src[col * 4 + 3];
        }
    }
    lv_display_flush_ready(disp);
}

} /* namespace */

int main(int argc, char **argv)
{
    const std::string so_path = (argc > 1) ? argv[1] : "apps/settings/libsettings.so";
    const std::string output = (argc > 2) ? argv[2] : "/tmp/ldesk_sim_app.png";

    signal(SIGABRT, abort_backtrace);
    lv_init();
    lv_tick_set_cb(tick_ms);

    if (const char *w = getenv("LDESK_SIM_WIDTH")) g_width = atoi(w);
    if (const char *h = getenv("LDESK_SIM_HEIGHT")) g_height = atoi(h);
    if (g_width <= 0 || g_height <= 0)
    {
        fprintf(stderr, "sim_app: invalid display size %dx%d\n", g_width, g_height);
        return 1;
    }
    g_frame.assign((size_t)g_width * g_height * 4, 0);
    std::vector<uint8_t> draw_buf((size_t)g_width * g_height * 4);
    lv_display_t *disp = lv_display_create(g_width, g_height);
#if LV_USE_PERF_MONITOR
    if (getenv("LDESK_SHOW_FPS") == nullptr ||
        strcmp(getenv("LDESK_SHOW_FPS"), "1") != 0)
    {
        lv_sysmon_hide_performance(disp);
    }
#endif
    lv_display_set_color_format(disp, LV_COLOR_FORMAT_ARGB8888);
    lv_display_set_flush_cb(disp, flush_cb);
    lv_display_set_buffers(disp, draw_buf.data(), nullptr, draw_buf.size(),
                            LV_DISPLAY_RENDER_MODE_FULL);
    g_indev = lv_indev_create();
    lv_indev_set_type(g_indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(g_indev, indev_read);

    lv_group_t *group = lv_group_create();
    lv_group_set_default(group);
    lv_indev_t *keypad = lv_indev_create();
    lv_indev_set_type(keypad, LV_INDEV_TYPE_KEYPAD);
    lv_indev_set_read_cb(keypad, key_read);
    lv_indev_set_group(keypad, group);

    ldesk_settings_init("/tmp/ldesk_sim_settings.ini");
    ldesk_i18n_init("conf/lang", ldesk_settings_get("i18n.locale", "zh_CN"));
    ldesk_theme_load(nullptr);
    const ldesk_theme_t *th = ldesk_theme_current();
    lv_obj_set_style_bg_color(lv_screen_active(), lv_color_hex(th->bg), 0);
    lv_obj_set_style_bg_opa(lv_screen_active(), LV_OPA_COVER, 0);

    void *handle = dlopen(so_path.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (handle == nullptr)
    {
        fprintf(stderr, "sim_app: dlopen %s failed: %s\n", so_path.c_str(), dlerror());
        return 1;
    }
    using AppMain = int (*)(lv_obj_t *);
    auto entry = (AppMain)dlsym(handle, "ldesk_app_main");
    if (entry == nullptr)
    {
        fprintf(stderr, "sim_app: no ldesk_app_main\n");
        return 1;
    }
    lv_obj_t *parent = lv_obj_create(lv_screen_active());
    lv_obj_set_size(parent, lv_pct(100), lv_pct(100));
    lv_obj_set_style_pad_all(parent, 0, 0);
    lv_obj_set_style_border_width(parent, 0, 0);
    lv_obj_set_style_bg_opa(parent, LV_OPA_TRANSP, 0);
    if (entry(parent) != 0)
    {
        fprintf(stderr, "sim_app: ldesk_app_main failed\n");
        return 1;
    }

    if (getenv("LDESK_SIM_MOVE") != nullptr)
    {
        int mx = 0, my = 0;
        if (sscanf(getenv("LDESK_SIM_MOVE"), "%d,%d", &mx, &my) == 2)
        {
            g_pointer_x = (int16_t)mx;
            g_pointer_y = (int16_t)my;
            g_pointer_state = LV_INDEV_STATE_RELEASED;
        }
    }
    for (int i = 0; i < 12; i++)
    {
        lv_timer_handler();
        usleep(20000);
    }

    if (const char *keys = getenv("LDESK_SIM_KEYS"))
    {
        for (const char *p = keys; *p != '\0'; p++)
        {
            if (*p == '\\' && p[1] != '\0')
            {
                p++;
                if (*p == 'n') g_keys.push_back(LV_KEY_ENTER);
                else if (*p == 'b') g_keys.push_back(LV_KEY_BACKSPACE);
                else g_keys.push_back((uint8_t)*p);
                continue;
            }
            g_keys.push_back((uint8_t)*p);
        }
    }

    auto do_drag = [](const char *drag) {
        if (drag == nullptr) return;
        int x1 = 0, y1 = 0, x2 = 0, y2 = 0;
        if (sscanf(drag, "%d,%d,%d,%d", &x1, &y1, &x2, &y2) != 4) return;
        g_pointer_x = (int16_t)x1;
        g_pointer_y = (int16_t)y1;
        g_pointer_state = LV_INDEV_STATE_PRESSED;
        lv_timer_handler();
        usleep(40000);
        for (int step = 1; step <= 10; step++)
        {
            g_pointer_x = (int16_t)(x1 + (x2 - x1) * step / 10);
            g_pointer_y = (int16_t)(y1 + (y2 - y1) * step / 10);
            lv_timer_handler();
            usleep(20000);
        }
        g_pointer_state = LV_INDEV_STATE_RELEASED;
        lv_timer_handler();
        usleep(60000);
        for (int i = 0; i < 6; i++)
        {
            lv_timer_handler();
            usleep(20000);
        }
    };
    do_drag(getenv("LDESK_SIM_DRAG"));

    std::string clicks = getenv("LDESK_SIM_CLICKS") != nullptr
                             ? getenv("LDESK_SIM_CLICKS")
                             : (getenv("LDESK_SIM_CLICK") != nullptr
                                    ? getenv("LDESK_SIM_CLICK") : "");
    size_t click_pos = 0;
    while (click_pos < clicks.size())
    {
        size_t click_end = clicks.find(';', click_pos);
        if (click_end == std::string::npos) click_end = clicks.size();
        int x = 0, y = 0;
        if (sscanf(clicks.substr(click_pos, click_end - click_pos).c_str(),
                   "%d,%d", &x, &y) == 2)
        {
            g_pointer_x = (int16_t)x;
            g_pointer_y = (int16_t)y;
            g_pointer_state = LV_INDEV_STATE_PRESSED;
            lv_timer_handler();
            usleep(40000);
            g_pointer_state = LV_INDEV_STATE_RELEASED;
            lv_timer_handler();
            usleep(40000);
            for (int i = 0; i < 8; i++)
            {
                lv_timer_handler();
                usleep(20000);
            }
        }
        click_pos = click_end + 1;
    }
    do_drag(getenv("LDESK_SIM_DRAG_AFTER"));
    if (!g_keys.empty() || getenv("LDESK_SIM_SETTLE") != nullptr)
    {
        for (int i = 0; i < 60; i++)
        {
            lv_timer_handler();
            usleep(20000);
        }
    }
    if (getenv("LDESK_SIM_DUMP") != nullptr)
    {
        std::function<void(lv_obj_t *, int)> dump = [&](lv_obj_t *o, int depth) {
            lv_area_t a;
            lv_obj_get_coords(o, &a);
            const char *text = "";
            if (lv_obj_check_type(o, &lv_label_class))
            {
                text = lv_label_get_text(o);
            }
            printf("%*s%s [%d,%d %dx%d] '%s'\n", depth * 2, "",
                   lv_obj_check_type(o, &lv_label_class) ? "label" :
                   (lv_obj_check_type(o, &lv_button_class) ? "button" : "obj"),
                   (int)a.x1, (int)a.y1, (int)(a.x2 - a.x1 + 1),
                   (int)(a.y2 - a.y1 + 1), text ? text : "");
            for (uint32_t i = 0; i < lv_obj_get_child_count(o); i++)
            {
                dump(lv_obj_get_child(o, i), depth + 1);
            }
        };
        dump(lv_screen_active(), 0);
    }
    if (!ldesk::write_png(output.c_str(), g_width, g_height, g_frame.data()))
    {
        fprintf(stderr, "sim_app: write png failed\n");
        return 1;
    }
    printf("sim_app: %s written\n", output.c_str());
    return 0;
}
