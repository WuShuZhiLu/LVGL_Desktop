# File manager prototype

A static, clickable reference for the ldesk file manager. It is a design
artifact, not the production UI: no build step, no framework, no network
requests. Open [`index.html`](index.html) in a browser.

The point of this prototype is **physical size and input method**, not a single
800 × 480 mockup:

- A 3.5″ 800 × 480 panel is ~267 ppi. 16 px text is only ~1.5 mm high, so it
  uses a phone layout with 28 px names, 84 px rows and 72 px header targets.
- A 7″ 800 × 600 panel is ~143 ppi. 16 px text is ~2.8 mm high, so it can use
  a Windows-like sidebar + table. Touch rows grow to 52 px; pointer rows stay
  at 40 px.
- A 7″ 1280 × 800 panel is ~216 ppi. The table uses 28 px text, 52 px rows and
  an extra Type column; preview opens as a centred dialog instead of taking a
  permanent third column.

![Physical size comparison](preview/size-comparison.png)

## Run

Open `index.html` in a browser. The page needs its sibling `style.css`,
`data.js`, `i18n.js`, `app.js`, `fonts/`, and `wallpapers/`.

Click **纯屏幕 ↗** (top right) for a clean 1:1 screen, or add `?solo=1`.

Useful URL parameters (they compose):

```text
?solo=1
?preset=small | pad | desk | wide
?theme=dark | light
?lang=zh | en
?root=0 | 1
?hw=0 | 1            # hardware keyboard present
?xdg=0 | 1           # pin Documents/Pictures/Downloads as places
?view=list | places | create | newfolder | newfile | preview
?cwd=~/Documents     # a path that exists in data.js
?file=tide.jpg       # preview selection
```

Example: `?solo=1&preset=desk&theme=dark&lang=zh&view=preview&file=tide.jpg`

The right-hand panel changes the device, theme, language, Root mode, hardware
keyboard, XDG shortcuts, and the visible screen. **↺** resets.

## Preview

- [Physical size comparison](preview/size-comparison.png)
- [3.5″ flow contact sheet](preview/small-flow.png)
- [7″ flow contact sheet](preview/desk-flow.png)
- [3.5″ list](preview/small-list-zh-dark.png)
- [3.5″ more menu, large touch rows](preview/small-more-menu-zh-dark.png)
- [3.5″ favourites in the drawer](preview/small-favorites-zh-dark.png)
- [3.5″ create menu](preview/small-create-menu-zh-dark.png)
- [3.5″ new file](preview/small-newfile-zh-dark.png)
- [3.5″ places, default /home only](preview/small-places-bottom-zh-dark.png)
- [3.5″ places, Root mode on](preview/small-root-places-zh-dark.png)
- [3.5″ image preview](preview/small-preview-zh-dark.png)
- [3.5″ Root confirmation](preview/small-rootconfirm-zh-dark.png)
- [3.5″ light theme](preview/small-light-zh.png)
- [3.5″ English](preview/small-en-dark.png)
- [7″ touch list](preview/pad-list-zh-dark.png)
- [7″ pointer list](preview/desk-list-zh-dark.png)
- [7″ window controls on hover](preview/desk-hover-zh-dark.png)
- [7″ centred preview dialog](preview/desk-preview-zh-dark.png)
- [7″ new file, hardware keyboard](preview/desk-newfile-zh-dark.png)
- [1280 × 800 list](preview/wide-list-zh-dark.png)
- [1280 × 800 window controls on hover](preview/wide-hover-zh-dark.png)
- [1280 × 800 centred preview](preview/wide-preview-zh-dark.png)
- [1280 × 800 Root mode / text preview](preview/wide-root-etc-zh-dark.png)

## Presets

| Preset | Canvas | Diagonal | PPI | Layout |
| --- | --- | --- | --- | --- |
| `small` | 800 × 480 | 3.5″ | 267 | Phone: header + full-width list + FAB |
| `pad` | 800 × 600 | 7.0″ | 143 | Desk touch: sidebar + table, 52 px rows |
| `desk` | 800 × 600 | 7.0″ | 143 | Desk pointer: sidebar + table, 40 px rows |
| `wide` | 1280 × 800 | 7.0″ | 216 | Sidebar + 4-column table + centred preview dialog |

Measured tokens (all values are logical pixels; millimetres use the preset PPI):

| Preset | Body | Row | Main target |
| --- | --- | --- | --- |
| `small` | 28 px ≈ 2.7 mm | 84 px ≈ 8.0 mm | 72 px ≈ 6.9 mm |
| `pad` | 16 px ≈ 2.8 mm | 52 px ≈ 9.2 mm | 44 px ≈ 7.8 mm |
| `desk` | 16 px ≈ 2.8 mm | 40 px ≈ 7.1 mm | 32 px ≈ 5.7 mm |
| `wide` | 28 px ≈ 3.3 mm | 52 px ≈ 6.1 mm | 48 px ≈ 5.6 mm |

Rules:

- **Physical size decides the mode.** `< 5.5″` always uses the phone layout.
  `≥ 6.5″` uses the desk layout when the canvas is at least 760 × 440. Between
  5.5″ and 6.5″, the presence of a mouse/keyboard decides.
