/**
 * @file    input_router.cpp
 * @brief   输入路由实现
 * @version 0.3.0
 * @date    2026-11-25
 */
#include <ldesk/input/input_router.h>
#include <ldesk/input/libinput_backend.h>
#include <ldesk/core/conf.h>
#include <ldesk/input/key_map.h>
#include <ldesk/core/log.h>

#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <cstring>

#include <pthread.h>
#include <sched.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>

namespace ldesk
{

bool InputRouter::init(const ConfInput &conf, int screen_w, int screen_h,
                       int rotation)
{
    if (!resume(conf, screen_w, screen_h, rotation))
    {
        return false;
    }

    if (m_pointer == nullptr)
    {
        m_pointer = lv_indev_create();
        lv_indev_set_type(m_pointer, LV_INDEV_TYPE_POINTER);
        lv_indev_set_read_cb(m_pointer, pointer_read_cb);
        lv_indev_set_user_data(m_pointer, this);

        /* LVGL's default read timer is LV_DEF_REFR_PERIOD (16 ms). Touch
           panels and mice report much faster; sampling the pointer every
           4 ms cuts tap/swipe latency and keeps the 60 Hz render cadence. */
        if (lv_timer_t *read_timer = lv_indev_get_read_timer(m_pointer))
        {
            lv_timer_set_period(read_timer, 4);
        }

        /* 箭头光标:# 描边 o 填充 . 透明,挂在顶层图层,有鼠标设备才显示 */
        static const char *kShape[] = {
            "#..........", "##.........", "#o#........", "#oo#.......", "#ooo#......",
            "#oooo#.....", "#ooooo#....", "#oooooo#...", "#ooooooo#..", "#oooo####..",
            "#oo#oo#....", "#o#.#oo#...", "##..#oo#...", "#....#oo#..",
            ".....#oo#..", "......##...",
        };
        constexpr int kW = 11, kH = 16;
        auto *pixels = new uint32_t[kW * kH];
        for (int y = 0; y < kH; y++)
        {
            for (int x = 0; x < kW; x++)
            {
                const char c = kShape[y][x];
                pixels[y * kW + x] = c == '#' ? 0xff000000U
                                    : c == 'o' ? 0xffffffffU : 0x00000000U;
            }
        }
        auto *dsc = new lv_image_dsc_t{};
        dsc->header.magic = LV_IMAGE_HEADER_MAGIC;
        dsc->header.cf = LV_COLOR_FORMAT_ARGB8888;
        dsc->header.w = kW;
        dsc->header.h = kH;
        dsc->header.stride = kW * 4;
        dsc->data_size = sizeof(uint32_t) * kW * kH;
        dsc->data = reinterpret_cast<const uint8_t *>(pixels);
        m_cursor = lv_image_create(lv_layer_top());
        lv_image_set_src(m_cursor, dsc);
        lv_indev_set_cursor(m_pointer, m_cursor);
        lv_obj_add_flag(m_cursor, LV_OBJ_FLAG_HIDDEN);
        sync_cursor();
    }

    if (m_keypad == nullptr)
    {
        m_keypad = lv_indev_create();
        lv_indev_set_type(m_keypad, LV_INDEV_TYPE_KEYPAD);
        lv_indev_set_read_cb(m_keypad, keypad_read_cb);
        lv_indev_set_user_data(m_keypad, this);
    }

    if (m_group == nullptr)
    {
        m_group = lv_group_create();
        lv_group_set_default(m_group);
    }
    lv_indev_set_group(m_keypad, m_group);

    LDESK_LOGI("input router ready (touch/pointer; keypad indev is idle without a keyboard device)");
    return true;
}

bool InputRouter::resume(const ConfInput &conf, int screen_w, int screen_h,
                          int rotation)
{
    /* Devices stay open across app switches: re-enumerating every
       /dev/input/event* node on each handoff costs tens of milliseconds and
       loses taps that happen while libinput is being rebuilt. */
    if (m_backend != nullptr)
    {
        m_backend->discard_pending();
        {
            const std::lock_guard<std::mutex> lock(m_capture_mutex);
            m_capture.clear();
        }
        m_pointer_queue.clear();
        m_key_queue.clear();
        m_pointer_state = LV_INDEV_STATE_RELEASED;
        m_key_state = LV_INDEV_STATE_RELEASED;
        m_last_key = 0;
        start_cursor();
        start_capture();
        return true;
    }

    auto libinput = std::make_unique<LibinputInputBackend>();
    /* 显示后端给出的是物理分辨率,鼠标在逻辑屏幕上移动 */
    const bool rotated = rotation == 90 || rotation == 270;
    const int logical_w = rotated ? screen_h : screen_w;
    const int logical_h = rotated ? screen_w : screen_h;
    if (!libinput->init(conf, logical_w, logical_h, rotation))
    {
        LDESK_LOGE("input: libinput backend unavailable (no devices or library)");
        return false;
    }
    m_backend = std::move(libinput);
    m_pointer_state = LV_INDEV_STATE_RELEASED;
    m_key_state = LV_INDEV_STATE_RELEASED;
    start_cursor();
    start_capture();
    return true;
}

/**
 * @brief 启动设备采集线程
 */
void InputRouter::start_capture()
{
    if (m_capture_run.load()) return;

    /* Root installations often start with RLIMIT_RTPRIO=0 even though the
       kernel allows real-time threads.  Raise both limits before creating the
       capture thread so SCHED_FIFO / nice -20 can actually take effect. */
    struct rlimit rt = {};
    rt.rlim_cur = rt.rlim_max = 99;
    setrlimit(RLIMIT_RTPRIO, &rt);
    struct rlimit nice_limit = {};
    nice_limit.rlim_cur = nice_limit.rlim_max = 40;
    setrlimit(RLIMIT_NICE, &nice_limit);

    m_capture_run = true;
    m_capture_thread = std::thread([this]() { capture_loop(); });
}

void InputRouter::stop_capture()
{
    if (!m_capture_run.exchange(false)) return;
    m_capture_wake.notify_all();
    if (m_capture_thread.joinable()) m_capture_thread.join();
}

void InputRouter::start_cursor()
{
    if (m_cursor_run.load()) return;
    m_cursor_run = true;
    m_cursor_thread = std::thread([this]() { cursor_loop(); });
}

void InputRouter::stop_cursor()
{
    if (!m_cursor_run.exchange(false)) return;
    m_cursor_wake.notify_all();
    if (m_cursor_thread.joinable()) m_cursor_thread.join();
}

/**
 * @brief 光标线程:合并最新坐标,以独立节奏移动 DRM 光标平面
 * @note  drmModeSetPlane 可能等到 vblank;它不能阻塞 libinput dispatch。
 */
void InputRouter::cursor_loop()
{
    pthread_setname_np(pthread_self(), "ldesk-cursor");
    while (m_cursor_run.load())
    {
        int x = 0;
        int y = 0;
        bool hide = false;
        {
            std::unique_lock<std::mutex> lock(m_cursor_mutex);
            m_cursor_wake.wait_for(lock, std::chrono::milliseconds(4),
                                   [this]() {
                                       return !m_cursor_run.load() ||
                                              m_pending_cursor_move ||
                                              m_pending_cursor_hide;
                                   });
            if (!m_cursor_run.load()) break;
            hide = m_pending_cursor_hide;
            m_pending_cursor_hide = false;
            x = m_pending_cursor_x;
            y = m_pending_cursor_y;
            m_pending_cursor_move = false;
        }
        if (!m_cursor_sink) continue;
        if (hide)
        {
            m_cursor_sink(0, 0, false);
            continue;
        }
        if (m_hw_cursor.load() == -1) continue;
        const bool ok = m_cursor_sink(x, y, true);
        m_hw_cursor.store(ok ? 1 : -1);
    }
}

/**
 * @brief 采集线程主体:持续读取后端,事件暂存后交由 UI 线程处理
 */
void InputRouter::capture_loop()
{
    /* Input must stay responsive while LVGL rasterizes a heavy frame.  A
       low-priority RT class is enough for the short dispatch path; if the
       process lacks RLIMIT_RTPRIO (e.g. host tests), fall back to nice -10. */
    pthread_setname_np(pthread_self(), "ldesk-input");

    /* Keep the libinput dispatch thread on its own core.  The UI thread can
       spend tens of milliseconds rasterizing a frame; without affinity a
       non-RT capture thread gets scheduled late and libinput reports
       "event processing lagging behind". */
    const long cpu_count = sysconf(_SC_NPROCESSORS_ONLN);
    if (cpu_count > 1)
    {
        cpu_set_t set;
        CPU_ZERO(&set);
        CPU_SET((int)cpu_count - 1, &set);
        const int aff_rc = pthread_setaffinity_np(pthread_self(), sizeof(set), &set);
        if (aff_rc == 0)
        {
            LDESK_LOGI("input: capture thread pinned to cpu%ld", cpu_count - 1);
        }
        else
        {
            LDESK_LOGW("input: capture affinity failed: %s", strerror(aff_rc));
        }
    }

    struct sched_param param = {};
    param.sched_priority = 20;
    const int rt_rc = pthread_setschedparam(pthread_self(), SCHED_FIFO, &param);
    if (rt_rc == 0)
    {
        LDESK_LOGI("input: capture thread SCHED_FIFO priority 20");
    }
    else if (setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), -20) == 0)
    {
        LDESK_LOGW("input: SCHED_FIFO unavailable (%s), using nice -20",
                   strerror(rt_rc));
    }
    else
    {
        LDESK_LOGW("input: cannot raise capture priority: %s",
                   strerror(errno));
    }

    InputEvent events[256];
    while (m_capture_run.load())
    {
        IInputBackend *backend = m_backend.get();
        if (backend == nullptr) break;
        /* A high-rate mouse can produce a long burst after a scheduling
           stall.  Keep enough room that a touch down/up behind that burst is
           never dropped. */
        const int count = backend->poll(events, 256, 2);
        if (count <= 0) continue;

        /* Hand the latest motion to the cursor thread; libinput dispatch must
           not wait for a DRM plane ioctl. */
        if (m_cursor_sink && m_hw_cursor.load() != -1)
        {
            int last_motion = -1;
            for (int idx = 0; idx < count; idx++)
            {
                if (events[idx].kind == InputKind::PointerMotion)
                {
                    last_motion = idx;
                }
            }
            if (last_motion >= 0)
            {
                {
                    const std::lock_guard<std::mutex> lock(m_cursor_mutex);
                    m_pending_cursor_x = events[last_motion].x;
                    m_pending_cursor_y = events[last_motion].y;
                    m_pending_cursor_move = true;
                }
                m_cursor_wake.notify_one();
            }
        }

        {
            const std::lock_guard<std::mutex> lock(m_capture_mutex);
            for (int idx = 0; idx < count; idx++) m_capture.push_back(events[idx]);
        }
        m_capture_wake.notify_one();
    }
}

