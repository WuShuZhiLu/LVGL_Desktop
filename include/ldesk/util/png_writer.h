/**
 * @file    png_writer.h
 * @brief   最小 PNG 写入器(zlib stored block,无额外大内存分配)
 */
#ifndef LDESK_UTIL_PNG_WRITER_H
#define LDESK_UTIL_PNG_WRITER_H

#include <cstdint>

namespace ldesk
{

/**
 * @brief  把 RGBA 像素写成 PNG 文件
 * @return true 成功
 */
bool write_png(const char *path, int width, int height, const uint8_t *rgba);

} /* namespace ldesk */

#endif
