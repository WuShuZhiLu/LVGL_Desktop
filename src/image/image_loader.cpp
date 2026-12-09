/**
 * @file    image_loader.cpp
 * @brief   图片解码服务:PNG/JPEG(含渐进式)→ BGRA RawImage
 * @note    使用 zlib/libpng 与 libjpeg-turbo;不依赖 LVGL image decoder。
 */
#include <ldesk/image.h>
#include <ldesk/accel/mpp_jpeg.h>
#include <ldesk/core/log.h>
#include <ldesk/status.h>

#include <csetjmp>
#include <chrono>
#include <mutex>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <strings.h>

#include <algorithm>
#include <deque>
#include <new>
#include <vector>

#include <jpeglib.h>
#include <png.h>

namespace
{

struct Cache
{
    std::deque<std::vector<uint8_t>> data;
    std::deque<ldesk_raw_image_t> images;
};

Cache g_cache;

/* 解码可由多个线程发起,缓存与发布需要串行化;scale/cover 内部调用 decode,故可重入 */
std::recursive_mutex g_decode_mutex;

void rgba_to_bgra(const uint8_t *src, uint8_t *dst, size_t pixels)
{
    for (size_t i = 0; i < pixels; i++)
    {
        const uint8_t r = src[i * 4 + 0];
        const uint8_t g = src[i * 4 + 1];
        const uint8_t b = src[i * 4 + 2];
        const uint8_t a = src[i * 4 + 3];
        dst[i * 4 + 0] = b;
        dst[i * 4 + 1] = g;
        dst[i * 4 + 2] = r;
        dst[i * 4 + 3] = a;
    }
}

ldesk_status_t publish(int w, int h, std::vector<uint8_t> pixels,
                       ldesk_raw_image_t *out)
{
    if (w <= 0 || h <= 0 || out == nullptr ||
        pixels.size() < (size_t)w * h * 4)
    {
        return LDESK_ERR_ARGUMENT;
    }
    try
    {
        g_cache.data.push_back(std::move(pixels));
        ldesk_raw_image_t image;
        image.w = w;
        image.h = h;
        image.bpp = 4;
        image.data = g_cache.data.back().data();
        g_cache.images.push_back(image);
        *out = g_cache.images.back();
    }
    catch (const std::bad_alloc &)
    {
        return LDESK_ERR_NOMEM;
    }
    return LDESK_OK;
}

ldesk_status_t read_file(const char *path, std::vector<uint8_t> &data)
{
    FILE *file = fopen(path, "rb");
    if (file == nullptr)
    {
        LDESK_LOGW("image open failed: %s", path);
        return LDESK_ERR_IO;
    }
    if (fseek(file, 0, SEEK_END) != 0)
    {
        fclose(file);
        return LDESK_ERR_IO;
    }
    const long length = ftell(file);
    if (length <= 0)
    {
        fclose(file);
        return LDESK_ERR_IO;
    }
    if (fseek(file, 0, SEEK_SET) != 0)
    {
        fclose(file);
        return LDESK_ERR_IO;
    }
    try
    {
        data.resize((size_t)length);
    }
    catch (const std::bad_alloc &)
    {
        fclose(file);
        return LDESK_ERR_NOMEM;
    }
    const size_t got = fread(data.data(), 1, data.size(), file);
    fclose(file);
    return got == data.size() ? LDESK_OK : LDESK_ERR_IO;
}

ldesk_status_t decode_png(const char *path, const std::vector<uint8_t> &encoded,
                          ldesk_raw_image_t *out)
{
    png_image image;
    memset(&image, 0, sizeof(image));
    image.version = PNG_IMAGE_VERSION;

    if (!png_image_begin_read_from_memory(&image, encoded.data(), encoded.size()))
    {
        LDESK_LOGW("png header failed %s: %s", path, image.message);
        png_image_free(&image);
        return LDESK_ERR_DECODE;
    }
    image.format = PNG_FORMAT_RGBA;
    const png_uint_32 width = image.width;
    const png_uint_32 height = image.height;
    try
    {
        std::vector<uint8_t> rgba(PNG_IMAGE_SIZE(image));
        if (!png_image_finish_read(&image, nullptr, rgba.data(), 0, nullptr))
        {
            LDESK_LOGW("png decode failed %s: %s", path, image.message);
            png_image_free(&image);
            return LDESK_ERR_DECODE;
        }
        png_image_free(&image);
        std::vector<uint8_t> bgra(rgba.size());
        rgba_to_bgra(rgba.data(), bgra.data(), (size_t)width * height);
        return publish((int)width, (int)height, std::move(bgra), out);
    }
    catch (const std::bad_alloc &)
    {
        png_image_free(&image);
        return LDESK_ERR_NOMEM;
    }
}

struct JpegError
{
    jpeg_error_mgr pub;
    jmp_buf jump;
};

void jpeg_error_exit(j_common_ptr cinfo)
{
    auto *error = reinterpret_cast<JpegError *>(cinfo->err);
    longjmp(error->jump, 1);
}

ldesk_status_t decode_jpeg(const char *path, const std::vector<uint8_t> &file,
                           ldesk_raw_image_t *out)
{
    jpeg_decompress_struct cinfo;
    JpegError error;
    memset(&cinfo, 0, sizeof(cinfo));
    cinfo.err = jpeg_std_error(&error.pub);
    error.pub.error_exit = jpeg_error_exit;

    bool created = false;
    if (setjmp(error.jump) != 0)
    {
        LDESK_LOGW("jpeg decode failed %s", path);
        if (created) jpeg_destroy_decompress(&cinfo);
        return LDESK_ERR_DECODE;
    }

    jpeg_create_decompress(&cinfo);
    created = true;
    jpeg_mem_src(&cinfo, const_cast<unsigned char *>(file.data()),
                 (unsigned long)file.size());

    if (jpeg_read_header(&cinfo, TRUE) != JPEG_HEADER_OK)
    {
        jpeg_destroy_decompress(&cinfo);
        return LDESK_ERR_DECODE;
    }
    cinfo.out_color_space = JCS_RGB;

    if (!jpeg_start_decompress(&cinfo))
    {
        jpeg_destroy_decompress(&cinfo);
        return LDESK_ERR_DECODE;
    }
    if (cinfo.output_width == 0 || cinfo.output_height == 0 ||
        cinfo.output_components != 3)
    {
        jpeg_destroy_decompress(&cinfo);
        return LDESK_ERR_DECODE;
    }

    const size_t width = cinfo.output_width;
    const size_t height = cinfo.output_height;
    if (height == 0 || width > (SIZE_MAX / 4) / height)
    {
        jpeg_destroy_decompress(&cinfo);
        return LDESK_ERR_NOMEM;
    }
    try
    {
        std::vector<uint8_t> bgra(width * height * 4);
        std::vector<uint8_t> row(width * 3);
        while (cinfo.output_scanline < cinfo.output_height)
        {
            JSAMPROW rows[1] = {row.data()};
            if (jpeg_read_scanlines(&cinfo, rows, 1) != 1)
            {
                jpeg_destroy_decompress(&cinfo);
                return LDESK_ERR_DECODE;
            }
            const size_t y = cinfo.output_scanline - 1;
            const uint8_t *src = row.data();
            uint8_t *dst = bgra.data() + y * width * 4;
            for (size_t x = 0; x < width; x++)
            {
                dst[0] = src[2];
                dst[1] = src[1];
                dst[2] = src[0];
                dst[3] = 0xff;
                src += 3;
                dst += 4;
            }
        }
        jpeg_finish_decompress(&cinfo);
        jpeg_destroy_decompress(&cinfo);
        return publish((int)width, (int)height, std::move(bgra), out);
    }
    catch (const std::bad_alloc &)
    {
        jpeg_destroy_decompress(&cinfo);
        return LDESK_ERR_NOMEM;
    }
}

bool is_progressive_jpeg(const std::vector<uint8_t> &data)
{
    /* Scan markers up to SOS; SOF2 is progressive DCT. MPP's JPEG decoder
       handles baseline only, so keep the existing libjpeg-turbo path for it. */
    for (size_t i = 0; i + 1 < data.size(); i++)
    {
        if (data[i] != 0xFF) continue;
        const uint8_t marker = data[i + 1];
        if (marker == 0xDA) break;       /* start of scan */
        if (marker == 0xC2) return true; /* SOF2 progressive */
    }
    return false;
}

bool ends_with(const char *path, const char *suffix)
{
    const size_t plen = strlen(path);
    const size_t slen = strlen(suffix);
    return plen >= slen && strcasecmp(path + plen - slen, suffix) == 0;
}

} /* namespace */

