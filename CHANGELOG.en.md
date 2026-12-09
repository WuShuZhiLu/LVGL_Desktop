# Changelog

[简体中文](./CHANGELOG.md)

This file is maintained by hand; the release process quotes the corresponding
version section as the release notes.

Format:

- `## Unreleased` always stays at the top and records the next release's
  additions, fixes and changes.
- When releasing, rename `## Unreleased` to `## vX.Y.Z - YYYY-MM-DD` and add a
  fresh empty `## Unreleased` above it.
- Group entries by Added / Fixed / Improved / Docs / Refactored / Other.
- Versions follow semantic versioning: features bump minor, fixes bump patch.

## Unreleased

### Added

- New **hardware acceleration**: explicit `[accel] rga` / `dma_buf` / `mpp`
  switches; RGA rotate/scale/YUV conversion, DMA-BUF scanout and draw buffers,
  and async MPP JPEG decode. With a switch on, initialization failure is fatal
  and never silently falls back to CPU.
- New **Media** app: photos, music and video share one manifest and one dock
  icon. Photos get a thumbnail grid, full-screen view, zoom and prev/next;
  music/video get a list, play/pause, prev/next, progress and duration. Video
  prefers the board ffmpeg `h264_rkmpp`/`hevc_rkmpp` decoders and reports a
  clear error when the backend is missing.
- Images and media are no longer scanned from default folders. Use the top-right
  `+` file picker to add them; the list is persisted and restored on next launch.
- File manager previews stay lightweight; "Open" hands the path to the matching
  Media surface through the Shell launch-file request.
- The permanent dock is Settings / Files / Terminal / Media (`dock_order`). New
  apps default to `dock:false`: they appear in the dock only while running and
  are removed when closed.

### Fixed

- Fixed DRM cursor-plane discovery with universal planes; MPP JPEG now forces
  NV12 output and owns its frames correctly.
- The FPS overlay is hidden by default and only shown with `LDESK_SHOW_FPS=1`,
  so it no longer covers app headers.

## v0.2.0 - 2026-12-06

### Added

- Settings → Display now has a screen-orientation selector (0°/90°/180°/270°).
  The choice is saved to `settings.ini`; returning to the desktop restarts
  ldesk so the display backend can apply it.
- Portrait Shell: a centered large clock/date, a centered app row and a 62%-wide
  dock; the small-screen landscape layout is unchanged.
- Portrait Settings: a single-column category home, single-column theme and
  language cards, a two-column wallpaper grid and single-column hardware
  metric cards.
- Files and Terminal use their single-column phone layout on portrait tablet
  widths; the 3.5″ compact layout is unchanged.
- Settings uses the prototype sizes directly: small = 28 title / 20 body /
  16 small / 48 controls / 84 header; default = 200 px sidebar and 56 px
  header; wide = 260 / 64.
- The large-screen Shell desktop now uses a left app rail, a large clock and a
  30%-wide dock; small screens keep the phone icon row and 42% dock.
- The large-screen Terminal now uses a left session rail (200/260 px) beside the
  terminal card under the header. Session rows show the name, working
  directory and close button, with a full-width "New terminal" button at the
  bottom; the 3.5″ compact layout keeps horizontal tabs.
- Real background apps: going home suspends the app-host LVGL loop and yields
  DRM/input while keeping the page and terminal/file state alive; tapping the
  dock icon resumes from that state and the dock dot stays lit. The window ×
  and `exit` still terminate the process; long-pressing the dock icon closes a
  background instance.
- The Shell dock now grows with the number of fixed apps, so five dock apps
  fit at 800×480 without overflow.

### Fixed

- Lower input latency: the capture thread polls every 4 ms and dispatches
  immediately, the device rescan was removed from the capture hot path, and
  app-host starts input before wallpaper decoding/app loading. Raw input logs
  now require `LDESK_INPUT_DEBUG=1`.
- Settings hardware cards are taller for the compact type tier, so CPU/GPU/NPU/
  temperature subtitles no longer overlap the progress bar.
- Settings About uses larger keys, values and row heights in compact mode, and
  switches to one column in portrait.
- Restored the page-scroll hit target so dragging on blank areas scrolls
  Settings pages; About rows are taller so separator lines no longer clip text.
- Theme and wallpaper selection preview immediately in Settings. Wallpaper
  selection now rebuilds only the current page, without losing scroll position.
- app-host no longer decodes a full-screen wallpaper synchronously on every
  launch; it uses the theme background and starts the app sooner.
- Terminal's empty-state hint is now centered in the output area instead of
  being the first transcript line; tapping the input on compact touch layouts
  always opens the software keyboard, even if a keyboard capability was
  reported by a power/consumer-control device.
