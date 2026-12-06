/**
 * @file    libinput_backend.h
 * @brief   Optional libinput input backend (loaded dynamically)
 * @note    The build does not require libinput headers at link time; the
 *          runtime loads libinput.so.10; there is no evdev fallback.
 */
#ifndef LDESK_INPUT_LIBINPUT_BACKEND_H
#define LDESK_INPUT_LIBINPUT_BACKEND_H

#include <ldesk/input/input_backend.h>

#include <cstdint>
#include <map>
#include <string>

struct libinput;

namespace ldesk
{

struct LibinputApi;

class LibinputInputBackend final : public IInputBackend
{
public:
    LibinputInputBackend() = default;
    ~LibinputInputBackend() override;

    bool init(const ConfInput &conf, int screen_w, int screen_h, int rotation) override;
    int poll(InputEvent *events, int max, int timeout_ms) override;
    void deinit() override;
    void discard_pending() override;
    bool has_mouse() const override { return m_has_mouse; }
    bool has_keyboard() const override { return m_has_keyboard; }

private:
    bool load_api();
    bool add_device(const std::string &path);
    void scan_auto_devices();
    void refresh_capabilities();
    void handle_event(void *event, InputEvent *events, int max, int &count);

    LibinputApi *m_api = nullptr;
    libinput *m_context = nullptr;
    int m_screen_w = 0;
    int m_screen_h = 0;
    int m_phys_w = 0;                 ///< 物理宽度,触摸坐标归一化用
    int m_phys_h = 0;                 ///< 物理高度
    int m_x = 0;
    int m_y = 0;
    /* libinput only permits coordinate queries on TOUCH_DOWN/TOUCH_MOTION.
       Keep the last position per seat slot for TOUCH_UP/TOUCH_CANCEL. */
    static constexpr int kTouchSlots = 32;
    bool m_touch_valid[kTouchSlots] = {};
    int32_t m_touch_x[kTouchSlots] = {};
    int32_t m_touch_y[kTouchSlots] = {};
    bool m_swap_xy = false;
    bool m_invert_x = false;
    bool m_invert_y = false;
    bool m_has_mouse = false;
    bool m_has_keyboard = false;
    bool m_has_touch = false;
    std::map<std::string, std::string> m_added;  ///< sysname -> 已添加的设备路径
    std::map<std::string, unsigned> m_caps;      ///< sysname -> 能力位
    int m_inotify_fd = -1;                       ///< /dev/input 热插拔通知
    bool m_scan_pending = false;
    uint32_t m_last_scan_ms = 0;                 ///< inotify 不可用时的回退节流
};

} /* namespace ldesk */

#endif
