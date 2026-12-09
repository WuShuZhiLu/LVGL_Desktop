/**
 * @file    app_host.cpp
 * @brief   独立应用进程(让出模型)
 * @note    Shell 启动本进程时已让出 DRM master 和输入设备;
 *          本进程独占显示/输入直到退出。
 */
#include <ldesk/app.h>
#include <ldesk/app_ui.h>
#include <ldesk_build_info.h>
#include <ldesk/core/conf.h>
#include <ldesk/core/crash.h>
#include <ldesk/core/log.h>
#include <ldesk/display/display_backend.h>
#include <ldesk/input/input_router.h>
#include <ldesk/settings.h>
#include <ldesk/i18n.h>
#include <ldesk/theme.h>
#include <ldesk/ui/font.h>

#include <lvgl.h>

#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <chrono>
#include <algorithm>
#include <dlfcn.h>
#include <string>
#include <sys/socket.h>
#include <unistd.h>

extern "C" const char *ldesk_app_tr(const char *key)
{
    return ldesk_i18n_tr(key);
}

extern "C" const ldesk_theme_t *ldesk_app_theme(void)
{
    return ldesk_theme_current();
}

extern "C" const lv_font_t *ldesk_app_font(void)
{
    return ldesk_ui_font();
}

extern "C" const lv_font_t *ldesk_app_font_large(void)
{
    return ldesk_ui_font_large();
}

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
    /* LVGL keeps the source pointer for file-backed images. The string must
       live as long as the image, so allocate it and free it on LV_EVENT_DELETE. */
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

volatile sig_atomic_t g_running = 1;
volatile sig_atomic_t g_close_requested = 0;
volatile sig_atomic_t g_home_requested = 0;
bool g_closing = false;
uint32_t g_close_anim_start = 0;
int g_exit_fd = -1;
void *g_handle = nullptr;
lv_obj_t *g_parent = nullptr;
using AppDeinit = void (*)(void);

void on_term(int)
{
    g_running = 0;
}

uint32_t tick_ms()
{
    using namespace std::chrono;
    return (uint32_t)duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

int env_int(const char *name, int fallback)
{
    const char *value = getenv(name);
    if (value == nullptr)
    {
        return fallback;
    }
    return atoi(value);
}

std::string env_str(const char *name, const char *fallback)
{
    const char *value = getenv(name);
    return (value == nullptr) ? std::string(fallback) : std::string(value);
}

bool load_app(const char *so_path)
{
    void *handle = dlopen(so_path, RTLD_NOW | RTLD_LOCAL);
    if (handle == nullptr)
    {
        LDESK_LOGE("app-host: dlopen %s failed: %s", so_path, dlerror());
        return false;
    }
    using AppMain = int (*)(lv_obj_t *);
    auto entry = (AppMain)dlsym(handle, "ldesk_app_main");
    if (entry == nullptr)
    {
        LDESK_LOGE("app-host: no ldesk_app_main");
        dlclose(handle);
        return false;
    }

    lv_obj_t *parent = lv_obj_create(lv_screen_active());
    lv_obj_set_size(parent, lv_pct(100), lv_pct(100));
    lv_obj_set_style_pad_all(parent, 0, 0);
    lv_obj_set_style_border_width(parent, 0, 0);
    lv_obj_set_style_bg_opa(parent, LV_OPA_TRANSP, 0);
    LDESK_LOGI("app-host: entering ldesk_app_main");
    const int main_result = entry(parent);
    LDESK_LOGI("app-host: ldesk_app_main returned %d", main_result);
    if (main_result != 0)
    {
        LDESK_LOGE("app-host: ldesk_app_main failed");
        lv_obj_delete(parent);
        dlclose(handle);
        return false;
    }
    g_handle = handle;
    g_parent = parent;
    LDESK_LOGI("app-host: screen=%dx%d parent=%dx%d rotation=%d",
            (int)lv_obj_get_width(lv_screen_active()),
            (int)lv_obj_get_height(lv_screen_active()),
            (int)lv_obj_get_width(parent), (int)lv_obj_get_height(parent),
            (int)lv_display_get_rotation(lv_display_get_default()));
    return true;
}

} /* namespace */

