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

#include <poll.h>

#include <cstring>

namespace ldesk
{

bool InputRouter::init(const ConfInput &conf, int screen_w, int screen_h)
{
    if (!resume(conf, screen_w, screen_h))
    {
        return false;
    }

    if (m_pointer == nullptr)
    {
        m_pointer = lv_indev_create();
        lv_indev_set_type(m_pointer, LV_INDEV_TYPE_POINTER);
        lv_indev_set_read_cb(m_pointer, pointer_read_cb);
        lv_indev_set_user_data(m_pointer, this);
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

bool InputRouter::resume(const ConfInput &conf, int screen_w, int screen_h)
{
    if (m_backend != nullptr) return true;

    auto libinput = std::make_unique<LibinputInputBackend>();
    if (!libinput->init(conf, screen_w, screen_h))
    {
        LDESK_LOGE("input: libinput backend unavailable (no devices or library)");
        return false;
    }
    m_backend = std::move(libinput);
    m_pointer_state = LV_INDEV_STATE_RELEASED;
    m_key_state = LV_INDEV_STATE_RELEASED;
    return true;
}

void InputRouter::suspend()
{
    /* Keep the LVGL indev/group alive: application launch runs inside an
       LVGL event callback, and lv_indev_read() still uses the indev after the
       callback returns. Deleting it here is a use-after-free. */
    m_backend.reset();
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

void InputRouter::poll(int timeout_ms)
{
    if (m_backend == nullptr)
    {
        if (timeout_ms > 0)
        {
            ::poll(nullptr, 0, timeout_ms);
        }
        return;
    }

    InputEvent events[64];
    const int count = m_backend->poll(events, 64, timeout_ms);
    for (int idx = 0; idx < count; idx++)
    {
        if (m_debug_count < 20)
        {
            m_debug_count++;
            LDESK_LOGI("input raw: kind=%u code=%u x=%d y=%d pressed=%d",
                       (unsigned)events[idx].kind, (unsigned)events[idx].code,
                       events[idx].x, events[idx].y, (int)events[idx].pressed);
        }
        if (m_app_sink)
        {
            m_app_sink(events[idx]);
        }
        switch (events[idx].kind)
        {
        case InputKind::Key:
            m_key_queue.push_back(events[idx]);
            break;
        case InputKind::PointerAxis:
            /* pointer indev 无法表达滚轮;Encoder indev 留待 M4 */
            break;
        case InputKind::Focus:
            break;
        default:
            m_pointer_queue.push_back(events[idx]);
            break;
        }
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

    const InputEvent event = m_pointer_queue.front();
    m_pointer_queue.pop_front();

    switch (event.kind)
    {
    case InputKind::Touch:
        m_last_x = event.x;
        m_last_y = event.y;
        m_pointer_state = event.pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
        break;
    case InputKind::PointerMotion:
        m_last_x = event.x;
        m_last_y = event.y;
        break;
    case InputKind::PointerButton:
        m_pointer_state = event.pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
        break;
    default:
        break;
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
