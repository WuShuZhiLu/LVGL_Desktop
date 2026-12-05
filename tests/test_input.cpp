/**
 * @file    test_input.cpp
 * @brief   输入坐标变换与事件枚举测试(纯逻辑,不依赖 evdev)
 * @version 0.3.0
 * @date    2026-11-25
 */
#include <ldesk/input/input_event.h>
#include <ldesk/ipc/protocol.h>

#include <cstdio>

using namespace ldesk;

static int failed = 0;

#define CHECK(cond)                                                         \
    do                                                                      \
    {                                                                       \
        if (!(cond))                                                        \
        {                                                                   \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            failed++;                                                       \
        }                                                                   \
    } while (0)

/* 内部事件与 IPC 事件数值一致,M4 可直接转发 */
static_assert((uint16_t)InputKind::PointerMotion == (uint16_t)ipc::InputKind::PointerMotion,
              "InputKind must match IPC");
static_assert((uint16_t)InputKind::PointerButton == (uint16_t)ipc::InputKind::PointerButton,
              "InputKind must match IPC");
static_assert((uint16_t)InputKind::PointerAxis == (uint16_t)ipc::InputKind::PointerAxis,
              "InputKind must match IPC");
static_assert((uint16_t)InputKind::Key == (uint16_t)ipc::InputKind::Key,
              "InputKind must match IPC");
static_assert((uint16_t)InputKind::Touch == (uint16_t)ipc::InputKind::Touch,
              "InputKind must match IPC");
static_assert((uint16_t)InputKind::Focus == (uint16_t)ipc::InputKind::Focus,
              "InputKind must match IPC");

int main()
{
    /* evdev 轴范围 → 屏幕像素 */
    CHECK(input_scale_axis(100, 100, 900, 800) == 0);
    CHECK(input_scale_axis(900, 100, 900, 800) == 799);
    CHECK(input_scale_axis(500, 100, 900, 800) == 399); /* 0.5 * 799 取整 */
    CHECK(input_scale_axis(5000, 100, 900, 800) == 799);   /* 上溢裁剪 */
    CHECK(input_scale_axis(-100, 100, 900, 800) == 0);     /* 下溢裁剪 */
    CHECK(input_scale_axis(10, 0, 0, 800) == 10);          /* 非法范围按原值裁剪 */
    CHECK(input_scale_axis(10, 0, 0, 0) == 0);             /* 零尺寸 */

    /* 触摸校准:不开启时保持原值 */
    {
        int32_t x = 120;
        int32_t y = 600;
        input_transform_touch(x, y, 480, 800, false, false, false);
        CHECK(x == 120);
        CHECK(y == 600);
    }

    /* 交换轴:先交换,再在交换后的坐标系里反向 */
    {
        int32_t x = 120;
        int32_t y = 600;
        input_transform_touch(x, y, 800, 480, true, false, false);
        CHECK(x == 600);
        CHECK(y == 120);
    }

    /* X/Y 反向 */
    {
        int32_t x = 120;
        int32_t y = 600;
        input_transform_touch(x, y, 480, 800, false, true, true);
        CHECK(x == 479 - 120);
        CHECK(y == 799 - 600);
    }

    /* 旋转:与 LVGL indev 的坐标变换一致 */
    {
        int32_t x = 10;
        int32_t y = 20;
        input_rotate_to_logical(x, y, 480, 800, 0);
        CHECK(x == 10 && y == 20);
    }
    {
        int32_t x = 10;
        int32_t y = 20;
        input_rotate_to_logical(x, y, 480, 800, 1);
        CHECK(x == 779 && y == 10);
    }
    {
        int32_t x = 10;
        int32_t y = 20;
        input_rotate_to_logical(x, y, 480, 800, 2);
        CHECK(x == 469 && y == 779);
    }
    {
        int32_t x = 10;
        int32_t y = 20;
        input_rotate_to_logical(x, y, 480, 800, 3);
        CHECK(x == 20 && y == 469);
    }

    if (failed == 0)
    {
        printf("all tests passed\n");
        return 0;
    }
    printf("%d checks failed\n", failed);
    return 1;
}