namespace
{


void intro_anim_cb(void *var, int32_t value)
{
    lv_obj_t *obj = static_cast<lv_obj_t *>(var);
    if (value < 0) value = 0;
    if (value > 255) value = 255;
    lv_obj_set_style_opa(obj, (lv_opa_t)value, 0);
    /* A full-screen transform_scale forces LVGL to render the whole app into
       an offscreen layer and scale it back on the CPU (about 5x a normal
       frame). A tiny vertical settle keeps the intent without that layer. */
    lv_obj_set_style_translate_y(obj, 14 - 14 * value / 255, 0);
}

void start_intro_animation(lv_obj_t *obj)
{
    if (obj == nullptr) return;
    lv_obj_update_layout(obj);
    lv_obj_set_style_opa(obj, LV_OPA_TRANSP, 0);
    lv_obj_set_style_translate_y(obj, 14, 0);
    lv_anim_t anim;
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, obj);
    lv_anim_set_values(&anim, 0, 255);
    lv_anim_set_duration(&anim, 180);
    lv_anim_set_path_cb(&anim, lv_anim_path_ease_out);
    lv_anim_set_exec_cb(&anim, intro_anim_cb);
    lv_anim_start(&anim);
}

void start_close_animation(lv_obj_t *obj)
{
    if (obj == nullptr) return;
    lv_anim_delete(obj, intro_anim_cb);
    lv_anim_t anim;
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, obj);
    lv_anim_set_values(&anim, 255, 0);
    lv_anim_set_duration(&anim, 140);
    lv_anim_set_path_cb(&anim, lv_anim_path_ease_in);
    lv_anim_set_exec_cb(&anim, intro_anim_cb);
    lv_anim_start(&anim);
}

} /* namespace */

namespace
{

bool write_byte(int fd, char value)
{
    if (fd < 0) return false;
    ssize_t written;
    do
    {
        written = send(fd, &value, 1, MSG_NOSIGNAL);
    } while (written < 0 && errno == EINTR && g_running);
    return written == 1;
}

bool read_byte(int fd, char &value)
{
    if (fd < 0) return false;
    ssize_t got;
    do
    {
        got = recv(fd, &value, 1, 0);
    } while (got < 0 && errno == EINTR && g_running);
    return got == 1;
}

bool write_all(int fd, const void *data, size_t size)
{
    if (fd < 0) return false;
    const uint8_t *bytes = static_cast<const uint8_t *>(data);
    size_t sent = 0;
    while (sent < size)
    {
        ssize_t wrote;
        do
        {
            wrote = send(fd, bytes + sent, size - sent, MSG_NOSIGNAL);
        } while (wrote < 0 && errno == EINTR && g_running);
        if (wrote <= 0) return false;
        sent += (size_t)wrote;
    }
    return true;
}

} /* namespace */

extern "C" void ldesk_app_request_close(void)
{
    if (!g_closing) g_close_requested = 1;
}

extern "C" void ldesk_app_request_home(void)
{
    if (!g_closing) g_home_requested = 1;
}

extern "C" void ldesk_app_open_file(const char *app_id, const char *path)
{
    if (app_id == nullptr || path == nullptr || g_exit_fd < 0) return;
    const size_t app_len = strlen(app_id);
    const size_t path_len = strlen(path);
    if (app_len == 0 || app_len > 255 || path_len > 4096) return;

    uint8_t header[5] = {
        'L',
        (uint8_t)(app_len & 0xff),
        (uint8_t)((app_len >> 8) & 0xff),
        (uint8_t)(path_len & 0xff),
        (uint8_t)((path_len >> 8) & 0xff),
    };
    if (!write_all(g_exit_fd, header, sizeof(header)) ||
        !write_all(g_exit_fd, app_id, app_len) ||
        !write_all(g_exit_fd, path, path_len))
    {
        return;
    }
    /* Let the current app hand the display back; the Shell will start the
       target app with LDESK_APP_FILE after the R handoff. */
    if (!g_closing) g_home_requested = 1;
}