- File manager icons now follow the prototype: header menu/info/more, FAB
  plus, refresh/sort/eye/copy/edit/delete/create menu icons are rasterized from
  the prototype SVGs (the same approach as Settings/Terminal) instead of
  hand-drawn LVGL lines; selected files and places get the left accent bar;
  path-meta and drawer subtitle use the compact type size.
- File manager: touch scrolling no longer leaves multiple hover rows
  highlighted; scrolling clears the selection; folder rows show
  `Folder · N items`; the more menu says "Hide files" and the overlay stays
  above the list.
- File manager header and row icons now follow the prototype ratios (button
  icons at 42%, row icons at 34 px), with matching row padding and gaps.
- The input capture thread now runs at a low real-time priority to reduce
  libinput event lag during heavy UI frames; removed the per-rebuild settings
  root log line.
- Removing a mouse recomputes device capabilities immediately, so the cursor
  no longer stays behind; hotplug also refreshes `LDESK_HAS_MOUSE` and
  `LDESK_HAS_KEYBOARD`.
- The Settings Wi-Fi password sheet is now as wide as the Files dialog (up to
  740×470), with a 60 px password field, 230 px keyboard and 44 px action
  buttons.
- Settings → Network gained a Wi-Fi radio switch (`nmcli radio wifi on/off`);
  turning it off hides the scan list and shows an off state, and turning it on
  refreshes the list automatically.
- The running dot now appears only below the dock icon, not on desktop icons,
  and uses the prototype's 4–5 px size.
- The dock long-press close bubble is now a 32 px circle with a downward
  triangle, theme danger colour and an SVG-style X; its bottom aligns with the
  dock top instead of covering the icon.
- The status bar shows a battery glyph with percentage, and a charge glyph with
  AC; percentage also falls back to `energy_now/energy_full` or
  `charge_now/charge_full`.
- The status bar shows Wi-Fi signal percentage from `/proc/net/wireless` next
  to the Wi-Fi glyph, matching the prototype; wired networks show `ETH`.
- Hardware cursor updates moved to a dedicated `ldesk-cursor` thread so a
  `drmModeSetPlane` vblank wait cannot block libinput capture.
- This DSI panel only exposes an overlay plane, and that overlay is not
  reliably composited above the primary by the VOP. The default now accepts
  only real cursor planes; overlay is opt-in via `LDESK_HW_CURSOR=overlay`,
  otherwise the LVGL cursor is used so the pointer cannot disappear.

### Improved

- The desktop status bar now shows the real network type (Wi-Fi/ETH), battery
  percentage and AC/charging state, refreshed every 5 s; without a battery
  sysfs entry it shows `AC`, and a battery without capacity shows `--%`.
  Running apps get an accent dot below their dock icon.
- The pointer prefers a DRM hardware cursor plane moved directly by the input
  capture thread, so it no longer waits for an LVGL redraw; it falls back to
  the LVGL cursor when no suitable plane exists.
- LVGL software rendering now uses three draw threads
  (`LV_USE_OS=LV_OS_PTHREAD`) while the main thread keeps input and present,
  shortening frame time on complex pages and animations.
- Input: an inotify watch on `/dev/input` handles hotplug without periodic
  rescans; pointer motion is coalesced to the latest position each frame,
  removing high-rate mouse lag.
- The input capture thread is pinned to a dedicated CPU and tries SCHED_FIFO
  priority 20 (falling back to nice -20); inotify scans only on device changes,
  reducing UI-render preemption of libinput dispatch.
- Files: cancelling the more menu no longer jumps the list to the bottom;
  row buttons no longer auto-scroll when focused, and the previous scroll
  position is restored on cancel.
- Files: the small layout always shows the on-screen keyboard for
  create/rename, even if a hardware keyboard was misreported.
- Files: the About sheet puts the app name and version on one row with the
  version at the far right. The light-theme dock is more transparent.
- Settings: storage lists only mounted filesystems and appends the mount point
  to the name, so partitions of the same disk no longer look duplicated; long
  mount points are ellipsized.
- Terminal: the input field uses one line height, aligning the caret, command
  text and `$` prompt; the placeholder is no longer covered by the caret.
- Unify the desktop and every app on two layout classes only: `small`
  (diagonal < 6") and `default` (>= 6"). Mouse/keyboard presence now only
  controls the top-right hover `−`/`×`; it never selects a layout. Default
  layouts adapt to resolution, with portrait-specific header/sidebar widths.
