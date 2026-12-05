/**
 * @file    key_map.cpp
 * @brief   evdev keycode → LVGL 键值映射实现
 * @version 0.4.0
 * @date    2026-11-26
 */
#include <ldesk/input/key_map.h>

#include <lvgl.h>
#include <linux/input-event-codes.h>

#include <cctype>

namespace ldesk
{

uint32_t input_map_lv_key(uint16_t code, uint32_t mods)
{
    switch (code)
    {
    case KEY_ENTER:
    case KEY_KPENTER: return LV_KEY_ENTER;
    case KEY_ESC:        return LV_KEY_ESC;
    case KEY_BACKSPACE:  return LV_KEY_BACKSPACE;
    case KEY_TAB:        return LV_KEY_NEXT;
    case KEY_UP:         return LV_KEY_UP;
    case KEY_DOWN:       return LV_KEY_DOWN;
    case KEY_LEFT:       return LV_KEY_LEFT;
    case KEY_RIGHT:      return LV_KEY_RIGHT;
    case KEY_HOME:       return LV_KEY_HOME;
    case KEY_END:        return LV_KEY_END;
    case KEY_DELETE:     return LV_KEY_DEL;
    case KEY_SPACE:      return ' ';
    case KEY_KP0: return '0';
    case KEY_KP1: return '1';
    case KEY_KP2: return '2';
    case KEY_KP3: return '3';
    case KEY_KP4: return '4';
    case KEY_KP5: return '5';
    case KEY_KP6: return '6';
    case KEY_KP7: return '7';
    case KEY_KP8: return '8';
    case KEY_KP9: return '9';
    case KEY_KPMINUS:    return '-';
    case KEY_KPPLUS:     return '+';
    case KEY_KPDOT:      return '.';
    case KEY_KPSLASH:    return '/';
    case KEY_KPASTERISK: return '*';
    default:
        break;
    }

    uint32_t key = 0;
    if (code >= KEY_A && code <= KEY_Z)
    {
        key = 'a' + (code - KEY_A);
        if (mods & 0x1)
        {
            key = (uint32_t)toupper((int)key);
        }
    }
    else if (code >= KEY_0 && code <= KEY_9)
    {
        key = '0' + (code - KEY_0);
    }
    return (key != 0) ? key : (uint32_t)code;
}

} /* namespace ldesk */
