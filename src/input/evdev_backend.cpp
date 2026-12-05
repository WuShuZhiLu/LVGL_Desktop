/**
 * @file    evdev_backend.cpp
 * @brief   evdev 输入后端实现
 * @version 0.3.0
 * @date    2026-11-25
 */
#include <ldesk/input/evdev_backend.h>
#include <ldesk/core/conf.h>
#include <ldesk/core/log.h>
#include <ldesk/input/input_event.h>

#include <dirent.h>
#include <fcntl.h>
#include <linux/input.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstring>

namespace ldesk
{

namespace
{

/**
 * @brief  去除字符串两端空白
 */
std::string trim(const std::string &text)
{
    size_t begin = 0;
    size_t end = text.size();
    while (begin < end && (text[begin] == ' ' || text[begin] == '\t'))
    {
        begin++;
    }
    while (end > begin && (text[end - 1] == ' ' || text[end - 1] == '\t'))
    {
        end--;
    }
    return text.substr(begin, end - begin);
}

/**
 * @brief  位图判断
 */
bool bit_set(const uint8_t *bits, int bit)
{
    return (bits[bit / 8] & (1U << (bit % 8))) != 0;
}

/**
 * @brief  写入一条事件
 */
void push_event(InputEvent *events, int max, int &count, const InputEvent &event)
{
    if (count < max)
    {
        events[count++] = event;
    }
}

/**
 * @brief  构造事件公共字段
 */
InputEvent base_event(InputKind kind, uint32_t now_ms)
{
    InputEvent event;
    event.kind = kind;
    event.time_ms = now_ms;
    return event;
}

} /* namespace */

bool EvdevInputBackend::init(const ConfInput &conf, int screen_w, int screen_h)
{
    m_screen_w = screen_w;
    m_screen_h = screen_h;
    m_swap_xy = conf.touch_swap_xy;
    m_invert_x = conf.touch_invert_x;
    m_invert_y = conf.touch_invert_y;

    /* 启动诊断:列出所有 event 节点的名称与能力,便于现场确认触摸节点 */
    {
        DIR *dp = opendir("/dev/input");
        if (dp != nullptr)
        {
            struct dirent *entry = nullptr;
            while ((entry = readdir(dp)) != nullptr)
            {
                const std::string name(entry->d_name);
                if (name.compare(0, 5, "event") != 0) continue;
                const std::string path = "/dev/input/" + name;
                int fd = open(path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
                if (fd < 0) continue;
                char dev_name[64] = {};
                const int n = ioctl(fd, EVIOCGNAME(sizeof(dev_name) - 1), dev_name);
                if (n > 0) dev_name[sizeof(dev_name) - 1] = '\0';
                uint8_t abs_bits[128] = {}, rel_bits[128] = {}, key_bits[128] = {};
                ioctl(fd, EVIOCGBIT(EV_ABS, sizeof(abs_bits)), abs_bits);
                ioctl(fd, EVIOCGBIT(EV_REL, sizeof(rel_bits)), rel_bits);
                ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(key_bits)), key_bits);
                const bool mt = bit_set(abs_bits, ABS_MT_POSITION_X) &&
                                bit_set(abs_bits, ABS_MT_POSITION_Y);
                const bool st = bit_set(abs_bits, ABS_X) && bit_set(abs_bits, ABS_Y) &&
                                bit_set(key_bits, BTN_TOUCH);
                const bool mouse = bit_set(rel_bits, REL_X) && bit_set(rel_bits, REL_Y) &&
                                   bit_set(key_bits, BTN_LEFT);
                const bool kb = bit_set(key_bits, KEY_A) && bit_set(key_bits, KEY_Z) &&
                                bit_set(key_bits, KEY_ENTER) && bit_set(key_bits, KEY_SPACE);
                LDESK_LOGI("input node %s name=%s touch=%d mouse=%d keyboard=%d",
                           path.c_str(), dev_name, (int)(mt || st), (int)mouse, (int)kb);
                close(fd);
            }
            closedir(dp);
        }
    }

    std::set<dev_t> seen;

    const auto add_paths = [this, &seen](const std::string &spec, DeviceRole role)
    {
        if (spec.empty() || spec == "auto")
        {
            return;
        }
        size_t begin = 0;
        while (begin <= spec.size())
        {
            const size_t end = spec.find(',', begin);
            const std::string path = trim(spec.substr(begin, end == std::string::npos
                                                                 ? std::string::npos
                                                                 : end - begin));
            if (!path.empty())
            {
                add_device(path, seen, role);
            }
            if (end == std::string::npos) break;
            begin = end + 1;
        }
    };

