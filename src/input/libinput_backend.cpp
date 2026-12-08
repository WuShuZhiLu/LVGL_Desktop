/**
 * @file    libinput_backend.cpp
 * @brief   Optional libinput backend loaded with dlopen
 */
#include <ldesk/input/libinput_backend.h>
#include <ldesk/core/conf.h>
#include <ldesk/core/log.h>
#include <ldesk/input/input_event.h>

#include "libinput.h"

#include <dirent.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/inotify.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <set>
#include <string>
#include <vector>

namespace ldesk
{

struct LibinputApi
{
    void *handle = nullptr;

    decltype(&libinput_path_create_context) path_create_context = nullptr;
    decltype(&libinput_path_add_device) path_add_device = nullptr;
    decltype(&libinput_unref) unref = nullptr;
    decltype(&libinput_get_fd) get_fd = nullptr;
    decltype(&libinput_dispatch) dispatch = nullptr;
    decltype(&libinput_get_event) get_event = nullptr;
    decltype(&libinput_event_destroy) event_destroy = nullptr;
    decltype(&libinput_event_get_type) event_get_type = nullptr;
    decltype(&libinput_event_get_device) event_get_device = nullptr;
    decltype(&libinput_device_has_capability) device_has_capability = nullptr;
    decltype(&libinput_device_get_sysname) device_get_sysname = nullptr;
    decltype(&libinput_event_get_touch_event) event_get_touch = nullptr;
    decltype(&libinput_event_touch_get_seat_slot) touch_seat_slot = nullptr;
    decltype(&libinput_event_touch_get_x_transformed) touch_x = nullptr;
    decltype(&libinput_event_touch_get_y_transformed) touch_y = nullptr;
    decltype(&libinput_event_get_pointer_event) event_get_pointer = nullptr;
    decltype(&libinput_event_pointer_get_dx) pointer_dx = nullptr;
    decltype(&libinput_event_pointer_get_dy) pointer_dy = nullptr;
    decltype(&libinput_event_pointer_get_absolute_x) pointer_abs_x = nullptr;
    decltype(&libinput_event_pointer_get_absolute_y) pointer_abs_y = nullptr;
    decltype(&libinput_event_pointer_get_button) pointer_button = nullptr;
    decltype(&libinput_event_pointer_get_button_state) pointer_button_state = nullptr;
    decltype(&libinput_event_pointer_has_axis) pointer_has_axis = nullptr;
    decltype(&libinput_event_pointer_get_axis_value) pointer_axis_value = nullptr;
    decltype(&libinput_event_get_keyboard_event) event_get_keyboard = nullptr;
    decltype(&libinput_event_keyboard_get_key) keyboard_key = nullptr;
    decltype(&libinput_event_keyboard_get_key_state) keyboard_state = nullptr;
};

namespace
{

int open_restricted(const char *path, int flags, void *)
{
    const int fd = open(path, flags | O_CLOEXEC);
    return fd < 0 ? -errno : fd;
}

void close_restricted(int fd, void *)
{
    close(fd);
}

const libinput_interface kInterface = {
    open_restricted,
    close_restricted,
};

void push_event(InputEvent *events, int max, int &count,
                const InputEvent &event)
{
    if (count < max) events[count++] = event;
}

std::string trim(const std::string &text)
{
    size_t begin = 0;
    size_t end = text.size();
    while (begin < end && (text[begin] == ' ' || text[begin] == '\t')) begin++;
    while (end > begin && (text[end - 1] == ' ' || text[end - 1] == '\t')) end--;
    return text.substr(begin, end - begin);
}

void add_spec_paths(std::set<std::string> &paths, const std::string &spec)
{
    if (spec.empty() || spec == "auto") return;
    size_t begin = 0;
    while (begin <= spec.size())
    {
        const size_t end = spec.find(',', begin);
        const std::string path = trim(spec.substr(
            begin, end == std::string::npos ? std::string::npos : end - begin));
        if (!path.empty()) paths.insert(path);
        if (end == std::string::npos) break;
        begin = end + 1;
    }
}

template <typename T>
bool load_symbol(void *handle, T &target, const char *name)
{
    target = reinterpret_cast<T>(dlsym(handle, name));
    return target != nullptr;
}

} /* namespace */

LibinputInputBackend::~LibinputInputBackend()
{
    deinit();
}

namespace
{

LibinputApi *make_api(void *handle)
{
    auto *api = new LibinputApi();
    api->handle = handle;
    bool ok = true;
    ok &= load_symbol(handle, api->path_create_context, "libinput_path_create_context");
    ok &= load_symbol(handle, api->path_add_device, "libinput_path_add_device");
    ok &= load_symbol(handle, api->unref, "libinput_unref");
    ok &= load_symbol(handle, api->get_fd, "libinput_get_fd");
    ok &= load_symbol(handle, api->dispatch, "libinput_dispatch");
    ok &= load_symbol(handle, api->get_event, "libinput_get_event");
    ok &= load_symbol(handle, api->event_destroy, "libinput_event_destroy");
    ok &= load_symbol(handle, api->event_get_type, "libinput_event_get_type");
    ok &= load_symbol(handle, api->event_get_device, "libinput_event_get_device");
    ok &= load_symbol(handle, api->device_has_capability, "libinput_device_has_capability");
    load_symbol(handle, api->device_get_sysname, "libinput_device_get_sysname");
    ok &= load_symbol(handle, api->event_get_touch, "libinput_event_get_touch_event");
    ok &= load_symbol(handle, api->touch_seat_slot, "libinput_event_touch_get_seat_slot");
    ok &= load_symbol(handle, api->touch_x, "libinput_event_touch_get_x_transformed");
    ok &= load_symbol(handle, api->touch_y, "libinput_event_touch_get_y_transformed");
    ok &= load_symbol(handle, api->event_get_pointer, "libinput_event_get_pointer_event");
    ok &= load_symbol(handle, api->pointer_dx, "libinput_event_pointer_get_dx");
    ok &= load_symbol(handle, api->pointer_dy, "libinput_event_pointer_get_dy");
    ok &= load_symbol(handle, api->pointer_abs_x, "libinput_event_pointer_get_absolute_x");
    ok &= load_symbol(handle, api->pointer_abs_y, "libinput_event_pointer_get_absolute_y");
    ok &= load_symbol(handle, api->pointer_button, "libinput_event_pointer_get_button");
    ok &= load_symbol(handle, api->pointer_button_state, "libinput_event_pointer_get_button_state");
    ok &= load_symbol(handle, api->pointer_has_axis, "libinput_event_pointer_has_axis");
    ok &= load_symbol(handle, api->pointer_axis_value, "libinput_event_pointer_get_axis_value");
    ok &= load_symbol(handle, api->event_get_keyboard, "libinput_event_get_keyboard_event");
    ok &= load_symbol(handle, api->keyboard_key, "libinput_event_keyboard_get_key");
    ok &= load_symbol(handle, api->keyboard_state, "libinput_event_keyboard_get_key_state");
    if (!ok)
    {
        delete api;
        return nullptr;
    }
    return api;
}

LibinputApi *try_load(const char *name)
{
    void *handle = dlopen(name, RTLD_NOW | RTLD_LOCAL);
    if (handle == nullptr)
    {
        const char *reason = dlerror();
        LDESK_LOGW("input: dlopen %s failed: %s", name,
                   reason != nullptr ? reason : "unknown");
        return nullptr;
    }
    LibinputApi *api = make_api(handle);
    if (api == nullptr) dlclose(handle);
    return api;
}

} /* namespace */

bool LibinputInputBackend::load_api()
{
    /* The product lib dir is scanned first (bundled runtime + quirks), then
       the normal system paths. */
    const std::string bundled = "/opt/ldesk/lib/libinput.so.10";
    if (access(bundled.c_str(), R_OK) == 0)
    {
        const char *preload[] = {"libmtdev.so.1", "libgudev-1.0.so.0",
                                 "libwacom.so.9"};
        for (const char *name : preload)
        {
            const std::string path = "/opt/ldesk/lib/" + std::string(name);
            dlopen(path.c_str(), RTLD_NOW | RTLD_GLOBAL | RTLD_NODELETE);
        }
        if (LibinputApi *api = try_load(bundled.c_str()))
        {
            m_api = api;
            LDESK_LOGI("input: libinput loaded (bundled %s)", bundled.c_str());
            return true;
        }
    }

    const char *system_names[] = {"libinput.so.10", "libinput.so.1",
                                  "libinput.so"};
    for (const char *name : system_names)
    {
        if (LibinputApi *api = try_load(name))
        {
            m_api = api;
            LDESK_LOGI("input: libinput loaded (system %s)", name);
            return true;
        }
    }

    LDESK_LOGW("input: libinput not available");
    return false;
}

void LibinputInputBackend::refresh_capabilities()
{
    m_has_touch = false;
    m_has_mouse = false;
    m_has_keyboard = false;
    for (const auto &item : m_caps)
    {
        const unsigned caps = item.second;
        if (caps & (1U << LIBINPUT_DEVICE_CAP_TOUCH)) m_has_touch = true;
        if ((caps & (1U << LIBINPUT_DEVICE_CAP_POINTER)) &&
            !(caps & (1U << LIBINPUT_DEVICE_CAP_TOUCH)))
        {
            m_has_mouse = true;
        }
        if (caps & (1U << LIBINPUT_DEVICE_CAP_KEYBOARD))
        {
            m_has_keyboard = true;
        }
    }
}

bool LibinputInputBackend::add_device(const std::string &path)
{
    for (const auto &item : m_added)
    {
        if (item.second == path) return false;
    }
    libinput_device *device = m_api->path_add_device(m_context, path.c_str());
    if (device == nullptr) return false;
    unsigned caps = 0;
    if (m_api->device_has_capability(device, LIBINPUT_DEVICE_CAP_TOUCH))
        caps |= 1U << LIBINPUT_DEVICE_CAP_TOUCH;
    if (m_api->device_has_capability(device, LIBINPUT_DEVICE_CAP_POINTER))
        caps |= 1U << LIBINPUT_DEVICE_CAP_POINTER;
    if (m_api->device_has_capability(device, LIBINPUT_DEVICE_CAP_KEYBOARD))
        caps |= 1U << LIBINPUT_DEVICE_CAP_KEYBOARD;

    const char *sysname = m_api->device_get_sysname != nullptr
                              ? m_api->device_get_sysname(device) : nullptr;
    if (sysname != nullptr)
    {
        m_added[sysname] = path;
        m_caps[sysname] = caps;
        refresh_capabilities();
    }
    else
    {
        /* No sysname means the device cannot be matched on removal; keep the
           positive capability bits at least for the initial session. */
        if (caps & (1U << LIBINPUT_DEVICE_CAP_TOUCH)) m_has_touch = true;
        if ((caps & (1U << LIBINPUT_DEVICE_CAP_POINTER)) &&
            !(caps & (1U << LIBINPUT_DEVICE_CAP_TOUCH)))
        {
            m_has_mouse = true;
        }
        if (caps & (1U << LIBINPUT_DEVICE_CAP_KEYBOARD))
        {
            m_has_keyboard = true;
        }
    }
    if (sysname != nullptr)
    {
        LDESK_LOGI("input: libinput device %s (%s)", path.c_str(), sysname);
    }
    return true;
}

void LibinputInputBackend::scan_auto_devices()
{
    DIR *dir = opendir("/dev/input");
    if (dir == nullptr) return;
    struct dirent *entry = nullptr;
    while ((entry = readdir(dir)) != nullptr)
    {
        const std::string name(entry->d_name);
        if (name.compare(0, 5, "event") != 0) continue;
        add_device("/dev/input/" + name);
    }
    closedir(dir);
}

bool LibinputInputBackend::init(const ConfInput &conf, int screen_w, int screen_h,
                                int rotation)
{
    /* 触摸按物理尺寸归一化后交给 LVGL 旋转;鼠标在逻辑屏幕上移动 */
    const bool rotated = rotation == 90 || rotation == 270;
    m_phys_w = rotated ? screen_h : screen_w;
    m_phys_h = rotated ? screen_w : screen_h;
    m_screen_w = screen_w;
    m_screen_h = screen_h;
    m_swap_xy = conf.touch_swap_xy;
    m_invert_x = conf.touch_invert_x;
    m_invert_y = conf.touch_invert_y;
    m_x = screen_w / 2;
    m_y = screen_h / 2;
    for (bool &valid : m_touch_valid) valid = false;
    if (!load_api()) return false;
    m_context = m_api->path_create_context(&kInterface, this);
    if (m_context == nullptr)
    {
        LDESK_LOGE("input: libinput_path_create_context failed");
        deinit();
        return false;
    }
    m_inotify_fd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    if (m_inotify_fd < 0 ||
        inotify_add_watch(m_inotify_fd, "/dev/input",
                          IN_CREATE | IN_DELETE | IN_ATTRIB) < 0)
    {
        if (m_inotify_fd >= 0) close(m_inotify_fd);
        m_inotify_fd = -1;
        LDESK_LOGW("input: /dev/input hotplug watch unavailable: %s",
                   strerror(errno));
    }

    std::set<std::string> paths;
    add_spec_paths(paths, conf.touch);
    add_spec_paths(paths, conf.mouse);
    add_spec_paths(paths, conf.keyboard);
    for (const std::string &path : paths) add_device(path);

    /* Also probe every event node when the config says auto; libinput
       classifies capabilities itself. */
    if (conf.touch.empty() || conf.touch == "auto" ||
        conf.mouse == "auto" || conf.keyboard == "auto")
    {
        scan_auto_devices();
    }

    m_api->dispatch(m_context);
    if (!m_has_touch && !m_has_mouse && !m_has_keyboard)
    {
        LDESK_LOGW("input: libinput found no usable devices, falling back");
        deinit();
        return false;
    }
    LDESK_LOGI("input: libinput ready (touch=%d mouse=%d keyboard=%d)",
               (int)m_has_touch, (int)m_has_mouse, (int)m_has_keyboard);
    return true;
}

int LibinputInputBackend::poll(InputEvent *events, int max, int timeout_ms)
{
    if (m_api == nullptr || m_context == nullptr) return 0;
    struct pollfd pfds[2] = {};
    pfds[0].fd = m_api->get_fd(m_context);
    pfds[0].events = POLLIN;
    int nfds = 1;
    if (m_inotify_fd >= 0)
    {
        pfds[1].fd = m_inotify_fd;
        pfds[1].events = POLLIN;
        nfds = 2;
    }
    const int ready = ::poll(pfds, nfds, timeout_ms);
    if (ready < 0 && errno != EINTR)
    {
        return 0;
    }
    if (nfds == 2 && (pfds[1].revents & POLLIN))
    {
        char buf[4096];
        while (::read(m_inotify_fd, buf, sizeof(buf)) > 0) { }
        m_scan_pending = true;
    }

    /* libinput_path_create_context does not monitor udev itself. inotify
       wakes us only when /dev/input changes, so normal pointer dispatch never
       pays for a directory rescan. The fallback rescans only while there is
       no pointer at all. */
    if (m_inotify_fd < 0)
    {
        const uint32_t now = input_now_ms();
        if (ready == 0 && !m_has_mouse && now - m_last_scan_ms >= 2000)
        {
            m_last_scan_ms = now;
            m_scan_pending = true;
        }
    }
    if (m_scan_pending)
    {
        m_scan_pending = false;
        scan_auto_devices();
    }

    /* Always drain after the wait, including a timeout/interrupt: this keeps
       libinput's dispatch cadence tight without a device-rescan stall on the
       input path. Devices are enumerated at startup. */
    m_api->dispatch(m_context);
    int count = 0;
    /* Stop before taking an event we cannot store: the remainder stays in
       libinput's queue for the next poll instead of being destroyed. */
    while (count < max)
    {
        libinput_event *event = m_api->get_event(m_context);
        if (event == nullptr) break;
        handle_event(event, events, max, count);
        m_api->event_destroy(event);
    }
    return count;
}

void LibinputInputBackend::handle_event(void *raw, InputEvent *events, int max,
                                        int &count)
{
    auto *event = static_cast<libinput_event *>(raw);
    const enum libinput_event_type type = m_api->event_get_type(event);
    const uint32_t now = input_now_ms();
    switch (type)
    {
        case LIBINPUT_EVENT_DEVICE_REMOVED:
        {
            libinput_device *device = m_api->event_get_device(event);
            if (device == nullptr) break;
            if (m_api->device_get_sysname != nullptr)
            {
                const char *sysname = m_api->device_get_sysname(device);
                if (sysname != nullptr)
                {
                    m_added.erase(sysname);
                    m_caps.erase(sysname);
                    refresh_capabilities();
                }
            }
            break;
        }
        case LIBINPUT_EVENT_DEVICE_ADDED:
        {
            libinput_device *device = m_api->event_get_device(event);
            if (device == nullptr) break;
            const char *sysname = m_api->device_get_sysname != nullptr
                                      ? m_api->device_get_sysname(device) : nullptr;
            if (sysname != nullptr)
            {
                unsigned caps = 0;
                if (m_api->device_has_capability(device, LIBINPUT_DEVICE_CAP_TOUCH))
                    caps |= 1U << LIBINPUT_DEVICE_CAP_TOUCH;
                if (m_api->device_has_capability(device, LIBINPUT_DEVICE_CAP_POINTER))
                    caps |= 1U << LIBINPUT_DEVICE_CAP_POINTER;
                if (m_api->device_has_capability(device, LIBINPUT_DEVICE_CAP_KEYBOARD))
                    caps |= 1U << LIBINPUT_DEVICE_CAP_KEYBOARD;
                m_caps[sysname] = caps;
                refresh_capabilities();
            }
            break;
        }
        case LIBINPUT_EVENT_TOUCH_DOWN:
        case LIBINPUT_EVENT_TOUCH_MOTION:
        case LIBINPUT_EVENT_TOUCH_UP:
        case LIBINPUT_EVENT_TOUCH_CANCEL:
        {
            libinput_event_touch *touch = m_api->event_get_touch(event);
            if (touch == nullptr) break;
            InputEvent out;
            out.kind = InputKind::Touch;
            const int slot = m_api->touch_seat_slot(touch);
            out.code = (uint16_t)(slot < 0 ? 0 : slot);
            const int cache = slot < 0
                ? 0 : std::min(slot, kTouchSlots - 1);
            const bool pressed = type == LIBINPUT_EVENT_TOUCH_DOWN ||
                                 type == LIBINPUT_EVENT_TOUCH_MOTION;
            if (pressed)
            {
                const double raw_x = m_api->touch_x(
                    touch, (uint32_t)(m_swap_xy ? m_phys_h : m_phys_w));
                const double raw_y = m_api->touch_y(
                    touch, (uint32_t)(m_swap_xy ? m_phys_w : m_phys_h));
                double x = m_swap_xy ? raw_y : raw_x;
                double y = m_swap_xy ? raw_x : raw_y;
                if (m_invert_x) x = (double)(m_phys_w - 1) - x;
                if (m_invert_y) y = (double)(m_phys_h - 1) - y;
                out.x = (int32_t)std::clamp(x, 0.0, (double)(m_phys_w - 1));
                out.y = (int32_t)std::clamp(y, 0.0, (double)(m_phys_h - 1));
                m_touch_x[cache] = out.x;
                m_touch_y[cache] = out.y;
                m_touch_valid[cache] = true;
            }
            else
            {
                /* Querying coordinates for UP/CANCEL is a libinput client bug
                   and returns 0,0, which would make LVGL release at the origin. */
                if (m_touch_valid[cache])
                {
                    out.x = m_touch_x[cache];
                    out.y = m_touch_y[cache];
                }
                else
                {
                    out.x = m_touch_x[cache];
                    out.y = m_touch_y[cache];
                }
                m_touch_valid[cache] = false;
            }
            out.time_ms = now;
            out.pressed = pressed;
            push_event(events, max, count, out);
            break;
        }
        case LIBINPUT_EVENT_POINTER_MOTION:
        {
            libinput_event_pointer *pointer = m_api->event_get_pointer(event);
            if (pointer == nullptr) break;
            m_x = std::clamp(m_x + (int)m_api->pointer_dx(pointer), 0,
                             std::max(0, m_screen_w - 1));
            m_y = std::clamp(m_y + (int)m_api->pointer_dy(pointer), 0,
                             std::max(0, m_screen_h - 1));
            InputEvent out;
            out.kind = InputKind::PointerMotion;
            out.x = m_x;
            out.y = m_y;
            out.time_ms = now;
            out.pressed = true;
            push_event(events, max, count, out);
            break;
        }
        case LIBINPUT_EVENT_POINTER_MOTION_ABSOLUTE:
        {
            libinput_event_pointer *pointer = m_api->event_get_pointer(event);
            if (pointer == nullptr) break;
            m_x = std::clamp((int)m_api->pointer_abs_x(pointer), 0,
                             std::max(0, m_screen_w - 1));
            m_y = std::clamp((int)m_api->pointer_abs_y(pointer), 0,
                             std::max(0, m_screen_h - 1));
            InputEvent out;
            out.kind = InputKind::PointerMotion;
            out.x = m_x;
            out.y = m_y;
            out.time_ms = now;
            out.pressed = true;
            push_event(events, max, count, out);
            break;
        }
        case LIBINPUT_EVENT_POINTER_BUTTON:
        {
            libinput_event_pointer *pointer = m_api->event_get_pointer(event);
            if (pointer == nullptr) break;
            InputEvent out;
            out.kind = InputKind::PointerButton;
            out.code = (uint16_t)m_api->pointer_button(pointer);
            out.x = m_x;
            out.y = m_y;
            out.time_ms = now;
            out.pressed = m_api->pointer_button_state(pointer) ==
                          LIBINPUT_BUTTON_STATE_PRESSED;
            push_event(events, max, count, out);
            break;
        }
        case LIBINPUT_EVENT_POINTER_AXIS:
        {
            libinput_event_pointer *pointer = m_api->event_get_pointer(event);
            if (pointer == nullptr) break;
            int value = 0;
            if (m_api->pointer_has_axis(pointer, LIBINPUT_POINTER_AXIS_SCROLL_VERTICAL))
            {
                value = (int)m_api->pointer_axis_value(
                    pointer, LIBINPUT_POINTER_AXIS_SCROLL_VERTICAL);
            }
            if (value == 0 &&
                m_api->pointer_has_axis(pointer, LIBINPUT_POINTER_AXIS_SCROLL_HORIZONTAL))
            {
                value = (int)m_api->pointer_axis_value(
                    pointer, LIBINPUT_POINTER_AXIS_SCROLL_HORIZONTAL);
            }
            InputEvent out;
            out.kind = InputKind::PointerAxis;
            out.x = m_x;
            out.y = m_y;
            out.value = value;
            out.time_ms = now;
            out.pressed = true;
            push_event(events, max, count, out);
            break;
        }
        case LIBINPUT_EVENT_KEYBOARD_KEY:
        {
            libinput_event_keyboard *keyboard = m_api->event_get_keyboard(event);
            if (keyboard == nullptr) break;
            InputEvent out;
            out.kind = InputKind::Key;
            out.code = (uint16_t)m_api->keyboard_key(keyboard);
            out.time_ms = now;
            out.pressed = m_api->keyboard_state(keyboard) ==
                          LIBINPUT_KEY_STATE_PRESSED;
            push_event(events, max, count, out);
            break;
        }
        default:
            break;
    }
}

void LibinputInputBackend::discard_pending()
{
    if (m_api == nullptr || m_context == nullptr) return;

    /* Devices stay open across app switches. Drop everything that happened
       while this process was not the input owner, but keep device-capability
       bookkeeping current. */
    if (m_inotify_fd >= 0)
    {
        char buf[4096];
        bool changed = false;
        while (::read(m_inotify_fd, buf, sizeof(buf)) > 0) changed = true;
        if (changed) m_scan_pending = true;
    }
    if (m_scan_pending)
    {
        m_scan_pending = false;
        scan_auto_devices();
    }

    m_api->dispatch(m_context);
    InputEvent discard[1];
    int count = 0;
    while (libinput_event *event = m_api->get_event(m_context))
    {
        handle_event(event, discard, 0, count);
        m_api->event_destroy(event);
    }
    for (bool &valid : m_touch_valid) valid = false;
}

void LibinputInputBackend::deinit()
{
    if (m_context != nullptr && m_api != nullptr && m_api->unref != nullptr)
    {
        m_api->unref(m_context);
        m_context = nullptr;
    }
    if (m_api != nullptr)
    {
        if (m_api->handle != nullptr) dlclose(m_api->handle);
        delete m_api;
        m_api = nullptr;
    }
    m_has_mouse = false;
    m_has_keyboard = false;
    m_has_touch = false;
    m_added.clear();
    m_caps.clear();
}

} /* namespace ldesk */