- **Input method decides the target size.** Touch keeps 8–9 mm rows; pointer
  can use 40 px rows. A pointer on a 3.5″ panel does not turn it into a desktop;
  app-host draws the `−`/`×` controls in the top-right hover strip.
- **When space is tight, drop information, not font size.** The phone list shows
  name + one metadata line. The 800 px desk table shows name, modified, size.
  The 1280 px table adds Type. The phone preview is full-screen; 7″+ preview is
  a centred dialog with metadata, navigation and keyboard hints.
- **Places are discovered, not assumed.** The default device only pins `/home`
  and the system root. Removable media appears only when actually mounted;
  Documents/Pictures/Downloads appear only if the device has them (the panel
  has a demo toggle for this). No `distro`-style fake mount is hard-coded.
- **Unknown diagonal is a fallback.** Without `display.diagonal_in`, the
  prototype uses canvas size and input. Production should set the diagonal so
  the physical target size is right.

## Create flow

There is one create entry per layout: the FAB on phone, the `+` button in the
desk toolbar. It opens a choice:

- **New folder**
- **New file**

The overflow menu no longer duplicates “New folder”; on touch it is a bottom
action sheet with 70 px rows, not a small desktop dropdown. New file keeps
exactly the name you type: no extension means no extension, and only a typed
extension decides whether it is a text/image/etc. file.

## Preview

Phone uses a full-screen preview. Desk layouts use one centred dialog:

- title bar: file icon, name, type · size · modified, Open, more, close;
- body: image / text / “Cannot preview” with a large icon and Open;
- footer: previous/next arrows, index, and `← → switch · Enter open · Esc close`
  for pointer, or the touch hint for touch.

The dialog is not a permanent right-hand pane. The table keeps its full width;
at 1280 px it gains a Type column.

## What is clickable

- Folder rows open; file rows open the preview. On pointer presets, double-click
  a folder; on touch presets, tap it.
- Back / forward / up exist in the desk header and use a real history stack.
- Window `−` / `×` appear in the top-right for pointer presets. Touch presets
  hide them and use follow-finger gestures: left/right edge drags back,
  bottom drags up returns home, and short drags rebound. A vertical drag that
  starts near an edge still scrolls the list.
- The phone header has back, places and more; the FAB is New. The more menu is
  a large bottom sheet with Refresh, Sort, Show hidden, Copy path.
- The places drawer/sidebar lists `/home`, removable devices and the system
  root. The XDG toggle in the control panel shows the optional extra shortcuts.
- **Root mode** is in the drawer/sidebar footer. When it is off, the root row is
  locked and opens a confirmation; when it is on, the header shows ROOT.
- Preview `⋯`: rename, copy path, delete. Rename and New file share the name
  sheet. With a hardware keyboard the on-screen keyboard is hidden.
- Theme and language switch immediately. English labels are longer; the table
  and header truncate rather than shrink.

## Root mode

The project decision is to run as root and use **Root mode as a guardrail**, not
as a security boundary:

- Normal mode shows only user places and removable media; the system row is
  locked.
- Turning Root mode on shows a confirmation that says system files can be
  modified. The ROOT chip stays visible while it is on.
- The process is still root; this protects against accidental taps, not against
  a malicious user. If that changes later, the same UI can sit in front of a
  narrower helper/broker.

The production app should still confirm delete/overwrite in Root mode. The mode
is for access, not for skipping warnings.

## Production mapping

This prototype replaces the rough file-manager draft currently in
`apps/filemgr/`. The intended production split:

- `filemgr.cpp` — app shell, navigation, places, root mode.
- `filemgr_model.*` — directory listing, metadata, sort, operations.
- `filemgr_preview.*` — centred preview dialog, metadata, next/previous.
- `filemgr_i18n` keys in `conf/lang/*.ini`.

The current LVGL proof-of-concept follows the same two-mode idea but uses a
smaller font tier and a fixed preview width; it is not the final design.

## Known limitations

- The filesystem, capacities, dates and previews are fake local data.
- The prototype uses a font subset for its own copy. Arbitrary CJK filenames
  and file contents need a full CJK face in production; this is already a known
  issue in `docs/UI_APP_PLAN.md`.
- The on-screen keyboard is Latin-only. Chinese filenames need an IME or a
  system-level input method; that is out of scope for this artifact.
- A new file is empty. Unknown extensions show “Cannot preview” and the Open
  button is a stub; production needs MIME/application launching.
- No multi-select, drag-and-drop, sorting, search, grid view, copy/move, or
  real thumbnails yet.
- Window `−` / `×` are app-host chrome, not file-manager content. The prototype
  shows them for pointer presets; production should match the Settings
  top-right hover behaviour.
- The image in the preview is a placeholder wallpaper; production uses
  `ldesk_image_cover()` and the image cache.

## Files

```text
index.html          artifact shell + controls
style.css           tokens, compact/desk layouts, create sheets, preview dialog
app.js              state, history, rendering, click/keyboard handlers
data.js             fake places, filesystem, text/image samples
i18n.js             zh/en strings
fonts/              Noto Sans SC + Montserrat + DejaVu Mono subsets
wallpapers/         preview images
tools/draw_compare.py  regenerates preview/size-comparison.png
tools/make_contact.py  regenerates the contact sheets
preview/            captured screenshots
```