    /* 触摸必须显式,绝不扫描 */
    add_paths(conf.touch, DeviceRole::Touch);

    const auto scan_auto = [this, &seen](DeviceRole role)
    {
        DIR *dp = opendir("/dev/input");
        if (dp == nullptr)
        {
            LDESK_LOGW("open /dev/input failed: %s", strerror(errno));
            return;
        }
        struct dirent *entry = nullptr;
        while ((entry = readdir(dp)) != nullptr)
        {
            const std::string name(entry->d_name);
            if (name.compare(0, 5, "event") != 0)
            {
                continue;
            }
            add_device("/dev/input/" + name, seen, role);
        }
        closedir(dp);
    };

    if (conf.mouse == "auto")    { scan_auto(DeviceRole::Mouse); }
    else                         { add_paths(conf.mouse, DeviceRole::Mouse); }

    if (conf.keyboard == "auto") { scan_auto(DeviceRole::Keyboard); }
    else                         { add_paths(conf.keyboard, DeviceRole::Keyboard); }

    LDESK_LOGI("input backend: %zu evdev device(s), screen %dx%d",
               m_devices.size(), m_screen_w, m_screen_h);
    return !m_devices.empty();
}

bool EvdevInputBackend::add_device(const std::string &path, std::set<dev_t> &seen,
                                   DeviceRole role)
{
    struct stat st = {};
    if (stat(path.c_str(), &st) != 0 || !S_ISCHR(st.st_mode))
    {
        return false;
    }
    if (seen.count(st.st_rdev) != 0)
    {
        return false;
    }

    const int fd = open(path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0)
    {
        LDESK_LOGW("open %s failed: %s", path.c_str(), strerror(errno));
        return false;
    }

    Device dev;
    dev.fd = fd;
    const int name_len = ioctl(fd, EVIOCGNAME(sizeof(dev.name) - 1), dev.name);
    if (name_len > 0)
    {
        dev.name[sizeof(dev.name) - 1] = '\0';
    }
    probe_capabilities(dev);

    bool accepted = false;
    switch (role)
    {
    case DeviceRole::Touch:
        accepted = (dev.has_mt || dev.has_single_touch);
        break;
    case DeviceRole::Mouse:
        accepted = dev.has_rel && dev.has_left_button;
        break;
    case DeviceRole::Keyboard:
        accepted = (dev.key_a && dev.key_z && dev.key_enter && dev.key_space);
        break;
    }

    if (!accepted)
    {
        LDESK_LOGI("input: %s (%s) rejected for role=%d", path.c_str(), dev.name, (int)role);
        close(fd);
        return false;
    }

    dev.is_mouse = (role == DeviceRole::Mouse);
    dev.is_keyboard = (role == DeviceRole::Keyboard);
    seen.insert(st.st_rdev);
    m_devices.push_back(dev);
    LDESK_LOGI("input: %s (%s) role=%d mt=%d abs=%d rel=%d key=%d",
               path.c_str(), dev.name, (int)role,
               dev.has_mt, dev.has_single_touch, dev.has_rel, dev.has_key);
    return true;
}

void EvdevInputBackend::probe_capabilities(Device &dev)
{
    uint8_t abs_bits[128] = {};
    uint8_t rel_bits[128] = {};
    uint8_t key_bits[128] = {};
    ioctl(dev.fd, EVIOCGBIT(EV_ABS, sizeof(abs_bits)), abs_bits);
    ioctl(dev.fd, EVIOCGBIT(EV_REL, sizeof(rel_bits)), rel_bits);
    ioctl(dev.fd, EVIOCGBIT(EV_KEY, sizeof(key_bits)), key_bits);

    dev.has_mt = bit_set(abs_bits, ABS_MT_POSITION_X) &&
                 bit_set(abs_bits, ABS_MT_POSITION_Y);
    dev.has_single_touch = bit_set(abs_bits, ABS_X) && bit_set(abs_bits, ABS_Y) &&
                           bit_set(key_bits, BTN_TOUCH);
    dev.has_rel = bit_set(rel_bits, REL_X) && bit_set(rel_bits, REL_Y);
    dev.has_left_button = bit_set(key_bits, BTN_LEFT);
    dev.key_a = bit_set(key_bits, KEY_A);
    dev.key_z = bit_set(key_bits, KEY_Z);
    dev.key_enter = bit_set(key_bits, KEY_ENTER);
    dev.key_space = bit_set(key_bits, KEY_SPACE);
    dev.has_key = dev.key_a || dev.key_enter;

    const int axes[] = { ABS_X, ABS_Y, ABS_MT_POSITION_X, ABS_MT_POSITION_Y };
    for (int axis : axes)
    {
        struct input_absinfo info = {};
        if (ioctl(dev.fd, EVIOCGABS(axis), &info) == 0)
        {
            dev.abs[axis].min = info.minimum;
            dev.abs[axis].max = info.maximum;
            dev.abs[axis].valid = true;
        }
    }

    dev.pointer_x = m_screen_w > 0 ? m_screen_w / 2 : 0;
    dev.pointer_y = m_screen_h > 0 ? m_screen_h / 2 : 0;
}