int main()
{
    ldesk::log_init("/etc/ldesk/zlog.conf", "zlog.conf");
    ldesk_install_crash_handlers("ldesk-app-host");

    const std::string so_path = env_str("LDESK_APP_SO", "");
    if (so_path.empty())
    {
        LDESK_LOGE("app-host: LDESK_APP_SO not set");
        return 1;
    }
    LDESK_LOGI("app-host: start so=%s", so_path.c_str());
    {
        const char *fd_text = getenv("LDESK_EXIT_FD");
        if (fd_text != nullptr) g_exit_fd = atoi(fd_text);
    }

    ldesk::ConfDisplay display;
    display.backend = env_str("LDESK_DISPLAY_BACKEND", "drm");
    display.device = env_str("LDESK_DISPLAY_DEVICE", "");
    display.width = env_int("LDESK_DISPLAY_WIDTH", 0);
    display.height = env_int("LDESK_DISPLAY_HEIGHT", 0);
    display.rotation = env_int("LDESK_DISPLAY_ROTATION", 0);

    ldesk::ConfInput input; /* 由 Shell 通过环境变量显式传入 */
    input.touch = env_str("LDESK_INPUT_TOUCH", "");
    input.mouse = env_str("LDESK_INPUT_MOUSE", "auto");
    input.keyboard = env_str("LDESK_INPUT_KEYBOARD", "auto");
    input.softkey = env_str("LDESK_INPUT_SOFTKEY", "off");

    signal(SIGTERM, on_term);
    signal(SIGINT, on_term);

    setenv("LDESK_SYSTEM_VERSION", LDESK_VERSION, 1);
    setenv("LDESK_CJK_FONT", "/opt/ldesk/fonts/NotoSansSC-Regular.ttf", 0);
    ldesk_settings_init(nullptr);
    ldesk_i18n_init(nullptr, ldesk_settings_get("i18n.locale", "zh_CN"));
    ldesk_theme_load(nullptr);

    /* The Shell normally passes its effective rotation in the environment.
       Read the saved value as well so a manually launched app-host uses the
       same orientation. */
    {
        const char *saved_rotation = ldesk_settings_get("display.rotation", "");
        const int rotation = saved_rotation[0] != '\0' ? atoi(saved_rotation) : -1;
        if (rotation == 0 || rotation == 90 || rotation == 180 ||
            rotation == 270)
        {
            display.rotation = rotation;
        }
    }

    /* Keep the Shell's last frame on the panel until this process presents its
       first frame; do not flash a second black buffer during app startup. */
    setenv("LDESK_PRESERVE_DISPLAY", "1", 1);
    auto backend = ldesk::create_display_backend(display);
    if (backend == nullptr)
    {
        LDESK_LOGE("app-host: display backend unavailable");
        return 1;
    }
    backend->acquire();

    lv_init();
    lv_tick_set_cb(tick_ms);
    LDESK_LOGI("render: LVGL software rasterizer, %d draw threads",
               (int)LV_DRAW_SW_DRAW_UNIT_CNT);
    lv_display_t *disp = backend->create_display();
    if (disp == nullptr)
    {
        LDESK_LOGE("app-host: create display failed");
        return 1;
    }
    LDESK_LOGI("app-host: display ready %dx%d rotation=%d",
            (int)lv_display_get_horizontal_resolution(disp),
            (int)lv_display_get_vertical_resolution(disp),
            (int)lv_display_get_rotation(disp));
#if LV_USE_PERF_MONITOR
    /* Same as the Shell: the overlay is auto-created, keep it hidden unless
       LDESK_SHOW_FPS=1, otherwise every app paints it over its header. */
    if (getenv("LDESK_SHOW_FPS") == nullptr ||
        strcmp(getenv("LDESK_SHOW_FPS"), "1") != 0)
    {
        lv_sysmon_hide_performance(disp);
    }
#endif

    ldesk::InputRouter router;
    const bool sim_mode = getenv("LDESK_APP_HOST_SIM") != nullptr;
    {
        ldesk::IDisplayBackend *cursor_backend = backend.get();
        router.set_cursor_sink([cursor_backend](int x, int y, bool visible) {
            return cursor_backend->set_cursor(x, y, visible);
        });
    }
    if (!sim_mode && !router.init(input, backend->width(), backend->height(),
                   display.rotation))
    {
        LDESK_LOGE("app-host: input init failed");
        return 1;
    }
    if (!sim_mode)
    {
        LDESK_LOGI("app-host: input ready mouse=%d keyboard=%d",
                router.has_mouse() ? 1 : 0, router.has_keyboard() ? 1 : 0);
        setenv("LDESK_HAS_MOUSE", router.has_mouse() ? "1" : "0", 1);
        setenv("LDESK_HAS_KEYBOARD", router.has_keyboard() ? "1" : "0", 1);
    }
    else
    {
        /* Diagnostics build: no input devices in the emulated host. */
        setenv("LDESK_HAS_MOUSE", "0", 1);
        setenv("LDESK_HAS_KEYBOARD", "1", 1);
    }

    /* 应用进程不重复解码桌面壁纸:app 根容器本身不透明,启动时先把
       主题底色铺上,省掉每次启动一次全屏 JPEG 解码。 */
    const ldesk_theme_t *th = ldesk_theme_current();
    lv_obj_set_style_bg_color(lv_screen_active(), lv_color_hex(th->bg), 0);
    lv_obj_set_style_bg_opa(lv_screen_active(), LV_OPA_COVER, 0);

    LDESK_LOGI("app-host: loading app %s", so_path.c_str());
    if (!load_app(so_path.c_str()))
    {
        router.deinit();
        backend->deinit();
        return 1;
    }
    if (sim_mode)
    {
        LDESK_LOGD("app-host: intro animation start");
    }
    start_intro_animation(g_parent);
    if (sim_mode)
    {
        LDESK_LOGD("app-host: intro animation done");
        const char *open_app = getenv("LDESK_APP_HOST_SIM_OPEN_APP");
        const char *open_file = getenv("LDESK_APP_HOST_SIM_OPEN_FILE");
        const char *open_when = getenv("LDESK_APP_HOST_SIM_OPEN_WHEN");
        if (open_app != nullptr && open_file != nullptr &&
            (open_when == nullptr || strstr(so_path.c_str(), open_when) != nullptr))
        {
            LDESK_LOGI("app-host: sim open request %s (%s)", open_app, open_file);
            ldesk_app_open_file(open_app, open_file);
        }
    }
    const uint32_t sim_exit_ms = (uint32_t)env_int("LDESK_APP_HOST_SIM_EXIT_MS", 4000);
    const uint32_t sim_home_ms = (uint32_t)env_int("LDESK_APP_HOST_SIM_HOME_MS", 0);
    const auto sim_start = std::chrono::steady_clock::now();
    auto active_start = sim_start;
    int sim_frame = 0;
    bool active = true;
    bool display_owned = true;
    bool first_frame = true;

    while (g_running)
    {
        if (!active)
        {
            /* Background: the Shell owns DRM/input and this process keeps its
               LVGL widget tree and app state.  G resumes, Q terminates. */
            char command = 0;
            if (!read_byte(g_exit_fd, command))
            {
                break;
            }
            if (command == 'Q')
            {
                break;
            }
            if (command != 'G')
            {
                continue;
            }
            backend->acquire();
            display_owned = true;
            if (!sim_mode &&
                !router.resume(input, backend->width(), backend->height(),
                               display.rotation))
            {
                LDESK_LOGW("app-host: input resume failed, continuing");
            }
            backend->restore();
            /* A bottom-swipe leaves the app root translated off-screen. Put it
               back before the process becomes visible again. Avoid replaying
               the intro animation: it adds ~180 ms to every app switch. */
            if (g_parent != nullptr)
            {
                lv_obj_set_style_translate_x(g_parent, 0, 0);
                lv_obj_set_style_translate_y(g_parent, 0, 0);
                lv_obj_set_style_x(g_parent, 0, 0);
                lv_obj_set_style_y(g_parent, 0, 0);
                lv_obj_update_layout(g_parent);
            }
            active = true;
            active_start = std::chrono::steady_clock::now();
            LDESK_LOGI("app-host: resumed");
            continue;
        }

        if (sim_mode &&
            std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - sim_start).count() >=
                (long long)sim_exit_ms)
        {
            break;
        }
        if (g_close_requested == 1 && !g_closing)
        {
            g_closing = true;
            g_close_requested = 2;
            g_close_anim_start = lv_tick_get();
            start_close_animation(g_parent);
        }
        if (g_close_requested == 2 &&
            lv_tick_elaps(g_close_anim_start) >= 150)
        {
            break;
        }

        /* Host-only lifecycle check: let a scripted app-host go home after a
           short active period, then resume on the next G command. */
        if (sim_home_ms > 0)
        {
            const auto active_ms =
                std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::steady_clock::now() - active_start).count();
            if (active_ms >= (long long)sim_home_ms)
            {
                ldesk_app_request_home();
            }
        }

        if (g_home_requested == 1)
        {
            g_home_requested = 0;
            if (!sim_mode)
            {
                router.suspend();
            }
            if (display_owned)
            {
                backend->yield();
                display_owned = false;
            }
            if (!write_byte(g_exit_fd, 'R'))
            {
                g_running = 0;
                break;
            }
            char ack = 0;
            if (!read_byte(g_exit_fd, ack))
            {
                g_running = 0;
                break;
            }
            active = false;
            LDESK_LOGI("app-host: suspended in background");
            continue;
        }

        if (sim_mode)
        {
            LDESK_LOGD("app-host: frame %d begin", sim_frame);
        }
        const uint32_t wait_ms = lv_timer_handler();
        if (first_frame)
        {
            first_frame = false;
            LDESK_LOGI("app-host: first frame presented");
        }
        if (sim_mode)
        {
            LDESK_LOGD("app-host: frame %d done (wait=%u)",
                    sim_frame++, wait_ms);
        }
        /* app-host owns the evdev fds; the Shell's poll loop is not running
           here. Without this call touch events are never moved from evdev into
           the LVGL indev queue. A 0 ms wait means a timer is already due, so
           do not add a fixed sleep after a slow frame. */
        if (!sim_mode)
        {
            const int timeout_ms = wait_ms > 1000 ? 1000 : (int)wait_ms;
            router.poll(timeout_ms);
        }
        else if (wait_ms > 0)
        {
            usleep(std::min<uint32_t>(wait_ms, 16) * 1000);
        }
    }

    if (sim_mode)
    {
        LDESK_LOGI("app-host: loop exited");
    }

    if (active)
    {
        /* App-initiated close: hand the scanout back, then wait for the Shell
           to acknowledge before tearing the widget tree down. */
        if (!sim_mode)
        {
            router.suspend();
        }
        if (display_owned)
        {
            backend->yield();
        }
        if (write_byte(g_exit_fd, 'X'))
        {
            char ack = 0;
            read_byte(g_exit_fd, ack);
        }
    }
    if (g_exit_fd >= 0)
    {
        close(g_exit_fd);
        g_exit_fd = -1;
    }

    if (g_handle != nullptr)
    {
        auto deinit = (AppDeinit)dlsym(g_handle, "ldesk_app_deinit");
        if (deinit != nullptr)
        {
            if (sim_mode) LDESK_LOGD("app-host: app deinit begin");
            deinit();
            if (sim_mode) LDESK_LOGD("app-host: app deinit done");
        }
    }
    /* Delete the widget tree while the app .so is still mapped: LVGL sends
       DELETE events and invokes app callbacks during teardown. Unloading the
       .so first leaves those callback pointers dangling. */
    if (g_parent != nullptr)
    {
        if (sim_mode) LDESK_LOGD("app-host: delete parent begin");
        lv_obj_delete(g_parent);
        g_parent = nullptr;
        if (sim_mode) LDESK_LOGD("app-host: delete parent done");
    }
    if (g_handle != nullptr)
    {
        dlclose(g_handle);
        g_handle = nullptr;
        if (sim_mode) LDESK_LOGD("app-host: app dlclose done");
    }

    router.deinit();
    backend->deinit();
    return 0;
}
