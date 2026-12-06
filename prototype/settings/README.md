# Settings prototype

A static, clickable reference for the ldesk Settings app and the Shell desktop.
It follows the same two layout classes as the file manager:

- **small** (physical diagonal < 6″): compact phone layout, category home,
  full-width pages;
- **default** (physical diagonal ≥ 6″): sidebar + content, with wider
  spacing/type on larger logical canvases.

The sample buttons are small/default × landscape/portrait plus one larger
default canvas. Orientation, resolution and mouse presence are independent;
a mouse only reveals the top-right `−` / `×` on hover.

It is a design artifact, not the production UI: no build step, no framework,
no network requests.

## Run

Open `index.html` in a browser. The page needs its sibling `style.css`,
`data.js`, `i18n.js`, `app.js`, `fonts/`, `icons/`, and `wallpapers/`.

Use **布局样例** in the panel or add
`?preset=small|smallPortrait|default|defaultPortrait|defaultLarge`, plus
`mouse=0|1`. For a clean 1:1 screen, click **纯屏幕 ↗** (top right), or add `?solo=1`.

The external panel changes language, theme, page, app/desktop state, network
backend, backlight capability, Swap on/off, dock stress, and window-control
visibility. **↺** resets to the default state.

Preview: [`preview/overview.jpg`](preview/overview.jpg) (the artifact with controls).
Contact sheets: [`preview/contact-zh-dark.jpg`](preview/contact-zh-dark.jpg),
[`preview/contact-matrix.jpg`](preview/contact-matrix.jpg),
[`preview/contact-lifecycle.jpg`](preview/contact-lifecycle.jpg).

## Layout by size

**small (compact):**

- Settings opens on a two-column category grid; the sidebar is hidden.
- A category page has a top-left back button and full-width touch rows; the
  header `i` still opens the app-version sheet.
- Window `−`/`×` appear on top-right hover when a mouse is present; without a
  mouse the same layout uses edge/bottom gestures.
- The desktop keeps the phone pattern: app row at top-left, dock at 42% width.

**default:**

- Settings keeps the sidebar + content layout, with larger type/spacing on
  wider canvases.
- Both landscape and portrait samples are available; portrait uses the
  single-column page adaptations.
- The desktop becomes a real desktop in landscape: app rail on the left, large
  clock at the top right, wider dock, taller status bar. Portrait keeps the
  phone arrangement.

## What is clickable

- Category navigation; display brightness; theme; wallpaper; language.
- In compact mode: category tiles, then the header back arrow returns to the
  category grid.
- Network Wi-Fi / Ethernet tabs, scan, connect sheet, password keyboard,
  disconnect, forget confirmation, wired connect/disconnect.
- **Debug → Desktop casting**: start/stop the MJPEG-over-HTTP desktop stream;
  the page shows the URL, port, service name and the dynamically sized shared
  memory footprint. Screenshots are taken on the PC; there is no in-app
  screenshot button.
- Dock: icon-only; small screens use 42% width, large screens size from the
  icon content. Click to open/resume; long-press a running icon to show the red
  close bubble; 12-app stress mode grows the dock and scrolls.
- Mouse: hover the top-right corner for `−` / `×`; wheel scrolls lists and the
  dock.
- Touch/pointer gestures: bottom swipe up backgrounds the app; left/right edge
  swipe back closes a modal, then a detail page, then exits at the root. The
  page follows the finger, a short drag rebounds, and a vertical drag that
  starts near an edge scrolls instead of claiming the gesture. The app keeps
  its page, scroll position, and running dot while backgrounded.

The **−** button and bottom swipe are intentionally the same action. **×** and
back-at-root both end the app. In compact mode the header back arrow only
returns to the category grid; it does not close the app.

## State model

- Theme, language, wallpaper, brightness, network backend, and backlight
  capability are encoded in the URL, so a reload keeps the demo state.
- The simulated app state includes the page, scroll position, Wi-Fi connection,
  and dock running state. These are not persisted across a full page reload.
- The debug casting toggle is simulated in the prototype. Production starts the
  `ldesk-cast` service; the shared-memory size is derived from the real frame
  width/height/stride and slot count, never hard-coded to 800 × 480.
- Network and hardware values are mock data. The panel calls this out; the
  production app must read real values and show `—` when unavailable.

## Known limitations

- Touch scrolling of long pages/dock is not separately implemented; the
  prototype uses wheel/drag gestures. Production input is LVGL/custom input.
- The three app icons are the current placeholder artwork, not a unified icon
  set. The wallpapers are design placeholders.
- Network actions, brightness writes, and persistence are simulated. The
  capability contract (`nm`/`none`, backlight device) is represented, not
  executed.
- Hardware data is a sample profile. Production reads CPU from `/proc/stat`,
  memory/Swap from `/proc/meminfo`, thermal zones from `/sys/class/thermal`,
  storage from `/sys/class/block` + `/proc/self/mountinfo` + `statvfs`, and
  OS/kernel/arch/SoC from `/etc/os-release`, `uname`, and device-tree
  `model`/`compatible`.
- GPU per-core utilization is not a standard interface; the page shows total
  usage. NPU per-core needs `rknpu/load` via debugfs. Thermal zones and storage
  devices are enumerated, never assumed. Storage has no boot/data role; the
  rootfs is just the device mounted at `/`.
- Full arbitrary CJK content (filenames, terminal output) still needs the
  production font decision; this artifact contains a subset for its own text.

## Fonts

`tools/gen_fonts.sh` regenerates the four WOFF subsets from the repo's Noto Sans
SC, Montserrat Medium/SemiBold, and the system DejaVu Sans Mono. It requires
`fonttools` and the fonts listed in the script.
