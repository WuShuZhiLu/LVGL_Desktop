/**
 * @file    frame_shm.h
 * @brief   Shared-memory frame ring between the active display and ldesk-cast
 *
 * Geometry is described by the header at runtime: width, height, stride,
 * pixel format and slot_bytes.  Nothing assumes 800x480 or 32-bit pixels.
 */
#ifndef LDESK_CAST_FRAME_SHM_H
#define LDESK_CAST_FRAME_SHM_H

#include <cstddef>
#include <cstdint>
#include <vector>

namespace ldesk
{

constexpr const char *kCastShmName = "/ldesk-screen";
constexpr uint32_t kCastShmMagic = 0x4c445343U; /* "LDSC" */
constexpr uint32_t kCastShmVersion = 2U;
constexpr uint32_t kCastFormatBgrx8888 = 1U;
constexpr uint32_t kCastSlots = 3U;

struct FrameShmHeader
{
    uint32_t magic;
    uint32_t version;
    uint32_t header_size;
    uint32_t width;
    uint32_t height;
    uint32_t stride;
    uint32_t format;
    uint32_t slots;
    uint32_t slot_bytes;
    uint32_t write_slot;
    uint32_t producer_pid;
    uint32_t layout_generation;
    uint64_t sequence;
    uint64_t updated_ms;
    uint64_t consumer_ms;
    uint64_t total_bytes;
    uint8_t reserved[48];
};

static_assert(sizeof(FrameShmHeader) == 128, "frame shm header ABI");

/**
 * @brief  Publish one displayed frame from the active display process.
 * @param  src         Source scanout buffer (32-bit BGRX/XRGB8888)
 * @param  width       Source width
 * @param  height      Source height
 * @param  stride      Source pitch in bytes
 * @param  rotation_cw Clockwise rotation needed to turn the scanout into the
 *                     user-visible logical frame (0/90/180/270)
 */
void cast_publish_frame(const uint8_t *src, int width, int height, int stride,
                        int rotation_cw);

/**
 * @brief  Reader used by ldesk-cast.  Keeps the mapping and validates the
 *         header before returning a frame copy.
 */
class FrameShmReader
{
public:
    ~FrameShmReader();

    bool open();
    void close();
    bool ready() const { return m_header != nullptr; }

    /**
     * @brief  Copy the newest complete frame.
     * @return false when the segment/header is not ready or no frame was
     *         published yet.
     */
    bool read(std::vector<uint8_t> &pixels, int &width, int &height,
              int &stride, uint32_t &format, uint64_t &sequence);

    /** Tell the producer that a consumer is alive. */
    void heartbeat();

private:
    bool remap(size_t min_size);

    int m_fd = -1;
    void *m_base = nullptr;
    size_t m_size = 0;
    FrameShmHeader *m_header = nullptr;
};

} /* namespace ldesk */

#endif /* LDESK_CAST_FRAME_SHM_H */
