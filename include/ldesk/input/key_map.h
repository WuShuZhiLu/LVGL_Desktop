/**
 * @file    key_map.h
 * @brief   evdev keycode → LVGL 键值映射
 * @note    供 Shell InputRouter 与 app-host 共用,保证键盘行为一致
 * @version 0.4.0
 * @date    2026-11-26
 */
#ifndef LDESK_INPUT_KEY_MAP_H
#define LDESK_INPUT_KEY_MAP_H

#include <cstdint>

namespace ldesk
{

/**
 * @brief  evdev keycode → LVGL key
 * @param  code  evdev keycode
 * @param  mods  修饰键掩码(bit0 Shift,1 Ctrl,2 Alt,3 Meta)
 */
uint32_t input_map_lv_key(uint16_t code, uint32_t mods);

} /* namespace ldesk */

#endif /* LDESK_INPUT_KEY_MAP_H */
