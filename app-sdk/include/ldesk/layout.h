/**
 * @file    layout.h
 * @brief   Shared small/default screen classification
 *
 * ldesk has exactly two layouts: small (physical diagonal below 6") and
 * default (6" and above). Pointer/keyboard presence only enables hover
 * controls; it must never select a layout. Within a class, apps adapt to the
 * logical resolution and portrait/landscape orientation.
 */
#ifndef LDESK_LAYOUT_H
#define LDESK_LAYOUT_H

#include <cstdlib>

namespace ldesk
{

constexpr double kSmallScreenDiagonalIn = 6.0;

struct ScreenLayout
{
    bool small = false;
    bool portrait = false;
    int width = 0;
    int height = 0;
};

inline ScreenLayout screen_layout(int width, int height)
{
    ScreenLayout out;
    out.width = width;
    out.height = height;
    out.portrait = height > width;

    const char *env = getenv("LDESK_DISPLAY_DIAGONAL_IN");
    const double diagonal = env != nullptr ? atof(env) : 0.0;
    if (diagonal > 0.0)
    {
        out.small = diagonal < kSmallScreenDiagonalIn;
    }
    else
    {
        /* No physical size configured: treat the 3.5" panel as small and
           anything with a larger logical canvas as default. */
        out.small = (long)width * height < 800L * 600L;
    }
    return out;
}

} /* namespace ldesk */

#endif
