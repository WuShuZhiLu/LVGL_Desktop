/**
 * @file    test_protocol.cpp
 * @brief   surface 布局与 IPC 协议结构测试(纯逻辑,无图形依赖)
 * @version 0.3.0
 * @date    2026-11-25
 */
#include <ldesk/compositor/surface.h>
#include <ldesk/ipc/protocol.h>

#include <cstdio>

using namespace ldesk;

static int failed = 0;

#define CHECK(cond)                                                         \
    do                                                                      \
    {                                                                       \
        if (!(cond))                                                        \
        {                                                                   \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            failed++;                                                       \
        }                                                                   \
    } while (0)

int main()
{
    CHECK(pixel_format_bpp(PixelFormat::XRGB8888) == 4);
    CHECK(pixel_format_bpp(PixelFormat::ARGB8888) == 4);
    CHECK(pixel_format_bpp(PixelFormat::RGB565) == 2);
    CHECK(pixel_format_bpp((PixelFormat)99) == 0);

    CHECK(surface_stride(0, PixelFormat::XRGB8888) == 0);
    CHECK(surface_stride(480, PixelFormat::XRGB8888) == 1920);
    CHECK(surface_stride(1, PixelFormat::RGB565) == 64);

    {
        SurfaceDesc desc;
        desc.width = 480;
        desc.height = 800;
        desc.format = (uint32_t)PixelFormat::XRGB8888;
        desc.slots = 2;
        CHECK(surface_layout(desc));
        CHECK(desc.stride == 1920);
        CHECK(desc.slot_size == 1920u * 800u);
        CHECK(desc.total_size == 2u * 1920u * 800u);
    }

    {
        SurfaceDesc desc;
        desc.width = 800;
        desc.height = 480;
        desc.format = (uint32_t)PixelFormat::RGB565;
        desc.slots = 1;
        CHECK(surface_layout(desc));
        CHECK(desc.stride == 1600);
        CHECK(desc.slot_size == 1600u * 480u);
    }

    {
        SurfaceDesc desc;
        desc.width = 480;
        desc.height = 800;
        desc.format = (uint32_t)PixelFormat::XRGB8888;
        desc.slots = 3; /* 协议只允许 1/2 槽 */
        CHECK(!surface_layout(desc));
    }

    {
        SurfaceDesc desc;
        desc.width = 480;
        desc.height = 800;
        desc.format = 99;
        desc.slots = 1;
        CHECK(!surface_layout(desc));
    }

    {
        SurfaceDesc desc;
        desc.width = 480;
        desc.height = 800;
        desc.format = (uint32_t)PixelFormat::XRGB8888;
        desc.stride = 100; /* 小于最小行宽 */
        desc.slots = 1;
        CHECK(!surface_layout(desc));
    }

    /* 协议版本与结构尺寸由 protocol.h 的 static_assert 保证,这里做行为检查 */
    CHECK(ipc::kProtocolVersion == 1);
    CHECK(ipc::kMaxSlots == 2);
    CHECK(ipc::kMaxDamageRects == 8);
    CHECK((uint16_t)ipc::MsgType::Hello == 1);
    CHECK((uint16_t)ipc::MsgType::Pong == 14);
    CHECK(ipc::kMaxMessageSize == sizeof(ipc::Header) + ipc::kMaxPayload);

    if (failed == 0)
    {
        printf("all tests passed\n");
        return 0;
    }
    printf("%d checks failed\n", failed);
    return 1;
}
