/**
 * @file    rga_blitter.h
 * @brief   Optional Rockchip RGA rotation/copy accelerator
 * @note    The library is loaded with dlopen at runtime. When it is absent or
 *          the operation fails, the DRM backend falls back to the CPU path.
 */
#ifndef LDESK_ACCEL_RGA_BLITTER_H
#define LDESK_ACCEL_RGA_BLITTER_H

#include <cstddef>
#include <cstdint>

namespace ldesk
{

class RgaBlitter
{
public:
    RgaBlitter();
    ~RgaBlitter();

    RgaBlitter(const RgaBlitter &) = delete;
    RgaBlitter &operator=(const RgaBlitter &) = delete;

    /** Try to load librga. Safe to call multiple times.
     *  required=true raises failures to error level (the caller will exit). */
    bool init(bool required = false);
    void deinit();
    bool available() const;

    /**
     * Rotate a 32-bit BGRA/XRGB region into a destination buffer.
     * rotation is 90/180/270 (same convention as lv_display_rotation_t).
     * dst points at the top-left of the destination region.
     */
    bool rotate(const void *src, int src_w, int src_h, int src_stride,
                void *dst, int dst_stride, int rotation);

    /** Copy a 32-bit region into a destination buffer. */
    bool copy(const void *src, int width, int height, int src_stride,
              void *dst, int dst_stride);

private:
    struct Impl;
    Impl *m_impl = nullptr;
};

} /* namespace ldesk */

#endif /* LDESK_ACCEL_RGA_BLITTER_H */
