/**
 * @file    evdev_backend.h
 * @brief   Linux evdev 输入后端
 * @note    直接读 <linux/input.h>,不引入 libevdev,保持依赖轻量。
 *          支持多点触摸(protocol B)、单点触摸、鼠标、键盘。
 * @version 0.3.0
 * @date    2026-11-25
 */
#ifndef LDESK_INPUT_EVDEV_BACKEND_H
#define LDESK_INPUT_EVDEV_BACKEND_H

#include <ldesk/input/input_backend.h>

#include <sys/types.h>

#include <set>
#include <string>
#include <vector>

struct input_event; /* linux/input.h,避免在 ldesk 命名空间内产生前向声明 */

namespace ldesk
{

enum class DeviceRole { Touch, Mouse, Keyboard };

/**
 * @brief evdev 实现
 */
class EvdevInputBackend : public IInputBackend
{
public:
    bool init(const ConfInput &conf, int screen_w, int screen_h) override;
    int poll(InputEvent *events, int max, int timeout_ms) override;
    void deinit() override;
    bool has_mouse() const override;
    bool has_keyboard() const override;

private:
    struct AbsInfo
    {
        int min = 0;
        int max = 0;
        bool valid = false;
    };

    struct TouchSlot
    {
        int x = 0;
        int y = 0;
        int tracking = -1;
        bool active = false;
        bool dirty = false;
    };

    struct Device
    {
        int fd = -1;
        char name[64] = {};
        bool has_mt = false;
        bool has_single_touch = false;
        bool has_rel = false;
        bool has_key = false;
        bool is_mouse = false;
        bool is_keyboard = false;
        bool has_left_button = false;
        bool key_a = false;
        bool key_z = false;
        bool key_enter = false;
        bool key_space = false;

        bool single_active = false;
        bool last_single_active = false;
        int single_x = 0;
        int single_y = 0;

        int slot = 0;
        int pointer_x = 0;
        int pointer_y = 0;
        uint32_t mods = 0;

        AbsInfo abs[64];
        TouchSlot slots[10];
    };

    bool add_device(const std::string &path, std::set<dev_t> &seen, DeviceRole role);
    void probe_capabilities(Device &dev);
    void handle_event(Device &dev, const struct input_event &ie,
                      InputEvent *events, int max, int &count);
    void emit_touch(Device &dev, int slot, bool pressed,
                    InputEvent *events, int max, int &count);

    std::vector<Device> m_devices;
    int m_screen_w = 0;
    int m_screen_h = 0;
    bool m_swap_xy = false;
    bool m_invert_x = false;
    bool m_invert_y = false;
};

} /* namespace ldesk */

#endif /* LDESK_INPUT_EVDEV_BACKEND_H */
