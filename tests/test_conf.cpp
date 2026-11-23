/**
 * @file    test_conf.cpp
 * @brief   配置解析单元测试(轻量断言,不引入测试框架)
 * @version 0.1.0
 * @date    2026-11-23
 */
#include "core/conf.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>

using namespace ldesk;

static int failed = 0;

#define CHECK(cond)                                                        \
    do                                                                     \
    {                                                                      \
        if (!(cond))                                                       \
        {                                                                  \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);\
            failed++;                                                       \
        }                                                                  \
    } while (0)

/**
 * @brief  写一个临时配置文件并解析
 */
static Conf load_text(const char *text)
{
    const char *path = "/tmp/ldesk_test.conf";
    {
        std::ofstream file(path);
        file << text;
    }
    Conf conf;
    conf_load(path, conf);
    return conf;
}

int main()
{
    /* 默认值 */
    {
        Conf conf;
        CHECK(conf_load("/nonexistent", conf) != 0);
        CHECK(conf.ui.scale == 1.0f);
        CHECK(conf.display.rotation == 0);
        CHECK(conf.display.dpi == 0);
    }

    /* 完整字段 + 注释 + 多余空白 */
    {
        const char *text =
            "; comment line\n"
            "[display]\n"
            "connector = HDMI-A-1\n"
            "width = 1280\n"
            "height = 720\n"
            "rotation = 90\n"
            "dpi = 210\n"
            "\n"
            "[ui]\n"
            "scale = 1.5\n"
            "theme = light\n"
            "[accel]\n"
            "rga = off\n";
        Conf conf = load_text(text);
        CHECK(conf.display.connector == "HDMI-A-1");
        CHECK(conf.display.width == 1280);
        CHECK(conf.display.height == 720);
        CHECK(conf.display.rotation == 90);
        CHECK(conf.display.dpi == 210);
        CHECK(conf.ui.scale == 1.5f);
        CHECK(conf.ui.theme == "light");
        CHECK(conf.accel.rga == "off");
    }

    /* dpi=auto 归一为 0;未知键忽略;坏值保默认 */
    {
        const char *text =
            "[display]\n"
            "dpi = auto\n"
            "rotation = abc\n"
            "unknown_key = 1\n";
        Conf conf = load_text(text);
        CHECK(conf.display.dpi == 0);
        CHECK(conf.display.rotation == 0);
    }

    if (failed == 0)
    {
        printf("all tests passed\n");
        return 0;
    }
    printf("%d checks failed\n", failed);
    return 1;
}
