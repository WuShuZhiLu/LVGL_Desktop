# ldesk design tokens and LVGL snippets

Concrete values and copy-paste patterns for the ldesk 800x480 UI. Pair this with
`SKILL.md`.

## Theme palette (source of truth: `src/core/theme.cpp`)

| Token | Dark | Light |
| --- | --- | --- |
| `bg` | `#0b0d10` | `#f2f4f8` |
| `surface` | `#14181e` | `#ffffff` |
| `surface2` | `#1e242d` | `#e6eaf0` |
| `text` | `#f2f4f7` | `#14181e` |
| `text_dim` | `#9aa3b0` | `#5c6674` |
| `accent` | `#0a84ff` | `#0a6cff` |
| `border` | `#2a313b` | `#c8d0dc` |
| `success` | `#30d158` | `#18864b` |
| `warning` | `#ff9f0a` | `#a95a00` |
| `danger` | `#ff453a` | `#c62828` |
| `radius` | 12 | 8 |

Semantic use: `success` is connection/healthy state, `warning` is temperature
and attention, `danger` is destructive actions and the dock close bubble. Do
not use `accent` for delete. Soft variants are the same hex at `LV_OPA_12` for
backgrounds and `LV_OPA_55` for outlines.

Do not copy these hex values into app code. Read them through
`ldesk_app_theme()` so a palette change stays in one place.

## Type ramp

| Token | Size | API |
| --- | --- | --- |
| Caption | 14 | `ldesk_app_font()` |
| Body | 16 | `ldesk_app_font()` |
| Section | 20 | `ldesk_app_font()` (build a 20px CJK face if a screen needs it) |
| Hero | 28 | `ldesk_app_font_large()` |

At 16 px, Noto Sans CJK has `line_height = 24`; the font is intentionally
generous. Terminal and dense lists may use `line_space = -4` on the label, not a
smaller font.

Settings uses an app-local subset that follows the 800×480 prototype instead,
raised by roughly 15% for touch comfort: 26 px title, 16 px body/nav, 14 px
data rows, 11 px captions, and 10/11/32 px DejaVu Sans Mono for values. The CJK
faces are generated with matching line heights and base lines so
Montserrat/DejaVu fallback glyphs share one baseline. Do not reuse that dense
scale for the desktop shell without checking touch legibility.

Layout class is determined only by physical size: `small` below 6", `default`
at 6" and above. Mouse/keyboard presence never selects a layout; within a class
the UI adapts to resolution and portrait/landscape. Settings exposes window
`−`/`×` only when a mouse is present; it appears when the pointer enters the
top-right 150 px strip. Touch-only devices use the edge swipe (back) and bottom
swipe (desktop) gestures instead.

## Layout constants

```c
#define LDESK_W              800
#define LDESK_H              480
#define LDESK_APP_HEADER_H    78
#define LDESK_SIDEBAR_W      212   /* clamp 196..248 */
#define LDESK_PAGE_PAD_X      24
#define LDESK_PAGE_PAD_Y      18
#define LDESK_ROW_H           44
#define LDESK_DATA_ROW_H      31
#define LDESK_TOUCH_MIN       44
```

Apps are full-screen; there is no system bar over an app and no top-left back
button. The desktop owns a 30 px status strip (time, network, power) that is not
part of the app frame.

Settings is a two-pane screen: a 212 px sidebar (wordmark + seven categories +
runtime footer) and a detail pane. The detail pane starts with a 78 px header
(title, subtitle, read-only metadata / window controls) and a scrolling body
with 18 px top and 24 px side padding. Do not add a "return to desktop" button;
the top-right `−` and the bottom swipe are the same background action.

## Dock sizing

The dock is icon-only and derives every dimension from the screen:

```
icon   = max(44, 7% of W)          56 at 800×480
gap    = 1.5% of W                 12
pad    = 1.5% of W                 12
height = 16.7% of H                80
bottom = 2.5% of H                 12
minW   = 45% of W                  360
maxW   = 90% of W                  720
width  = clamp(pad*2 + n*icon + (n-1)*gap, minW, maxW)
```

