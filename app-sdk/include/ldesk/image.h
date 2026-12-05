/**
 * @file    image.h
 * @brief   图片解码服务 API(纯数据,不依赖 LVGL)
 */
#ifndef LDESK_IMAGE_H
#define LDESK_IMAGE_H

#include <stdint.h>
#include <ldesk/status.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ldesk_raw_image {
    int w;
    int h;
    uint32_t bpp;            /* 当前固定 4(BGRA) */
    const uint8_t *data;     /* 由服务层缓存持有,只读 */
} ldesk_raw_image_t;

/**
 * @brief  解码 PNG/JPG 文件(含渐进式 JPEG)
 * @return LDESK_OK 成功;否则为 LDESK_ERR_* 状态码
 * @note   输出 BGRA,由服务层缓存持有,下一次调用后可能失效。
 */
ldesk_status_t ldesk_image_decode(const char *path, ldesk_raw_image_t *out);

/**
 * @brief  解码后按 object-fit: cover 缩放到目标尺寸并居中裁切
 * @return LDESK_OK 成功;否则为 LDESK_ERR_* 状态码
 * @note   输出 BGRA,由服务层缓存持有。
 */
ldesk_status_t ldesk_image_cover(const char *path, int width, int height,
                                ldesk_raw_image_t *out);

/**
 * @brief  解码后按 object-fit: contain 等比缩放到目标尺寸(不裁切)
 * @return LDESK_OK 成功;否则为 LDESK_ERR_* 状态码
 * @note   缩小采用面积平均,按 alpha 加权避免透明边缘发黑;输出 BGRA,由服务层缓存持有。
 */
ldesk_status_t ldesk_image_scale(const char *path, int width, int height,
                                 ldesk_raw_image_t *out);

#ifdef __cplusplus
}
#endif

#endif
