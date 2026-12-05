/**
 * @file    theme.cpp
 * @brief   深浅主题调色板(纯数据)
 */
#include <ldesk/theme.h>
#include <ldesk/settings.h>

#include <cstring>

namespace
{

ldesk_theme_t g_current = {};

void apply(ldesk_theme_t *out, bool dark)
{
    out->dark = dark ? 1 : 0;
    out->radius = dark ? 12 : 8;
    if (dark)
    {
        out->bg        = 0x0b0d10;
        out->surface   = 0x14181e;
        out->surface2  = 0x1e242d;
        out->text      = 0xf2f4f7;
        out->text_dim  = 0x9aa3b0;
        out->accent    = 0x0a84ff;
        out->border    = 0x2a313b;
    }
    else
    {
        out->bg        = 0xf2f4f8;
        out->surface   = 0xffffff;
        out->surface2  = 0xe6eaf0;
        out->text      = 0x14181e;
        out->text_dim  = 0x5c6674;
        out->accent    = 0x0a6cff;
        out->border    = 0xc8d0dc;
    }
}

} /* namespace */

extern "C" void ldesk_theme_load(ldesk_theme_t *out)
{
    const char *mode = ldesk_settings_get("theme.mode", "dark");
    const bool dark = (strcmp(mode, "light") != 0);
    if (out != nullptr) apply(out, dark);
    apply(&g_current, dark);
}

extern "C" const ldesk_theme_t *ldesk_theme_current(void)
{
    return &g_current;
}