If the content is wider than `maxW`, the row scrolls horizontally; never shrink
icons below 44 px. A running app has a 4 px accent dot under its icon.
Long-press (≈520 ms) a running icon to show a 32 px `danger` circle with `×`
8 px above the dock; release/scroll dismisses it. The dock is
`surface` at `LV_OPA_70` (dark) / a light glass surface (light), radius 20,
height 80, bottom 12.

Desktop chrome follows the wallpaper tone, not only the theme: status text and
desktop icon labels switch between light and dark for readability, while the
dock, toast, sheets and app surfaces follow the theme palette. Sample the
wallpaper or store an explicit `tone` with each installed wallpaper.

## Screen root

```c
#include <ldesk/app.h>
#include <ldesk/app_ui.h>

static void screen_init(lv_obj_t *parent)
{
    const ldesk_theme_t *th = ldesk_app_theme();

    lv_obj_set_style_bg_color(parent, lv_color_hex(th->bg), 0);
    lv_obj_set_style_bg_opa(parent, LV_OPA_COVER, 0);
    lv_obj_set_style_text_font(parent, ldesk_app_font(), 0);
    lv_obj_set_style_text_color(parent, lv_color_hex(th->text), 0);
    lv_obj_set_style_pad_all(parent, LDESK_PAGE_PAD_X, 0);
    lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(parent, 16, 0);
}
```

## Section title

```c
lv_obj_t *title = lv_label_create(parent);
lv_label_set_text(title, ldesk_app_tr("settings.appearance"));
lv_obj_set_style_text_font(title, ldesk_app_font_large(), 0);
lv_obj_set_style_text_color(title, lv_color_hex(th->text), 0);
```

## Settings row (label + value + chevron)

```c
static lv_obj_t *row_create(lv_obj_t *parent, const char *label,
                            const char *value, lv_event_cb_t cb)
{
    const ldesk_theme_t *th = ldesk_app_theme();
    lv_obj_t *row = lv_obj_create(parent);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, lv_pct(100), LDESK_ROW_H);
    lv_obj_set_style_bg_color(row, lv_color_hex(th->surface), 0);
    lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(row, th->radius, 0);
    lv_obj_set_style_pad_hor(row, 16, 0);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
    if (cb != NULL) lv_obj_add_event_cb(row, cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *name = lv_label_create(row);
    lv_label_set_text(name, label);
    lv_obj_set_flex_grow(name, 1);
    lv_obj_set_style_text_color(name, lv_color_hex(th->text), 0);

    lv_obj_t *val = lv_label_create(row);
    lv_label_set_text(val, value);
    lv_obj_set_style_text_color(val, lv_color_hex(th->text_dim), 0);

    /* LV_SYMBOL_* 来自 Montserrat 回退,颜色单独设置 */
    lv_obj_t *chev = lv_label_create(row);
    lv_label_set_text(chev, LV_SYMBOL_RIGHT);
    lv_obj_set_style_text_color(chev, lv_color_hex(th->text_dim), 0);
    return row;
}
```

## Toggle row

```c
lv_obj_t *sw = lv_switch_create(row);
lv_obj_set_size(sw, 48, 28);
lv_obj_set_style_bg_color(sw, lv_color_hex(th->surface2), LV_PART_MAIN);
lv_obj_set_style_bg_color(sw, lv_color_hex(th->accent), LV_PART_INDICATOR | LV_STATE_CHECKED);
lv_obj_add_event_cb(sw, on_toggle, LV_EVENT_VALUE_CHANGED, NULL);
```

Make the whole row clickable and toggle the switch, not just the 48x28 control.

## Primary button

```c
lv_obj_t *btn = lv_button_create(parent);
lv_obj_set_height(btn, LDESK_TOUCH_MIN);
lv_obj_set_style_bg_color(btn, lv_color_hex(th->accent), 0);
lv_obj_set_style_radius(btn, th->radius, 0);
lv_obj_set_style_shadow_width(btn, 0, 0);

lv_obj_t *txt = lv_label_create(btn);
lv_label_set_text(txt, ldesk_app_tr("settings.apply"));
lv_obj_center(txt);
```

Destructive button: same shape, background `danger`, white text; never use
accent for delete. Destructive menu text uses `danger` on the normal surface.

