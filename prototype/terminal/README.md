# Terminal prototype

A static, clickable reference for the ldesk terminal. It is a design artifact,
not the production UI: no build step, no framework, no network requests. Open
[`index.html`](index.html) in a browser.

The point is **physical size and input method**, not a single 800 × 480 mockup:

- 3.5″ 800 × 480 is ~267 ppi. 14 px text is ~1.3 mm high, so the phone layout
  uses 28 px titles, 20 px monospace output, 64 px input rows and a 200 px
  on-screen keyboard.
- 7″ 800 × 600 is ~143 ppi. A 14–16 px UI is readable; the keyboard stays at
  210 px and the tab bar stays visible.
- 7″ 1280 × 800 is ~216 ppi. The wide layout uses 20 px output, a 56 px input
  row and the same hover window controls as Settings/Filemgr.

![Physical size comparison](preview/size-comparison.png)

## Run

Open `index.html` in a browser. The page needs its sibling `style.css`,
`app.js` and `fonts/`.

Useful URL parameters (they compose):

```text
?solo=1
?preset=small | pad | desk | wide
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
- On 3.5″ and 7″ touch presets, tapping the input opens the on-screen keyboard.
  The 3.5″ layout hides the tab bar while typing so the transcript stays
  visible; 7″ keeps it.
- On 7″ desk / wide presets, move the pointer over the header to reveal the
  `−` / `×` controls. Production uses a top-right proximity strip instead of
  whole-header hover.
- Touch presets use the shared follow-finger gestures: left/right edge drags
  close the about sheet or keyboard first, then exit at the root; bottom drag
  up returns home; short drags rebound and edge-started vertical drags scroll.
- Theme and language switch immediately; the prototype re-renders labels,
  welcome copy and the keyboard.

## Production mapping

| Prototype | Production |
|---|---|
| header / tabs / card / input | `apps/terminal/terminal.cpp` |
| 3.5″ / 7″ / wide switch | `init_metrics()` (diagonal + input flags) |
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
