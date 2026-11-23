/**
 * @file    main.cpp
 * @brief   ldesk 入口:加载配置 → 初始化后端 → 起主循环
 * @note    M1 阶段渲染一个测试画面用于验证分辨率/旋转/缩放配置
 * @version 0.1.0
 * @date    2026-11-23
 */
#include "backend/backend.h"
#include "core/app_mgr.h"
#include "core/conf.h"
#include "core/log.h"
#include "shell/shell.h"

#include <lvgl.h>

#include <chrono>
#include <cstdio>
#include <unistd.h>

#if LDESK_HAS_DRM
#include "drm/drm_backend.h"
#endif

using namespace ldesk;

/**
 * @brief  LVGL tick 来源
 */
static uint32_t tick_ms()
{
    using namespace std::chrono;
    return (uint32_t)duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

int main(int argc, char *argv[])
{
    if (log_init("/etc/ldesk/zlog.conf", "zlog.conf") != 0)
    {
        fprintf(stderr, "ldesk: zlog conf not found, fallback to stderr\n");
    }

    const char *conf_path = (argc > 1) ? argv[1] : "/etc/ldesk/ldesk.conf";
    Conf conf;
    if (conf_load(conf_path, conf) != 0)
    {
        LDESK_LOGW("cannot load %s, using defaults", conf_path);
    }

#if LDESK_HAS_DRM
    DrmBackend backend;
#else
#error "no display backend enabled"
#endif

    if (!backend.init(conf.display))
    {
        LDESK_LOGE("backend init failed");
        log_deinit();
        return 1;
    }

    lv_init();
    lv_tick_set_cb(tick_ms);

    lv_display_t *disp = backend.create_lv_display();
    if (disp == nullptr)
    {
        LDESK_LOGE("create lv display failed");
        log_deinit();
        return 1;
    }
    if (backend.dpi() > 0)
    {
        lv_display_set_dpi(disp, backend.dpi());
    }

    /* Shell + 应用管理器 */
    AppManager app_mgr;
    lv_obj_t *content = shell_init(lv_screen_active(), &app_mgr, conf.ui.scale);
    app_mgr.init(content);
    const int app_count = app_mgr.scan(conf.apps.dir);
    if (app_count < 0)
    {
        LDESK_LOGW("app dir not found: %s", conf.apps.dir.c_str());
    }
    else
    {
        LDESK_LOGI("%d apps registered", app_count);
    }
    LDESK_LOGI("enter main loop");

    while (true)
    {
        uint32_t wait_ms = lv_timer_handler();
        usleep((wait_ms > 0 ? wait_ms : 5) * 1000);
    }

    backend.deinit();
    log_deinit();
    return 0;
}
