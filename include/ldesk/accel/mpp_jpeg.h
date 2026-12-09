/**
 * @file    mpp_jpeg.h
 * @brief   Optional Rockchip MPP JPEG decoder
 * @note    Compiled with SDK headers; the runtime library is loaded from the
 *          board with dlopen. When MPP is disabled the image loader uses
 *          libjpeg-turbo.
 */
#ifndef LDESK_ACCEL_MPP_JPEG_H
#define LDESK_ACCEL_MPP_JPEG_H

#include <cstddef>
#include <cstdint>
#include <vector>

namespace ldesk
{

/** Load librga/MPP and verify that a JPEG decoder context can be created. */
bool mpp_probe();

/** True when LDESK_MPP=on. */
bool mpp_enabled();

/**
 * Decode a JPEG file to BGRA using MPP.
 * Returns false on any MPP/library/format failure; the caller must not fall
 * back to CPU when MPP was explicitly enabled.
 */
bool mpp_decode_jpeg(const uint8_t *data, size_t size, int &width, int &height,
                     std::vector<uint8_t> &bgra);

} /* namespace ldesk */

#endif /* LDESK_ACCEL_MPP_JPEG_H */
