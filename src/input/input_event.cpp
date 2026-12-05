/**
 * @file    input_event.cpp
 * @brief   输入事件辅助函数实现
 * @version 0.3.0
 * @date    2026-11-25
 */
#include <ldesk/input/input_event.h>

#include <algorithm>
#include <ctime>
#include <utility>

namespace ldesk
{

int32_t input_scale_axis(int raw, int min, int max, int screen_size)
{
    if (screen_size <= 0)
    {
        return 0;
    }

    int64_t value = raw;
    if (max > min)
    {
        value = (int64_t)(raw - min) * (screen_size - 1) / (max - min);
    }
    return (int32_t)std::clamp<int64_t>(value, 0, screen_size - 1);
}

void input_transform_touch(int32_t &x, int32_t &y, int screen_w, int screen_h,
                           bool swap_xy, bool invert_x, bool invert_y)
{
    if (swap_xy)
    {
        std::swap(x, y);
    }
    if (invert_x)
    {
        x = screen_w - 1 - x;
    }
    if (invert_y)
    {
        y = screen_h - 1 - y;
    }
}

void input_rotate_to_logical(int32_t &x, int32_t &y, int screen_w, int screen_h,
                             int rotation)
{
    if (rotation == 2 || rotation == 3)
    {
        x = screen_w - 1 - x;
        y = screen_h - 1 - y;
    }
    if (rotation == 1 || rotation == 3)
    {
        const int32_t tmp = y;
        y = x;
        x = screen_h - 1 - tmp;
    }
}

uint32_t input_now_ms()
{
    struct timespec ts = {};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)((uint64_t)ts.tv_sec * 1000 + (uint64_t)ts.tv_nsec / 1000000);
}

} /* namespace ldesk */
