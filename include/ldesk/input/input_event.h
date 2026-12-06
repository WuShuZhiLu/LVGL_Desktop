/**
 * @file    input_event.h
 * @brief   归一化输入事件与坐标变换辅助
 * @note    坐标是**屏幕物理坐标**(未旋转);LVGL 会按 display rotation
 *          自动变换 indev 坐标,因此后端不得再做旋转。
 *          枚举数值与 ipc::InputKind 保持一致,M4 可直接转换转发。
 * @version 0.3.0
 * @date    2026-11-25
 */
#ifndef LDESK_INPUT_INPUT_EVENT_H
#define LDESK_INPUT_INPUT_EVENT_H

#include <cstdint>

namespace ldesk
{

/**
 * @brief 输入事件类型(数值与 ipc::InputKind 一致)
 */
enum class InputKind : uint16_t
{
    PointerMotion = 1,
    PointerButton = 2,
    PointerAxis   = 3,
    Key           = 4,
    Touch         = 5,
    Focus         = 6,
};

/**
 * @brief 归一化输入事件
 */
struct InputEvent
{
    InputKind kind = InputKind::PointerMotion;
    uint16_t code = 0;       ///< evdev key/btn 码或触摸 slot
    int32_t x = 0;           ///< 屏幕物理坐标
    int32_t y = 0;
    int32_t value = 0;       ///< 轴增量或修饰键掩码
    uint32_t time_ms = 0;    ///< 单调时钟毫秒
    bool pressed = false;    ///< 按下/移动=1,抬起=0
};

/**
 * @brief  把 evdev 轴值映射到屏幕像素
 * @param  raw        原始轴值
 * @param  min,max    EVIOCGABS 得到的范围
 * @param  screen_size 屏幕宽或高(像素)
 * @return 裁剪到 [0, screen_size-1] 的像素值
 */
int32_t input_scale_axis(int raw, int min, int max, int screen_size);

/**
 * @brief  应用触摸校准(先交换轴,再反向)
 */
void input_transform_touch(int32_t &x, int32_t &y, int screen_w, int screen_h,
                           bool swap_xy, bool invert_x, bool invert_y);

/**
 * @brief  把物理屏幕坐标变换为 LVGL 逻辑坐标
 * @param  rotation  LVGL display rotation 枚举值(0/1/2/3 对应 0/90/180/270)
 * @note    与 LVGL 9 的 indev_pointer_proc 变换保持一致,
 *          用于 Shell 把原始输入坐标映射到应用逻辑内容区
 */
void input_rotate_to_logical(int32_t &x, int32_t &y, int screen_w, int screen_h,
                             int rotation);

/**
 * @brief  单调时钟毫秒
 */
uint32_t input_now_ms();

} /* namespace ldesk */

#endif /* LDESK_INPUT_INPUT_EVENT_H */
