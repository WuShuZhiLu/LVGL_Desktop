/**
 * @file    mpp_jpeg.cpp
 * @brief   Optional Rockchip MPP JPEG decoder
 */
#include <ldesk/accel/mpp_jpeg.h>
#include <ldesk/accel/rga_blitter.h>
#include <ldesk/core/log.h>

#include <dlfcn.h>
#include <unistd.h>

#include <cstdlib>
#include <cstring>
#include <mutex>
#include <new>

#if LDESK_HAS_MPP
#include <mpp_buffer.h>
#include <mpp_frame.h>
#include <mpp_meta.h>
#include <mpp_packet.h>
#include <rk_mpi.h>
#include <rk_mpi_cmd.h>
#include <rk_vdec_cfg.h>
#endif

namespace ldesk
{

namespace
{

#if LDESK_HAS_MPP

struct MppApiFns
{
    void *handle = nullptr;
    decltype(&mpp_create) create = nullptr;
    decltype(&mpp_init) init = nullptr;
    decltype(&mpp_destroy) destroy = nullptr;
    decltype(&mpp_packet_init) packet_init = nullptr;
    decltype(&mpp_packet_deinit) packet_deinit = nullptr;
    decltype(&mpp_packet_set_pos) packet_set_pos = nullptr;
    decltype(&mpp_packet_set_length) packet_set_length = nullptr;
    decltype(&mpp_packet_init_with_buffer) packet_init_with_buffer = nullptr;
    decltype(&mpp_packet_get_length) packet_length = nullptr;
    decltype(&mpp_packet_get_meta) packet_get_meta = nullptr;
    decltype(&mpp_meta_set_frame) meta_set_frame = nullptr;
    decltype(&mpp_buffer_get_with_tag) buffer_get = nullptr;
    decltype(&mpp_buffer_put_with_caller) buffer_put = nullptr;
    decltype(&mpp_buffer_group_limit_config) buffer_group_limit_config = nullptr;
    decltype(&mpp_dec_cfg_init) dec_cfg_init = nullptr;
    decltype(&mpp_dec_cfg_set_u32) dec_cfg_set_u32 = nullptr;
    decltype(&mpp_dec_cfg_deinit) dec_cfg_deinit = nullptr;
    decltype(&mpp_buffer_group_get) buffer_group_get = nullptr;
    decltype(&mpp_buffer_group_put) buffer_group_put = nullptr;
    decltype(&mpp_frame_deinit) frame_deinit = nullptr;
    decltype(&mpp_frame_init) frame_init = nullptr;
    decltype(&mpp_frame_set_buffer) frame_set_buffer = nullptr;
    decltype(&mpp_frame_get_width) frame_width = nullptr;
    decltype(&mpp_frame_get_height) frame_height = nullptr;
    decltype(&mpp_frame_get_hor_stride) frame_hor_stride = nullptr;
    decltype(&mpp_frame_get_ver_stride) frame_ver_stride = nullptr;
    decltype(&mpp_frame_get_fmt) frame_fmt = nullptr;
    decltype(&mpp_frame_get_buffer) frame_buffer = nullptr;
    decltype(&mpp_frame_get_info_change) frame_info_change = nullptr;
    decltype(&mpp_frame_get_errinfo) frame_errinfo = nullptr;
    decltype(&mpp_frame_get_buf_size) frame_buf_size = nullptr;
    decltype(&mpp_buffer_get_ptr_with_caller) buffer_ptr = nullptr;
    decltype(&mpp_buffer_get_fd_with_caller) buffer_fd = nullptr;
    decltype(&mpp_buffer_get_size_with_caller) buffer_size = nullptr;
};

std::mutex g_mutex;
MppApiFns g_api;
RgaBlitter g_rga;
std::once_flag g_rga_once;
bool g_rga_ready = false;
bool g_loaded = false;
bool g_ok = false;
MppCtx g_ctx = nullptr;
MppApi *g_mpi = nullptr;
bool g_ctx_ready = false;

template <typename T>
bool load_symbol(void *handle, T &target, const char *name)
{
    target = reinterpret_cast<T>(dlsym(handle, name));
    if (target == nullptr)
    {
        LDESK_LOGE("mpp: missing symbol %s", name);
        return false;
    }
    return true;
}

void init_rga()
{
    const char *mode = getenv("LDESK_RGA");
    if (mode != nullptr && strcmp(mode, "on") == 0)
    {
        g_rga_ready = g_rga.init(true);
        if (!g_rga_ready) LDESK_LOGE("mpp: RGA is on but initialization failed");
    }
}

bool load_api()
{
    const std::lock_guard<std::mutex> lock(g_mutex);
    if (g_loaded) return g_ok;
    g_loaded = true;

    /* The dynamic loader owns the path policy (/opt/ldesk/lib + system). */
    const char *names[] = {
        "librockchip_mpp.so.0",
        "librockchip_mpp.so.1",
        "librockchip_mpp.so",
    };
    for (const char *name : names)
    {
        void *handle = dlopen(name, RTLD_NOW | RTLD_LOCAL);
        if (handle == nullptr)
        {
            const char *reason = dlerror();
            LDESK_LOGW("mpp: dlopen %s failed: %s", name,
                       reason != nullptr ? reason : "unknown");
            continue;
        }
        MppApiFns api;
        api.handle = handle;
        bool ok = true;
        ok &= load_symbol(handle, api.create, "mpp_create");
        ok &= load_symbol(handle, api.init, "mpp_init");
        ok &= load_symbol(handle, api.destroy, "mpp_destroy");
        ok &= load_symbol(handle, api.packet_init, "mpp_packet_init");
        ok &= load_symbol(handle, api.packet_deinit, "mpp_packet_deinit");
        ok &= load_symbol(handle, api.packet_set_pos, "mpp_packet_set_pos");
        ok &= load_symbol(handle, api.packet_set_length, "mpp_packet_set_length");
        ok &= load_symbol(handle, api.packet_init_with_buffer, "mpp_packet_init_with_buffer");
        ok &= load_symbol(handle, api.packet_length, "mpp_packet_get_length");
        ok &= load_symbol(handle, api.packet_get_meta, "mpp_packet_get_meta");
        ok &= load_symbol(handle, api.meta_set_frame, "mpp_meta_set_frame");
        ok &= load_symbol(handle, api.buffer_get, "mpp_buffer_get_with_tag");
        ok &= load_symbol(handle, api.buffer_put, "mpp_buffer_put_with_caller");
        ok &= load_symbol(handle, api.buffer_group_limit_config, "mpp_buffer_group_limit_config");
        ok &= load_symbol(handle, api.dec_cfg_init, "mpp_dec_cfg_init");
        ok &= load_symbol(handle, api.dec_cfg_set_u32, "mpp_dec_cfg_set_u32");
        ok &= load_symbol(handle, api.dec_cfg_deinit, "mpp_dec_cfg_deinit");
        ok &= load_symbol(handle, api.buffer_group_get, "mpp_buffer_group_get");
        ok &= load_symbol(handle, api.buffer_group_put, "mpp_buffer_group_put");
        ok &= load_symbol(handle, api.frame_deinit, "mpp_frame_deinit");
        ok &= load_symbol(handle, api.frame_init, "mpp_frame_init");
        ok &= load_symbol(handle, api.frame_set_buffer, "mpp_frame_set_buffer");
        ok &= load_symbol(handle, api.frame_width, "mpp_frame_get_width");
        ok &= load_symbol(handle, api.frame_height, "mpp_frame_get_height");
        ok &= load_symbol(handle, api.frame_hor_stride, "mpp_frame_get_hor_stride");
        ok &= load_symbol(handle, api.frame_ver_stride, "mpp_frame_get_ver_stride");
        ok &= load_symbol(handle, api.frame_fmt, "mpp_frame_get_fmt");
        ok &= load_symbol(handle, api.frame_buffer, "mpp_frame_get_buffer");
        ok &= load_symbol(handle, api.frame_info_change, "mpp_frame_get_info_change");
        ok &= load_symbol(handle, api.frame_errinfo, "mpp_frame_get_errinfo");
        ok &= load_symbol(handle, api.frame_buf_size, "mpp_frame_get_buf_size");
        ok &= load_symbol(handle, api.buffer_ptr, "mpp_buffer_get_ptr_with_caller");
        ok &= load_symbol(handle, api.buffer_fd, "mpp_buffer_get_fd_with_caller");
        ok &= load_symbol(handle, api.buffer_size, "mpp_buffer_get_size_with_caller");
        if (!ok)
        {
            dlclose(handle);
            continue;
        }
        g_api = api;
        g_ok = true;
        LDESK_LOGI("mpp: loaded (%s)", name);
        return true;
    }
    LDESK_LOGE("mpp: library not available");
    return false;
}

void destroy_context(MppCtx &ctx)
{
    if (ctx != nullptr && g_api.destroy != nullptr)
    {
        g_api.destroy(ctx);
        ctx = nullptr;
    }
}

MppBufferGroup create_group(bool output, size_t size)
{
    const MppBufferType types[] = {
        MPP_BUFFER_TYPE_ION,
        MPP_BUFFER_TYPE_DMA_HEAP,
        MPP_BUFFER_TYPE_DRM,
        MPP_BUFFER_TYPE_NORMAL,
    };
    for (MppBufferType type : types)
    {
        MppBufferGroup group = nullptr;
        const MPP_RET ret = g_api.buffer_group_get(
            &group, type, MPP_BUFFER_INTERNAL, "ldesk", __FUNCTION__);
        if (ret != MPP_OK || group == nullptr) continue;
        if (output &&
            (g_api.buffer_group_limit_config == nullptr ||
             g_api.buffer_group_limit_config(group, size, 24) != MPP_OK))
        {
            g_api.buffer_group_put(group);
            continue;
        }
        LDESK_LOGI("mpp: %s buffer group type=%d size=%zu",
                   output ? "output" : "input", (int)type, size);
        return group;
    }
    LDESK_LOGE("mpp: cannot create %s buffer group",
               output ? "output" : "input");
    return nullptr;
}

bool create_context(MppCtx &ctx, MppApi *&mpi)
{
    ctx = nullptr;
    mpi = nullptr;
    if (g_api.create(&ctx, &mpi) != MPP_OK || ctx == nullptr || mpi == nullptr)
    {
        LDESK_LOGE("mpp: mpp_create failed");
        destroy_context(ctx);
        return false;
    }
    if (g_api.init(ctx, MPP_CTX_DEC, MPP_VIDEO_CodingMJPEG) != MPP_OK)
    {
        LDESK_LOGE("mpp: mpp_init(JPEG) failed");
        destroy_context(ctx);
        return false;
    }
    return true;
}

inline uint8_t clamp_u8(int value)
{
    if (value < 0) return 0;
    if (value > 255) return 255;
    return (uint8_t)value;
}

bool convert_yuv(const uint8_t *base, int width, int height, int hor_stride,
                 int ver_stride, MppFrameFormat format,
                 std::vector<uint8_t> &bgra)
{
    try
    {
        bgra.assign((size_t)width * height * 4U, 0xFF);
    }
    catch (const std::bad_alloc &)
    {
        return false;
    }

    const size_t y_size = (size_t)hor_stride * ver_stride;
    const uint8_t *uv = base + y_size;
    const bool nv12 = format == MPP_FMT_YUV420SP;
    const bool nv21 = format == MPP_FMT_YUV420SP_VU;
    const bool i420 = format == MPP_FMT_YUV420P;
    if (!nv12 && !nv21 && !i420)
    {
        LDESK_LOGE("mpp: unsupported frame format 0x%x", (unsigned)format);
        return false;
    }

    const int chroma_stride = i420 ? hor_stride / 2 : hor_stride;
    const uint8_t *u_plane = i420 ? uv : nullptr;
    const uint8_t *v_plane = i420 ? uv + (size_t)chroma_stride * (ver_stride / 2)
                                  : nullptr;

    for (int y = 0; y < height; y++)
    {
        const uint8_t *y_row = base + (size_t)y * hor_stride;
        const int cy = y / 2;
        for (int x = 0; x < width; x++)
        {
            int u = 128;
            int v = 128;
            if (nv12)
            {
                const uint8_t *p = uv + (size_t)cy * chroma_stride + (x / 2) * 2;
                u = p[0];
                v = p[1];
            }
            else if (nv21)
            {
                const uint8_t *p = uv + (size_t)cy * chroma_stride + (x / 2) * 2;
                v = p[0];
                u = p[1];
            }
            else
            {
                u = u_plane[(size_t)cy * chroma_stride + x / 2];
                v = v_plane[(size_t)cy * chroma_stride + x / 2];
            }

            const int yy = y_row[x];
            const int d = u - 128;
            const int e = v - 128;
            uint8_t *dst = bgra.data() + ((size_t)y * width + x) * 4U;
            /* JPEG/MJPEG is full-range BT.601. */
            dst[0] = clamp_u8(yy + ((454 * d) >> 8));
            dst[1] = clamp_u8(yy - ((88 * d + 183 * e) >> 8));
            dst[2] = clamp_u8(yy + ((359 * e) >> 8));
            dst[3] = 0xFF;
        }
    }
    return true;
}

#endif /* LDESK_HAS_MPP */

} /* namespace */

bool mpp_enabled()
{
    const char *value = getenv("LDESK_MPP");
    return value != nullptr && strcmp(value, "on") == 0;
}

bool jpeg_dimensions(const uint8_t *data, size_t size, int &width, int &height)
{
    size_t i = 2;
    while (i + 4 <= size)
    {
        if (data[i] != 0xFF)
        {
            i++;
            continue;
        }
        const uint8_t marker = data[i + 1];
        if (marker == 0xD8 || marker == 0xD9 ||
            (marker >= 0xD0 && marker <= 0xD7))
        {
            i += 2;
            continue;
        }
        const size_t len = ((size_t)data[i + 2] << 8) | data[i + 3];
        if (len < 2) break;
        if (marker == 0xC0 || marker == 0xC1 || marker == 0xC2)
        {
            if (i + 9 > size) break;
            height = (int)(((uint16_t)data[i + 5] << 8) | data[i + 6]);
            width = (int)(((uint16_t)data[i + 7] << 8) | data[i + 8]);
            return width > 0 && height > 0;
        }
        i += 2 + len;
    }
    return false;
}

bool mpp_probe()
{
#if LDESK_HAS_MPP
    if (!load_api()) return false;
    if (g_ctx_ready) return true;
    if (!create_context(g_ctx, g_mpi)) return false;

    MppDecCfg cfg = nullptr;
    if (g_api.dec_cfg_init(&cfg) != MPP_OK || cfg == nullptr)
    {
        LDESK_LOGE("mpp: decoder cfg init failed");
        destroy_context(g_ctx);
        g_mpi = nullptr;
        return false;
    }
    MPP_RET ret = g_mpi->control(g_ctx, MPP_DEC_GET_CFG, cfg);
    if (ret == MPP_OK)
        ret = g_api.dec_cfg_set_u32(cfg, "base:split_parse", 1);
    if (ret == MPP_OK)
        ret = g_mpi->control(g_ctx, MPP_DEC_SET_CFG, cfg);
    g_api.dec_cfg_deinit(&cfg);
    if (ret != MPP_OK)
    {
        LDESK_LOGE("mpp: decoder cfg setup failed (%d)", (int)ret);
        destroy_context(g_ctx);
        g_mpi = nullptr;
        return false;
    }
    g_ctx_ready = true;
    LDESK_LOGI("mpp: JPEG decoder probe passed");
    return true;
#else
    LDESK_LOGE("mpp: built without MPP support");
    return false;
#endif
}

bool mpp_decode_jpeg(const uint8_t *data, size_t size, int &width, int &height,
                     std::vector<uint8_t> &bgra)
{
#if LDESK_HAS_MPP
    if (data == nullptr || size == 0) return false;
    if (!mpp_probe()) return false;

    int jpeg_w = 0;
    int jpeg_h = 0;
    if (!jpeg_dimensions(data, size, jpeg_w, jpeg_h))
    {
        LDESK_LOGE("mpp: cannot parse JPEG dimensions");
        return false;
    }
    const int hor_stride = (jpeg_w + 15) & ~15;
    const int ver_stride = (jpeg_h + 15) & ~15;
    const size_t frame_size = (size_t)hor_stride * (size_t)ver_stride * 4U;

    MppCtx ctx = g_ctx;
    MppApi *mpi = g_mpi;

    MppBufferGroup in_group = nullptr;
    MppBuffer in_buf = nullptr;
    MppBufferGroup out_group = nullptr;
    MppBuffer out_buf = nullptr;
    MppPacket packet = nullptr;
    MppFrame frame = nullptr;
    bool decoded = false;

    auto cleanup = [&]() {
        if (packet != nullptr) g_api.packet_deinit(&packet);
        if (frame != nullptr) g_api.frame_deinit(&frame);
        if (out_buf != nullptr) g_api.buffer_put(out_buf, "mpp_decode_jpeg");
        if (in_buf != nullptr) g_api.buffer_put(in_buf, "mpp_decode_jpeg");
        if (out_group != nullptr) g_api.buffer_group_put(out_group);
        if (in_group != nullptr) g_api.buffer_group_put(in_group);
        if (mpi != nullptr && mpi->reset != nullptr) mpi->reset(ctx);
    };

    in_group = create_group(false, size);
    if (in_group == nullptr)
    {
        cleanup();
        return false;
    }
    if (g_api.buffer_get(in_group, &in_buf, size, "ldesk", __FUNCTION__) !=
            MPP_OK ||
        in_buf == nullptr)
    {
        LDESK_LOGE("mpp: input buffer alloc failed");
        cleanup();
        return false;
    }
    void *in_ptr = g_api.buffer_ptr(in_buf, "mpp_decode_jpeg");
    if (in_ptr == nullptr)
    {
        LDESK_LOGE("mpp: input buffer has no CPU mapping");
        cleanup();
        return false;
    }
    memcpy(in_ptr, data, size);

    if (g_api.packet_init_with_buffer(&packet, in_buf) != MPP_OK ||
        packet == nullptr)
    {
        LDESK_LOGE("mpp: packet init failed");
        cleanup();
        return false;
    }
    g_api.packet_set_pos(packet, in_ptr);
    g_api.packet_set_length(packet, size);

    out_group = create_group(true, frame_size);
    if (out_group == nullptr)
    {
        cleanup();
        return false;
    }
    if (g_api.buffer_get(out_group, &out_buf, frame_size, "ldesk",
                         __FUNCTION__) != MPP_OK ||
        out_buf == nullptr)
    {
        LDESK_LOGE("mpp: output buffer alloc failed");
        cleanup();
        return false;
    }
    if (g_api.frame_init(&frame) != MPP_OK || frame == nullptr)
    {
        LDESK_LOGE("mpp: frame init failed");
        cleanup();
        return false;
    }
    g_api.frame_set_buffer(frame, out_buf);

    MppMeta meta = g_api.packet_get_meta(packet);
    if (meta == nullptr ||
        g_api.meta_set_frame(meta, KEY_OUTPUT_FRAME, frame) != MPP_OK)
    {
        LDESK_LOGE("mpp: packet meta setup failed");
        cleanup();
        return false;
    }

    const MPP_RET put = mpi->decode_put_packet(ctx, packet);
    if (put != MPP_OK)
    {
        LDESK_LOGE("mpp: decode_put_packet failed (%d)", (int)put);
        cleanup();
        return false;
    }

    for (int attempt = 0; attempt < 500; attempt++)
    {
        MppFrame out = nullptr;
        const MPP_RET ret = mpi->decode_get_frame(ctx, &out);
        if (ret == MPP_ERR_TIMEOUT || ret == MPP_NOK)
        {
            usleep(2000);
            continue;
        }
        if (ret != MPP_OK || out == nullptr)
        {
            break;
        }
        if (g_api.frame_info_change(out))
        {
            LDESK_LOGE("mpp: unexpected info-change frame");
            g_api.frame_deinit(&out);
            break;
        }
        if (g_api.frame_errinfo(out))
        {
            LDESK_LOGE("mpp: frame decode error");
            g_api.frame_deinit(&out);
            if (out == frame) frame = nullptr;
            break;
        }

        const int w = (int)g_api.frame_width(out);
        const int h = (int)g_api.frame_height(out);
        const int hs = (int)g_api.frame_hor_stride(out);
        const int vs = (int)g_api.frame_ver_stride(out);
        const MppFrameFormat raw_fmt = g_api.frame_fmt(out);
        if (!MPP_FRAME_FMT_IS_YUV(raw_fmt) || MPP_FRAME_FMT_IS_FBC(raw_fmt) ||
            MPP_FRAME_FMT_IS_TILE(raw_fmt))
        {
            LDESK_LOGE("mpp: unsupported frame format 0x%x", (unsigned)raw_fmt);
            g_api.frame_deinit(&out);
            if (out == frame) frame = nullptr;
            break;
        }
        const MppFrameFormat fmt =
            (MppFrameFormat)(raw_fmt & MPP_FRAME_FMT_MASK);
        MppBuffer buffer = g_api.frame_buffer(out);
        if (w <= 0 || h <= 0 || hs <= 0 || vs <= 0 || buffer == nullptr)
        {
            LDESK_LOGE("mpp: invalid frame %dx%d stride=%dx%d", w, h, hs, vs);
            g_api.frame_deinit(&out);
            if (out == frame) frame = nullptr;
            break;
        }
        RgaBlitter::YuvFormat yuv = RgaBlitter::YuvFormat::Nv12;
        if (fmt == MPP_FMT_YUV420SP_VU) yuv = RgaBlitter::YuvFormat::Nv21;
        else if (fmt == MPP_FMT_YUV420P) yuv = RgaBlitter::YuvFormat::I420;
        else if (fmt != MPP_FMT_YUV420SP)
        {
            LDESK_LOGE("mpp: unsupported YUV format 0x%x", (unsigned)fmt);
            g_api.frame_deinit(&out);
            if (out == frame) frame = nullptr;
            break;
        }

        std::call_once(g_rga_once, init_rga);
        if (g_rga_ready)
        {
            const int fd = g_api.buffer_fd(buffer, "ldesk");
            try
            {
                bgra.assign((size_t)w * h * 4U, 0);
            }
            catch (const std::bad_alloc &)
            {
                g_api.frame_deinit(&out);
                if (out == frame) frame = nullptr;
                break;
            }
            if (fd < 0 ||
                !g_rga.convert_yuv_to_bgra(fd, w, h, hs, yuv, bgra.data(),
                                           w * 4))
            {
                LDESK_LOGE("mpp: RGA yuv->bgra failed");
                g_api.frame_deinit(&out);
                if (out == frame) frame = nullptr;
                break;
            }
            decoded = true;
        }
        else
        {
            const uint8_t *base = static_cast<const uint8_t *>(
                g_api.buffer_ptr(buffer, "ldesk"));
            if (base == nullptr)
            {
                LDESK_LOGE("mpp: frame buffer has no CPU mapping");
                g_api.frame_deinit(&out);
                if (out == frame) frame = nullptr;
                break;
            }
            decoded = convert_yuv(base, w, h, hs, vs, fmt, bgra);
        }
        if (decoded)
        {
            width = w;
            height = h;
        }
        g_api.frame_deinit(&out);
        if (out == frame) frame = nullptr;
        break;
    }

    cleanup();
    if (!decoded) LDESK_LOGE("mpp: JPEG decode produced no frame");
    return decoded;
#else
    (void)data;
    (void)size;
    (void)width;
    (void)height;
    (void)bgra;
    return false;
#endif
}

} /* namespace ldesk */
