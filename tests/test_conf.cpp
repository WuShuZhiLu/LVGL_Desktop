/**
 * @file    test_conf.cpp
 * @brief   严格 INI 配置解析测试
 */
#include <ldesk/core/conf.h>

#include <cstdio>
#include <fstream>

using namespace ldesk;

static int failed = 0;

#define CHECK(cond)                                                        \
    do                                                                     \
    {                                                                      \
        if (!(cond))                                                       \
        {                                                                  \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            failed++;                                                       \
        }                                                                  \
    } while (0)

static const char *kValid =
    "[display]\n"
    "backend = drm\n"
    "device  = DSI-1\n"
    "width   = 480\n"
    "height  = 800\n"
    "rotation = 0\n"
    "[ui]\n"
    "scale = 1.0\n"
    "theme = dark\n"
    "taskbar_pos = bottom\n"
    "[input]\n"
    "touch = /dev/input/event2\n"
    "mouse = auto\n"
    "keyboard = auto\n"
    "softkey = off\n"
    "touch_swap_xy = off\n"
    "touch_invert_x = off\n"
    "touch_invert_y = off\n"
    "[accel]\n"
    "rga = on\n"
    "dma_buf = on\n"
    "mpp = on\n"
    "dma2d = off\n"
    "drm_plane = off\n"
    "gpu = off\n"
    "[apps]\n"
    "dir = /opt/ldesk/apps\n"
    "runtime = process\n"
    "restart = restart\n";

static int load_text(const char *text, Conf &conf)
{
    const char *path = "/tmp/ldesk_test.ini";
    {
        std::ofstream file(path);
        file << text;
    }
    return conf_load(path, conf);
}

int main()
{
    {
        Conf conf;
        CHECK(conf_load("/nonexistent", conf) != 0);
    }

    {
        Conf conf;
        CHECK(load_text(kValid, conf) == 0);
        CHECK(conf.display.backend == "drm");
        CHECK(conf.display.device == "DSI-1");
        CHECK(conf.display.width == 480);
        CHECK(conf.display.height == 800);
        CHECK(conf.display.rotation == 0);
        CHECK(conf.apps.runtime == "process");
        CHECK(conf.apps.restart == "restart");
        CHECK(conf.accel.rga == "on");
        CHECK(conf.accel.dma_buf == "on");
        CHECK(conf.accel.mpp == "on");
    }

    /* 非法 backend 必须失败 */
    {
        Conf conf;
        std::string bad = kValid;
        bad.replace(bad.find("backend = drm"), 13, "backend = auto");
        CHECK(load_text(bad.c_str(), conf) != 0);
    }

    /* 未知键必须失败 */
    {
        Conf conf;
        std::string bad = std::string(kValid) + "unknown_key = 1\n";
        CHECK(load_text(bad.c_str(), conf) != 0);
    }

    /* 非法旋转必须失败 */
    {
        Conf conf;
        std::string bad = kValid;
        bad.replace(bad.find("rotation = 0"), 12, "rotation = 45");
        CHECK(load_text(bad.c_str(), conf) != 0);
    }

    /* 非法 accel 值必须失败 */
    {
        Conf conf;
        std::string bad = kValid;
        bad.replace(bad.find("rga = on"), 8, "rga = maybe");
        CHECK(load_text(bad.c_str(), conf) != 0);
    }

    /* include:被包含文件先解析,主文件覆盖同名键 */
    {
        {
            std::ofstream base("/tmp/ldesk_test_base.ini");
            base << "[display]\n"
                    "device  = HDMI-A-1\n"
                    "width   = 1280\n"
                    "height  = 720\n";
        }
        const char *text =
            "include = ldesk_test_base.ini\n"
            "[display]\n"
            "width = 800\n"
            "[input]\n"
            "touch = /dev/input/event2\n"
            "[apps]\n"
            "runtime = inprocess\n"
            "restart = none\n";
        Conf conf;
        CHECK(load_text(text, conf) == 0);
        CHECK(conf.display.device == "HDMI-A-1");
        CHECK(conf.display.width == 800);
        CHECK(conf.display.height == 720);
        CHECK(conf.apps.runtime == "inprocess");
    }

    /* 输入校准开关严格校验 */
    {
        Conf conf;
        std::string text = kValid;
        text.replace(text.find("touch_swap_xy = off"), 19, "touch_swap_xy = on");
        CHECK(load_text(text.c_str(), conf) == 0);
        CHECK(conf.input.touch_swap_xy);
    }

    if (failed == 0)
    {
        printf("all tests passed\n");
        return 0;
    }
    printf("%d checks failed\n", failed);
    return 1;
}
