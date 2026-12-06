/**
 * @file    inprocess_runtime.cpp
 * @brief   进程内插件运行时实现
 * @version 0.3.0
 * @date    2026-11-25
 */
#include <ldesk/app/inprocess_runtime.h>
#include <ldesk/core/log.h>

#include <dlfcn.h>

namespace ldesk
{

namespace
{

using AppMain = int (*)(lv_obj_t *);
using AppDeinit = void (*)(void);

/**
 * @brief  创建应用根容器(铺满内容区)
 */
lv_obj_t *create_container(lv_obj_t *root)
{
    lv_obj_t *container = lv_obj_create(root);
    lv_obj_set_size(container, lv_pct(100), lv_pct(100));
    lv_obj_set_style_bg_color(container, lv_color_hex(0x1a1a2e), 0);
    lv_obj_set_style_pad_all(container, 0, 0);
    lv_obj_set_style_border_width(container, 0, 0);
    lv_obj_center(container);
    return container;
}

} /* namespace */

bool InProcessRuntime::start(const AppInfo &app, lv_obj_t *root, AppInstance &inst)
{
    void *handle = dlopen(app.so_path.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (handle == nullptr)
    {
        LDESK_LOGE("dlopen %s failed: %s", app.so_path.c_str(), dlerror());
        return false;
    }

    auto entry = (AppMain)dlsym(handle, "ldesk_app_main");
    if (entry == nullptr)
    {
        LDESK_LOGE("dlsym ldesk_app_main failed: %s", dlerror());
        dlclose(handle);
        return false;
    }

    lv_obj_t *container = create_container(root);
    const int rc = entry(container);
    if (rc != 0)
    {
        LDESK_LOGE("app %s entry returned %d", app.id.c_str(), rc);
        lv_obj_delete(container);
        dlclose(handle);
        return false;
    }

    inst.handle = handle;
    inst.container = container;
    inst.running = true;
    LDESK_LOGI("app launched (inprocess): %s", app.id.c_str());
    return true;
}

void InProcessRuntime::stop(AppInstance &inst)
{
    if (!inst.running && inst.handle == nullptr && inst.container == nullptr)
    {
        return;
    }

    /* 先让应用自己清理 timer/fd,再删容器,最后卸载模块 */
    if (inst.handle != nullptr)
    {
        auto deinit = (AppDeinit)dlsym(inst.handle, "ldesk_app_deinit");
        if (deinit != nullptr)
        {
            deinit();
        }
    }
    if (inst.container != nullptr)
    {
        lv_obj_delete(inst.container);
        inst.container = nullptr;
    }
    if (inst.handle != nullptr)
    {
        dlclose(inst.handle);
        inst.handle = nullptr;
    }
    inst.running = false;
    if (inst.app != nullptr)
    {
        LDESK_LOGI("app closed: %s", inst.app->id.c_str());
    }
}

void InProcessRuntime::set_foreground(AppInstance &inst, bool foreground)
{
    if (inst.container == nullptr)
    {
        return;
    }
    if (foreground)
    {
        lv_obj_remove_flag(inst.container, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_to_index(inst.container, -1);
    }
    else
    {
        lv_obj_add_flag(inst.container, LV_OBJ_FLAG_HIDDEN);
    }
}

} /* namespace ldesk */
