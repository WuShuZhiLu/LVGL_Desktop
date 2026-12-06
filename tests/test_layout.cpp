#include <ldesk/layout.h>

#include <cstdio>
#include <cstdlib>

static int failures = 0;

static void check(bool condition, const char *name)
{
    if (!condition)
    {
        std::fprintf(stderr, "layout: FAIL %s\n", name);
        failures++;
    }
}

int main()
{
    setenv("LDESK_DISPLAY_DIAGONAL_IN", "3.5", 1);
    ldesk::ScreenLayout small = ldesk::screen_layout(800, 480);
    check(small.small, "3.5in is small");
    check(!small.portrait, "800x480 is landscape");

    setenv("LDESK_DISPLAY_DIAGONAL_IN", "5.99", 1);
    check(ldesk::screen_layout(800, 600).small, "5.99in is small");

    setenv("LDESK_DISPLAY_DIAGONAL_IN", "6.0", 1);
    check(!ldesk::screen_layout(800, 600).small, "6.0in is default");

    setenv("LDESK_DISPLAY_DIAGONAL_IN", "7.0", 1);
    ldesk::ScreenLayout desk = ldesk::screen_layout(800, 600);
    check(!desk.small, "7.0in is default");
    check(!desk.portrait, "800x600 is landscape");

    ldesk::ScreenLayout portrait = ldesk::screen_layout(480, 800);
    check(portrait.portrait, "480x800 is portrait");

    unsetenv("LDESK_DISPLAY_DIAGONAL_IN");
    check(ldesk::screen_layout(800, 480).small,
          "unknown diagonal 800x480 falls back to small");
    check(!ldesk::screen_layout(800, 600).small,
          "unknown diagonal 800x600 falls back to default");

    if (failures != 0) return 1;
    std::printf("layout: OK\n");
    return 0;
}
