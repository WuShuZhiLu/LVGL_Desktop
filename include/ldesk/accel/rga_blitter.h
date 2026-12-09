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
    enum class YuvFormat
    {
        Nv12,
        Nv21,
        I420,
    };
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

    /** DMA-BUF variant: both source and destination are dma-buf fds. */
    bool rotate_fd(int src_fd, int src_w, int src_h, int src_stride,
                   int dst_fd, int dst_stride, int rotation);

    /** Virtual source -> dma-buf destination (LVGL partial flush buffers). */
    bool rotate_to_fd(const void *src, int src_w, int src_h, int src_stride,
                      int dst_fd, int dst_stride, int rotation);

    /** Copy a 32-bit region into a destination buffer. */
    bool copy(const void *src, int width, int height, int src_stride,
              void *dst, int dst_stride);

    /** DMA-BUF variant of copy(). */
    bool copy_fd(int src_fd, int width, int height, int src_stride,
                 int dst_fd, int dst_stride);

    /** Virtual source -> dma-buf destination. */
    bool copy_to_fd(const void *src, int width, int height, int src_stride,
                    int dst_fd, int dst_stride);

    /** Convert a YUV420 dma-buf frame to BGRA in a CPU buffer. */
    bool convert_yuv_to_bgra(int src_fd, int src_w, int src_h, int src_stride,
                             YuvFormat format, void *dst, int dst_stride);

private:
    struct Impl;
    Impl *m_impl = nullptr;
};

} /* namespace ldesk */

#endif /* LDESK_ACCEL_RGA_BLITTER_H */