- Share one size set across Settings/Files/Terminal: small = 28 title / 20
  body / 48 controls / 84 header; default = 28 / 16 / 44 / 56 with a 200 px
  sidebar; wide default = 28 / 20 / 48 / 64 with a 260 px sidebar. Window
  controls match the header buttons, and the desktop app rail puts labels
  below icons.
- App launch uses `posix_spawn` instead of `fork` + child-side `setenv`, which
  is safer in a threaded host and removes some launch overhead.
- Settings font tiers: small 28/20/16/14, default 28/16/14/11, wide
  28/20/16/14.
- DRM rendering path: sync only the previous frame's damage box instead of a
  full-frame copy, and give LVGL a full-screen draw buffer. Page flip is
  verified on the first frame and then runs asynchronously, with a SetCrtc
  fallback.
- 32-bit display rotation now uses 16×16 tiles and writes straight into the
  scanout buffer, removing a second full-frame copy.
- Optional `LDESK_DRM_STATS=1` logs fps, frame time, flush time and present time
  every 120 frames for board profiling.

### Other

- Versioning: desktop 0.2.0; app versions are independent — changed apps in this
  0.2.0 development cycle are Settings 0.2.0, Files 0.2.0 and Terminal 0.2.0.

## v0.1.0 - 2026-12-05

### Added

**Desktop Shell**

- DRM/KMS and fbdev backends; the 480×800 DSI panel is rotated to an 800×480
  logical canvas with double buffering and scanout preservation.
- Status bar (time, date, battery/network), wallpaper, desktop icons and dock.
- App registry plus a separate `ldesk-app-host` process; apps hand DRM
  master/input back to the Shell on exit.
- Runtime theme, language and wallpaper switching; only the necessary parts of
  the Shell are rebuilt.

**Settings**

- Display, theme, wallpaper, language, hardware, network, about and debug pages.
- Async hardware/network loading; `nm`/`none` capability detection.
- 3.5″ compact layout (category grid + single-column pages + back arrow) and a
  7″/wide sidebar layout.
- Debug page: MJPEG-over-HTTP desktop casting toggle, status and URL.

**File manager**

- Places/favorites/history, create/rename/delete, hidden files, Root mode,
  image/text preview.
- Phone / 7″ / wide layouts; icon and row sizing follows physical size and
  input method.
- Follow-finger edge back, bottom home, rebound on short drags, and vertical
  edge drags leave scrolling to the list.

**Terminal**

- Multi-tab terminal, command execution, transcript scrolling, software and
  hardware keyboards, about sheet.
- Responsive phone / 7″ / wide layouts.

**Input and gestures**

- libinput only at runtime (no evdev fallback); touch axis swap/invert and
  automatic enumeration.
- File manager, Settings and Terminal share one follow-finger controller
  (`swipe_gesture.h`).
- Long-press a running dock icon to show the close bubble; dock is icon-only.

**Casting**

- `ldesk-cast` daemon reads `/dev/shm/ldesk-screen` and serves MJPEG over HTTP
  on port 8099.
- The shared-memory header carries width, height, stride, pixel format, slot
  count and `slot_bytes`; size is derived from the actual frame, never hard-coded
  to 800×480×4.
- The active display process (Shell or app-host) publishes the scanout; casting
  survives app switches.

**Packaging and deployment**

- aarch64 package, `install.sh` / `uninstall.sh` / `clean.sh`, libinput runtime
  and 1.20.0 quirks.
- App manifest versions are independent from the system version; the system
  version is shown only in About.

### Fixed

- libinput no longer queries coordinates for `TOUCH_UP`/`TOUCH_CANCEL`; release
  coordinates are cached per slot, removing the `client bug` and `(0,0)`
  releases.
- Installed libinput 1.20.0 quirks to `/usr/share/libinput`, removing
  `failed to find data files`.
- Fixed Shell heap corruption caused by deleting the active LVGL indev during
  app switches.
- Fixed app-host dangling DELETE callbacks by deleting the widget tree before
  `dlclose`.
- Fixed CJK font baselines, icon scaling overflow, clock styling and preset
  selection inversion.
- Fixed stale package cleanup and inconsistent installer paths.

### Improved

- `LV_DEF_REFR_PERIOD=16`, ~60Hz input and rendering.
- App switches preserve the previous scanout instead of flashing black.
- Dedicated input polling thread; mouse coordinates follow screen rotation.
- Async page loading keeps hardware/network data off the first-frame path.

### Docs

- Architecture, protocol, build, hardware test, UI design and three HTML
  prototypes.
- SDK-less aarch64 build, qemu app-host diagnostics and the board handoff
  checklist.