## Terminal input bar

```c
lv_obj_t *bar = lv_obj_create(parent);
lv_obj_remove_style_all(bar);
lv_obj_set_size(bar, lv_pct(100), 48);
lv_obj_set_style_bg_color(bar, lv_color_hex(th->surface2), 0);
lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
lv_obj_set_style_radius(bar, th->radius, 0);
lv_obj_set_style_pad_hor(bar, 12, 0);
lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW);
lv_obj_set_flex_align(bar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                      LV_FLEX_ALIGN_CENTER);

lv_obj_t *input = lv_textarea_create(bar);
lv_textarea_set_one_line(input, true);
lv_textarea_set_placeholder_text(input, "$");
lv_obj_set_flex_grow(input, 1);
lv_obj_set_style_text_font(input, ldesk_app_font(), 0);
lv_obj_set_style_bg_opa(input, LV_OPA_TRANSP, 0);
lv_obj_set_style_border_width(input, 0, 0);
```

Keep the input bar pinned above the keyboard/edge; output scrolls behind it.

## Confirmation sheet

```c
lv_obj_t *scrim = lv_obj_create(lv_layer_top());
lv_obj_remove_style_all(scrim);
lv_obj_set_size(scrim, LV_PCT(100), LV_PCT(100));
lv_obj_set_style_bg_color(scrim, lv_color_hex(th->bg), 0);
lv_obj_set_style_bg_opa(scrim, LV_OPA_60, 0);

lv_obj_t *sheet = lv_obj_create(scrim);
lv_obj_set_size(sheet, 480, LV_SIZE_CONTENT);
lv_obj_center(sheet);
lv_obj_set_style_bg_color(sheet, lv_color_hex(th->surface), 0);
lv_obj_set_style_radius(sheet, 20, 0);
lv_obj_set_style_pad_all(sheet, 24, 0);
lv_obj_set_style_pad_row(sheet, 16, 0);
```

Sheet title 20 px, body `text_dim`, actions right aligned; cancel first, primary
last. Close on scrim tap and on `LV_EVENT_CANCEL`.

## Empty state

```c
lv_obj_t *empty = lv_label_create(parent);
lv_label_set_text(empty, ldesk_app_tr("filemgr.empty"));
lv_obj_set_style_text_color(empty, lv_color_hex(th->text_dim), 0);
lv_obj_set_style_text_align(empty, LV_TEXT_ALIGN_CENTER, 0);
lv_obj_set_width(empty, lv_pct(100));
lv_obj_set_flex_grow(empty, 1);
lv_obj_center(empty);
```

Every list must ship with an empty string key (`<app>.empty`).

## CJK font coverage

The binary embeds a subset containing ASCII plus exactly the characters in
`conf/lang/*.ini`. Adding a string with a new Chinese character requires:

```sh
python3 scripts/gen_cjk_font.py \
  /path/to/NotoSansCJKsc-Regular.otf \
  src/font/ldesk_font_cjk.c conf/lang/*.ini
python3 scripts/gen_cjk_font.py --size 28 --name ldesk_font_cjk_28 \
  /path/to/NotoSansCJKsc-Regular.otf \
  src/font/ldesk_font_cjk_28.c conf/lang/*.ini
```

The generated font falls back to Montserrat, so `LV_SYMBOL_*` still renders.
User content (file names, terminal output) is **not** covered; if a screen shows
arbitrary Chinese, plan a full CJK TTF (`lv_tiny_ttf`) instead of the subset.

## Contrast pairs (pre-checked)

| Pair | Ratio | Verdict |
| --- | --- | --- |
| `text` on `bg` (dark) | ~17:1 | pass |
| `text_dim` on `bg` (dark) | ~7:1 | pass |
| `text_dim` on `surface` (dark) | ~5.5:1 | pass |
| `text` on `bg` (light) | ~15:1 | pass |
| `text_dim` on `surface` (light) | ~5.5:1 | pass |
| `accent` on `surface` (dark) | ~4.3:1 | large text only |
| `accent` on `surface` (light) | ~4.5:1 | borderline; bold/large only |

When in doubt, measure with a contrast checker; do not eyeball grays.
