/**
 * @file    input_backend.h
 * @brief   输入后端抽象
 * @note    后端只负责把 evdev 事件归一化成 InputEvent(屏幕物理坐标),
 *          不做旋转、不做应用路由;这些由 Shell 的 InputRouter 处理。
 * @version 0.3.0
 * @date    2026-11-25
 */
#ifndef LDESK_INPUT_INPUT_BACKEND_H
#define LDESK_INPUT_INPUT_BACKEND_H

#include <ldesk/input/input_event.h>

namespace ldesk
{

struct ConfInput;

/**
 * @brief 输入后端接口
 */
class IInputBackend
{
public:
    virtual ~IInputBackend() = default;

    /**
     * @brief  初始化设备
     * @param  conf        输入配置
     * @param  screen_w    逻辑屏幕宽度(像素,用户视角)
     * @param  screen_h    逻辑屏幕高度(像素,用户视角)
     * @param  rotation    用户视角顺时针角度:0/90/180/270
     * @return true 成功;没有任何可用设备也可返回 true(静默)
     */
    virtual bool init(const ConfInput &conf, int screen_w, int screen_h,
                      int rotation) = 0;

    /**
     * @brief  采集事件
     * @param  events  输出数组
     * @param  max     数组容量
     * @param  timeout_ms  最长等待毫秒;0 表示立即返回
     * @return 实际写入的事件数
     */
    virtual int poll(InputEvent *events, int max, int timeout_ms) = 0;

    /**
     * @brief  释放设备
     */
    virtual void deinit() = 0;

    /**
     * @brief  丢弃挂起期间积压的事件
     * @note   设备在应用前后台切换时保持打开,恢复采集前调用;只更新
     *         设备能力,不把旧触摸/鼠标事件交给新的前台。
     */
    virtual void discard_pending() {}

    /** 是否有鼠标(用于窗口按钮 hover 等桌面交互) */
    virtual bool has_mouse() const { return false; }
    /** 是否有物理键盘 */
    virtual bool has_keyboard() const { return false; }
};

} /* namespace ldesk */

#endif /* LDESK_INPUT_INPUT_BACKEND_H */