void EvdevInputBackend::emit_touch(Device &dev, int slot, bool pressed,
                                   InputEvent *events, int max, int &count)
{
    int raw_x = 0;
    int raw_y = 0;
    int abs_x = ABS_X;
    int abs_y = ABS_Y;

    if (slot >= 0 && slot < (int)(sizeof(dev.slots) / sizeof(dev.slots[0])))
    {
        raw_x = dev.slots[slot].x;
        raw_y = dev.slots[slot].y;
        abs_x = ABS_MT_POSITION_X;
        abs_y = ABS_MT_POSITION_Y;
    }
    else
    {
        raw_x = dev.single_x;
        raw_y = dev.single_y;
    }

    InputEvent event = base_event(InputKind::Touch, input_now_ms());
    event.code = (uint16_t)(slot >= 0 ? slot : 0);
    event.x = input_scale_axis(raw_x, dev.abs[abs_x].min, dev.abs[abs_x].max, m_screen_w);
    event.y = input_scale_axis(raw_y, dev.abs[abs_y].min, dev.abs[abs_y].max, m_screen_h);
    input_transform_touch(event.x, event.y, m_screen_w, m_screen_h,
                          m_swap_xy, m_invert_x, m_invert_y);
    event.pressed = pressed;
    push_event(events, max, count, event);
}

void EvdevInputBackend::handle_event(Device &dev, const struct input_event &ie,
                                     InputEvent *events, int max, int &count)
{
    switch (ie.type)
    {
    case EV_SYN:
        if (ie.code != SYN_REPORT)
        {
            break;
        }
        if (dev.has_mt)
        {
            for (int idx = 0; idx < (int)(sizeof(dev.slots) / sizeof(dev.slots[0])); idx++)
            {
                if (dev.slots[idx].dirty)
                {
                    emit_touch(dev, idx, dev.slots[idx].active, events, max, count);
                    dev.slots[idx].dirty = false;
                }
            }
        }
        else if (dev.has_single_touch && (dev.single_active || dev.last_single_active))
        {
            emit_touch(dev, -1, dev.single_active, events, max, count);
            dev.last_single_active = dev.single_active;
        }
        break;

    case EV_ABS:
        if (dev.has_mt)
        {
            switch (ie.code)
            {
            case ABS_MT_SLOT:
                if (ie.value >= 0 && ie.value < (int)(sizeof(dev.slots) / sizeof(dev.slots[0])))
                {
                    dev.slot = ie.value;
                }
                break;
            case ABS_MT_POSITION_X:
                dev.slots[dev.slot].x = ie.value;
                break;
            case ABS_MT_POSITION_Y:
                dev.slots[dev.slot].y = ie.value;
                break;
            case ABS_MT_TRACKING_ID:
                dev.slots[dev.slot].tracking = ie.value;
                dev.slots[dev.slot].active = (ie.value >= 0);
                dev.slots[dev.slot].dirty = true;
                break;
            default:
                break;
            }
        }
        if (dev.has_single_touch)
        {
            if (ie.code == ABS_X) { dev.single_x = ie.value; }
            if (ie.code == ABS_Y) { dev.single_y = ie.value; }
        }
        break;

    case EV_KEY:
        switch (ie.code)
        {
        case BTN_TOUCH:
            dev.single_active = (ie.value != 0);
            break;
        case BTN_LEFT:
        case BTN_RIGHT:
        {
            InputEvent event = base_event(InputKind::PointerButton, input_now_ms());
            event.code = (uint16_t)ie.code;
            event.x = dev.pointer_x;
            event.y = dev.pointer_y;
            event.pressed = (ie.value != 0);
            push_event(events, max, count, event);
            break;
        }
        case KEY_LEFTSHIFT:
        case KEY_RIGHTSHIFT:
            if (ie.value != 0) { dev.mods |= 1U << 0; } else { dev.mods &= ~(1U << 0); }
            break;
        case KEY_LEFTCTRL:
        case KEY_RIGHTCTRL:
            if (ie.value != 0) { dev.mods |= 1U << 1; } else { dev.mods &= ~(1U << 1); }
            break;
        case KEY_LEFTALT:
        case KEY_RIGHTALT:
            if (ie.value != 0) { dev.mods |= 1U << 2; } else { dev.mods &= ~(1U << 2); }
            break;
        case KEY_LEFTMETA:
        case KEY_RIGHTMETA:
            if (ie.value != 0) { dev.mods |= 1U << 3; } else { dev.mods &= ~(1U << 3); }
            break;
        default:
            if (dev.has_key && ie.value >= 0 && ie.value <= 2)
            {
                InputEvent event = base_event(InputKind::Key, input_now_ms());
                event.code = (uint16_t)ie.code;
                event.value = (int32_t)dev.mods;
                event.pressed = (ie.value != 0);
                push_event(events, max, count, event);
            }
            break;
        }
        break;

    case EV_REL:
        if (m_screen_w <= 0 || m_screen_h <= 0)
        {
            break;
        }
        switch (ie.code)
        {
        case REL_X:
        case REL_Y:
        {
            const uint32_t now = input_now_ms();
            if (ie.code == REL_X)
            {
                dev.pointer_x = std::clamp(dev.pointer_x + ie.value, 0, m_screen_w - 1);
            }
            else
            {
                dev.pointer_y = std::clamp(dev.pointer_y + ie.value, 0, m_screen_h - 1);
            }
            InputEvent event = base_event(InputKind::PointerMotion, now);
            event.x = dev.pointer_x;
            event.y = dev.pointer_y;
            push_event(events, max, count, event);
            break;
        }
        case REL_WHEEL:
        case REL_HWHEEL:
        {
            InputEvent event = base_event(InputKind::PointerAxis, input_now_ms());
            event.code = (uint16_t)ie.code;
            event.x = dev.pointer_x;
            event.y = dev.pointer_y;
            event.value = ie.value;
            push_event(events, max, count, event);
            break;
        }
        default:
            break;
        }
        break;

    default:
        break;
    }
}

