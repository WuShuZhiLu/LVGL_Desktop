# File manager prototype

A static, clickable reference for the ldesk file manager. It is a design
artifact, not the production UI: no build step, no framework, no network
requests. Open [`index.html`](index.html) in a browser.

The prototype has exactly **two layout classes**:

- **small** (physical diagonal < 6″): phone layout — header, full-width list,
  drawer, full-screen preview and FAB.
- **default** (physical diagonal ≥ 6″): sidebar + table, centred preview
  dialog. Wider logical canvases add columns and larger type.

Orientation, resolution and mouse presence are independent dimensions, not
layout classes. Both classes can be landscape or portrait, and both can have a
mouse; a mouse only reveals the top-right `−` / `×` on hover. There are no
device-size, touch or pointer presets.

![Layout samples](preview/size-comparison.png)

## Run

Open `index.html` in a browser. The page needs its sibling `style.css`,
`data.js`, `i18n.js`, `app.js`, `fonts/`, and `wallpapers/`.

Click **纯屏幕 ↗** (top right) for a clean 1:1 screen, or add `?solo=1`.

Useful URL parameters (they compose):

```text
?solo=1
?preset=small | smallPortrait | default | defaultPortrait | defaultLarge
?mouse=0 | 1           # mouse present; only affects hover controls
?theme=dark | light
?lang=zh | en
?root=0 | 1
?hw=0 | 1            # hardware keyboard present
?xdg=0 | 1           # pin Documents/Pictures/Downloads as places
?view=list | places | create | newfolder | newfile | preview
?cwd=~/Documents     # a path that exists in data.js
?file=tide.jpg       # preview selection
```

Example: `?solo=1&preset=default&mouse=1&theme=dark&lang=zh&view=preview&file=tide.jpg`

The right-hand panel changes the device, theme, language, Root mode, hardware
keyboard, XDG shortcuts, and the visible screen. **↺** resets.

## Preview

- [Layout samples](preview/size-comparison.png)
- [small flow contact sheet](preview/small-flow.png)
- [default flow contact sheet](preview/desk-flow.png)
- [small list](preview/small-list-zh-dark.png)
- [small more menu, large touch rows](preview/small-more-menu-zh-dark.png)
- [small favourites in the drawer](preview/small-favorites-zh-dark.png)
- [small create menu](preview/small-create-menu-zh-dark.png)
- [small new file](preview/small-newfile-zh-dark.png)
- [small places, default /home only](preview/small-places-bottom-zh-dark.png)
- [small places, Root mode on](preview/small-root-places-zh-dark.png)
- [small image preview](preview/small-preview-zh-dark.png)
- [small Root confirmation](preview/small-rootconfirm-zh-dark.png)
- [small light theme](preview/small-light-zh.png)
- [small English](preview/small-en-dark.png)
- [default list](preview/pad-list-zh-dark.png)
- [default list](preview/desk-list-zh-dark.png)
- [default window controls on hover](preview/desk-hover-zh-dark.png)
- [default centred preview dialog](preview/desk-preview-zh-dark.png)
- [default new file, hardware keyboard](preview/desk-newfile-zh-dark.png)
- [default large list](preview/wide-list-zh-dark.png)
- [default large window controls on hover](preview/wide-hover-zh-dark.png)
- [default large centred preview](preview/wide-preview-zh-dark.png)
- [default large Root mode / text preview](preview/wide-root-etc-zh-dark.png)

## Presets

| Sample | Canvas | Layout |
| --- | --- | --- |
| `small` | 800 × 480 | small, landscape: header + full-width list + FAB |
| `smallPortrait` | 480 × 800 | small, portrait: same phone layout |
| `default` | 800 × 600 | default, landscape: sidebar + table, 52 px rows |
| `defaultPortrait` | 600 × 800 | default, portrait: sidebar + table, narrower header |
| `defaultLarge` | 1280 × 800 | default, large canvas: 4-column table |

The five entries are samples of size/orientation/resolution, not five states.
`defaultLarge` is the same `default` class with a larger canvas.

Rules:

- **Only physical size selects the class.** `< 6″` is small; `≥ 6″` is
  default. A mouse or keyboard never changes it.
- **The mouse only controls chrome.** When present, hovering the top-right
  reveals the `−`/`×`; without a mouse the same layout stays and gestures work.
- **Orientation and resolution are independent.** Both classes support
  portrait/landscape; within a class, wider canvases add columns and larger
  type instead of creating another state.
- **When space is tight, drop information, not font size.** The phone list shows
  name + one metadata line. The 800 px desk table shows name, modified, size.
  The 1280 px table adds Type. The small preview is full-screen; the default preview is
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

- Folder rows open; file rows open the preview. With a mouse, double-click a folder; on touch, tap it.
- Back / forward / up exist in the desk header and use a real history stack.
- Window `−` / `×` appear in the top-right on hover when a mouse is present;
  without a mouse they stay hidden and the follow-finger gestures work: left/right edge drags back,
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
- Window `−` / `×` are app-host chrome, not file-manager content. The prototype shows them whenever a mouse is present, on both layout
  classes; production should match the Settings top-right hover behaviour.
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
