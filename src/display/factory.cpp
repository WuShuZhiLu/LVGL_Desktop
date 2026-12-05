/**
 * @file    factory.cpp
 * @brief   显示后端工厂:唯一根据配置选择后端的地方
 * @note    没有 auto,失败不回退;编译期不可用的后端直接报错。
 */
#include <ldesk/display/display_backend.h>
#if LDESK_HAS_DRM
#include <ldesk/display/drm_display_backend.h>
#endif
#if LDESK_HAS_FBDEV
#include <ldesk/display/fbdev_display_backend.h>
#endif
#if LDESK_HAS_SIM
#include <ldesk/display/sim_display_backend.h>
#endif
#include <ldesk/core/conf.h>
#include <ldesk/core/log.h>

namespace ldesk
{

std::unique_ptr<IDisplayBackend> create_display_backend(const ConfDisplay &conf)
{
    if (conf.backend == "drm")
    {
#if LDESK_HAS_DRM
        auto backend = std::make_unique<DrmDisplayBackend>();
        if (backend->init(conf)) return backend;
        LDESK_LOGE("drm backend init failed");
#else
        LDESK_LOGE("drm backend not compiled in");
#endif
        return nullptr;
    }

    if (conf.backend == "fbdev")
    {
#if LDESK_HAS_FBDEV
        auto backend = std::make_unique<FbdevDisplayBackend>();
        if (backend->init(conf)) return backend;
        LDESK_LOGE("fbdev backend init failed");
#else
        LDESK_LOGE("fbdev backend not compiled in");
#endif
        return nullptr;
    }

    if (conf.backend == "sim")
    {
#if LDESK_HAS_SIM
        auto backend = std::make_unique<SimDisplayBackend>();
        if (backend->init(conf)) return backend;
        LDESK_LOGE("sim backend init failed");
#else
        LDESK_LOGE("sim backend not compiled in");
#endif
        return nullptr;
    }

    LDESK_LOGE("unknown display backend '%s'; use drm, fbdev or sim", conf.backend.c_str());
    return nullptr;
}

} /* namespace ldesk */
