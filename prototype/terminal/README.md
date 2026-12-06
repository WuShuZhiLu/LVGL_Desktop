# Terminal prototype

A static, clickable reference for the ldesk terminal. It is a design artifact,
not the production UI: no build step, no framework, no network requests. Open
[`index.html`](index.html) in a browser.

The prototype has exactly **two layout classes**:

- **small** (< 6″ diagonal): phone layout, 28 px title, 20 px monospace
  output, 64 px input row and a 200 px on-screen keyboard;
- **default** (≥ 6″): sidebar session rail + terminal card, 16 px UI / 14 px
  monospace at 800 × 600, larger type and a 260 px rail on wide canvases.

Both classes can be landscape or portrait, and both can have a mouse. A mouse
only reveals the top-right `−` / `×` on hover; it does not select a layout.

![Layout samples](preview/size-comparison.png)

## Run

Open `index.html` in a browser. The page needs its sibling `style.css`,
`app.js` and `fonts/`.

Useful URL parameters (they compose):

```text
?solo=1
?preset=small | smallPortrait | default | defaultPortrait | defaultLarge
?mouse=0 | 1
?theme=dark | light
?lang=zh | en
```

The **纯屏幕 ↗** link opens a clean 1:1 screen.

## Interaction model

- Click the input, press Enter, or click **运行** to execute. The prototype
  simulates `echo`, `pwd`, `ls`, `cd`, `clear`, `help` and an unknown-command
  error with exit code.
- The header `ⓘ` opens the app version sheet. The transcript never prints the
  version; the ldesk system version stays in Settings → About.
- `+` adds a tab (maximum 4); the small `×` inside a tab closes it.
- In the small class, tapping the input opens the on-screen keyboard; the
  compact layout hides the tab bar while typing. Default uses the physical
  keyboard.
- Whenever the mouse toggle is on, move the pointer over the header to reveal
  the `−` / `×` controls. Production uses a top-right proximity strip instead
  of whole-header hover.
- On touch, the shared follow-finger gestures work in both classes:
  left/right edge drags close the about sheet or keyboard first, then exit at
  the root; bottom drag up returns home; short drags rebound and edge-started
  vertical drags scroll.
- Theme and language switch immediately; the prototype re-renders labels,
  welcome copy and the keyboard.

## Production mapping

| Prototype | Production |
|---|---|
| header / tabs / card / input | `apps/terminal/terminal.cpp` |
| small / default switch | `init_metrics()` (physical diagonal only) |
| 20 px mono / 14 px mono | `terminal_mono_20` / `terminal_mono_14` + CJK fallback |
| keyboard | LVGL `lv_keyboard`, dark item styles |
| tab state | per-`Tab` cwd and transcript |
| command output | `/bin/sh -c`, non-blocking pipe, 60 ms LVGL timer |
| hover controls | 50 ms pointer-indev timer |

The production terminal is **line oriented**: stdout/stderr are streamed into a
label, with `cd`, `clear` and `exit` handled in-app. It is not a PTY and does
not parse arbitrary ANSI/curses output. Full-screen programs (`vim`, `top`) are
out of scope for this version.

The `−` and `×` controls both request app close; true background/minimize waits
for the lifecycle control channel. The on-screen keyboard’s letter keys use the
built-in Montserrat font; CJK and arbitrary command output use the local subset
fonts, so rare characters still need a full font face later.