extern "C" ldesk_status_t ldesk_image_cover(const char *path, int width,
                                           int height, ldesk_raw_image_t *out)
{
    const std::lock_guard<std::recursive_mutex> lock(g_decode_mutex);
    if (path == nullptr || out == nullptr || width <= 0 || height <= 0)
    {
        return LDESK_ERR_ARGUMENT;
    }
    ldesk_raw_image_t src = {};
    const ldesk_status_t decoded = ldesk_image_decode(path, &src);
    if (decoded != LDESK_OK || src.w <= 0 || src.h <= 0 || src.data == nullptr)
    {
        return decoded != LDESK_OK ? decoded : LDESK_ERR_DECODE;
    }
    const double scale = std::max((double)width / src.w, (double)height / src.h);
    const double crop_w = width / scale;
    const double crop_h = height / scale;
    const double crop_x = (src.w - crop_w) * 0.5;
    const double crop_y = (src.h - crop_h) * 0.5;
    try
    {
        std::vector<uint8_t> pixels((size_t)width * height * 4);
        for (int y = 0; y < height; y++)
        {
            const double sy = crop_y + (y + 0.5) * crop_h / height - 0.5;
            int y0 = (int)sy;
            if (y0 < 0) y0 = 0;
            if (y0 >= src.h) y0 = src.h - 1;
            int y1 = y0 + 1;
            if (y1 >= src.h) y1 = src.h - 1;
            const double fy = sy - y0;
            for (int x = 0; x < width; x++)
            {
                const double sx = crop_x + (x + 0.5) * crop_w / width - 0.5;
                int x0 = (int)sx;
                if (x0 < 0) x0 = 0;
                if (x0 >= src.w) x0 = src.w - 1;
                int x1 = x0 + 1;
                if (x1 >= src.w) x1 = src.w - 1;
                const double fx = sx - x0;
                const uint8_t *p00 = src.data + ((size_t)y0 * src.w + x0) * 4;
                const uint8_t *p10 = src.data + ((size_t)y0 * src.w + x1) * 4;
                const uint8_t *p01 = src.data + ((size_t)y1 * src.w + x0) * 4;
                const uint8_t *p11 = src.data + ((size_t)y1 * src.w + x1) * 4;
                uint8_t *dst = pixels.data() + ((size_t)y * width + x) * 4;
                for (int c = 0; c < 4; c++)
                {
                    const double top = p00[c] + (p10[c] - p00[c]) * fx;
                    const double bottom = p01[c] + (p11[c] - p01[c]) * fx;
                    dst[c] = (uint8_t)(top + (bottom - top) * fy + 0.5);
                }
            }
        }
        return publish(width, height, std::move(pixels), out);
    }
    catch (const std::bad_alloc &)
    {
        return LDESK_ERR_NOMEM;
    }
}

