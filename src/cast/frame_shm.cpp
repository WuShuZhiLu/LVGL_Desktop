/**
 * @file    frame_shm.cpp
 * @brief   Shared-memory frame publication/consumption
 */
#include <ldesk/cast/frame_shm.h>

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

namespace ldesk
{

namespace
{

uint64_t now_ms()
{
    struct timespec ts = {};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000ULL + (uint64_t)ts.tv_nsec / 1000000ULL;
}

class FrameShmWriter
{
public:
    ~FrameShmWriter() { close(); }

    void publish(const uint8_t *src, int width, int height, int stride,
                 int rotation_cw)
    {
        if (src == nullptr || width <= 0 || height <= 0 || stride < width * 4)
        {
            return;
        }

        const bool swap = rotation_cw == 90 || rotation_cw == 270;
        const int out_w = swap ? height : width;
        const int out_h = swap ? width : height;
        const uint32_t out_stride = (uint32_t)out_w * 4U;
        if (!ensure(out_w, out_h, out_stride)) return;

        const uint64_t consumer =
            __atomic_load_n(&m_header->consumer_ms, __ATOMIC_ACQUIRE);
        const uint64_t now = now_ms();
        /* No ldesk-cast reading: keep the header alive, but do not copy. */
        if (consumer == 0 || now > consumer + 2000ULL)
        {
            __atomic_store_n(&m_header->updated_ms, now, __ATOMIC_RELEASE);
            return;
        }
        if (now - m_last_publish < 100ULL) return;
        m_last_publish = now;

        const uint32_t slot =
            (__atomic_load_n(&m_header->write_slot, __ATOMIC_RELAXED) + 1) %
            m_header->slots;
        uint8_t *dst = static_cast<uint8_t *>(m_base) + m_header->header_size +
                       (size_t)slot * m_header->slot_bytes;
        rotate(src, width, height, stride, dst, out_w, out_h, rotation_cw);

        __atomic_store_n(&m_header->write_slot, slot, __ATOMIC_RELEASE);
        __atomic_add_fetch(&m_header->sequence, 1, __ATOMIC_RELEASE);
        __atomic_store_n(&m_header->updated_ms, now, __ATOMIC_RELEASE);
    }

private:
    static void rotate(const uint8_t *src, int sw, int sh, int sstride,
                       uint8_t *dst, int dw, int dh, int rotation)
    {
        const uint32_t out_stride = (uint32_t)dw * 4U;
        switch (rotation)
        {
        case 90:
            for (int sy = 0; sy < sh; sy++)
            {
                const uint32_t *src_row =
                    reinterpret_cast<const uint32_t *>(src + (size_t)sy * sstride);
                for (int sx = 0; sx < sw; sx++)
                {
                    const int ox = sh - 1 - sy;
                    const int oy = sx;
                    *reinterpret_cast<uint32_t *>(
                        dst + (size_t)oy * out_stride + (size_t)ox * 4) =
                        src_row[sx];
                }
            }
            break;
        case 180:
            for (int sy = 0; sy < sh; sy++)
            {
                const uint32_t *src_row =
                    reinterpret_cast<const uint32_t *>(src + (size_t)sy * sstride);
                uint32_t *dst_row = reinterpret_cast<uint32_t *>(
                    dst + (size_t)(sh - 1 - sy) * out_stride);
                for (int sx = 0; sx < sw; sx++)
                {
                    dst_row[sw - 1 - sx] = src_row[sx];
                }
            }
            break;
        case 270:
            for (int sy = 0; sy < sh; sy++)
            {
                const uint32_t *src_row =
                    reinterpret_cast<const uint32_t *>(src + (size_t)sy * sstride);
                for (int sx = 0; sx < sw; sx++)
                {
                    const int ox = sy;
                    const int oy = sw - 1 - sx;
                    *reinterpret_cast<uint32_t *>(
                        dst + (size_t)oy * out_stride + (size_t)ox * 4) =
                        src_row[sx];
                }
            }
            break;
        default:
            for (int y = 0; y < sh; y++)
            {
                memcpy(dst + (size_t)y * out_stride, src + (size_t)y * sstride,
                       (size_t)sw * 4U);
            }
            break;
        }
    }

    bool map(size_t size)
    {
        if (m_base != nullptr) munmap(m_base, m_size);
        m_base = nullptr;
        m_size = 0;
        m_header = nullptr;
        if (size < sizeof(FrameShmHeader)) return false;
        void *base = mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_SHARED, m_fd, 0);
        if (base == MAP_FAILED)
        {
            fprintf(stderr, "ldesk-cast: mmap shm failed: %s\n", strerror(errno));
            return false;
        }
        m_base = base;
        m_size = size;
        m_header = static_cast<FrameShmHeader *>(base);
        return true;
    }