void InputRouter::suspend()
{
    /* Keep the LVGL indev/group alive: application launch runs inside an
       LVGL event callback, and lv_indev_read() still uses the indev after the
       callback returns. Deleting it here is a use-after-free. */
    stop_capture();
    stop_cursor();
    if (m_cursor_sink && m_hw_cursor.load() == 1)
    {
        m_cursor_sink(0, 0, false);
    }
    m_hw_cursor.store(0);
    {
        const std::lock_guard<std::mutex> lock(m_cursor_mutex);
        m_pending_cursor_move = false;
        m_pending_cursor_hide = false;
    }
    /* Keep the libinput context and device fds open while another process
       owns input. resume() drops the events that accumulated in between. */
    {
        const std::lock_guard<std::mutex> lock(m_capture_mutex);
        m_capture.clear();
    }
    m_pointer_queue.clear();
    m_key_queue.clear();
    m_pointer_state = LV_INDEV_STATE_RELEASED;
    m_key_state = LV_INDEV_STATE_RELEASED;
    m_last_key = 0;
}

bool InputRouter::has_mouse() const
{
    return m_backend != nullptr && m_backend->has_mouse();
}

bool InputRouter::has_keyboard() const
{
    return m_backend != nullptr && m_backend->has_keyboard();
}

void InputRouter::sync_cursor()
{
    const bool mouse = has_mouse();
    const bool hardware = m_hw_cursor.load() == 1;
    if (hardware && !mouse && m_cursor_sink)
    {
        {
            const std::lock_guard<std::mutex> lock(m_cursor_mutex);
            m_pending_cursor_hide = true;
        }
        m_cursor_wake.notify_one();
    }
    const bool show = mouse && !hardware;
    if (m_cursor == nullptr || show == m_cursor_shown) return;
    m_cursor_shown = show;
    if (show)
    {
        lv_obj_move_foreground(m_cursor);
        lv_obj_clear_flag(m_cursor, LV_OBJ_FLAG_HIDDEN);
    }
    else
    {
        lv_obj_add_flag(m_cursor, LV_OBJ_FLAG_HIDDEN);
    }
}

