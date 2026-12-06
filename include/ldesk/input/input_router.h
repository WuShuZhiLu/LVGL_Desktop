/**
 * @file    input_router.h
 * @brief   输入路由:evdev → 事件队列 → LVGL indev
 * @note    事件先归一化到屏幕物理坐标,LVGL 按 display rotation 自动变换;
 *          M4 可直接从同一队列转发给前台 app-host。
 * @version 0.3.0
 * @date    2026-11-25
 */
#ifndef LDESK_INPUT_INPUT_ROUTER_H
#define LDESK_INPUT_INPUT_ROUTER_H

#include <ldesk/input/input_backend.h>

#include <lvgl.h>

#include <atomic>
#include <condition_variable>
#include <deque>
#include <vector>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <utility>

namespace ldesk
{

/**
 * @brief 输入路由器
 */
class InputRouter
{
public:
    /**
     * @brief  初始化输入后端与 LVGL indev
     */
    bool init(const ConfInput &conf, int phys_w, int phys_h, int rotation);

    /**
     * @brief  暂停输入后端,保留 LVGL indev/group
     * @note   app-host 启动时需要让出设备,但不能在 LVGL 事件回调里删除
     *         正在处理事件的 indev;应用退出后调用 resume() 恢复。
     */
    void suspend();

    /**
     * @brief  恢复输入后端;indev/group 已在 init() 中创建
     */
    bool resume(const ConfInput &conf, int phys_w, int phys_h, int rotation);

    /**
     * @brief  取走采集线程收到的事件并处理;timeout_ms 同时充当主循环的休眠时间
     * @note   设备采集在独立线程进行,UI 线程渲染再慢也不会让事件积压
     */
    void poll(int timeout_ms);

    /**
     * @brief  释放设备与 indev(Shell 退出时调用)
     */
    void deinit();

    bool has_mouse() const;
    bool has_keyboard() const;

    /**
     * @brief  设置转发给前台应用的事件回调
     * @note    回调收到的仍是屏幕物理坐标,由调用方做旋转/内容区变换
     */
    void set_app_sink(std::function<void(const InputEvent &)> sink)
    {
        m_app_sink = std::move(sink);
    }

    /**
     * @brief  设置硬件光标回调
     * @return 回调返回 true 表示显示后端已接管光标;false 时保留 LVGL 光标
     * @note   回调在采集线程调用,必须只做短小的 DRM ioctl,不能渲染。
     */
    void set_cursor_sink(std::function<bool(int, int, bool)> sink)
    {
        m_cursor_sink = std::move(sink);
        m_hw_cursor.store(0);
    }

private:
    static void pointer_read_cb(lv_indev_t *indev, lv_indev_data_t *data);
    static void keypad_read_cb(lv_indev_t *indev, lv_indev_data_t *data);

    bool read_pointer(lv_indev_data_t *data);
    bool read_keypad(lv_indev_data_t *data);

    void start_capture();
    void stop_capture();
    void capture_loop();
    void start_cursor();
    void stop_cursor();
    void cursor_loop();
    void dispatch(const InputEvent &event);

    std::unique_ptr<IInputBackend> m_backend;
    std::deque<InputEvent> m_pointer_queue;
    std::deque<InputEvent> m_key_queue;

    std::vector<InputEvent> m_capture;         ///< 采集线程待交付的事件
    std::mutex m_capture_mutex;
    std::condition_variable m_capture_wake;    ///< 新事件到达时唤醒 UI 线程
    std::thread m_capture_thread;
    std::atomic<bool> m_capture_run{false};

    /* Cursor plane ioctls can wait for vblank.  Keep them off the libinput
       capture thread so dispatch never blocks on DRM. */
    std::thread m_cursor_thread;
    std::atomic<bool> m_cursor_run{false};
    std::mutex m_cursor_mutex;
    std::condition_variable m_cursor_wake;
    int m_pending_cursor_x = 0;
    int m_pending_cursor_y = 0;
    bool m_pending_cursor_move = false;
    bool m_pending_cursor_hide = false;

    lv_indev_t *m_pointer = nullptr;
    lv_obj_t *m_cursor = nullptr;              ///< 鼠标光标,无鼠标设备时隐藏
    bool m_cursor_shown = false;
    void sync_cursor();
    lv_indev_t *m_keypad = nullptr;
    lv_group_t *m_group = nullptr;

    int32_t m_last_x = 0;
    int32_t m_last_y = 0;
    lv_indev_state_t m_pointer_state = LV_INDEV_STATE_RELEASED;

    uint32_t m_last_key = 0;
    lv_indev_state_t m_key_state = LV_INDEV_STATE_RELEASED;

    std::function<void(const InputEvent &)> m_app_sink;
    std::function<bool(int, int, bool)> m_cursor_sink;
    std::atomic<int> m_hw_cursor{0}; ///< 0 未探测,1 硬件, -1 回退 LVGL
    int m_debug_count = 0;
};

} /* namespace ldesk */

#endif /* LDESK_INPUT_INPUT_ROUTER_H */