    bool ensure(int width, int height, uint32_t stride)
    {
        if (m_fd < 0)
        {
            m_fd = shm_open(kCastShmName, O_CREAT | O_RDWR, 0666);
            if (m_fd < 0) return false;
        }

        const uint32_t slot_bytes = stride * (uint32_t)height;
        const size_t total = sizeof(FrameShmHeader) +
                             (size_t)kCastSlots * slot_bytes;
        struct stat st = {};
        if (fstat(m_fd, &st) != 0) return false;

        if (m_base == nullptr || m_size < sizeof(FrameShmHeader))
        {
            if ((size_t)st.st_size < total && ftruncate(m_fd, (off_t)total) != 0)
                return false;
            if (!map(total)) return false;
        }

        if (m_header->magic == kCastShmMagic &&
            m_header->version == kCastShmVersion &&
            m_header->width == (uint32_t)width &&
            m_header->height == (uint32_t)height &&
            m_header->stride == stride &&
            m_header->format == kCastFormatBgrx8888 &&
            m_header->slots == kCastSlots &&
            m_header->slot_bytes == slot_bytes &&
            m_header->total_bytes == total)
        {
            __atomic_store_n(&m_header->producer_pid, (uint32_t)getpid(),
                             __ATOMIC_RELEASE);
            return true;
        }

        if (m_size < total)
        {
            if (ftruncate(m_fd, (off_t)total) != 0) return false;
            if (!map(total)) return false;
        }
        else if ((size_t)st.st_size < total)
        {
            if (ftruncate(m_fd, (off_t)total) != 0) return false;
        }

        memset(m_base, 0, total);
        m_header->magic = kCastShmMagic;
        m_header->version = kCastShmVersion;
        m_header->header_size = sizeof(FrameShmHeader);
        m_header->width = (uint32_t)width;
        m_header->height = (uint32_t)height;
        m_header->stride = stride;
        m_header->format = kCastFormatBgrx8888;
        m_header->slots = kCastSlots;
        m_header->slot_bytes = slot_bytes;
        m_header->write_slot = 0;
        m_header->producer_pid = (uint32_t)getpid();
        m_header->layout_generation++;
        m_header->sequence = 0;
        m_header->updated_ms = now_ms();
        m_header->consumer_ms = 0;
        m_header->total_bytes = total;
        return true;
    }

    void close()
    {
        if (m_base != nullptr)
        {
            munmap(m_base, m_size);
            m_base = nullptr;
        }
        m_size = 0;
        m_header = nullptr;
        if (m_fd >= 0)
        {
            ::close(m_fd);
            m_fd = -1;
        }
    }

    int m_fd = -1;
    void *m_base = nullptr;
    size_t m_size = 0;
    FrameShmHeader *m_header = nullptr;
    uint64_t m_last_publish = 0;
};

FrameShmWriter g_writer;

} /* namespace */

void cast_publish_frame(const uint8_t *src, int width, int height, int stride,
                        int rotation_cw)
{
    g_writer.publish(src, width, height, stride, rotation_cw);
}

FrameShmReader::~FrameShmReader()
{
    close();
}

bool FrameShmReader::open()
{
    if (m_fd < 0)
    {
        m_fd = shm_open(kCastShmName, O_RDWR, 0666);
        if (m_fd < 0) return false;
    }
    struct stat st = {};
    if (fstat(m_fd, &st) != 0 || st.st_size < (off_t)sizeof(FrameShmHeader))
    {
        return false;
    }
    if (m_base == nullptr)
    {
        void *base = mmap(nullptr, (size_t)st.st_size, PROT_READ | PROT_WRITE,
                          MAP_SHARED, m_fd, 0);
        if (base == MAP_FAILED) return false;
        m_base = base;
        m_size = (size_t)st.st_size;
        m_header = static_cast<FrameShmHeader *>(base);
    }
    return m_header->magic == kCastShmMagic &&
           m_header->version == kCastShmVersion;
}

void FrameShmReader::close()
{
    if (m_base != nullptr)
    {
        munmap(m_base, m_size);
        m_base = nullptr;
    }
    m_header = nullptr;
    m_size = 0;
    if (m_fd >= 0)
    {
        ::close(m_fd);
        m_fd = -1;
    }
}

bool FrameShmReader::read(std::vector<uint8_t> &pixels, int &width, int &height,
                          int &stride, uint32_t &format, uint64_t &sequence)
{
    if (m_header == nullptr || m_header->magic != kCastShmMagic ||
        m_header->version != kCastShmVersion)
    {
        return false;
    }

    const uint32_t slots = m_header->slots;
    const uint32_t slot_bytes = m_header->slot_bytes;
    const uint32_t total = m_header->total_bytes;
    if (slots == 0 || slots > 8 || slot_bytes == 0 ||
        slot_bytes > 64U * 1024U * 1024U ||
        total < m_header->header_size + (uint64_t)slots * slot_bytes)
    {
        return false;
    }
    if (total > m_size)
    {
        struct stat st = {};
        if (fstat(m_fd, &st) != 0 || (uint64_t)st.st_size < total) return false;
        void *base = mmap(nullptr, total, PROT_READ | PROT_WRITE, MAP_SHARED,
                          m_fd, 0);
        if (base == MAP_FAILED) return false;
        munmap(m_base, m_size);
        m_base = base;
        m_size = total;
        m_header = static_cast<FrameShmHeader *>(base);
    }

    for (int attempt = 0; attempt < 4; attempt++)
    {
        const uint64_t s1 =
            __atomic_load_n(&m_header->sequence, __ATOMIC_ACQUIRE);
        if (s1 == 0) return false;
        const uint32_t slot =
            __atomic_load_n(&m_header->write_slot, __ATOMIC_ACQUIRE);
        if (slot >= slots) continue;
        const uint32_t w = m_header->width;
        const uint32_t h = m_header->height;
        const uint32_t st = m_header->stride;

        pixels.resize(slot_bytes);
        memcpy(pixels.data(),
               static_cast<uint8_t *>(m_base) + m_header->header_size +
                   (size_t)slot * slot_bytes,
               slot_bytes);
        const uint64_t s2 =
            __atomic_load_n(&m_header->sequence, __ATOMIC_ACQUIRE);
        if (s1 == s2 && w == m_header->width && h == m_header->height &&
            st == m_header->stride)
        {
            width = (int)w;
            height = (int)h;
            stride = (int)st;
            format = m_header->format;
            sequence = s2;
            return true;
        }
    }
    return false;
}

void FrameShmReader::heartbeat()
{
    if (m_header != nullptr)
    {
        __atomic_store_n(&m_header->consumer_ms, now_ms(), __ATOMIC_RELEASE);
    }
}

} /* namespace ldesk */