extern "C" ldesk_status_t ldesk_image_scale(const char *path, int width,
                                            int height, ldesk_raw_image_t *out)
{
    const std::lock_guard<std::recursive_mutex> lock(g_decode_mutex);
    if (path == nullptr || out == nullptr || width <= 0 || height <= 0)
    {
        return LDESK_ERR_ARGUMENT;
    }
    ldesk_raw_image_t src = {};
    const ldesk_status_t decoded = ldesk_image_decode(path, &src);
    if (decoded != LDESK_OK || src.w <= 0 || src.h <= 0 || src.data == nullptr)
    {
        return decoded != LDESK_OK ? decoded : LDESK_ERR_DECODE;
    }
    const double ratio = std::min((double)width / src.w, (double)height / src.h);
    const int dw = (int)(src.w * ratio + 0.5);
    const int dh = (int)(src.h * ratio + 0.5);
    try
    {
        /* 目标像素覆盖源图 [x*sw/dw,(x+1)*sw/dw),对覆盖区域做 alpha 加权平均 */
        std::vector<uint8_t> pixels((size_t)dw * dh * 4, 0);
        const double sx = (double)src.w / dw;
        const double sy = (double)src.h / dh;
        for (int y = 0; y < dh; y++)
        {
            const double ty0 = y * sy;
            const double ty1 = (y + 1) * sy;
            int y0 = (int)ty0;
            int y1 = (int)ty1;
            if (y1 >= src.h) y1 = src.h - 1;
            for (int x = 0; x < dw; x++)
            {
                const double tx0 = x * sx;
                const double tx1 = (x + 1) * sx;
                int x0 = (int)tx0;
                int x1 = (int)tx1;
                if (x1 >= src.w) x1 = src.w - 1;
                double color[3] = {0.0, 0.0, 0.0};
                double alpha = 0.0;
                double total = 0.0;
                for (int iy = y0; iy <= y1; iy++)
                {
                    const double wy = (iy + 1 < ty1 ? iy + 1 : ty1) - (iy > ty0 ? iy : ty0);
                    for (int ix = x0; ix <= x1; ix++)
                    {
                        const double wx = (ix + 1 < tx1 ? ix + 1 : tx1) - (ix > tx0 ? ix : tx0);
                        const double weight = wx * wy;
                        const uint8_t *p = src.data + ((size_t)iy * src.w + ix) * 4;
                        for (int c = 0; c < 3; c++)
                        {
                            color[c] += p[c] * p[3] * weight;
                        }
                        alpha += p[3] * weight;
                        total += weight;
                    }
                }
                uint8_t *dst = pixels.data() + ((size_t)y * dw + x) * 4;
                for (int c = 0; c < 3; c++)
                {
                    /* 颜色按 alpha 加权,透明像素的颜色不参与 */
                    dst[c] = alpha > 0.0 ? (uint8_t)(color[c] / alpha + 0.5) : 0;
                }
                dst[3] = (uint8_t)(alpha / total + 0.5);
            }
        }
        return publish(dw, dh, std::move(pixels), out);
    }
    catch (const std::bad_alloc &)
    {
        return LDESK_ERR_NOMEM;
    }
}

