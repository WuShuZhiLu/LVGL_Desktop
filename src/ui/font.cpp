/**
 * @file    font.cpp
 * @brief   按当前语言选择字体,CJK 字体挂 Montserrat 回退以显示符号图标
 */
#include <ldesk/ui/font.h>
#include <ldesk/i18n.h>
#include <ldesk/font.h>

#include <cstring>
#include <cstdlib>
#include <unistd.h>

namespace
{

lv_font_t g_cjk;
lv_font_t g_cjk_large;
lv_font_t g_symbol14;
lv_font_t g_symbol28;
bool g_ready = false;

void init_cjk_fonts()
{
    if (g_ready)
    {
        return;
    }
    g_cjk = ldesk_font_cjk;
    /* 先走 Montserrat 的符号/Latin,再走 FreeType 全量 CJK 回退 */
    g_symbol14 = lv_font_montserrat_14;
    g_symbol14.fallback = ldesk_app_font_cjk(16);
    g_cjk.fallback = &g_symbol14;
    g_cjk_large = ldesk_font_cjk_28;
    g_symbol28 = lv_font_montserrat_28;
    g_symbol28.fallback = ldesk_app_font_cjk(28);
    g_cjk_large.fallback = &g_symbol28;
    g_ready = true;
}

bool use_cjk()
{
    return strcmp(ldesk_i18n_locale(), "zh_CN") == 0;
}

} /* namespace */

extern "C" const lv_font_t *ldesk_ui_font(void)
{
    if (use_cjk())
    {
        init_cjk_fonts();
        return &g_cjk;
    }
    return &lv_font_montserrat_14;
}

extern "C" const lv_font_t *ldesk_ui_font_large(void)
{
    if (use_cjk())
    {
        init_cjk_fonts();
        return &g_cjk_large;
    }
    return &lv_font_montserrat_28;
}

/* --------------------------------------------------------------- full CJK */

extern "C" const lv_font_t *ldesk_app_font_cjk(int pixel_size)
{
#if LV_USE_FREETYPE
    static const int sizes[] = {11, 12, 13, 14, 16, 17, 18, 19, 20, 22, 26, 28, 30, 31, 44};
    static lv_font_t *cache[sizeof(sizes) / sizeof(sizes[0])] = {};
    int slot = -1;
    for (size_t i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++)
    {
        if (sizes[i] == pixel_size)
        {
            slot = (int)i;
            break;
        }
    }
    if (slot < 0) return nullptr;
    if (cache[slot] != nullptr) return cache[slot];

    const char *env = getenv("LDESK_CJK_FONT");
    const char *candidates[] = {
        env,
        "/opt/ldesk/fonts/NotoSansSC-Regular.ttf",
        "resources/fonts/NotoSansSC-Regular.ttf",
        "third_party/lvgl/tests/src/test_files/fonts/noto/NotoSansSC-Regular.ttf",
    };
    for (const char *path : candidates)
    {
        if (path == nullptr || path[0] == '\0') continue;
        if (access(path, R_OK) != 0) continue;
        cache[slot] = lv_freetype_font_create(
            path, LV_FREETYPE_FONT_RENDER_MODE_BITMAP, (uint32_t)pixel_size,
            LV_FREETYPE_FONT_STYLE_NORMAL);
        if (cache[slot] != nullptr) break;
    }
    return cache[slot];
#else
    (void)pixel_size;
    return nullptr;
#endif
}