void InputRouter::poll(int timeout_ms)
{
    sync_cursor();
    std::vector<InputEvent> events;
    {
        /* UI 线程空闲时休眠到超时或有新事件到达 */
        std::unique_lock<std::mutex> lock(m_capture_mutex);
        if (m_capture.empty() && timeout_ms > 0)
        {
            if (m_backend != nullptr)
            {
                m_capture_wake.wait_for(lock,
                                        std::chrono::milliseconds(timeout_ms));
            }
            else
            {
                /* No input backend: nobody will notify us. Sleep instead of
                   busy-spinning the main loop at 100% CPU. */
                lock.unlock();
                std::this_thread::sleep_for(
                    std::chrono::milliseconds(timeout_ms));
                lock.lock();
            }
        }
        events.swap(m_capture);
    }
    for (const InputEvent &event : events)
    {
        dispatch(event);
    }
}

/**
 * @brief 处理一条输入事件:记录调试日志、转发给前台应用、按类型入队
 */
void InputRouter::dispatch(const InputEvent &event)
{
    const char *debug = getenv("LDESK_INPUT_DEBUG");
    if (debug != nullptr && strcmp(debug, "1") == 0 && m_debug_count < 20)
    {
        m_debug_count++;
        LDESK_LOGI("input raw: kind=%u code=%u x=%d y=%d pressed=%d",
                   (unsigned)event.kind, (unsigned)event.code,
                   event.x, event.y, (int)event.pressed);
    }
    if (m_app_sink)
    {
        m_app_sink(event);
    }
    InputEvent routed = event;
    if (event.kind == InputKind::PointerMotion)
    {
        /* 鼠标按逻辑屏幕坐标累计,而 LVGL 读到坐标后会按 display rotation
         * 再变换一次;这里先逆变换回物理坐标,与触摸事件保持同一坐标系 */
        lv_display_t *disp = m_pointer != nullptr
            ? lv_indev_get_display(m_pointer) : nullptr;
        if (disp != nullptr)
        {
            const int32_t w = (int32_t)lv_display_get_horizontal_resolution(disp);
            const int32_t h = (int32_t)lv_display_get_vertical_resolution(disp);
            const int32_t x = event.x;
            const int32_t y = event.y;
            switch (lv_display_get_rotation(disp))
            {
            case LV_DISPLAY_ROTATION_90:  routed.x = y; routed.y = h - 1 - x; break;
            case LV_DISPLAY_ROTATION_180: routed.x = w - 1 - x; routed.y = h - 1 - y; break;
            case LV_DISPLAY_ROTATION_270: routed.x = h - 1 - y; routed.y = x; break;
            default: break;
            }
        }
    }
    switch (routed.kind)
    {
        case InputKind::Key:
            m_key_queue.push_back(routed);
            break;
        case InputKind::PointerAxis:
            /* pointer indev 无法表达滚轮;Encoder indev 留待 M4 */
            break;
        case InputKind::Focus:
            break;
        default:
            m_pointer_queue.push_back(routed);
            break;
    }
}