extern "C" ldesk_status_t ldesk_image_decode(const char *path,
                                             ldesk_raw_image_t *out)
{
    const std::lock_guard<std::recursive_mutex> lock(g_decode_mutex);
    if (path == nullptr || out == nullptr)
    {
        return LDESK_ERR_ARGUMENT;
    }
    const auto started = std::chrono::steady_clock::now();
    std::vector<uint8_t> file;
    const ldesk_status_t read = read_file(path, file);
    if (read != LDESK_OK) return read;

    ldesk_status_t status = LDESK_ERR_UNSUPPORTED;
    const char *backend = "cpu";
    if (ends_with(path, ".png"))
    {
        status = decode_png(path, file, out);
    }
    else if (ends_with(path, ".jpg") || ends_with(path, ".jpeg"))
    {
        if (ldesk::mpp_enabled() && !is_progressive_jpeg(file))
        {
            int width = 0;
            int height = 0;
            std::vector<uint8_t> bgra;
            if (!ldesk::mpp_decode_jpeg(file.data(), file.size(), width, height,
                                        bgra))
            {
                LDESK_LOGE("mpp: jpeg decode failed: %s", path);
                status = LDESK_ERR_DECODE;
            }
            else
            {
                status = publish(width, height, std::move(bgra), out);
                backend = "mpp";
            }
        }
        else
        {
            status = decode_jpeg(path, file, out);
        }
    }

    if (getenv("LDESK_IMAGE_STATS") != nullptr)
    {
        const auto ended = std::chrono::steady_clock::now();
        const double ms =
            std::chrono::duration<double, std::milli>(ended - started).count();
        LDESK_LOGI("image: %s %s %.2fms status=%d", backend, path, ms,
                   (int)status);
    }
    return status;
}

