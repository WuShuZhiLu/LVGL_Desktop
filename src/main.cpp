/**
 * @file    main.cpp
 * @brief   ldesk 入口:加载配置 → 初始化后端 → 起主循环
 * @note    M1 阶段渲染一个测试画面用于验证分辨率/旋转/缩放配置
 * @version 0.1.0
 * @date    2026-11-23
 */
#include "backend/backend.h"
#include "core/conf.h"
#include "core/log.h"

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

/**
 * @brief  M1 测试画面:渐变背景 + 版本文字,验证渲染通路
 */
static void make_test_screen(lv_obj_t *scr, int dpi, float scale)
{
    lv_obj_set_style_bg_color(scr, lv_color_hex(0x101828), 0);

    lv_obj_t *label = lv_label_create(scr);
    lv_label_set_text_fmt(label, "ldesk M1\n%d dpi  scale %.2f", dpi, scale);
    lv_obj_set_style_text_color(label, lv_color_hex(0xffffff), 0);
    lv_obj_set_style_text_font(label, &lv_font_montserrat_28, 0);
    lv_obj_center(label);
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

    make_test_screen(lv_screen_active(), backend.dpi(), conf.ui.scale);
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