int EvdevInputBackend::poll(InputEvent *events, int max, int timeout_ms)
{
    if (events == nullptr || max <= 0)
    {
        return 0;
    }

    if (m_devices.empty())
    {
        if (timeout_ms > 0)
        {
            poll(nullptr, 0, timeout_ms);
        }
        return 0;
    }

    std::vector<struct pollfd> pfds(m_devices.size());
    for (size_t idx = 0; idx < m_devices.size(); idx++)
    {
        pfds[idx].fd = m_devices[idx].fd;
        pfds[idx].events = POLLIN;
        pfds[idx].revents = 0;
    }

    const int rc = ::poll(pfds.data(), pfds.size(), timeout_ms);
    if (rc <= 0)
    {
        return 0;
    }

    int count = 0;
    for (size_t idx = 0; idx < m_devices.size() && count < max; idx++)
    {
        Device &dev = m_devices[idx];
        if (dev.fd < 0 || (pfds[idx].revents & POLLIN) == 0)
        {
            continue;
        }

        struct input_event buf[32];
        while (count < max)
        {
            const ssize_t nread = read(dev.fd, buf, sizeof(buf));
            if (nread < 0)
            {
                if (errno == EINTR)
                {
                    continue;
                }
                if (errno == EAGAIN || errno == EWOULDBLOCK)
                {
                    break;
                }
                LDESK_LOGW("read %s failed: %s", dev.name, strerror(errno));
                close(dev.fd);
                dev.fd = -1;
                break;
            }
            if (nread == 0)
            {
                close(dev.fd);
                dev.fd = -1;
                break;
            }

            const size_t num = (size_t)nread / sizeof(struct input_event);
            for (size_t j = 0; j < num && count < max; j++)
            {
                handle_event(dev, buf[j], events, max, count);
            }
            if ((size_t)nread < sizeof(buf))
            {
                break;
            }
        }
    }
    return count;
}

bool EvdevInputBackend::has_mouse() const
{
    for (const Device &dev : m_devices)
    {
        if (dev.is_mouse) return true;
    }
    return false;
}

bool EvdevInputBackend::has_keyboard() const
{
    for (const Device &dev : m_devices)
    {
        if (dev.is_keyboard) return true;
    }
    return false;
}

void EvdevInputBackend::deinit()
{
    for (Device &dev : m_devices)
    {
        if (dev.fd >= 0)
        {
            close(dev.fd);
            dev.fd = -1;
        }
    }
    m_devices.clear();
}

} /* namespace ldesk */
