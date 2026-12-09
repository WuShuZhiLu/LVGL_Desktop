# Media prototype

A static, clickable reference for the merged ldesk **Media** app and the
file-manager handoff. It follows the same artifact pattern as the Settings,
Files and Terminal prototypes: no build step, no framework, no network
requests.

The app has one manifest and one dock icon. Photos, music and video are three
top-level tabs; the photo viewer and the player are separate surfaces inside
the same app.

## Dock policy

Permanent dock items are **Settings, Files, Terminal and Media**. These are the
apps people launch all the time.

Everything developed later defaults to `"dock": false`. A non-pinned app still
appears in the dock while it is running or backgrounded, then disappears when
it is closed with the long-press `×`; it remains available from the desktop.

## Run

Open [`index.html`](index.html) in a browser. The page needs its sibling
`style.css`, `data.js`, `i18n.js`, `app.js`, and `fonts/`.

For a clean 1:1 screen, click **纯屏幕 ↗** or add `?solo=1`.

URL parameters (they compose):

```text
?solo=1
?theme=dark | light
?lang=zh | en
?tab=photos | music | video
?view=library | viewer | player
?state=normal | empty | loading | error
?orientation=landscape | portrait
```

Example:

```text
?solo=1&theme=dark&lang=zh&tab=photos&view=library
```

The right-hand panel changes layout, theme, language, tab, surface and state.

## Layout

The production panel is 800 × 480 logical pixels. The prototype also shows a
480 × 800 portrait frame so the same components are checked in the other
orientation.

- **Library**: 78 px app header, 44 px tab row, scrolling content.
  - Photos: 3-column grid landscape / 2-column portrait; 16:10 thumbnails,
    filename and size under each card.
  - Music: 60 px rows, artwork tile, title, format/duration, play/pause state.
  - Video: 3-column grid landscape / 2-column portrait, 16:10 thumbnail,
    duration badge, play overlay.
- **Viewer** (Photos): black stage, centred image, 64 px control bar with
  previous, zoom out, `1×–4×`, zoom in, next.
- **Player**:
  - Audio: 184 px cover, title/artist, progress, previous/play/next, queue.
  - Video: 16:9 stage, title/metadata, progress, transport.
- **Mini player**: appears above the dock area when audio continues while the
  user is back in the library or another tab. It is not shown inside the
  immersive photo viewer.

## States

The panel exposes the four states every library must handle:

- **Normal** — the media library.
- **Empty** — no photos/music/video; explains how to add content and offers
  “Open Files”.
- **Loading** — skeleton cards or rows, matching the tab.
- **Error** — unreadable storage/permission; retry action.

The player also distinguishes playing/paused. A missing decoder backend should
surface as an error in the player, not as a silent no-op.

## Interactions

- Tabs switch between Photos, Music and Video; the active tab is an accent pill.
- Clicking a photo opens the viewer; left/right arrows and the bottom controls
  switch photos; zoom is 1×–4×.
- Clicking a track opens the audio player and starts playback. Back returns to
  the library and the mini player keeps audio visible.
- Clicking a video opens the video player. Back stops the video.
- Switching to Photos or Video while audio plays keeps the audio and the mini
  player; opening a video stops the audio.
- Keyboard: `Esc` back, `←`/`→` switch, `+`/`-` zoom, `Space` play/pause.

## Production mapping

- One `apps/media` app: `manifest.json` id `media`, entry `libmedia.so`,
  `"dock": true` (permanent), permissions for the media roots and audio.
  Future apps default to `"dock": false` and are only transiently visible in
  the dock while running.
- `Photos` tab uses the shared image service (`ldesk_image`) for thumbnails and
  previews; the full-screen viewer is a Media surface, not a Files surface.
- `Music`/`Video` use the board's ffmpeg with Rockchip decoders
  (`h264_rkmpp`/`hevc_rkmpp`) where available. The player must report a missing
  backend, not silently fall back.
- Files keeps a **lightweight preview** (thumbnail/metadata/text). Its “Open”
  action sends `path + kind` through the shell launch-file contract; the shell
  opens Media on the Photos viewer or the player. Files does not embed Media's
  viewer/player UI.

## Files

```text
index.html   artifact shell + control panel
style.css    tokens, library/viewer/player layouts, responsive portrait
data.js      mock photos, tracks and videos
i18n.js      zh/en strings
app.js       state, rendering, tab/view/state controls, keyboard
fonts/       Noto Sans SC + Montserrat + DejaVu Mono subsets
```

## Known limitations

- Media files, durations, progress and artwork are mock data.
- Thumbnails are gradients, not decoded images.
- The mini player simulates playback; there is no audio engine.
- The “Open Files”/“Retry” actions simulate a reload.
- The prototype does not implement pinch gestures; the viewer exposes explicit
  zoom controls and keyboard shortcuts.