bool InputRouter::read_pointer(lv_indev_data_t *data)
{
    data->point.x = m_last_x;
    data->point.y = m_last_y;
    data->state = m_pointer_state;

    if (m_pointer_queue.empty())
    {
        return false;
    }

    /* Coalesce every queued motion into the latest position. Consume at most
       one non-motion event per LVGL read so taps/clicks are not lost. Draining
       one motion per frame made a 125 Hz mouse trail the cursor by seconds. */
    bool consumed_non_motion = false;
    while (!m_pointer_queue.empty())
    {
        const InputEvent event = m_pointer_queue.front();
        if (event.kind != InputKind::PointerMotion && consumed_non_motion)
        {
            break;
        }
        m_pointer_queue.pop_front();

        switch (event.kind)
        {
        case InputKind::Touch:
            m_last_x = event.x;
            m_last_y = event.y;
            m_pointer_state = event.pressed ? LV_INDEV_STATE_PRESSED
                                             : LV_INDEV_STATE_RELEASED;
            consumed_non_motion = true;
            break;
        case InputKind::PointerMotion:
            m_last_x = event.x;
            m_last_y = event.y;
            break;
        case InputKind::PointerButton:
            m_pointer_state = event.pressed ? LV_INDEV_STATE_PRESSED
                                             : LV_INDEV_STATE_RELEASED;
            consumed_non_motion = true;
            break;
        default:
            consumed_non_motion = true;
            break;
        }
    }

    data->point.x = m_last_x;
    data->point.y = m_last_y;
    data->state = m_pointer_state;
    return !m_pointer_queue.empty();
}

