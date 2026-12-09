/**
 * @file    main.cpp
 * @brief   ldesk 入口:加载配置 → 初始化后端 → Shell/应用 → 主循环
 * @note    M3 仍为单进程模型;M4 接入 ldesk-app-host
 * @version 0.2.0
 * @date    2026-11-25
 */
#include <ldesk/app/app_manager.h>
#include <ldesk_build_info.h>
#include <ldesk/backlight.h>
#include <ldesk/core/conf.h>
#include <ldesk/core/crash.h>
#include <ldesk/core/log.h>
#include <ldesk/display/display_backend.h>
#include <ldesk/accel/rga_blitter.h>
#include <ldesk/accel/mpp_jpeg.h>
#include <ldesk/input/input_router.h>
#include <ldesk/shell/shell.h>
#include <ldesk/settings.h>
#include <ldesk/i18n.h>
#include <ldesk/theme.h>

#include <lvgl.h>

#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <unistd.h>

using namespace ldesk;

static char **g_restart_argv = nullptr;
static AppManager *g_app_manager = nullptr;

/**
 * @brief  LVGL tick 来源
 */
static uint32_t tick_ms()
{
    using namespace std::chrono;
    return (uint32_t)duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

/**
 * @brief 重新执行 ldesk 自身,让显示方向等只能启动时应用的设置生效
 */
static void restart_desktop()
{
    LDESK_LOGI("display: restarting ldesk to apply the new orientation");
    /* Suspended app-host processes have already yielded DRM, but they still
       hold their sockets and memory; terminate them before exec. */
    if (g_app_manager != nullptr)
    {
        g_app_manager->close_all();
    }
    fflush(nullptr);
    if (g_restart_argv != nullptr)
    {
        execv("/proc/self/exe", g_restart_argv);
        execv(g_restart_argv[0], g_restart_argv);
    }
    LDESK_LOGE("display: restart failed: %s", strerror(errno));
}

int main(int argc, char *argv[])
{
    g_restart_argv = argv;
    if (log_init("/etc/ldesk/zlog.conf", "zlog.conf") != 0)
    {
        fprintf(stderr,
                "ldesk: zlog init failed (config missing/unreadable, or "
                "/var/log/ldesk.log not writable), fallback to stderr\n");
    }
    ldesk_install_crash_handlers("ldesk");

    printf("============================================================\n");
    printf("\tLVGL Desktop Version: %s\n", LDESK_VERSION);
    printf("\tBuilt info: %s \n\t\tauthor %s@%s\n\t\tbranch %s\n\t\tcommit %s (%s)\n",
           LDESK_BUILD_DATE, LDESK_BUILD_USER, LDESK_BUILD_HOST,
           LDESK_GIT_BRANCH, LDESK_GIT_COMMIT, LDESK_GIT_DIRTY);
    printf("============================================================\n");

    const char *conf_path = "/etc/ldesk/ldesk.ini";
    bool have_conf_path = false;
    for (int idx = 1; idx < argc; idx++)
    {
        const char *arg = argv[idx];
        if (strcmp(arg, "--version") == 0)
        {
            printf("============================================================\n");
            printf("LVGL Desktop Version: %s\n", LDESK_VERSION);
            printf("Built info: %s by %s@%s, branch %s, commit %s (%s)\n",
                   LDESK_BUILD_DATE, LDESK_BUILD_USER, LDESK_BUILD_HOST,
                   LDESK_GIT_BRANCH, LDESK_GIT_COMMIT, LDESK_GIT_DIRTY);
            printf("============================================================\n");
            return 0;
        }
        if (strcmp(arg, "--check-rga") == 0)
        {
            RgaBlitter rga;
            const bool ok = rga.init(true);
            if (ok) LDESK_LOGI("rga: check passed");
            else LDESK_LOGE("rga: check failed");
            log_deinit();
            return ok ? 0 : 1;
        }
        if (strcmp(arg, "--check-mpp") == 0)
        {
            const bool ok = ldesk::mpp_probe();
            if (ok) LDESK_LOGI("mpp: check passed");
            else LDESK_LOGE("mpp: check failed");
            log_deinit();
            return ok ? 0 : 1;
        }
        if (strcmp(arg, "-h") == 0 || strcmp(arg, "--help") == 0)
        {
            printf("usage: ldesk [config.ini] [--version] [--check-rga] "
                   "[--check-mpp]\n");
            return 0;
        }
        if (arg[0] == '-')
        {
            fprintf(stderr, "ldesk: unknown option '%s'\n", arg);
            return 1;
        }
        if (have_conf_path)
        {
            fprintf(stderr, "ldesk: too many arguments\n");
            return 1;
        }
        conf_path = arg;
        have_conf_path = true;
    }
    Conf conf;
    if (conf_load(conf_path, conf) != 0)
    {
        LDESK_LOGE("invalid config: %s", conf_path);
        log_deinit();
        return 1;
    }

    /* Settings → Display stores the user's orientation in settings.ini.  It
       wins over the board default in ldesk.ini; the display backend only reads
       the effective rotation at startup, so a change re-execs the Shell. */
    if (conf.accel.rga == "on" && conf.display.backend != "drm")
    {
        LDESK_LOGE("accel: rga=on requires the DRM display backend (got '%s')",
                   conf.display.backend.c_str());
        log_deinit();
        return 1;
    }
    if (conf.accel.dma_buf == "on" && conf.display.backend != "drm")
    {
        LDESK_LOGE("accel: dma_buf=on requires the DRM display backend (got '%s')",
                   conf.display.backend.c_str());
        log_deinit();
        return 1;
    }
    if (conf.accel.dma2d == "on")
    {
        LDESK_LOGE("accel: dma2d=on but this build has no DMA2D backend");
        log_deinit();
        return 1;
    }
    if (conf.accel.drm_plane == "on")
    {
        LDESK_LOGE("accel: drm_plane=on but DRM plane composition is not implemented");
        log_deinit();
        return 1;
    }
    if (conf.accel.gpu == "on")
    {
        LDESK_LOGE("accel: gpu=on but the GPU/EGL backend is not implemented");
        log_deinit();
        return 1;
    }
    setenv("LDESK_RGA", conf.accel.rga.c_str(), 1);
    setenv("LDESK_DMA_BUF", conf.accel.dma_buf.c_str(), 1);
    setenv("LDESK_MPP", conf.accel.mpp.c_str(), 1);
    if (conf.accel.mpp == "on")
    {
        if (!ldesk::mpp_probe())
        {
            LDESK_LOGE("accel: mpp=on but MPP JPEG decoder initialization failed");
            log_deinit();
            return 1;
        }
    }

    ldesk_settings_init(nullptr);
    {
        const char *saved_rotation = ldesk_settings_get("display.rotation", "");
        if (saved_rotation[0] != '\0')
        {
            const int rotation = atoi(saved_rotation);
            if (rotation == 0 || rotation == 90 || rotation == 180 ||
                rotation == 270)
            {
                conf.display.rotation = rotation;
            }
            else
            {
                LDESK_LOGW("settings: invalid display.rotation '%s', using %d",
                           saved_rotation, conf.display.rotation);
            }
        }
    }

    std::unique_ptr<IDisplayBackend> backend = create_display_backend(conf.display);
    if (backend == nullptr)
    {
        LDESK_LOGE("no display backend available (conf.display.backend=%s)",
                   conf.display.backend.c_str());
        log_deinit();
        return 1;
    }

    lv_init();
    lv_tick_set_cb(tick_ms);
    LDESK_LOGI("render: LVGL software rasterizer, %d draw threads",
               (int)LV_DRAW_SW_DRAW_UNIT_CNT);

    lv_display_t *disp = backend->create_display();
    if (disp == nullptr)
    {
        LDESK_LOGE("create lv display failed");
        log_deinit();
        return 1;
    }
    if (backend->dpi() > 0)
    {
        lv_display_set_dpi(disp, backend->dpi());
    }
#if LV_USE_PERF_MONITOR
    /* LVGL creates the performance overlay as soon as the display exists when
       LV_USE_PERF_MONITOR is enabled. Keep it hidden unless explicitly asked
       for; calling show again would create a second label. */
    if (getenv("LDESK_SHOW_FPS") == nullptr ||
        strcmp(getenv("LDESK_SHOW_FPS"), "1") != 0)
    {
        lv_sysmon_hide_performance(disp);
    }
#endif

    /* 集中输入:在 Shell UI 创建前初始化,以便控件加入默认 focus group */
    InputRouter input;
    {
        /* Install the sink before the capture thread starts. */
        IDisplayBackend *cursor_backend = backend.get();
        input.set_cursor_sink([cursor_backend](int x, int y, bool visible) {
            return cursor_backend->set_cursor(x, y, visible);
        });
    }
    if (!input.init(conf.input, backend->width(), backend->height(),
               conf.display.rotation))
    {
        LDESK_LOGW("input init failed, continuing without input");
    }
    setenv("LDESK_HAS_MOUSE", input.has_mouse() ? "1" : "0", 1);
    setenv("LDESK_HAS_KEYBOARD", input.has_keyboard() ? "1" : "0", 1);
    {
        char diagonal[32];
        snprintf(diagonal, sizeof(diagonal), "%.2f", conf.display.diagonal_in);
        setenv("LDESK_DISPLAY_DIAGONAL_IN", diagonal, 1);
    }

    /* Shell + 应用管理器 */
    AppManager app_manager;
    g_app_manager = &app_manager;
    app_manager.set_runtime(conf.apps.runtime);
    app_manager.process_runtime().set_context(
        backend.get(), &input, &conf.display, &conf.input);
    app_manager.process_runtime().set_restart_callback(restart_desktop);
    const int app_count = app_manager.scan(conf.apps.dir);
    if (app_count < 0)
    {
        LDESK_LOGW("app dir not found: %s", conf.apps.dir.c_str());
    }
    else
    {
        LDESK_LOGI("%d apps registered", app_count);
    }
    /* 运行时设置优先于静态配置:主题 / 语言 / 壁纸 */
    ldesk_settings_init(nullptr);
    if (ldesk_settings_get("theme.mode", "")[0] == '\0')
    {
        ldesk_settings_set("theme.mode", conf.ui.theme.empty() ? "dark" : conf.ui.theme.c_str());
    }
    ldesk_i18n_init(nullptr, ldesk_settings_get("i18n.locale", "zh_CN"));
    ldesk_theme_load(nullptr);

    /* 能力通过环境传给 app-host/inprocess 应用;不把硬件路径写死在 UI 里 */
    setenv("LDESK_BACKLIGHT_DEVICE", conf.backlight.device.c_str(), 1);
    setenv("LDESK_NETWORK_BACKEND", conf.network.backend.c_str(), 1);
    setenv("LDESK_WALLPAPER_DIR", conf.ui.wallpaper_dir.c_str(), 1);
    setenv("LDESK_CJK_FONT", "/opt/ldesk/fonts/NotoSansSC-Regular.ttf", 0);
    if (ldesk_backlight_apply_saved() != LDESK_OK &&
        strcmp(conf.backlight.device.c_str(), "none") != 0)
    {
        LDESK_LOGW("cannot apply saved brightness to %s",
                   conf.backlight.device.c_str());
    }

    std::string wallpaper = conf.ui.wallpaper;
    const char *saved_wallpaper = ldesk_settings_get("ui.wallpaper", "");
    if (saved_wallpaper[0] != '\0') wallpaper = saved_wallpaper;

    lv_obj_t *content = shell_init(lv_screen_active(), &app_manager,
                                   conf.ui.scale, wallpaper);
    app_manager.init(content);
    LDESK_LOGI("enter main loop");

    while (true)
    {
        /* poll 在有输入时立即返回,无输入时按 LVGL 的等待时间休眠。
           wait_ms == 0 表示已有 timer 到期,不能固定睡 5ms;慢帧后再睡
           5ms 会把一次 30fps 的抖动放大成 25ms/帧。 */
        const uint32_t wait_ms = lv_timer_handler();
        const int timeout_ms = wait_ms > 1000 ? 1000 : (int)wait_ms;
        input.poll(timeout_ms);
    }

    input.deinit();
    backend->deinit();
    log_deinit();
    return 0;
}
