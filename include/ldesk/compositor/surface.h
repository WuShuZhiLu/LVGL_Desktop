/**
 * @file    surface.h
 * @brief   应用 surface 的格式、尺寸与内存布局
 * @note    surface 是 Shell 与应用宿主之间唯一的像素契约;
 *          M4 使用 memfd,后续可平滑替换为 DMA-BUF(描述不变)
 * @version 0.3.0
 * @date    2026-11-25
 */
#ifndef LDESK_COMPOSITOR_SURFACE_H
#define LDESK_COMPOSITOR_SURFACE_H

#include <cstdint>

namespace ldesk
{

/**
 * @brief 像素格式
 * @note  数值写入 IPC 协议,不可随意改动
 */
enum class PixelFormat : uint32_t
{
    XRGB8888 = 1, ///< 32bpp,忽略 alpha,默认格式
    ARGB8888 = 2, ///< 32bpp,带 alpha
    RGB565   = 3, ///< 16bpp,低带宽/低内存设备
};

/**
 * @brief 旋转由谁执行
 */
enum class RotateMode : uint8_t
{
    None       = 0, ///< 不旋转
    Client     = 1, ///< 应用宿主在写入 surface 时旋转(M4 默认)
    Compositor = 2, ///< Shell 合成/扫描输出时旋转(需要 plane/GPU)
};

/**
 * @brief surface 布局描述
 */
struct SurfaceDesc
{
    uint32_t width = 0;   ///< 像素宽度(物理 surface)
    uint32_t height = 0;  ///< 像素高度
    uint32_t stride = 0;  ///< 行字节数
    uint32_t format = 0;  ///< PixelFormat 数值
    uint32_t slots = 1;   ///< 缓冲槽数,1 或 2
    uint64_t slot_size = 0;  ///< 单槽字节数
    uint64_t total_size = 0; ///< memfd/mmap 总长度
};

/**
 * @brief  像素格式每像素字节数
 * @return 0 表示未知格式
 */
uint32_t pixel_format_bpp(PixelFormat format);

/**
 * @brief  按 64 字节对齐计算行字节数
 * @return 0 表示参数非法
 */
uint32_t surface_stride(uint32_t width, PixelFormat format);

/**
 * @brief  计算并填充 surface 布局
 * @param  desc  [in/out] width/height/format/slots 必须已填,stride 可为 0
 * @return true 成功;false 表示参数非法或尺寸溢出
 */
bool surface_layout(SurfaceDesc &desc);

} /* namespace ldesk */

#endif /* LDESK_COMPOSITOR_SURFACE_H */