bool InputRouter::read_keypad(lv_indev_data_t *data)
{
    data->key = m_last_key;
    data->state = m_key_state;

    if (m_key_queue.empty())
    {
        return false;
    }

    const InputEvent event = m_key_queue.front();
    m_key_queue.pop_front();

    m_last_key = input_map_lv_key(event.code, (uint32_t)event.value);
    m_key_state = event.pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;

    data->key = m_last_key;
    data->state = m_key_state;
    return !m_key_queue.empty();
}

void InputRouter::pointer_read_cb(lv_indev_t *indev, lv_indev_data_t *data)
{
    auto *self = static_cast<InputRouter *>(lv_indev_get_user_data(indev));
    if (self != nullptr && data != nullptr)
    {
        self->read_pointer(data);
    }
}

void InputRouter::keypad_read_cb(lv_indev_t *indev, lv_indev_data_t *data)
{
    auto *self = static_cast<InputRouter *>(lv_indev_get_user_data(indev));
    if (self != nullptr && data != nullptr)
    {
        self->read_keypad(data);
    }
}

void InputRouter::deinit()
{
    suspend();
    m_backend.reset();

    if (m_pointer != nullptr)
    {
        lv_indev_delete(m_pointer);
        m_pointer = nullptr;
    }
    if (m_keypad != nullptr)
    {
        lv_indev_delete(m_keypad);
        m_keypad = nullptr;
    }
    if (m_group != nullptr)
    {
        lv_group_set_default(nullptr);
        lv_group_delete(m_group);
        m_group = nullptr;
    }
    m_pointer_queue.clear();
    m_key_queue.clear();
}

} /* namespace ldesk */
