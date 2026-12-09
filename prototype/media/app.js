/* ldesk media prototype — state, rendering, interactions. */
(() => {
  "use strict";

  const DATA = window.MEDIA_DATA;
  const STRINGS = window.MEDIA_I18N;
  const screen = document.getElementById("screen");
  const device = document.getElementById("device");
  const content = document.getElementById("content");
  const tabs = document.getElementById("tabs");
  const sidebar = document.getElementById("sidebar");
  const appTitle = document.getElementById("appTitle");
  const appSub = document.getElementById("appSub");
  const headMeta = document.getElementById("headMeta");
  const refreshBtn = document.getElementById("refreshBtn");
  const backBtn = document.getElementById("backBtn");
  const mini = document.getElementById("mini");
  const miniCover = document.getElementById("miniCover");
  const miniName = document.getElementById("miniName");
  const miniMeta = document.getElementById("miniMeta");
  const miniToggle = document.getElementById("miniToggle");
  const miniNext = document.getElementById("miniNext");
  const sizeChip = document.getElementById("sizeChip");
  const deviceName = document.getElementById("deviceName");
  const deviceSpec = document.getElementById("deviceSpec");
  const metricLine = document.getElementById("metricLine");
  const soloLink = document.getElementById("soloLink");

  const ICONS = {
    back: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.9" stroke-linecap="round" stroke-linejoin="round"><path d="M15 5l-7 7 7 7"></path></svg>',
    refresh: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"><path d="M20 11a8 8 0 1 0-2.3 6.3"></path><path d="M20 4v7h-7"></path></svg>',
    photos: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"><rect x="3" y="4" width="18" height="16" rx="3"></rect><path d="M8 14l2.5-3 2.5 2.5L16 10l3 4"></path><circle cx="8.5" cy="8.5" r="1.2" fill="currentColor" stroke="none"></circle></svg>',
    music: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"><path d="M9 18V6l10-2v12"></path><circle cx="6.5" cy="18" r="2.5"></circle><circle cx="16.5" cy="16" r="2.5"></circle></svg>',
    video: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"><rect x="3" y="5" width="18" height="14" rx="3"></rect><path d="M10 9.5l5 2.5-5 2.5z" fill="currentColor" stroke="none"></path></svg>',
    play: '<svg viewBox="0 0 24 24" fill="currentColor"><path d="M8 5.5l11 6.5-11 6.5z"></path></svg>',
    pause: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.2" stroke-linecap="round"><path d="M8.5 5.5v13M15.5 5.5v13"></path></svg>',
    prev: '<svg viewBox="0 0 24 24" fill="currentColor"><path d="M18 6.5l-8 5.5 8 5.5z"></path><rect x="6" y="5.5" width="2.2" height="13" rx="1"></rect></svg>',
    next: '<svg viewBox="0 0 24 24" fill="currentColor"><path d="M6 6.5l8 5.5-8 5.5z"></path><rect x="15.8" y="5.5" width="2.2" height="13" rx="1"></rect></svg>',
    zoomIn: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round"><circle cx="10.5" cy="10.5" r="6.5"></circle><path d="M15.5 15.5L21 21M10.5 7.5v6M7.5 10.5h6"></path></svg>',
    zoomOut: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round"><circle cx="10.5" cy="10.5" r="6.5"></circle><path d="M15.5 15.5L21 21M7.5 10.5h6"></path></svg>',
    folder: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"><path d="M3 7.5A2.5 2.5 0 0 1 5.5 5H10l2 2h6.5A2.5 2.5 0 0 1 21 9.5v7A2.5 2.5 0 0 1 18.5 19h-13A2.5 2.5 0 0 1 3 16.5z"></path></svg>',
    queue: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round"><path d="M4 7h16M4 12h16M4 17h9"></path><path d="M17 15l4 2-4 2z" fill="currentColor" stroke="none"></path></svg>',
    more: '<svg viewBox="0 0 24 24" fill="currentColor"><circle cx="5" cy="12" r="1.7"></circle><circle cx="12" cy="12" r="1.7"></circle><circle cx="19" cy="12" r="1.7"></circle></svg>',
    error: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"><path d="M12 8v5"></path><path d="M12 16.5v.1"></path><path d="M12 3l9 16H3z"></path></svg>',
    empty: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.6" stroke-linecap="round" stroke-linejoin="round"><rect x="3.5" y="5" width="17" height="14" rx="3"></rect><path d="M7.5 15l3-3.5 2.5 2.5L16 11l3 4"></path><circle cx="9" cy="9" r="1.3"></circle></svg>',
  };

  const state = {
    theme: "dark",
    lang: "zh",
    tab: "photos",
    view: "library",
    status: "normal",
    size: "small",
    orientation: "landscape",
    mouse: 0,
    keyboard: 0,
    photoIndex: 0,
    musicIndex: 0,
    videoIndex: 0,
    playing: false,
    playingKind: null,
    audioProgress: 0.28,
    videoProgress: 0.22,
    zoom: 1,
  };

  const counts = {
    photos: DATA.photos.length,
    music: DATA.music.length,
    video: DATA.videos.length,
  };

  const T = (key, vars = {}) => {
    const table = STRINGS[state.lang] || STRINGS.zh;
    let text = table[key] ?? STRINGS.zh[key] ?? key;
    for (const [name, value] of Object.entries(vars)) {
      text = text.replaceAll(`{${name}}`, String(value));
    }
    return text;
  };

  const esc = (value) =>
    String(value).replace(/[&<>"']/g, (ch) => ({
      "&": "&amp;",
      "<": "&lt;",
      ">": "&gt;",
      '"': "&quot;",
      "'": "&#39;",
    }[ch]));

  const icon = (name) => ICONS[name] || "";
  const currentTrack = () => DATA.music[state.musicIndex];
  const currentVideo = () => DATA.videos[state.videoIndex];
  const currentPhoto = () => DATA.photos[state.photoIndex];

  function setTab(tab) {
    if (state.tab === "video" && tab !== "video") {
      if (state.playingKind === "video") {
        state.playing = false;
        state.playingKind = null;
      }
    }
    state.tab = tab;
    state.view = "library";
    state.status = "normal";
    state.zoom = 1;
  }

  function setView(view) {
    if (view === "viewer") {
      state.tab = "photos";
      state.view = "viewer";
      state.status = "normal";
      state.zoom = 1;
      return;
    }
    if (view === "player") {
      if (state.tab === "photos") state.tab = "music";
      state.view = "player";
      state.status = "normal";
      if (state.tab === "music") {
        state.playing = true;
        state.playingKind = "audio";
      } else if (state.tab === "video") {
        state.playing = true;
        state.playingKind = "video";
      }
      return;
    }
    if (state.playingKind === "video") {
      state.playing = false;
      state.playingKind = null;
    }
    state.view = "library";
  }

  function setStatus(status) {
    state.status = status;
    if (status !== "normal") state.view = "library";
  }

  function openPhoto(index) {
    state.photoIndex = index;
    state.view = "viewer";
    state.zoom = 1;
  }

  function openTrack(index) {
    state.musicIndex = index;
    state.view = "player";
    state.tab = "music";
    state.playing = true;
    state.playingKind = "audio";
    state.audioProgress = DATA.music[index].progress || 0;
  }

  function openVideo(index) {
    state.videoIndex = index;
    state.view = "player";
    state.tab = "video";
    state.playing = true;
    state.playingKind = "video";
    state.videoProgress = 0.22;
  }

  function stepPhoto(delta) {
    const n = DATA.photos.length;
    state.photoIndex = (state.photoIndex + delta + n) % n;
    state.zoom = 1;
  }

  function stepTrack(delta) {
    const n = DATA.music.length;
    state.musicIndex = (state.musicIndex + delta + n) % n;
    state.audioProgress = 0;
    state.playing = true;
    state.playingKind = "audio";
  }

  function stepVideo(delta) {
    const n = DATA.videos.length;
    state.videoIndex = (state.videoIndex + delta + n) % n;
    state.videoProgress = 0;
    state.playing = true;
    state.playingKind = "video";
  }

  function togglePlay() {
    if (state.playingKind === "audio" || state.playingKind === "video") {
      state.playing = !state.playing;
    } else if (state.tab === "music") {
      state.playing = true;
      state.playingKind = "audio";
    } else if (state.tab === "video") {
      state.playing = true;
      state.playingKind = "video";
    }
  }

  function countLabel(tab, n) {
    if (tab === "photos") return T("photos.count", { n });
    if (tab === "music") return T("music.count", { n });
    return T("video.count", { n });
  }

  function renderHead() {
    let title = T("app.title");
    let sub = T("app.sub");
    let meta = "";
    let showRefresh = false;

    if (state.view === "viewer") {
      const photo = currentPhoto();
      title = photo.name;
      sub = T("viewer.counter", {
        i: state.photoIndex + 1,
        n: DATA.photos.length,
      });
    } else if (state.view === "player") {
      if (state.tab === "video") {
        const video = currentVideo();
        title = video.name;
        sub = `${T("player.video")} · ${video.meta}`;
      } else {
        const track = currentTrack();
        title = track.name;
        sub = `${T("player.audio")} · ${track.artist}`;
      }
    } else {
      showRefresh = true;
      if (state.status === "normal") {
        meta = T(
          state.tab === "photos"
            ? "photos.meta"
            : state.tab === "music"
              ? "music.meta"
              : "video.meta",
          { n: counts[state.tab] }
        );
      } else if (state.status === "empty") {
        meta = T(
          state.tab === "photos"
            ? "photos.meta"
            : state.tab === "music"
              ? "music.meta"
              : "video.meta",
          { n: 0 }
        );
      }
    }

    appTitle.textContent = title;
    appSub.textContent = sub;
    headMeta.textContent = meta;
    headMeta.hidden = meta === "";
    refreshBtn.hidden = !showRefresh;
  }

  function renderTabs() {
    const labels = {
      photos: "tab.photos",
      music: "tab.music",
      video: "tab.video",
    };
    tabs.querySelectorAll(".tab").forEach((tab) => {
      const label = tab.querySelector("span[data-i18n]");
      if (label) label.textContent = T(labels[tab.dataset.tab]);
      tab.classList.toggle("is-on", tab.dataset.tab === state.tab);
      tab.setAttribute("aria-selected", tab.dataset.tab === state.tab ? "true" : "false");
    });
  }

  function renderSidebar() {
    if (state.size !== "default") {
      sidebar.innerHTML = "";
      return;
    }
    const tabsList = ["photos", "music", "video"];
    sidebar.innerHTML = `
      <span class="side-label">${esc(T("sidebar.label"))}</span>
      ${tabsList.map((tab) => `
        <button type="button" class="side-item${state.tab === tab ? " is-on" : ""}"
                data-tab="${tab}">
          ${icon(tab)}
          <span>${esc(T(`tab.${tab}`))}</span>
          <span class="count">${counts[tab]}</span>
        </button>`).join("")}`;
  }

  function sectionHead(titleKey, tab) {
    return `
      <div class="section-head">
        <h2>${esc(T(titleKey))}</h2>
        <span class="count">${esc(countLabel(tab, counts[tab]))}</span>
        <span class="spacer"></span>
        <button type="button" class="ghost-btn" data-action="open-folder">
          ${esc(T(tab === "photos" ? "photos.open" : tab === "music" ? "music.open" : "video.open"))}
        </button>
      </div>`;
  }

  function renderPhotos() {
    return `
      <section class="library">
        ${sectionHead("photos.title", "photos")}
        <div class="media-grid">
          ${DATA.photos.map((photo, index) => `
            <button type="button" class="media-card" data-action="open-photo" data-index="${index}">
              <span class="thumb" style="--tone:${photo.tone};--tone2:${photo.tone2}">
                <span class="badge">${esc(photo.badge)}</span>
              </span>
              <span class="card-copy">
                <span class="name">${esc(photo.name)}</span>
                <span class="meta">${esc(photo.meta)}</span>
              </span>
            </button>`).join("")}
        </div>
      </section>`;
  }

  function renderMusic() {
    return `
      <section class="library">
        ${sectionHead("music.title", "music")}
        <div class="track-list">
          ${DATA.music.map((track, index) => {
            const active = state.playing && state.playingKind === "audio" && index === state.musicIndex;
            return `
              <button type="button" class="track${active ? " is-playing" : ""}"
                      data-action="open-track" data-index="${index}">
                <span class="track-icon" style="--tone:${track.tone};--tone2:${track.tone2}">${icon("music")}</span>
                <span class="track-copy">
                  <span class="name">${esc(track.name)}</span>
                  <span class="meta">${esc(track.meta)}</span>
                </span>
                <span class="track-action">${icon(active ? "pause" : "play")}</span>
              </button>`;
          }).join("")}
        </div>
      </section>`;
  }

  function renderVideos() {
    return `
      <section class="library">
        ${sectionHead("video.title", "video")}
        <div class="media-grid">
          ${DATA.videos.map((video, index) => `
            <button type="button" class="media-card" data-action="open-video" data-index="${index}">
              <span class="thumb" style="--tone:${video.tone};--tone2:${video.tone2}">
                <span class="play-mark"><span>${icon("play")}</span></span>
                <span class="badge">${esc(video.duration)}</span>
              </span>
              <span class="card-copy">
                <span class="name">${esc(video.name)}</span>
                <span class="meta">${esc(video.meta)}</span>
              </span>
            </button>`).join("")}
        </div>
      </section>`;
  }

  function renderViewer() {
    const photo = currentPhoto();
    return `
      <section class="viewer">
        <div class="viewer-stage">
          <div class="viewer-photo"
               style="--tone:${photo.tone};--tone2:${photo.tone2};--zoom:${state.zoom}">
          </div>
        </div>
        <div class="viewer-hint">${esc(T(state.keyboard ? "viewer.hint.keyboard" : "viewer.hint.touch"))}</div>
        <div class="viewer-controls">
          <button type="button" class="icon-btn" data-action="photo-prev" aria-label="${esc(T("player.prev"))}">${icon("prev")}</button>
          <button type="button" class="icon-btn" data-action="zoom-out" aria-label="${esc(T("player.zoomOut"))}">${icon("zoomOut")}</button>
          <span class="zoom-label">${esc(T("viewer.zoom", { z: state.zoom }))}</span>
          <button type="button" class="icon-btn" data-action="zoom-in" aria-label="${esc(T("player.zoomIn"))}">${icon("zoomIn")}</button>
          <button type="button" class="icon-btn" data-action="photo-next" aria-label="${esc(T("player.next"))}">${icon("next")}</button>
        </div>
      </section>`;
  }

  function transport(kind) {
    return `
      <div class="transport">
        <button type="button" class="icon-btn" data-action="${kind}-prev" aria-label="${esc(T("player.prev"))}">${icon("prev")}</button>
        <button type="button" class="icon-btn is-primary" data-action="toggle-play" aria-label="${esc(T(state.playing ? "player.pause" : "player.play"))}">
          ${icon(state.playing ? "pause" : "play")}
        </button>
        <button type="button" class="icon-btn" data-action="${kind}-next" aria-label="${esc(T("player.next"))}">${icon("next")}</button>
        <span class="spacer"></span>
        <button type="button" class="text-btn" data-action="queue">${esc(T(kind === "audio" ? "player.queue" : "player.more"))}</button>
      </div>`;
  }

  function renderAudioPlayer() {
    const track = currentTrack();
    const progress = state.playing ? Math.max(state.audioProgress, 0.02) : state.audioProgress;
    return `
      <section class="player audio">
        <div class="cover" style="--tone:${track.tone};--tone2:${track.tone2}">${icon("music")}</div>
        <div class="player-info">
          <p class="player-kicker">${esc(T("music.now"))}</p>
          <h2>${esc(track.name)}</h2>
          <p class="artist">${esc(track.artist)}</p>
          <div class="progress" style="--progress:${Math.round(progress * 100)}%"><span></span></div>
          <div class="time-row"><span>${esc(track.elapsed)}</span><span>${esc(track.duration)}</span></div>
          ${transport("audio")}
          ${state.keyboard ? `<p class="key-hint">${esc(T("player.hint.keyboard"))}</p>` : ""}
        </div>
      </section>`;
  }

  function renderVideoPlayer() {
    const video = currentVideo();
    return `
      <section class="player video">
        <div class="video-stage" data-action="toggle-play" style="--tone:${video.tone};--tone2:${video.tone2}">
          <span class="video-play"><span>${icon(state.playing ? "pause" : "play")}</span></span>
        </div>
        <div class="video-meta">
          <h2>${esc(video.name)}</h2>
          <p class="artist">${esc(video.meta)}</p>
          <div class="progress" style="--progress:${Math.round(state.videoProgress * 100)}%"><span></span></div>
          <div class="time-row"><span>0:09</span><span>${esc(video.duration)}</span></div>
          ${transport("video")}
          ${state.keyboard ? `<p class="key-hint">${esc(T("player.hint.keyboard"))}</p>` : ""}
        </div>
      </section>`;
  }

  function renderState() {
    const tab = state.tab;
    if (state.status === "loading") {
      if (tab === "music") {
        return `<div class="skeleton-list">${Array.from({ length: 4 }, () => `<div class="skeleton-row"></div>`).join("")}</div>`;
      }
      return `<div class="skeleton-grid">${Array.from({ length: 6 }, () => `<div class="skeleton-card"></div>`).join("")}</div>`;
    }

    const isError = state.status === "error";
    const title = isError
      ? T("error.title")
      : T(tab === "photos" ? "empty.photos.title" : tab === "music" ? "empty.music.title" : "empty.video.title");
    const sub = isError
      ? T("error.sub")
      : T(tab === "photos" ? "empty.photos.sub" : tab === "music" ? "empty.music.sub" : "empty.video.sub");
    const action = isError ? T("error.retry") : T("empty.open");
    return `
      <div class="state-view">
        <span class="state-icon">${icon(isError ? "error" : "empty")}</span>
        <h3>${esc(title)}</h3>
        <p>${esc(sub)}</p>
        <button type="button" class="primary-btn" data-action="${isError ? "retry" : "open-files"}">${esc(action)}</button>
      </div>`;
  }

  function renderContent() {
    if (state.status !== "normal") {
      content.innerHTML = renderState();
      return;
    }
    if (state.view === "viewer") {
      content.innerHTML = renderViewer();
      return;
    }
    if (state.view === "player") {
      content.innerHTML = state.tab === "video" ? renderVideoPlayer() : renderAudioPlayer();
      return;
    }
    if (state.tab === "photos") content.innerHTML = renderPhotos();
    else if (state.tab === "music") content.innerHTML = renderMusic();
    else content.innerHTML = renderVideos();
  }

  function renderMini() {
    const show = state.status === "normal" && state.playing &&
      state.playingKind === "audio" && state.view === "library";
    mini.hidden = !show;
    screen.classList.toggle("has-mini", show);
    if (!show) return;

    const track = currentTrack();
    miniCover.style.setProperty("--tone", track.tone);
    miniCover.style.setProperty("--tone2", track.tone2);
    miniName.textContent = track.name;
    miniMeta.textContent = `${track.artist} · ${track.meta}`;
    miniToggle.innerHTML = icon(state.playing ? "pause" : "play");
    miniToggle.setAttribute("aria-label", T(state.playing ? "player.pause" : "player.play"));
    miniNext.innerHTML = icon("next");
  }

  function syncPanel() {
    document.querySelectorAll("[data-control]").forEach((group) => {
      const control = group.dataset.control;
      const value = control === "state" ? state.status : state[control];
      group.querySelectorAll("button[data-value]").forEach((button) => {
        button.classList.toggle("is-on", button.dataset.value === String(value));
      });
    });
  }

  function render() {
    screen.dataset.theme = state.theme;
    screen.dataset.lang = state.lang;
    screen.dataset.tab = state.tab;
    screen.dataset.view = state.view;
    screen.dataset.state = state.status;
    screen.dataset.size = state.size;
    screen.dataset.orientation = state.orientation;
    screen.dataset.mouse = String(state.mouse);
    screen.dataset.keyboard = String(state.keyboard);
    device.dataset.size = state.size;
    device.dataset.orientation = state.orientation;
    document.documentElement.lang = state.lang === "zh" ? "zh-CN" : "en";

    const landscape = state.orientation === "landscape";
    const dims = state.size === "small"
      ? (landscape ? "800 × 480" : "480 × 800")
      : (landscape ? "800 × 600" : "600 × 800");
    sizeChip.textContent = `${T(state.size === "small" ? "size.small" : "size.default")} · ${dims}`;
    deviceName.textContent = `${T(state.size === "small" ? "size.small" : "size.default")} · ${T(landscape ? "size.landscape" : "size.portrait")}`;
    deviceSpec.textContent = dims;
    metricLine.textContent = `${T(state.size === "small" ? "size.small" : "size.default")} · ${dims} · 一个 Media 应用 · 不常驻 dock`;

    renderHead();
    renderTabs();
    renderSidebar();
    renderContent();
    renderMini();
    syncPanel();
  }

  function reset() {
    Object.assign(state, {
      theme: "dark",
      lang: "zh",
      tab: "photos",
      view: "library",
      status: "normal",
      size: "small",
      orientation: "landscape",
      mouse: 0,
      keyboard: 0,
      photoIndex: 0,
      musicIndex: 0,
      videoIndex: 0,
      playing: false,
      playingKind: null,
      audioProgress: 0.28,
      videoProgress: 0.22,
      zoom: 1,
    });
    render();
  }

  tabs.addEventListener("click", (event) => {
    const button = event.target.closest("[data-tab]");
    if (!button) return;
    setTab(button.dataset.tab);
    render();
  });

  sidebar.addEventListener("click", (event) => {
    const button = event.target.closest("[data-tab]");
    if (!button) return;
    setTab(button.dataset.tab);
    render();
  });

  content.addEventListener("click", (event) => {
    const button = event.target.closest("[data-action]");
    if (!button) return;
    const action = button.dataset.action;
    const index = Number(button.dataset.index || 0);

    switch (action) {
      case "open-photo":
        openPhoto(index);
        render();
        break;
      case "open-track":
        openTrack(index);
        render();
        break;
      case "open-video":
        openVideo(index);
        render();
        break;
      case "photo-prev":
        stepPhoto(-1);
        render();
        break;
      case "photo-next":
        stepPhoto(1);
        render();
        break;
      case "zoom-in":
        state.zoom = Math.min(4, state.zoom + 1);
        render();
        break;
      case "zoom-out":
        state.zoom = Math.max(1, state.zoom - 1);
        render();
        break;
      case "audio-prev":
        stepTrack(-1);
        render();
        break;
      case "audio-next":
        stepTrack(1);
        render();
        break;
      case "video-prev":
        stepVideo(-1);
        render();
        break;
      case "video-next":
        stepVideo(1);
        render();
        break;
      case "toggle-play":
        togglePlay();
        render();
        break;
      case "retry":
      case "open-files":
        state.status = "loading";
        render();
        window.setTimeout(() => {
          state.status = "normal";
          render();
        }, 520);
        break;
      default:
        break;
    }
  });

  backBtn.addEventListener("click", () => {
    if (state.view === "player" && state.playingKind === "video") {
      state.playing = false;
      state.playingKind = null;
    }
    state.view = "library";
    render();
  });

  document.getElementById("winControls").addEventListener("click", (event) => {
    const button = event.target.closest("[data-action]");
    if (!button) return;
    if (button.dataset.action === "win-close") {
      state.playing = false;
      state.playingKind = null;
    }
    state.view = "library";
    render();
  });

  refreshBtn.addEventListener("click", () => {
    if (state.status !== "normal") {
      state.status = "loading";
      render();
      window.setTimeout(() => {
        state.status = "normal";
        render();
      }, 520);
    }
  });

  miniToggle.addEventListener("click", () => {
    togglePlay();
    render();
  });

  miniNext.addEventListener("click", () => {
    stepTrack(1);
    render();
  });

  document.querySelector(".panel").addEventListener("click", (event) => {
    const button = event.target.closest("button[data-value]");
    if (!button) return;
    const group = button.closest("[data-control]");
    if (!group) return;
    const control = group.dataset.control;
    const value = button.dataset.value;

    if (control === "theme") state.theme = value;
    else if (control === "lang") state.lang = value;
    else if (control === "size") state.size = value;
    else if (control === "orientation") state.orientation = value;
    else if (control === "mouse") state.mouse = Number(value);
    else if (control === "keyboard") state.keyboard = Number(value);
    else if (control === "tab") setTab(value);
    else if (control === "view") setView(value);
    else if (control === "state") setStatus(value);
    render();
  });

  document.getElementById("resetBtn").addEventListener("click", reset);

  document.addEventListener("keydown", (event) => {
    if (event.key === "Escape" && state.view !== "library") {
      event.preventDefault();
      backBtn.click();
      return;
    }
    if (state.view === "viewer") {
      if (event.key === "ArrowLeft") {
        event.preventDefault();
        stepPhoto(-1);
        render();
      } else if (event.key === "ArrowRight") {
        event.preventDefault();
        stepPhoto(1);
        render();
      } else if (event.key === "+" || event.key === "=") {
        event.preventDefault();
        state.zoom = Math.min(4, state.zoom + 1);
        render();
      } else if (event.key === "-") {
        event.preventDefault();
        state.zoom = Math.max(1, state.zoom - 1);
        render();
      }
      return;
    }
    if (state.view === "player") {
      if (event.key === " ") {
        event.preventDefault();
        togglePlay();
        render();
      } else if (event.key === "ArrowLeft") {
        event.preventDefault();
        if (state.tab === "video") stepVideo(-1);
        else stepTrack(-1);
        render();
      } else if (event.key === "ArrowRight") {
        event.preventDefault();
        if (state.tab === "video") stepVideo(1);
        else stepTrack(1);
        render();
      }
    }
  });

  const params = new URLSearchParams(window.location.search);
  if (params.get("solo") === "1") {
    document.body.classList.add("solo");
    soloLink.hidden = true;
  }
  const fromParams = (key, fallback) => params.get(key) || fallback;
  state.theme = fromParams("theme", state.theme);
  state.lang = fromParams("lang", state.lang);
  state.tab = fromParams("tab", state.tab);
  state.view = fromParams("view", state.view);
  state.status = fromParams("state", state.status);
  state.size = fromParams("size", state.size);
  state.orientation = fromParams("orientation", state.orientation);
  state.mouse = Number(fromParams("mouse", state.mouse));
  state.keyboard = Number(fromParams("keyboard", state.keyboard));
  if (state.view === "viewer") state.tab = "photos";
  if (state.view === "player" && state.tab === "photos") state.tab = "music";

  render();
})();
