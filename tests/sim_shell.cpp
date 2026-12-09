/**
 * @file    sim_shell.cpp
 * @brief   主机端 LVGL Shell 仿真:渲染若干帧后输出 PNG,用于自测 UI
 */
#include <ldesk/app/app_manager.h>
#include <ldesk/core/conf.h>
#include <ldesk/core/log.h>
#include <ldesk/display/sim_display_backend.h>
#include <ldesk/input/input_router.h>
#include <ldesk/shell/shell.h>
#include <ldesk/settings.h>
#include <ldesk/i18n.h>
#include <ldesk/theme.h>
#include <ldesk/ui/font.h>
#include <ldesk/util/png_writer.h>

#include <lvgl.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <unistd.h>
#include <vector>

/* Inprocess app runtime resolves these host symbols from the executable. */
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
    if (parent == nullptr || path == nullptr) return nullptr;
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

namespace
{

int g_width = 800;
int g_height = 480;

std::vector<uint8_t> g_frame;
int16_t g_pointer_x = 0;
int16_t g_pointer_y = 0;
lv_indev_state_t g_pointer_state = LV_INDEV_STATE_RELEASED;

void pointer_read(lv_indev_t *, lv_indev_data_t *data)
{
    data->point.x = g_pointer_x;
    data->point.y = g_pointer_y;
    data->state = g_pointer_state;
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
    const uint32_t px = lv_color_format_get_size(LV_COLOR_FORMAT_ARGB8888);
    for (int32_t row = 0; row < h; row++)
    {
        const uint8_t *src = px_map + (size_t)row * w * px;
        uint8_t *dst = g_frame.data() +
                       ((size_t)(area->y1 + row) * g_width + area->x1) * 4;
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
    const std::string app_dir = (argc > 1) ? argv[1] : "build/apps";
    const std::string wallpaper = (argc > 2) ? argv[2] : "resources/wallpaper.jpg";
    const std::string output = (argc > 3) ? argv[3] : "/tmp/ldesk_sim.png";

    ldesk::log_init("/etc/ldesk/zlog.conf", "zlog.conf");

    lv_init();
    lv_tick_set_cb(tick_ms);

    if (const char *w = getenv("LDESK_SIM_WIDTH")) g_width = atoi(w);
    if (const char *h = getenv("LDESK_SIM_HEIGHT")) g_height = atoi(h);
    if (g_width <= 0 || g_height <= 0)
    {
        fprintf(stderr, "sim: invalid size %dx%d\n", g_width, g_height);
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

    lv_indev_t *pointer = lv_indev_create();
    lv_indev_set_type(pointer, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(pointer, pointer_read);

    ldesk::Conf conf;
    conf.ui.wallpaper = wallpaper;

    ldesk_settings_init("/tmp/ldesk_sim_settings.ini");
    ldesk_i18n_init("conf/lang", ldesk_settings_get("i18n.locale", "zh_CN"));
    ldesk_theme_load(nullptr);

    const bool process_mode =
        getenv("LDESK_SIM_RUNTIME") != nullptr &&
        strcmp(getenv("LDESK_SIM_RUNTIME"), "process") == 0;

    ldesk::SimDisplayBackend sim_backend;
    ldesk::InputRouter input_router;
    ldesk::ConfDisplay display_conf;
    display_conf.backend = "sim";
    display_conf.width = g_width;
    display_conf.height = g_height;
    display_conf.rotation = 0;
    if (process_mode)
    {
        sim_backend.init(display_conf);
        input_router.init(conf.input, g_width, g_height, 0);
        setenv("LDESK_APP_HOST", "build-sim/ldesk-app-host", 1);
        setenv("LDESK_APP_HOST_SIM", "1", 1);
        setenv("LDESK_APP_HOST_SIM_HOME_MS", "600", 1);
    }

    ldesk::AppManager mgr;
    mgr.set_runtime(process_mode ? "process" : "inprocess");
    if (process_mode)
    {
        mgr.process_runtime().set_context(&sim_backend, &input_router,
                                          &display_conf, &conf.input);
    }
    int count = mgr.scan(app_dir);
    LDESK_LOGI("sim: %d apps", count);

    lv_obj_t *content = ldesk::shell_init(lv_screen_active(), &mgr,
                                          1.0f, conf.ui.wallpaper);
    mgr.init(content);

    for (int i = 0; i < 12; i++)
    {
        lv_timer_handler();
        usleep(20000);
    }

    auto pump = [](int frames) {
        for (int i = 0; i < frames; i++)
        {
            lv_timer_handler();
            usleep(20000);
        }
    };
    auto click = [&](int x, int y) {
        g_pointer_x = (int16_t)x;
        g_pointer_y = (int16_t)y;
        g_pointer_state = LV_INDEV_STATE_PRESSED;
        pump(3);
        g_pointer_state = LV_INDEV_STATE_RELEASED;
        pump(8);
    };
    auto click_list = [&](const char *list) {
        if (list == nullptr) return;
        std::string text(list);
        size_t pos = 0;
        while (pos < text.size())
        {
            const size_t end = text.find(';', pos);
            const std::string item = text.substr(
                pos, end == std::string::npos ? std::string::npos : end - pos);
            int x = 0, y = 0;
            if (sscanf(item.c_str(), "%d,%d", &x, &y) == 2) click(x, y);
            if (end == std::string::npos) break;
            pos = end + 1;
        }
    };

    click_list(getenv("LDESK_SIM_CLICKS"));

    if (const char *lp = getenv("LDESK_SIM_LONG_PRESS"))
    {
        int x = 0, y = 0, ms = 700;
        if (sscanf(lp, "%d,%d,%d", &x, &y, &ms) >= 2)
        {
            g_pointer_x = (int16_t)x;
            g_pointer_y = (int16_t)y;
            g_pointer_state = LV_INDEV_STATE_PRESSED;
            for (int elapsed = 0; elapsed < ms; elapsed += 16)
            {
                lv_timer_handler();
                usleep(16000);
            }
            g_pointer_state = LV_INDEV_STATE_RELEASED;
            pump(10);
        }
    }

    click_list(getenv("LDESK_SIM_CLICKS_AFTER"));
    if (getenv("LDESK_SIM_SETTLE") != nullptr) pump(30);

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
            printf("%*s%s [%d,%d %dx%d] '%s' bgopa=%d text=%06x\n",
                   depth * 2, "",
                   lv_obj_check_type(o, &lv_label_class) ? "label" :
                   (lv_obj_check_type(o, &lv_button_class) ? "button" : "obj"),
                   (int)a.x1, (int)a.y1, (int)(a.x2 - a.x1 + 1),
                   (int)(a.y2 - a.y1 + 1), text ? text : "",
                   (int)lv_obj_get_style_bg_opa(o, LV_PART_MAIN),
                   (unsigned)lv_color_to_u32(lv_obj_get_style_text_color(o, LV_PART_MAIN)));
            for (uint32_t i = 0; i < lv_obj_get_child_count(o); i++)
            {
                dump(lv_obj_get_child(o, i), depth + 1);
            }
        };
        dump(lv_screen_active(), 0);
    }
    if (!ldesk::write_png(output.c_str(), g_width, g_height, g_frame.data()))
    {
        fprintf(stderr, "sim: write png failed\n");
        return 1;
    }
    printf("sim: %s written\n", output.c_str());
    return 0;
}
