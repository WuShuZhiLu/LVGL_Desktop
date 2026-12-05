/**
 * @file    png_writer.cpp
 * @brief   最小 PNG 写入器实现(zlib stored block)
 */
#include <ldesk/util/png_writer.h>

#include <cstdio>

namespace ldesk
{

namespace
{

uint32_t crc32_update(uint32_t crc, const uint8_t *data, size_t len)
{
    for (size_t i = 0; i < len; i++)
    {
        crc ^= data[i];
        for (int k = 0; k < 8; k++)
        {
            crc = (crc & 1) ? (0xedb88320U ^ (crc >> 1)) : (crc >> 1);
        }
    }
    return crc;
}

void write_be32(FILE *file, uint32_t value)
{
    const uint8_t bytes[4] = {
        (uint8_t)(value >> 24), (uint8_t)(value >> 16),
        (uint8_t)(value >> 8), (uint8_t)value
    };
    fwrite(bytes, 1, 4, file);
}

void write_chunk(FILE *file, const char *type, const uint8_t *data, size_t len)
{
    write_be32(file, (uint32_t)len);
    fwrite(type, 1, 4, file);
    if (len > 0)
    {
        fwrite(data, 1, len, file);
    }
    uint32_t crc = 0xffffffffU;
    crc = crc32_update(crc, (const uint8_t *)type, 4);
    if (len > 0)
    {
        crc = crc32_update(crc, data, len);
    }
    write_be32(file, crc ^ 0xffffffffU);
}

} /* namespace */

bool write_png(const char *path, int width, int height, const uint8_t *rgba)
{
    if (path == nullptr || rgba == nullptr || width <= 0 || height <= 0)
    {
        return false;
    }

    FILE *file = fopen(path, "wb");
    if (file == nullptr)
    {
        return false;
    }

    static const uint8_t signature[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
    fwrite(signature, 1, 8, file);

    uint8_t ihdr[13] = {};
    ihdr[0] = (uint8_t)(width >> 24);
    ihdr[1] = (uint8_t)(width >> 16);
    ihdr[2] = (uint8_t)(width >> 8);
    ihdr[3] = (uint8_t)width;
    ihdr[4] = (uint8_t)(height >> 24);
    ihdr[5] = (uint8_t)(height >> 16);
    ihdr[6] = (uint8_t)(height >> 8);
    ihdr[7] = (uint8_t)height;
    ihdr[8] = 8;
    ihdr[9] = 6;
    ihdr[10] = 0;
    ihdr[11] = 0;
    ihdr[12] = 0;
    write_chunk(file, "IHDR", ihdr, sizeof(ihdr));

    const size_t row_bytes = (size_t)width * 4 + 1;
    const size_t raw_size = row_bytes * height;
    const size_t blocks = (raw_size + 65534) / 65535;
    const size_t zlib_size = 2 + blocks * 5 + raw_size + 4;
    write_be32(file, (uint32_t)zlib_size);
    fwrite("IDAT", 1, 4, file);

    uint32_t crc = 0xffffffffU;
    crc = crc32_update(crc, (const uint8_t *)"IDAT", 4);

    const uint8_t zlib_header[2] = { 0x78, 0x01 };
    fwrite(zlib_header, 1, 2, file);
    crc = crc32_update(crc, zlib_header, 2);

    uint32_t a = 1;
    uint32_t b = 0;
    size_t written = 0;
    size_t remaining = raw_size;
    while (remaining > 0)
    {
        const size_t chunk = (remaining > 65535) ? 65535 : remaining;
        const uint8_t block_header[5] = {
            (uint8_t)(remaining <= 65535 ? 1 : 0),
            (uint8_t)(chunk & 0xff), (uint8_t)((chunk >> 8) & 0xff),
            (uint8_t)((~chunk) & 0xff), (uint8_t)((~chunk >> 8) & 0xff)
        };
        fwrite(block_header, 1, 5, file);
        crc = crc32_update(crc, block_header, 5);

        for (size_t i = 0; i < chunk; i++)
        {
            const size_t pos = written + i;
            uint8_t value = 0;
            if (pos % row_bytes == 0)
            {
                value = 0;
            }
            else
            {
                value = rgba[pos - (pos / row_bytes) - 1];
            }
            fputc(value, file);
            crc = crc32_update(crc, &value, 1);
            a = (a + value) % 65521U;
            b = (b + a) % 65521U;
        }
        written += chunk;
        remaining -= chunk;
    }

    const uint32_t adler = (b << 16) | a;
    const uint8_t adler_bytes[4] = {
        (uint8_t)(adler >> 24), (uint8_t)(adler >> 16),
        (uint8_t)(adler >> 8), (uint8_t)adler
    };
    fwrite(adler_bytes, 1, 4, file);
    crc = crc32_update(crc, adler_bytes, 4);
    write_be32(file, crc ^ 0xffffffffU);

    write_chunk(file, "IEND", nullptr, 0);
    const bool ok = (ferror(file) == 0);
    fclose(file);
    return ok;
}

} /* namespace ldesk */
