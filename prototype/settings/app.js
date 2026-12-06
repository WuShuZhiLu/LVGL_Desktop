/* ldesk settings prototype — interaction and rendering. */
(() => {
  "use strict";

  // ---------------------------------------------------------------------------
  // Shared data
  // ---------------------------------------------------------------------------

  const {
    NAV, WALLPAPERS, NETWORKS, WIFI_INFO, WIRED_INFO, EXTRA_APPS,
    CPU_CORES, GPU_CORES, NPU_CORES, TEMP_ZONES, STORAGE_DEVICES, SYSTEM,
    MARK, icon, signal,
  } = window.LDESK_DATA;
  const { tr } = window.LDESK_I18N;

  // ---------------------------------------------------------------------------
  // Size / input presets
  // ---------------------------------------------------------------------------

  /* Only two layout classes. The extra entries are orientation and
     resolution samples, not additional classes. */
  const PRESETS = {
    small: {
      w: 800, h: 480, mode: "compact", orientation: "landscape",
      name: "small · 800 × 480",
      logical: "small · logical 800 × 480",
    },
    smallPortrait: {
      w: 480, h: 800, mode: "compact", orientation: "portrait",
      name: "small · 480 × 800",
      logical: "small · logical 480 × 800",
    },
    default: {
      w: 800, h: 600, mode: "default", orientation: "landscape",
      name: "default · 800 × 600",
      logical: "default · logical 800 × 600",
    },
    defaultPortrait: {
      w: 600, h: 800, mode: "default", orientation: "portrait",
      name: "default · 600 × 800",
      logical: "default · logical 600 × 800",
    },
    defaultLarge: {
      w: 1280, h: 800, mode: "default", orientation: "landscape",
      name: "default · 1280 × 800",
      logical: "default · logical 1280 × 800",
    },
  };

  // ---------------------------------------------------------------------------
  // State
  // ---------------------------------------------------------------------------

  const state = {
    preset: "small",
    mouse: true,
    compactHome: true,
    lang: "zh",
    theme: "dark",
    page: "display",
    rotation: 90,
    savedRotation: 90,
    detail: null,
    wallpaper: "tide",
    brightness: 65,
    backlight: true,
    networkBackend: "nm",
    netTab: "wifi",
    networks: NETWORKS.map((n) => ({ ...n })),
    connectedId: "ldesk",
    netMenu: false,
    scanning: false,
    wiredConnected: true,
    appOpen: true,
    running: true,
    castEnabled: false,
    castPort: 8099,
    dockStress: false,
    forceControls: false,
    solo: false,
    dockCloseId: null,
    dockCloseIndex: 0,
    dockScroll: 0,
    pageScrollTop: 0,
    modal: null,
    appAbout: false,
    password: "",
    showPassword: false,
    kbLayer: "abc",
    kbShift: false,
    modalError: "",
    modalLoading: false,
    hw: {
      cpu: 23, gpu: 12, npu: 4, temp: 48, mem: 3.1,
      swapEnabled: true, swapTotal: 4.0, swapUsed: 1.2,
      cpuCores: CPU_CORES.map((core) => core.usage),
      gpuCores: GPU_CORES.map((core) => core.usage),
      npuCores: NPU_CORES.map((core) => core.usage),
      temps: TEMP_ZONES.map((zone) => zone.temp),
    },
  };

  const el = {
    screen: document.getElementById("screen"),
    desktop: document.getElementById("desktop"),
    app: document.getElementById("app"),
    sidebar: document.getElementById("sidebar"),
    title: document.getElementById("pageTitle"),
    subtitle: document.getElementById("pageSubtitle"),
    meta: document.getElementById("pageMeta"),
    page: document.getElementById("page"),
    pageScroll: document.getElementById("pageScroll"),
    topRight: document.getElementById("topRight"),
    compactBack: document.getElementById("compactBack"),
    compactInfo: document.getElementById("compactInfo"),
    toast: document.getElementById("toast"),
    gesture: document.getElementById("gestureHint"),
    modalRoot: document.getElementById("modalRoot"),
    soloLink: document.getElementById("soloLink"),
    resetBtn: document.getElementById("resetBtn"),
    sizeChip: document.getElementById("sizeChip"),
    deviceName: document.getElementById("deviceName"),
    deviceLogical: document.getElementById("deviceLogical"),
    metricLine: document.getElementById("metricLine"),
    deviceWrap: document.querySelector(".device-wrap"),
    device: document.querySelector(".device"),
  };

  let hwTimer = null;
  let toastTimer = null;
  let scanTimer = null;
  let connectTimer = null;
  let longPressTimer = null;
  let suppressDockClick = false;
  let gesture = null;

  // ---------------------------------------------------------------------------
  // Helpers
  // ---------------------------------------------------------------------------

  const clamp = (v, lo, hi) => Math.max(lo, Math.min(hi, v));

  function preset() { return PRESETS[state.preset]; }
  function isCompact() { return preset().mode === "compact"; }
  function isWide() { return !isCompact() && preset().w >= 1000; }
  function isPortrait() { return preset().orientation === "portrait"; }
  function rotationLandscape(rotation = state.savedRotation) {
    return rotation === 90 || rotation === 270;
  }
  function panelSize() {
    return isCompact() ? { w: 480, h: 800 }
                       : { w: preset().w, h: preset().h };
  }
  function logicalSize(rotation = state.savedRotation) {
    const p = panelSize();
    return rotationLandscape(rotation) ? { w: p.h, h: p.w } : { w: p.w, h: p.h };
  }

  function t(key, vars) {
    return tr(state.lang, key, vars);
  }

  function esc(value) {
    return String(value).replace(/[&<>"']/g, (c) => ({
      "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;",
    })[c]);
  }

  function currentWallpaper() {
    return WALLPAPERS.find((w) => w.id === state.wallpaper) || WALLPAPERS[0];
  }

  function currentNetwork() {
    return state.networks.find((n) => n.id === state.connectedId) || null;
  }

  function themeLabel(theme = state.theme) {
    return t(`theme.${theme}`);
  }

  function languageLabel(lang = state.lang) {
    return lang === "zh" ? t("language.currentZh") : t("language.currentEn");
  }

  function wallpaperLabel(id = state.wallpaper) {
    return t(`wallpaper.${id}`);
  }

  function gpuPerCore() {
    return GPU_CORES.every((core) => core.available !== false);
  }

  function npuPerCore() {
    return NPU_CORES.every((core) => core.available !== false);
  }

  function maxTempLimit() {
    return TEMP_ZONES.length
      ? Math.max(...TEMP_ZONES.map((zone) => zone.limit))
      : null;
  }

  function cpuSub() {
    const base = t("hardware.coreCount", { n: CPU_CORES.length });
    return SYSTEM.cpuMaxFreq ? `${base} · ${SYSTEM.cpuMaxFreq}` : base;
  }

  function gpuSub() {
    const name = SYSTEM.gpuName || "GPU";
    return SYSTEM.gpuFreq ? `${name} · ${SYSTEM.gpuFreq}` : name;
  }

  function npuSub() {
    const name = SYSTEM.npuName || "NPU";
    return SYSTEM.npuDesc ? `${name} · ${SYSTEM.npuDesc}` : name;
  }

  function parseParams() {
    const p = new URLSearchParams(window.location.search);
    if (PRESETS[p.get("preset")]) state.preset = p.get("preset");
    state.mouse = p.get("mouse") !== "0";
    state.rotation = isPortrait() ? 0 : 90;
    state.savedRotation = state.rotation;
    const savedRotation = Number.parseInt(p.get("rotation"), 10);
    if ([0, 90, 180, 270].includes(savedRotation)) state.savedRotation = savedRotation;
    state.compactHome = isCompact() && p.get("cpage") !== "1";
    state.lang = p.get("lang") === "en" ? "en" : "zh";
    state.theme = p.get("theme") === "light" ? "light" : "dark";
    state.networkBackend = p.get("backend") === "none" ? "none" : "nm";
    state.backlight = p.get("backlight") !== "off";
    const wp = WALLPAPERS.find((w) => w.id === p.get("wallpaper"));
    state.wallpaper = wp ? wp.id : "tide";
    const validPages = NAV.map((n) => n.id);
    state.page = validPages.includes(p.get("page")) ? p.get("page") : "display";
    const detail = p.get("detail");
    if (["cpu", "gpu", "npu", "temp", "storage"].includes(detail)) {
      state.detail = detail;
      state.page = "hardware";
      state.appOpen = true;
      state.compactHome = false;
    }
    state.netTab = p.get("nettab") === "wired" ? "wired" : "wifi";
    state.appOpen = p.get("state") !== "desktop";
    state.running = true;
    state.castEnabled = p.get("cast") === "1";
    state.dockStress = p.get("dock") === "12";
    state.forceControls = p.get("controls") === "on";
    state.solo = p.get("solo") === "1" || p.get("chrome") === "0";
    const brightness = Number.parseInt(p.get("brightness"), 10);
    if (Number.isFinite(brightness)) state.brightness = clamp(brightness, 5, 100);
    state.hw.swapEnabled = p.get("swap") !== "off";
    state.hw.swapTotal = state.hw.swapEnabled ? 4.0 : 0;
    state.hw.swapUsed = state.hw.swapEnabled ? 1.2 : 0;
    if (state.networkBackend === "none" && state.page === "network") state.page = "display";
    const modal = p.get("modal");
    if (modal === "wifi" || modal === "forget") {
      state.appOpen = true;
      state.page = "network";
      state.networkBackend = "nm";
      const net = state.networks.find((n) => n.id === "studio") || state.networks[0];
      state.modal = { type: modal === "forget" ? "forget" : "connect", id: net.id };
      if (modal === "forget") state.connectedId = net.id;
    }
  }

  function applyChrome() {
    el.screen.dataset.theme = state.theme;
    el.screen.dataset.lang = state.lang;
    el.screen.dataset.view = state.appOpen ? "app" : "desktop";
    el.screen.dataset.preset = state.preset;
    el.screen.dataset.mode = preset().mode;
    el.screen.dataset.orientation = preset().orientation || "landscape";
    el.screen.dataset.mouse = state.mouse ? "1" : "0";
    el.screen.classList.toggle("force-controls", state.forceControls);
    el.screen.dataset.wallpaperTone = currentWallpaper().tone;
    document.documentElement.lang = state.lang === "zh" ? "zh-CN" : "en";
    document.body.classList.toggle("solo", state.solo);
    el.screen.style.setProperty("--wallpaper-image", `url("${currentWallpaper().file}")`);
  }

  function syncURL() {
    const p = new URLSearchParams();
    if (state.preset !== "small") p.set("preset", state.preset);
    if (!state.mouse) p.set("mouse", "0");
    if (isCompact() && !state.compactHome) p.set("cpage", "1");
    p.set("lang", state.lang);
    p.set("theme", state.theme);
    p.set("page", state.page);
    p.set("backend", state.networkBackend);
    p.set("backlight", state.backlight ? "on" : "off");
    if (state.brightness !== 65) p.set("brightness", String(state.brightness));
    if (!state.hw.swapEnabled) p.set("swap", "off");
    if (state.wallpaper !== "tide") p.set("wallpaper", state.wallpaper);
    if (state.savedRotation !== state.rotation) p.set("rotation", String(state.savedRotation));
    if (state.page === "hardware" && state.detail) p.set("detail", state.detail);
    if (state.netTab === "wired") p.set("nettab", "wired");
    if (!state.appOpen) p.set("state", "desktop");
    if (state.dockStress) p.set("dock", "12");
    if (state.castEnabled) p.set("cast", "1");
    if (state.forceControls) p.set("controls", "on");
    if (state.solo) p.set("solo", "1");
    if (state.modal && state.modal.type === "connect") p.set("modal", "wifi");
    if (state.modal && state.modal.type === "forget") p.set("modal", "forget");
    try {
      const url = new URL(window.location.href);
      url.search = p.toString();
      window.history.replaceState(null, "", url);
      const solo = new URL(url);
      solo.searchParams.set("solo", "1");
      if (el.soloLink) el.soloLink.href = solo.href;
    } catch (err) {
      /* file previews can reject history updates; the UI still works. */
    }
    const pageTitle = isCompact() && state.compactHome
      ? t("nav.title")
      : t(`nav.${state.page}`);
    document.title = `ldesk · ${pageTitle} · ${state.lang}`;
  }

  function showToast(message) {
    window.clearTimeout(toastTimer);
    el.toast.textContent = message;
    el.toast.classList.add("is-visible");
    toastTimer = window.setTimeout(() => el.toast.classList.remove("is-visible"), 1900);
  }

  function updatePanel() {
    document.querySelectorAll("[data-control]").forEach((group) => {
      const control = group.dataset.control;
      let value;
      switch (control) {
        case "lang": value = state.lang; break;
        case "theme": value = state.theme; break;
        case "page": value = state.page; break;
        case "view": value = state.appOpen ? "app" : "desktop"; break;
        case "network": value = state.networkBackend; break;
        case "backlight": value = state.backlight ? "on" : "off"; break;
        case "swap": value = state.hw.swapEnabled ? "on" : "off"; break;
        case "dock": value = state.dockStress ? "12" : "3"; break;
        case "controls": value = state.forceControls ? "on" : "hover"; break;
        case "mouse": value = state.mouse ? "mouse" : "touch"; break;
        default: value = "";
      }
      group.querySelectorAll("button").forEach((btn) => {
        btn.classList.toggle("is-active", btn.dataset.value === String(value));
        if (control === "page" && btn.dataset.value === "network") {
          btn.disabled = state.networkBackend === "none";
        }
      });
    });
    const mouse = document.getElementById("mouseToggle");
    if (mouse) mouse.checked = state.mouse;
  }

  // ---------------------------------------------------------------------------
  // Static chrome
  // ---------------------------------------------------------------------------

  function visibleNav() {
    return NAV.filter((item) => item.id !== "network" || state.networkBackend !== "none");
  }

  function renderSidebar() {
    const navItems = visibleNav().map((item) => `
      <button type="button" class="nav-item" data-page="${item.id}"
        aria-current="${state.page === item.id ? "page" : "false"}">
        ${icon(item.icon, 18)}
        <span>${t(`nav.${item.id}`)}</span>
      </button>`).join("");

    el.sidebar.innerHTML = `
      <div class="sidebar-head">
        <div class="wordmark">${MARK}<span>ldesk</span></div>
        <div class="sidebar-title">
          <h1>${t("nav.title")}</h1>
          <button type="button" class="app-info" data-action="app-about"
                  aria-label="${esc(t("appAbout.title"))}">i</button>
        </div>
      </div>
      <nav class="nav" aria-label="${esc(t("nav.title"))}">${navItems}</nav>`;
  }

  function renderHeader() {
    const compact = isCompact();
    const home = compact && state.compactHome;
    el.compactBack.classList.toggle("is-visible", compact && !home);
    if (home) {
      el.title.textContent = t("nav.title");
      el.subtitle.textContent = t("compact.choose");
      el.meta.textContent = "";
      return;
    }
    if (state.page === "hardware" && state.detail) {
      const detail = state.detail;
      const counts = {
        cpu: CPU_CORES.length,
        gpu: GPU_CORES.length,
        npu: NPU_CORES.length,
        temp: TEMP_ZONES.length,
        storage: STORAGE_DEVICES.length,
      };
      el.title.textContent = t(`hardware.detail.${detail}.title`);
      if (detail === "cpu") {
        el.subtitle.textContent = `${t("hardware.coreCount", { n: CPU_CORES.length })} · ${t("hardware.perCore")}`;
        el.meta.textContent = t("hardware.meta.cpu", { n: CPU_CORES.length });
      } else if (detail === "gpu") {
        el.subtitle.textContent = `${SYSTEM.gpuName || "GPU"} · ${gpuPerCore() ? t("hardware.perCore") : t("hardware.totalUsage")}`;
        el.meta.textContent = gpuPerCore()
          ? t("hardware.meta.gpu", { n: GPU_CORES.length })
          : t("hardware.totalUsage");
      } else if (detail === "npu") {
        el.subtitle.textContent = `${SYSTEM.npuName || "NPU"} · ${npuPerCore() ? t("hardware.perCore") : t("hardware.totalUsage")}`;
        el.meta.textContent = npuPerCore()
          ? t("hardware.meta.npu", { n: NPU_CORES.length })
          : t("hardware.totalUsage");
      } else {
        el.subtitle.textContent = t(`hardware.detail.${detail}.sub`);
        el.meta.textContent = t(`hardware.meta.${detail}`, { n: counts[detail] });
      }
      return;
    }
    el.title.textContent = t(`nav.${state.page}`);
    const subKey = state.page === "display" && !state.backlight
      ? "page.display.subNoBacklight"
      : `page.${state.page}.sub`;
    el.subtitle.textContent = t(subKey);
    el.meta.innerHTML = state.page === "about"
      ? esc(SYSTEM.arch)
      : t(`meta.${state.page}`, { n: WALLPAPERS.length });
  }

  function setPage(page, animate = true) {
    if (page === "network" && state.networkBackend === "none") page = "display";
    state.page = page;
    state.detail = null;
    state.compactHome = false;
    state.netMenu = false;
    renderSidebar();
    renderHeader();
    renderPage(animate);
    if (animate) el.pageScroll.scrollTop = 0;
    syncURL();
  }

  function renderAll(animate = false) {
    if (state.page === "network" && state.networkBackend === "none") state.page = "display";
    applyChrome();
    renderSidebar();
    renderHeader();
    renderPage(animate);
    renderDesktop();
    updatePanel();
    syncURL();
  }

  // ---------------------------------------------------------------------------
  // Page rendering
  // ---------------------------------------------------------------------------

  function renderCompactHome() {
    const items = visibleNav().map((item) => `
      <button type="button" class="compact-home-item" data-page="${item.id}">
        <span class="compact-home-icon">${icon(item.icon, 22)}</span>
        <span class="compact-home-copy">
          <strong>${t(`nav.${item.id}`)}</strong>
          <small>${t(`page.${item.id}.sub`)}</small>
        </span>
        <span class="compact-home-chevron">›</span>
      </button>`).join("");
    return `<div class="compact-home">${items}</div>`;
  }

  function renderPage(animate = false) {
    stopHwTimer();
    if (isCompact() && state.compactHome) {
      el.page.innerHTML = renderCompactHome();
      return;
    }
    let html = "";
    switch (state.page) {
      case "theme": html = pageTheme(); break;
      case "wallpaper": html = pageWallpaper(); break;
      case "language": html = pageLanguage(); break;
      case "hardware": html = state.detail ? pageHardwareDetail(state.detail) : pageHardware(); break;
      case "network": html = pageNetwork(); break;
      case "about": html = pageAbout(); break;
      case "debug": html = pageDebug(); break;
      default: html = pageDisplay(); break;
    }
    el.page.innerHTML = html;
    if (animate) {
      el.page.classList.remove("page-enter");
      void el.page.offsetWidth;
      el.page.classList.add("page-enter");
    }
    if (state.page === "hardware" && state.appOpen) startHwTimer();
  }

  function dataRow(key, value, suffix = "") {
    return `<div class="data-row"><span class="k">${key}</span><span class="v">${value}${suffix ? `<em>${suffix}</em>` : ""}</span></div>`;
  }

  function rotationSvg() {
    const physical = panelSize();
    const logical = logicalSize();
    const land = rotationLandscape();
    const boxW = land ? 62 : 38;
    const boxH = land ? 38 : 62;
    const boxX = land ? 98 : 110;
    const boxY = land ? 38 : 28;
    const valueY = boxY + boxH + 10;
    return `<svg viewBox="0 0 166 150" role="img" aria-label="${physical.w} × ${physical.h} panel rotated ${state.savedRotation} degrees to ${logical.w} × ${logical.h}">
      <text class="lbl" x="2" y="8">${t("display.diagramPhysical")}</text>
      <rect x="8" y="22" width="46" height="78" rx="3" fill="var(--accent-soft)" stroke="var(--accent)" stroke-width="1.2"/>
      <text class="val" x="31" y="112" text-anchor="middle">${physical.w} × ${physical.h}</text>
      <path d="M62 57 C 71 46, 78 46, 87 57" fill="none" stroke="var(--accent)" stroke-width="1.2" stroke-linecap="round"/>
      <path d="m83 55 5 3-5 3" fill="none" stroke="var(--accent)" stroke-width="1.2" stroke-linecap="round" stroke-linejoin="round"/>
      <text class="num" x="76" y="43" text-anchor="middle">${state.savedRotation}°</text>
      <text class="lbl" x="103" y="8">${t("display.diagramLogical")}</text>
      <rect x="${boxX}" y="${boxY}" width="${boxW}" height="${boxH}" rx="3" fill="var(--surface2)" stroke="var(--border)" stroke-width="1.2"/>
      <text class="val" x="${boxX + boxW / 2}" y="${valueY}" text-anchor="middle">${logical.w} × ${logical.h}</text>
    </svg>`;
  }

  function orientationCard() {
    const pending = state.savedRotation !== state.rotation;
    const buttons = [0, 90, 180, 270].map((rotation) => `
      <button type="button" class="orient-btn" data-orientation="${rotation}"
        aria-pressed="${state.savedRotation === rotation}">
        <span>${t(rotationLandscape(rotation) ? "display.landscape" : "display.portrait")}</span>
        <small>${rotation}°</small>
      </button>`).join("");
    return `<section class="card orient-card">
      <div class="section-head">
        <p class="section-label">${t("display.orientation")}</p>
        <span class="tag">${t("display.current")} ${state.rotation}°</span>
      </div>
      <p class="orient-sub">${t("display.orientationSub")}</p>
      <div class="orient-grid">${buttons}</div>
      ${pending ? `<p class="orient-pending">${t("display.pending")}</p>
        <button type="button" class="orient-apply" data-orientation-apply>${t("display.apply")}</button>` : ""}
    </section>`;
  }

  function pageDisplay() {
    const current = logicalSize(state.rotation);
    const physical = panelSize();
    const brightness = state.backlight ? `
      <section class="card bright-card">
        <div class="bright-top">
          <div class="bright-name">
            ${icon("sun", 17)}
            <div>
              <div class="bright-title">${t("display.brightness")}</div>
              <div class="bright-sub">${t("display.brightnessSub")}</div>
            </div>
          </div>
          <div class="bright-value"><span id="brightValue">${state.brightness}</span><small>%</small></div>
        </div>
        <input class="range" id="brightnessRange" type="range" min="5" max="100" step="1"
          value="${state.brightness}" style="--pct:${state.brightness}%"
          aria-label="${esc(t("display.brightness"))}">
        <div class="range-ends"><span>5</span><span>100</span></div>
      </section>` : "";

    return `<div class="stack">
      ${brightness}
      ${orientationCard()}
      <section class="card screen-card">
        <div class="section-head">
          <p class="section-label">${t("display.screenInfo")}</p>
          <span class="tag">${t("display.readonly")}</span>
        </div>
        <div class="screen-body">
          <div class="data-list">
            ${dataRow(t("display.logical"), `${current.w} × ${current.h}`)}
            ${dataRow(t("display.physical"), `${physical.w} × ${physical.h}`)}
            ${dataRow(t("display.rotation"), state.savedRotation !== state.rotation
              ? `${state.rotation}° → ${state.savedRotation}°`
              : `${state.rotation}°`, t("display.clockwise"))}
            ${dataRow(t("display.connector"), "DSI-1")}
            ${dataRow(t("display.backend"), "DRM / KMS")}
          </div>
          <div class="rotation">${rotationSvg()}</div>
        </div>
      </section>
      <p class="footnote">${t(state.backlight ? "display.note" : "display.noteNoBacklight")}</p>
    </div>`;
  }

  function themePreview(theme) {
    return `<div class="theme-preview" data-preview-theme="${theme}">
      <div class="mini-status"><i></i><i></i></div>
      <div class="mini-app">
        <div class="mini-side"><i class="mark"></i><i></i><i></i><i></i><i></i><i></i><i></i><i></i></div>
        <div class="mini-main">
          <div class="mini-title"></div>
          <div class="mini-row"></div>
          <div class="mini-row short"></div>
          <div class="mini-block"><div class="mini-slider"></div></div>
          <div class="mini-row"></div>
          <div class="mini-row short"></div>
        </div>
      </div>
      <div class="mini-dock"><i></i><i></i><i></i></div>
    </div>`;
  }

  function themeCard(theme) {
    const selected = state.theme === theme;
    return `<button type="button" class="theme-card" data-theme-choice="${theme}"
      aria-pressed="${selected}" aria-label="${esc(t(`theme.${theme}`))}">
      ${themePreview(theme)}
      <span class="theme-check">${icon("check", 12, 2)}</span>
      <span class="theme-foot">
        <span class="radio"></span>
        <span class="theme-name">${t(`theme.${theme}`)}</span>
        <span class="theme-desc">${t(`theme.${theme}Desc`)}</span>
      </span>
    </button>`;
  }

  function pageTheme() {
    return `<div class="stack">
      <div class="theme-grid">${themeCard("dark")}${themeCard("light")}</div>
      <p class="footnote">${t("theme.note")}</p>
    </div>`;
  }

  function pageWallpaper() {
    const wp = currentWallpaper();
    const items = WALLPAPERS.map((item) => `
      <button type="button" class="wall-item" data-wallpaper="${item.id}"
        aria-pressed="${item.id === state.wallpaper}">
        <span class="wall-thumb">
          <img src="${item.file}" alt="${esc(t(`wallpaper.${item.id}`))}">
          <span class="wall-check">${icon("check", 10, 2)}</span>
        </span>
        <span class="wall-name"><span>${t(`wallpaper.${item.id}`)}</span><em>5:3</em></span>
      </button>`).join("");

    return `<div class="stack">
      <div class="wall-hero">
        <img src="${wp.file}" alt="${esc(t(`wallpaper.${wp.id}`))}">
        <span class="wall-badge">${icon("image", 11)}${t("wallpaper.current")}</span>
        <div class="wall-copy">
          <strong>${t(`wallpaper.${wp.id}`)}</strong>
          <span>${wp.size} · JPG</span>
        </div>
      </div>
      <div class="section-head">
        <p class="section-label">${t("wallpaper.installed")}</p>
        <span class="tag">${t("wallpaper.count", { n: WALLPAPERS.length })}</span>
      </div>
      <div class="wall-grid">${items}</div>
      <p class="footnote">${t("wallpaper.note")}</p>
    </div>`;
  }

  function langCard(lang) {
    const selected = state.lang === lang;
    const native = lang === "zh" ? "简体中文" : "English";
    return `<button type="button" class="lang-card" data-lang-choice="${lang}"
      aria-pressed="${selected}" aria-label="${esc(native)}">
      <span class="lang-native">${native}</span>
      <span class="lang-sub">${t(`language.${lang}Sub`)}</span>
      <span class="lang-sample">${t(`language.${lang}Sample`)}</span>
      <span class="theme-check">${icon("check", 11, 2)}</span>
    </button>`;
  }

  function pageLanguage() {
    return `<div class="stack">
      <div class="lang-grid">${langCard("zh")}${langCard("en")}</div>
      <section class="card lang-info">
        ${dataRow(t("language.current"), languageLabel())}
        ${dataRow(t("language.font"), t(state.lang === "zh" ? "language.fontZh" : "language.fontEn"))}
        ${dataRow(t("language.format"), t(state.lang === "zh" ? "language.zhFormat" : "language.enFormat"))}
      </section>
      <p class="footnote">${t("language.note")}</p>
    </div>`;
  }

  function fmtGb(value) {
    if (!Number.isFinite(value)) return "—";
    return Number(value).toFixed(1).replace(/\.0$/, "");
  }

  function orDash(value) {
    return value === null || value === undefined ? "—" : value;
  }

  function barValue(value) {
    return value === null || value === undefined ? 0 : value;
  }

  function storageRow(device) {
    const pct = device.total > 0 ? clamp((device.used / device.total) * 100, 0, 100) : 0;
    const mount = device.mount || t("hardware.unmounted");
    const sub = [device.dev, mount, device.fs];
    if (device.removable) sub.push(t("hardware.removable"));
    return `<div class="storage-row">
      <span class="dev-badge">${esc(device.kind)}</span>
      <div class="storage-info">
        <div class="storage-name"><b>${esc(device.name)}</b></div>
        <div class="storage-sub">${esc(sub.join(" · "))}</div>
      </div>
      <div class="storage-usage"><b>${fmtGb(device.used)}</b> / ${fmtGb(device.total)} GB</div>
      <div class="storage-bar"><i style="width:${pct}%"></i></div>
    </div>`;
  }

  function metricCard(id, name, value, unit, sub, more, warm = false, barPct = value) {
    return `<button type="button" class="metric-card${warm ? " is-warm" : ""}"
      data-hw-detail="${id}" aria-label="${esc(`${name} ${more}`)}">
      <span class="metric-name"><span>${name}</span>
        <span class="metric-more">${more}${icon("chevronRight", 10)}</span>
      </span>
      <span class="metric-value"><span data-hw-value="${id}">${value}</span><small>${unit}</small></span>
      <span class="metric-sub">${sub}</span>
      <span class="metric-bar"><i data-hw-bar="${id}" style="width:${barPct}%"></i></span>
    </button>`;
  }

  function pageHardware() {
    const hw = state.hw;
    const limit = maxTempLimit();
    const hasTemps = TEMP_ZONES.length > 0 && hw.temp !== null && hw.temp !== undefined;
    const tempValue = hasTemps ? hw.temp : "—";
    const tempPct = hasTemps && limit ? (hw.temp / limit) * 100 : 0;
    const tempSub = limit
      ? t("hardware.tempSubValue", { v: limit })
      : t("hardware.noTempZones");

    const ramTotal = SYSTEM.ramGb;
    const swapTotal = hw.swapEnabled ? hw.swapTotal : 0;
    const swapUsed = hw.swapEnabled ? hw.swapUsed : 0;
    const poolTotal = ramTotal + swapTotal;
    const poolUsed = hw.mem + swapUsed;
    const ramPct = poolTotal > 0 ? (hw.mem / poolTotal) * 100 : 0;
    const swapPct = poolTotal > 0 ? (swapUsed / poolTotal) * 100 : 0;
    const memCached = hw.mem * 0.68;
    const memFree = Math.max(0, ramTotal - hw.mem);
    const rootfs = STORAGE_DEVICES.find((device) => device.mount === "/") || null;
    const rootfsPct = rootfs && rootfs.total > 0 ? (rootfs.used / rootfs.total) * 100 : 0;

    return `<div class="stack">
      <div class="metric-grid">
        ${metricCard("cpu", t("hardware.cpu"), orDash(hw.cpu), "%", cpuSub(), t("hardware.perCore"), false, barValue(hw.cpu))}
        ${metricCard("gpu", t("hardware.gpu"), orDash(hw.gpu), "%", gpuSub(), gpuPerCore() ? t("hardware.perCore") : t("hardware.details"), false, barValue(hw.gpu))}
        ${metricCard("npu", t("hardware.npu"), orDash(hw.npu), "%", npuSub(), npuPerCore() ? t("hardware.perCore") : t("hardware.details"), false, barValue(hw.npu))}
        ${metricCard("temp", t("hardware.temp"), tempValue, "°C", tempSub, t("hardware.sensors"), true, tempPct)}
      </div>
      <div class="hw-lower">
        <section class="card mem-card">
          <div class="mem-top">
            <span class="mem-label">${icon("memory", 14)}${t("hardware.mem")}
              <span class="mem-tag">${hw.swapEnabled ? t("hardware.memTag") : t("hardware.memTagRam")}</span>
            </span>
            <span class="mem-val"><b data-mem-pool-used>${poolUsed.toFixed(1)}</b> / <span data-mem-pool-total>${fmtGb(poolTotal)}</span> GB</span>
          </div>
          <div class="mem-stack">
            <i class="mem-ram" data-mem-ram-bar style="width:${ramPct}%"></i>
            ${hw.swapEnabled ? `<i class="mem-swap" data-mem-swap-bar style="width:${swapPct}%"></i>` : ""}
          </div>
          <div class="mem-legend">
            <span><i class="legend-dot legend-ram"></i>RAM <b data-mem-ram-used>${hw.mem.toFixed(1)}</b> / <span data-mem-ram-total>${fmtGb(ramTotal)}</span></span>
            ${hw.swapEnabled
              ? `<span><i class="legend-dot legend-swap"></i>Swap <b data-mem-swap-used>${swapUsed.toFixed(1)}</b> / <span data-mem-swap-total>${fmtGb(swapTotal)}</span></span>`
              : `<span class="is-off">${t("hardware.swapOff")}</span>`}
          </div>
          <div class="mem-sub">
            <span>${t("hardware.cached")} <b data-mem-cached>${memCached.toFixed(1)}</b> GB</span>
            <span>${t("hardware.free")} <b data-mem-free>${memFree.toFixed(1)}</b> GB</span>
          </div>
        </section>
        <section class="card storage-mini">
          <div class="storage-mini-head">
            <p class="section-label">${t("hardware.storage")}</p>
            <button type="button" class="text-btn storage-all" data-hw-detail="storage">
              ${t("hardware.allStorage")}${icon("chevronRight", 10)}
            </button>
          </div>
          ${rootfs ? `<div class="storage-root">
            <span class="dev-kind">${esc(rootfs.kind)}</span>
            <b>${esc(rootfs.name)}</b>
            <span>${fmtGb(rootfs.used)} / ${fmtGb(rootfs.total)} GB</span>
          </div>
          <div class="bar-track"><i style="width:${rootfsPct}%"></i></div>
          <div class="storage-root-sub">${esc(rootfs.dev)} · ${esc(rootfs.mount || t("hardware.unmounted"))} · ${esc(rootfs.fs)}</div>`
          : `<div class="mini-missing">${t("hardware.noStorage")}</div>`}
        </section>
      </div>
      <p class="footnote">${t("hardware.note")}</p>
    </div>`;
  }

  function detailTotal(key, value, unit, sub, barPct, label = t("hardware.total")) {
    return `<section class="card detail-total">
      <span class="section-label">${label}</span>
      <div class="detail-total-line">
        <span class="detail-total-value"><span data-hw-value="${key}">${value}</span><small>${unit}</small></span>
        <span class="detail-total-sub">${sub}</span>
      </div>
      <div class="bar-track"><i data-hw-bar="${key}" style="width:${barPct}%"></i></div>
    </section>`;
  }

  function coreRows(kind, cores) {
    const values = kind === "cpu" ? state.hw.cpuCores
      : (kind === "gpu" ? state.hw.gpuCores : state.hw.npuCores);
    const available = cores.every((core) => core.available !== false);
    return cores.map((core) => {
      const index = kind === "cpu"
        ? CPU_CORES.indexOf(core)
        : (kind === "gpu" ? GPU_CORES.indexOf(core) : NPU_CORES.indexOf(core));
      const usage = values[index] !== undefined ? values[index] : core.usage;
      if (!available) {
        return `<div class="core-row is-unavailable">
          <span class="core-name">${esc(core.label)}</span>
          <span class="core-freq">${esc(core.freq)}</span>
          <span class="core-track"><i style="width:0"></i></span>
          <span class="core-pct core-missing">—</span>
        </div>`;
      }
      return `<div class="core-row">
        <span class="core-name">${esc(core.label)}</span>
        <span class="core-freq">${esc(core.freq)}</span>
        <span class="core-track"><i data-core-bar="${kind}:${index}" style="width:${usage}%"></i></span>
        <span class="core-pct"><b data-core-value="${kind}:${index}">${usage}</b>%</span>
      </div>`;
    }).join("");
  }

  function tempRows() {
    return TEMP_ZONES.map((zone, index) => {
      const temp = state.hw.temps[index] !== undefined ? state.hw.temps[index] : zone.temp;
      const pct = clamp((temp / zone.limit) * 100, 0, 100);
      return `<div class="core-row temp-row${temp >= 75 ? " is-warm" : ""}">
        <span class="core-name">${esc(zone.label)}</span>
        <span class="core-freq">${t("hardware.limit", { v: zone.limit })}</span>
        <span class="core-track"><i data-temp-bar="${index}" style="width:${pct}%"></i></span>
        <span class="core-pct"><b data-temp-value="${index}">${temp}</b>°C</span>
      </div>`;
    }).join("");
  }

  function pageHardwareDetail(detail) {
    const hw = state.hw;
    const crumb = `<button type="button" class="crumb" data-hw-back>
      ${icon("chevronLeft", 12)}${t("hardware.detailBack")}
    </button>`;

    if (detail === "cpu") {
      const freq = SYSTEM.cpuMaxFreq ? ` · ${SYSTEM.cpuMaxFreq}` : "";
      return `<div class="stack">
        ${crumb}
        ${detailTotal("cpu", orDash(hw.cpu), "%", `${t("hardware.coresOnline", { n: CPU_CORES.length })}${freq}`, barValue(hw.cpu))}
        <section class="card detail-card cpu-grid">
          <div class="cpu-cluster">
            <div class="detail-group">${t("hardware.bigCluster")}</div>
            ${coreRows("cpu", CPU_CORES.filter((core) => core.cluster === "big"))}
          </div>
          <div class="cpu-cluster">
            <div class="detail-group">${t("hardware.littleCluster")}</div>
            ${coreRows("cpu", CPU_CORES.filter((core) => core.cluster === "little"))}
          </div>
        </section>
        <p class="footnote">${t("hardware.note")}</p>
      </div>`;
    }

    const gpuName = SYSTEM.gpuName || "GPU";
    const gpuFreq = SYSTEM.gpuFreq ? ` · ${SYSTEM.gpuFreq}` : "";
    if (detail === "gpu") {
      return `<div class="stack">
        ${crumb}
        ${detailTotal("gpu", orDash(hw.gpu), "%", `${gpuName}${gpuFreq}`, barValue(hw.gpu))}
        ${gpuPerCore() ? `<section class="card detail-card">
          <div class="detail-group">${esc(gpuName)}</div>
          ${coreRows("gpu", GPU_CORES)}
        </section>` : ""}
        <p class="footnote">${t("hardware.gpuNote")}</p>
      </div>`;
    }

    const npuName = SYSTEM.npuName || "NPU";
    const npuDesc = SYSTEM.npuDesc ? ` · ${SYSTEM.npuDesc}` : "";
    if (detail === "npu") {
      return `<div class="stack">
        ${crumb}
        ${detailTotal("npu", orDash(hw.npu), "%", `${npuName}${npuDesc}`, barValue(hw.npu))}
        ${npuPerCore() ? `<section class="card detail-card">
          <div class="detail-group">${esc(npuName)}</div>
          ${coreRows("npu", NPU_CORES)}
        </section>` : ""}
        <p class="footnote">${t("hardware.npuNote")}</p>
      </div>`;
    }

    if (detail === "temp") {
      if (!TEMP_ZONES.length) {
        return `<div class="stack">
          ${crumb}
          <section class="card detail-card">
            <div class="detail-group">${t("hardware.tempZoneLabel")}</div>
            <div class="detail-empty">${t("hardware.noTempZones")}</div>
          </section>
          <p class="footnote">${t("hardware.tempSourceNote")}</p>
        </div>`;
      }
      const limit = maxTempLimit();
      return `<div class="stack">
        ${crumb}
        ${detailTotal("temp", orDash(hw.temp), "°C", t("hardware.tempSubValue", { v: limit }), limit && hw.temp !== null ? (hw.temp / limit) * 100 : 0, t("hardware.maxTemp"))}
        <section class="card detail-card temp-grid">
          <div class="detail-group temp-group">${t("hardware.tempZoneLabel")}</div>
          ${tempRows()}
        </section>
        <p class="footnote">${t("hardware.tempSourceNote")}</p>
      </div>`;
    }

    return `<div class="stack">
      ${crumb}
      <section class="card storage-card">
        ${STORAGE_DEVICES.length
          ? STORAGE_DEVICES.map(storageRow).join("")
          : `<div class="detail-empty">${t("hardware.noStorage")}</div>`}
      </section>
      <p class="footnote">${t("hardware.storageNote")}</p>
    </div>`;
  }

  function aboutCell(label, value) {
    return `<div class="about-cell"><span class="k">${label}</span><span class="v">${esc(value)}</span></div>`;
  }

  function castUrl() {
    const ip = state.netTab === "wired" ? WIRED_INFO.ip : WIFI_INFO.ip;
    return `http://${ip}:${state.castPort}/`;
  }

  function pageDebug() {
    const on = state.castEnabled;
    return `<div class="stack">
      <section class="card cast-card">
        <div class="section-head">
          <p class="section-label">${t("cast.title")}</p>
          <span class="meta">MJPEG · HTTP</span>
        </div>
        <p class="cast-desc">${t("cast.desc")}</p>
        <div class="cast-status${on ? " is-on" : ""}">
          <span class="cast-dot"></span>
          <div class="cast-status-copy">
            <strong>${t(on ? "cast.running" : "cast.stopped")}</strong>
            <small>${on ? castUrl() : t("cast.offHint")}</small>
          </div>
          <button type="button" class="btn${on ? " is-secondary" : ""}"
                  data-action="cast-toggle">${t(on ? "cast.stop" : "cast.start")}</button>
        </div>
      </section>
      <section class="card">
        <div class="data-list">
          <div class="data-row"><span class="k">${t("cast.service")}</span><span class="v">ldesk-cast</span></div>
          <div class="data-row"><span class="k">${t("cast.protocol")}</span><span class="v">MJPEG / HTTP</span></div>
          <div class="data-row"><span class="k">${t("cast.port")}</span><span class="v">${state.castPort}</span></div>
        </div>
      </section>
    </div>`;
  }

  function pageAbout() {
    return `<div class="stack">
      <section class="card about-merged">
        <div class="about-hero">
          <span class="about-mark">${MARK}</span>
          <div>
            <div class="about-name">ldesk</div>
            <div class="about-tag">${t("about.tagline")}</div>
          </div>
          <div class="about-version">
            <b>v${t("about.versionValue")}</b>
            <span>${t("about.version")}</span>
          </div>
        </div>
        <div class="about-grid about-ldesk-grid">
          ${aboutCell(t("about.abi"), t("about.abiValue"))}
          ${aboutCell(t("about.build"), t("about.buildValue"))}
          ${aboutCell(t("about.uptime"), t("about.uptimeValue"))}
          ${aboutCell(t("about.theme"), themeLabel())}
          ${aboutCell(t("about.language"), languageLabel())}
          ${aboutCell(t("about.wallpaper"), wallpaperLabel())}
        </div>
      </section>
      <section class="card about-block">
        <div class="section-head">
          <p class="section-label">${t("about.system")}</p>
        </div>
        <div class="about-grid">
          ${aboutCell(t("about.os"), SYSTEM.os)}
          ${aboutCell(t("about.kernel"), SYSTEM.kernel)}
          ${aboutCell(t("about.arch"), SYSTEM.arch)}
          ${aboutCell(t("about.soc"), SYSTEM.soc)}
          ${aboutCell(t("about.board"), SYSTEM.board)}
          ${aboutCell(t("about.ram"), `${SYSTEM.ramGb} GB`)}
        </div>
      </section>
      <div class="about-foot">
        <span>${t("about.config")} <code>${t("about.configPath")}</code></span>
        <span>${t("about.license")}</span>
      </div>
    </div>`;
  }

  // ---------------------------------------------------------------------------
  // Hardware refresh
  // ---------------------------------------------------------------------------

  function startHwTimer() {
    stopHwTimer();
    hwTimer = window.setInterval(tickHardware, 1200);
  }

  function stopHwTimer() {
    if (hwTimer !== null) {
      window.clearInterval(hwTimer);
      hwTimer = null;
    }
  }

  function jitter(value, amount, lo, hi) {
    return clamp(value + (Math.random() * 2 - 1) * amount, lo, hi);
  }

  function tickHardware() {
    if (!state.appOpen || state.page !== "hardware") return;
    const hw = state.hw;
    hw.cpuCores = hw.cpuCores.map((value, index) =>
      Math.round(jitter(value, index < 4 ? 5 : 4, index < 4 ? 6 : 2, index < 4 ? 72 : 55)));
    hw.cpu = Math.round(hw.cpuCores.reduce((sum, value) => sum + value, 0) / hw.cpuCores.length);
    hw.gpuCores = hw.gpuCores.map((value) => Math.round(jitter(value, 4, 2, 55)));
    hw.gpu = Math.round(hw.gpuCores.reduce((sum, value) => sum + value, 0) / hw.gpuCores.length);
    hw.npuCores = hw.npuCores.map((value) => Math.round(jitter(value, 3, 0, 40)));
    hw.npu = Math.round(hw.npuCores.reduce((sum, value) => sum + value, 0) / hw.npuCores.length);
    hw.temps = hw.temps.map((value, index) => {
      const limit = TEMP_ZONES[index] ? TEMP_ZONES[index].limit : 85;
      return Math.round(jitter(value, 0.9, 34, Math.min(72, limit - 8)));
    });
    hw.temp = hw.temps.length ? Math.max(...hw.temps) : null;
    hw.mem = Number(jitter(hw.mem, 0.12, 2.7, 3.7).toFixed(1));
    updateHardwareDom();
  }

  function updateHardwareDom() {
    const hw = state.hw;
    el.page.querySelectorAll("[data-hw-value]").forEach((node) => {
      const key = node.dataset.hwValue;
      const value = hw[key];
      node.textContent = value === null || value === undefined ? "—" : String(value);
    });
    el.page.querySelectorAll("[data-hw-bar]").forEach((node) => {
      const key = node.dataset.hwBar;
      const limit = maxTempLimit();
      let percent = 0;
      if (key === "temp") percent = limit && hw.temp !== null ? (hw.temp / limit) * 100 : 0;
      else if (hw[key] !== null && hw[key] !== undefined) percent = hw[key];
      node.style.width = `${clamp(percent, 0, 100)}%`;
    });
    ["cpu", "gpu", "npu"].forEach((kind) => {
      const caps = kind === "gpu" ? gpuPerCore() : (kind === "npu" ? npuPerCore() : true);
      if (!caps) return;
      hw[`${kind}Cores`].forEach((value, index) => {
        el.page.querySelectorAll(`[data-core-value="${kind}:${index}"]`).forEach((node) => {
          node.textContent = String(value);
        });
        el.page.querySelectorAll(`[data-core-bar="${kind}:${index}"]`).forEach((node) => {
          node.style.width = `${clamp(value, 0, 100)}%`;
        });
      });
    });
    hw.temps.forEach((value, index) => {
      const limit = TEMP_ZONES[index] ? TEMP_ZONES[index].limit : 85;
      el.page.querySelectorAll(`[data-temp-value="${index}"]`).forEach((node) => {
        node.textContent = String(value);
      });
      el.page.querySelectorAll(`[data-temp-bar="${index}"]`).forEach((node) => {
        node.style.width = `${clamp((value / limit) * 100, 0, 100)}%`;
      });
    });
    el.page.querySelectorAll(".temp-row").forEach((row, index) => {
      const value = hw.temps[index];
      row.classList.toggle("is-warm", value !== undefined && value >= 75);
    });

    const ramTotal = SYSTEM.ramGb;
    const swapTotal = hw.swapEnabled ? hw.swapTotal : 0;
    const swapUsed = hw.swapEnabled ? hw.swapUsed : 0;
    const poolTotal = ramTotal + swapTotal;
    const poolUsed = hw.mem + swapUsed;
    el.page.querySelectorAll("[data-mem-pool-used]").forEach((node) => { node.textContent = poolUsed.toFixed(1); });
    el.page.querySelectorAll("[data-mem-pool-total]").forEach((node) => { node.textContent = fmtGb(poolTotal); });
    el.page.querySelectorAll("[data-mem-ram-used]").forEach((node) => { node.textContent = hw.mem.toFixed(1); });
    el.page.querySelectorAll("[data-mem-ram-total]").forEach((node) => { node.textContent = fmtGb(ramTotal); });
    el.page.querySelectorAll("[data-mem-swap-used]").forEach((node) => { node.textContent = swapUsed.toFixed(1); });
    el.page.querySelectorAll("[data-mem-swap-total]").forEach((node) => { node.textContent = fmtGb(swapTotal); });
    el.page.querySelectorAll("[data-mem-cached]").forEach((node) => { node.textContent = (hw.mem * 0.68).toFixed(1); });
    el.page.querySelectorAll("[data-mem-free]").forEach((node) => { node.textContent = Math.max(0, ramTotal - hw.mem).toFixed(1); });
    const ramPct = poolTotal > 0 ? (hw.mem / poolTotal) * 100 : 0;
    const swapPct = poolTotal > 0 ? (swapUsed / poolTotal) * 100 : 0;
    el.page.querySelectorAll("[data-mem-ram-bar]").forEach((node) => { node.style.width = `${clamp(ramPct, 0, 100)}%`; });
    el.page.querySelectorAll("[data-mem-swap-bar]").forEach((node) => { node.style.width = `${clamp(swapPct, 0, 100)}%`; });
  }

  // ---------------------------------------------------------------------------
  // Network
  // ---------------------------------------------------------------------------

  function networkById(id) {
    return state.networks.find((n) => n.id === id) || null;
  }

  function netGrid(info) {
    const value = (v) => (info ? v : "—");
    return `<div class="net-grid">
      <span class="net-kv"><span>${t("network.ip")}</span><b>${value(info && info.ip)}</b></span>
      <span class="net-kv"><span>${t("network.gateway")}</span><b>${value(info && info.gateway)}</b></span>
      <span class="net-kv"><span>${t("network.dns")}</span><b>${value(info && info.dns)}</b></span>
      <span class="net-kv"><span>${t("network.mac")}</span><b>${value(info && info.mac)}</b></span>
    </div>`;
  }

  function wifiCard() {
    const net = currentNetwork();
    const connected = Boolean(net);
    const kebab = connected ? `
      <div class="kebab-wrap">
        <button type="button" class="icon-btn" data-kebab aria-label="${esc(t("network.more"))}" aria-expanded="${state.netMenu}">
          ${icon("more", 16)}
        </button>
        ${state.netMenu ? `<div class="kebab-menu" role="menu">
          <button type="button" role="menuitem" data-net-action="disconnect">${t("network.disconnect")}</button>
          <hr>
          <button type="button" class="danger" role="menuitem" data-net-action="forget">${t("network.forget")}</button>
        </div>` : ""}
      </div>` : "";

    return `<section class="card net-card">
      <div class="net-top">
        <span class="net-icon">${icon("wifi", 17)}</span>
        <div class="net-heading">
          <div class="net-title">${connected ? esc(net.ssid) : t("network.disconnected")}</div>
          <div class="net-sub">${connected
            ? t("network.wifiSub", { sec: t(net.secure ? "network.secured" : "network.open") })
            : t("network.disconnectedSub")}</div>
        </div>
        <div class="net-right">
          <span class="pill${connected ? "" : " is-off"}">${connected ? t("network.connected") : t("network.disconnected")}</span>
          ${connected ? signal(net.level) : ""}
          ${kebab}
        </div>
      </div>
      ${netGrid(connected ? WIFI_INFO : null)}
    </section>`;
  }

  function netRow(net) {
    return `<div class="net-row">
      <span class="sig-wrap">${signal(net.level)}</span>
      <div class="net-info">
        <div class="ssid">${esc(net.ssid)}${net.secure ? `<span class="lock">${icon("lock", 10, 1.8)}</span>` : ""}</div>
        <div class="sec">${t(net.secure ? "network.secured" : "network.open")}</div>
      </div>
      <button type="button" class="text-btn row-action" data-connect="${net.id}">${t("network.connect")}</button>
    </div>`;
  }

  function scanButton() {
    return `<button type="button" class="text-btn scan-btn${state.scanning ? " is-loading" : ""}" data-scan>
      ${icon("refresh", 12)}${state.scanning ? t("network.scanning") : t("network.scan")}
    </button>`;
  }

  function wifiPage() {
    const current = currentNetwork();
    const available = state.networks.filter((n) => !current || n.id !== current.id);
    const list = available.length
      ? `<div class="net-list">${available.map(netRow).join("")}</div>`
      : `<p class="footnote">${t("network.empty")}</p>`;
    return `${wifiCard()}
      <div class="net-section-head">
        <p class="section-label">${t("network.available")}</p>
        ${scanButton()}
      </div>
      ${list}`;
  }

  function wiredPage() {
    const on = state.wiredConnected;
    const info = on ? WIRED_INFO : null;
    return `<section class="card net-card">
      <div class="net-top">
        <span class="net-icon">${icon("plug", 17)}</span>
        <div class="net-heading">
          <div class="net-title">${t("network.wiredTitle")}</div>
          <div class="net-sub">${on ? t("network.wiredSub") : t("network.wiredOff")}</div>
        </div>
        <div class="net-right">
          <span class="pill${on ? "" : " is-off"}">${on ? t("network.connected") : t("network.disconnected")}</span>
        </div>
      </div>
      ${netGrid(info)}
      <div class="wired-actions">
        <button type="button" class="btn${on ? " is-secondary" : ""}" data-wired-toggle>
          ${on ? t("network.disconnect") : t("network.connect")}
        </button>
      </div>
    </section>`;
  }

  function pageNetwork() {
    const wifiTab = state.netTab === "wifi";
    return `<div class="stack">
      <div class="net-tabs" role="tablist">
        <button type="button" class="net-tab" role="tab" data-net-tab="wifi"
          aria-selected="${wifiTab}">${t("network.wifi")}</button>
        <button type="button" class="net-tab" role="tab" data-net-tab="wired"
          aria-selected="${!wifiTab}">${t("network.wired")}</button>
      </div>
      ${wifiTab ? wifiPage() : wiredPage()}
      <p class="footnote">${t("network.note")}</p>
    </div>`;
  }

  // ---------------------------------------------------------------------------
  // Modal + on-screen keyboard
  // ---------------------------------------------------------------------------

  function openConnectModal(net) {
    state.netMenu = false;
    renderPage(false);
    state.modal = { type: "connect", id: net.id };
    state.password = "";
    state.showPassword = false;
    state.kbLayer = "abc";
    state.kbShift = false;
    state.modalError = "";
    state.modalLoading = false;
    renderModal();
    syncURL();
    focusPassword();
  }

  function openForgetModal(net) {
    state.netMenu = false;
    renderPage(false);
    state.modal = { type: "forget", id: net.id };
    state.modalError = "";
    state.modalLoading = false;
    renderModal();
    syncURL();
  }

  function closeModal() {
    if (state.modalLoading) return;
    state.modal = null;
    state.password = "";
    state.modalError = "";
    state.kbLayer = "abc";
    state.kbShift = false;
    el.modalRoot.classList.remove("is-open");
    el.modalRoot.innerHTML = "";
    syncURL();
  }

  function focusPassword() {
    window.requestAnimationFrame(() => {
      const field = document.getElementById("wifiPassword");
      if (field) {
        field.focus();
        field.setSelectionRange(field.value.length, field.value.length);
      }
    });
  }

  function kbKey(key, label, extra = "") {
    return `<button type="button" class="kb-key ${extra}" data-key="${esc(key)}">${label || esc(key)}</button>`;
  }

  function keyboardHtml() {
    const letters = (word) => [...word].map((k) => kbKey(state.kbShift ? k.toUpperCase() : k)).join("");
    let rows;
    if (state.kbLayer === "abc") {
      rows = [
        [..."qwertyuiop"].map((k) => kbKey(state.kbShift ? k.toUpperCase() : k)).join(""),
        [..."asdfghjkl"].map((k) => kbKey(state.kbShift ? k.toUpperCase() : k)).join(""),
        `<button type="button" class="kb-key${state.kbShift ? " is-active" : ""}" data-kb-shift aria-label="shift">${icon("shift", 14)}</button>`
          + letters("zxcvbnm")
          + `<button type="button" class="kb-key" data-kb-backspace aria-label="backspace">${icon("backspace", 14)}</button>`,
        `<button type="button" class="kb-key is-wide" data-kb-layer>?123</button>`
          + `<button type="button" class="kb-key is-space" data-key=" ">space</button>`
          + kbKey(".", ".")
          + kbKey("@", "@")
          + kbKey("-", "-"),
      ];
    } else {
      rows = [
        [..."1234567890"].map((k) => kbKey(k)).join(""),
        [..."@#$%&*()-"].map((k) => kbKey(k)).join(""),
        [..."_=+[]{}/:;"].map((k) => kbKey(k)).join(""),
        `<button type="button" class="kb-key is-wide" data-kb-layer>ABC</button>`
          + `<button type="button" class="kb-key is-space" data-key=" ">space</button>`
          + kbKey(".", ".")
          + kbKey(",", ",")
          + kbKey("?", "?"),
      ];
    }
    return `<div class="keyboard">${rows.map((row) => `<div class="kb-row">${row}</div>`).join("")}</div>`;
  }

  function renderAppAbout() {
    el.modalRoot.innerHTML = `
      <div class="scrim" data-modal-close></div>
      <section class="sheet" role="dialog" aria-modal="true" aria-labelledby="appAboutTitle">
        <div class="sheet-head">
          <div>
            <h3 class="sheet-title" id="appAboutTitle">${t("appAbout.title")}</h3>
          </div>
          <button type="button" class="sheet-close" data-modal-close aria-label="${t("appAbout.close")}">×</button>
        </div>
        <div class="about-app">
          <strong>${t("nav.title")}</strong>
          <span>v${t("about.versionValue")}</span>
        </div>
        <div class="sheet-actions">
          <button type="button" class="btn" data-modal-close>${t("appAbout.close")}</button>
        </div>
      </section>`;
    void el.modalRoot.offsetWidth;
    el.modalRoot.classList.add("is-open");
  }

  function openAppAbout() {
    state.modal = null;
    state.appAbout = true;
    renderAppAbout();
  }

  function closeAppAbout() {
    state.appAbout = false;
    el.modalRoot.classList.remove("is-open");
    el.modalRoot.innerHTML = "";
  }

  function renderModal() {
    if (state.appAbout) {
      renderAppAbout();
      return;
    }
    if (!state.modal) {
      el.modalRoot.classList.remove("is-open");
      el.modalRoot.innerHTML = "";
      return;
    }
    const net = networkById(state.modal.id);
    if (!net) {
      state.modal = null;
      el.modalRoot.classList.remove("is-open");
      el.modalRoot.innerHTML = "";
      return;
    }

    let sheet = "";
    if (state.modal.type === "forget") {
      sheet = `<section class="sheet is-confirm" role="dialog" aria-modal="true" aria-labelledby="sheetTitle">
        <div class="sheet-head">
          <div>
            <h3 class="sheet-title" id="sheetTitle">${t("network.forgetTitle")}</h3>
            <p class="sheet-sub">${esc(net.ssid)}</p>
          </div>
          <button type="button" class="sheet-close" data-modal-close aria-label="${esc(t("network.cancel"))}">×</button>
        </div>
        <p class="confirm-copy">${t("network.forgetBody", { ssid: esc(net.ssid) })}</p>
        <div class="sheet-actions">
          <button type="button" class="btn is-secondary" data-modal-close>${t("network.cancel")}</button>
          <button type="button" class="btn is-danger" data-modal-forget>${t("network.forgetConfirm")}</button>
        </div>
      </section>`;
    } else {
      const error = state.modalError ? `<p class="error-text">${t("network.errorShort")}</p>` : "";
      const action = state.modalLoading
        ? `<span class="spinner"></span>${t("network.joining")}`
        : t("network.join");
      sheet = `<section class="sheet" role="dialog" aria-modal="true" aria-labelledby="sheetTitle">
        <div class="sheet-head">
          <div>
            <h3 class="sheet-title" id="sheetTitle">${t("network.modalTitle", { ssid: esc(net.ssid) })}</h3>
            <p class="sheet-sub">${t("network.modalSub")}</p>
          </div>
          <button type="button" class="sheet-close" data-modal-close aria-label="${esc(t("network.cancel"))}">×</button>
        </div>
        <div class="field-wrap${state.modalError ? " is-error" : ""}">
          <input class="field" id="wifiPassword" type="${state.showPassword ? "text" : "password"}"
            value="${esc(state.password)}" placeholder="${esc(t("network.passwordPlaceholder"))}"
            maxlength="63" autocomplete="off" autocapitalize="off" spellcheck="false"
            aria-label="${esc(t("network.password"))}">
          <button type="button" class="field-eye" data-eye aria-label="${state.showPassword ? "hide" : "show"}">
            ${icon(state.showPassword ? "eyeOff" : "eye", 15)}
          </button>
        </div>
        ${error}
        ${keyboardHtml()}
        <div class="sheet-actions">
          <button type="button" class="btn is-secondary" data-modal-close>${t("network.cancel")}</button>
          <button type="button" class="btn" data-modal-connect${state.modalLoading ? " disabled" : ""}>${action}</button>
        </div>
      </section>`;
    }

    el.modalRoot.innerHTML = `<div class="scrim" data-modal-close></div>${sheet}`;
    void el.modalRoot.offsetWidth;
    el.modalRoot.classList.add("is-open");
  }

  function onKeyboardKey(key) {
    if (state.modalLoading) return;
    if (key === "backspace") {
      state.password = state.password.slice(0, -1);
    } else if (key === "shift") {
      state.kbShift = !state.kbShift;
    } else if (key === "layer") {
      state.kbLayer = state.kbLayer === "abc" ? "sym" : "abc";
      state.kbShift = false;
    } else if (key === " ") {
      state.password += " ";
    } else {
      state.password += state.kbShift ? key.toUpperCase() : key;
      state.kbShift = false;
    }
    state.password = state.password.slice(0, 63);
    state.modalError = "";
    renderModal();
    focusPassword();
  }

  function submitConnect() {
    const net = state.modal && networkById(state.modal.id);
    if (!net) return;
    if (net.secure && state.password.length < 8) {
      state.modalError = t("network.errorShort");
      renderModal();
      focusPassword();
      return;
    }
    state.modalLoading = true;
    renderModal();
    connectTimer = window.setTimeout(() => {
      state.modalLoading = false;
      state.modal = null;
      state.password = "";
      state.connectedId = net.id;
      state.netMenu = false;
      el.modalRoot.classList.remove("is-open");
      el.modalRoot.innerHTML = "";
      renderAll();
      showToast(t("network.connectedTo", { ssid: net.ssid }));
    }, 900);
  }

  function submitForget() {
    const net = state.modal && networkById(state.modal.id);
    if (!net) return;
    state.connectedId = null;
    state.netMenu = false;
    state.modal = null;
    el.modalRoot.classList.remove("is-open");
    el.modalRoot.innerHTML = "";
    renderAll();
    showToast(t("network.forgotten", { ssid: net.ssid }));
  }

  function connectNetwork(net) {
    if (net.secure) {
      openConnectModal(net);
      return;
    }
    state.connectedId = net.id;
    state.netMenu = false;
    renderAll();
    showToast(t("network.connectedTo", { ssid: net.ssid }));
  }

  function disconnectWifi() {
    const net = currentNetwork();
    if (!net) return;
    state.connectedId = null;
    state.netMenu = false;
    renderAll();
    showToast(t("network.disconnectedToast", { ssid: net.ssid }));
  }

  function scanNetworks() {
    if (state.scanning) return;
    state.scanning = true;
    renderPage();
    scanTimer = window.setTimeout(() => {
      state.scanning = false;
      const known = state.networks.some((n) => n.id === "lab");
      if (!known) {
        state.networks.push({ id: "lab", ssid: "Lab-5G", secure: true, level: 3 });
        showToast(t("network.scanDone"));
      } else {
        showToast(t("network.scanNone"));
      }
      if (state.page === "network") renderPage();
    }, 1100);
  }

  // ---------------------------------------------------------------------------
  // Desktop and dock
  // ---------------------------------------------------------------------------

  function dockMetrics(count) {
    const p = preset();
    const W = p.w;
    const H = p.h;
    const compact = isCompact();
    const iconSize = compact ? Math.max(44, Math.round(W * 0.07))
                             : Math.round(W * 0.045);
    const gap = Math.round(W * (compact ? 0.015 : 0.012));
    const pad = Math.round(W * (compact ? 0.015 : 0.012));
    const height = Math.round(H * (compact ? 0.167 : 0.13));
    const bottom = Math.round(H * 0.025);
    const bubbleGap = Math.round(H * 0.015);
    const content = pad * 2 + count * iconSize + Math.max(0, count - 1) * gap;
    const minWidth = Math.round(W * (compact ? 0.42 : 0.30));
    const maxWidth = Math.round(W * (compact ? 0.78 : 0.50));
    const width = Math.min(maxWidth, Math.max(minWidth, content));
    return {
      W, H, iconSize, gap, pad, height, bottom, bubbleGap,
      content, minWidth, maxWidth, width, compact,
    };
  }

  function dockApps() {
    const apps = [
      { id: "filemgr", icon: "icons/filemgr.png", label: t("desktop.files"), running: false },
      { id: "terminal", icon: "icons/terminal.png", label: t("desktop.terminal"), running: false },
      { id: "settings", icon: "icons/settings.png", label: t("desktop.settings"), running: state.running },
    ];
    if (state.dockStress) {
      EXTRA_APPS.forEach((app) => apps.push({
        id: app.id, icon: null, label: app.id, running: false,
        letter: app.letter, a: app.a, b: app.b,
      }));
    }
    return apps;
  }

  function dockBubbleX(metrics, apps) {
    const index = apps.findIndex((app) => app.id === state.dockCloseId);
    if (index < 0) return -100;
    const base = metrics.content > metrics.width
      ? metrics.pad + index * (metrics.iconSize + metrics.gap) + metrics.iconSize / 2 - state.dockScroll
      : (metrics.width - metrics.content) / 2 + metrics.pad + index * (metrics.iconSize + metrics.gap) + metrics.iconSize / 2;
    return clamp(base, 18, metrics.width - 18);
  }

  function updateMetrics() {
    const p = preset();
    const tokens = {
      small: { font: 20, btn: 48, side: 0 },
      smallPortrait: { font: 20, btn: 48, side: 0 },
      default: { font: 16, btn: 44, side: 200 },
      defaultPortrait: { font: 16, btn: 44, side: 200 },
      defaultLarge: { font: 20, btn: 48, side: 260 },
    }[state.preset];
    el.metricLine.innerHTML =
      `<strong>${p.name}</strong> · 正文 ${tokens.font}px · 主按钮 ${tokens.btn}px · 侧栏 ${tokens.side}px · ${state.mouse ? "鼠标" : "触摸"}`;
    el.sizeChip.textContent = `${p.w} × ${p.h}`;
    el.deviceName.textContent = p.name;
    el.deviceLogical.textContent = p.logical;
    el.screen.setAttribute("aria-label", `ldesk ${p.w} × ${p.h} screen`);
  }

  function layout() {
    const p = preset();
    el.screen.style.width = `${p.w}px`;
    el.screen.style.height = `${p.h}px`;
    if (state.solo) {
      el.device.style.width = `${p.w}px`;
      el.device.style.height = `${p.h}px`;
      el.screen.style.transform = "none";
      return;
    }
    const availW = Math.max(320, el.deviceWrap.clientWidth - 4);
    const availH = Math.max(320, window.innerHeight - 250);
    const scale = Math.min(1, availW / (p.w + 24), availH / (p.h + 24));
    el.device.style.width = `${(p.w + 24) * scale}px`;
    el.device.style.height = `${(p.h + 24) * scale}px`;
    el.screen.style.transform = `scale(${scale})`;
  }

  function selectPreset(name) {
    if (!PRESETS[name]) return;
    state.preset = name;
    state.rotation = isPortrait() ? 0 : 90;
    state.savedRotation = state.rotation;
    state.compactHome = isCompact();
    state.detail = null;
    renderAll(false);
    layout();
    updateMetrics();
    syncPresetButtons();
    syncURL();
  }

  function syncPresetButtons() {
    document.querySelectorAll("#presetOptions button").forEach((button) => {
      button.setAttribute("aria-pressed", String(button.dataset.preset === state.preset));
    });
  }

  function renderDesktop() {
    const apps = dockApps();
    const metrics = dockMetrics(apps.length);
    const bubbleX = dockBubbleX(metrics, apps);
    const dockLeft = (metrics.W - metrics.width) / 2;
    const bubble = state.dockCloseId
      ? `<button type="button" class="dock-close" data-dock-close
          style="left:${dockLeft + bubbleX - 16}px;bottom:${metrics.bottom + metrics.height + metrics.bubbleGap}px"
          aria-label="${esc(t("toast.closed"))}">${icon("close", 13, 2.2)}</button>`
      : "";

    const dockItems = apps.map((app) => {
      const visual = app.icon
        ? `<img src="${app.icon}" alt="">`
        : `<span class="fake-icon" style="--fake-a:${app.a};--fake-b:${app.b}">${app.letter}</span>`;
      return `<button type="button" class="dock-item${app.running ? " is-running" : ""}"
        data-app-id="${app.id}" aria-label="${esc(app.label)}">${visual}<span class="dock-dot"></span></button>`;
    }).join("");

    const desktopApps = [
      { id: "filemgr", icon: "icons/filemgr.png", label: t("desktop.files") },
      { id: "terminal", icon: "icons/terminal.png", label: t("desktop.terminal") },
      { id: "settings", icon: "icons/settings.png", label: t("desktop.settings") },
    ].map((app) => `<button type="button" class="desktop-app" data-open-app="${app.id}" aria-label="${esc(app.label)}">
      <img src="${app.icon}" alt=""><span>${app.label}</span>
    </button>`).join("");

    const desktopClock = metrics.compact ? "" : `
      <div class="desktop-clock">
        <strong>${t("desktop.time")}</strong>
        <span>${t("desktop.date")}</span>
      </div>`;

    el.desktop.innerHTML = `
      <div class="statusbar">
        <div class="status-left">
          <span class="status-time">${t("desktop.time")}</span>
          <span class="status-date">${t("desktop.date")}</span>
        </div>
        <div class="status-right">
          ${state.networkBackend === "nm"
            ? `${icon("wifi", 13)}<span>${state.connectedId ? "86%" : "—"}</span>`
            : ""}
          ${icon("power", 13)}
          <span class="status-power">${t("desktop.ac")}</span>
        </div>
      </div>
      <div class="desktop-apps">${desktopApps}</div>
      ${desktopClock}
      <div class="dock" style="--dock-w:${metrics.width}px;--dock-icon:${metrics.iconSize}px;--dock-gap:${metrics.gap}px;--dock-pad:${metrics.pad}px;--dock-h:${metrics.height}px;--dock-bottom:${metrics.bottom}px">
        <div class="dock-scroll${metrics.content > metrics.width ? " is-scrollable" : ""}">${dockItems}</div>
      </div>
      ${bubble}`;

    const scroller = el.desktop.querySelector(".dock-scroll");
    if (scroller) {
      scroller.scrollLeft = state.dockScroll;
      scroller.classList.toggle("is-scrollable", metrics.content > metrics.width);
      scroller.addEventListener("scroll", () => {
        state.dockScroll = scroller.scrollLeft;
        if (state.dockCloseId) {
          state.dockCloseId = null;
          const node = el.desktop.querySelector("[data-dock-close]");
          if (node) node.remove();
        }
      }, { passive: true });
      scroller.addEventListener("wheel", (event) => {
        if (scroller.scrollWidth > scroller.clientWidth) {
          event.preventDefault();
          scroller.scrollLeft += event.deltaY + event.deltaX;
          state.dockScroll = scroller.scrollLeft;
        }
      }, { passive: false });
    }
    bindDockLongPress();
  }

  function bindDockLongPress() {
    if (longPressTimer !== null) {
      window.clearTimeout(longPressTimer);
      longPressTimer = null;
    }
    const scroller = el.desktop.querySelector(".dock-scroll");
    el.desktop.querySelectorAll(".dock-item").forEach((button, index) => {
      if (!button.classList.contains("is-running")) return;
      button.addEventListener("pointerdown", (event) => {
        if (event.pointerType === "mouse" && event.button !== 0) return;
        const startX = event.clientX;
        const startY = event.clientY;
        if (longPressTimer !== null) window.clearTimeout(longPressTimer);

        const cancel = () => {
          if (longPressTimer !== null) {
            window.clearTimeout(longPressTimer);
            longPressTimer = null;
          }
          window.removeEventListener("pointermove", onMove);
        };
        const onMove = (moveEvent) => {
          if (Math.hypot(moveEvent.clientX - startX, moveEvent.clientY - startY) > 8) cancel();
        };
        window.addEventListener("pointermove", onMove, { passive: true });
        window.addEventListener("pointerup", cancel, { once: true });
        window.addEventListener("pointercancel", cancel, { once: true });

        longPressTimer = window.setTimeout(() => {
          longPressTimer = null;
          window.removeEventListener("pointermove", onMove);
          if (state.appOpen) return;
          state.dockScroll = scroller ? scroller.scrollLeft : 0;
          state.dockCloseId = button.dataset.appId;
          state.dockCloseIndex = index;
          suppressDockClick = true;
          window.setTimeout(() => { suppressDockClick = false; }, 700);
          renderDesktop();
        }, 520);
      });
    });
  }

  function animateAppIn() {
    el.app.classList.remove("is-entering");
    void el.app.offsetWidth;
    el.app.classList.add("is-entering");
  }

  // ---------------------------------------------------------------------------
  // Lifecycle
  // ---------------------------------------------------------------------------

  function openApp(id = "settings") {
    if (id !== "settings") {
      showToast(t("toast.notImplemented"));
      return;
    }
    const wasRunning = state.running;
    if (!state.running) {
      state.page = "display";
      state.detail = null;
      state.pageScrollTop = 0;
      state.compactHome = isCompact();
    }
    state.running = true;
    state.appOpen = true;
    state.dockCloseId = null;
    state.netMenu = false;
    applyChrome();
    renderAll(false);
    el.pageScroll.scrollTop = state.pageScrollTop;
    animateAppIn();
    if (wasRunning) showToast(t("toast.opened"));
  }

  function minimizeApp() {
    if (!state.appOpen) return;
    if (state.modal) closeModal();
    state.pageScrollTop = el.pageScroll.scrollTop;
    state.appOpen = false;
    state.dockCloseId = null;
    state.netMenu = false;
    stopHwTimer();
    applyChrome();
    renderDesktop();
    updatePanel();
    syncURL();
    showToast(t("toast.minimized"));
  }

  function closeApp() {
    if (!state.appOpen && !state.running) return;
    state.pageScrollTop = 0;
    state.appOpen = false;
    state.running = false;
    state.page = "display";
    state.detail = null;
    state.compactHome = isCompact();
    state.netMenu = false;
    state.dockCloseId = null;
    state.modal = null;
    state.modalLoading = false;
    state.password = "";
    stopHwTimer();
    el.modalRoot.classList.remove("is-open");
    el.modalRoot.innerHTML = "";
    applyChrome();
    renderDesktop();
    updatePanel();
    syncURL();
    showToast(t("toast.closed"));
  }

  function compactBack() {
    if (state.detail) {
      state.detail = null;
      renderHeader();
      renderPage(true);
      syncURL();
      return;
    }
    state.compactHome = true;
    renderHeader();
    renderPage(true);
    syncURL();
  }

  function backAction() {
    if (state.modal) {
      closeModal();
      return;
    }
    if (isCompact() && !state.compactHome) {
      compactBack();
      return;
    }
    if (state.page === "hardware" && state.detail) {
      closeHardwareDetail();
      return;
    }
    if (state.appOpen) closeApp();
  }

  function openHardwareDetail(detail) {
    if (!["cpu", "gpu", "npu", "temp", "storage"].includes(detail)) return;
    state.page = "hardware";
    state.detail = detail;
    state.compactHome = false;
    state.running = true;
    state.appOpen = true;
    state.dockCloseId = null;
    state.netMenu = false;
    state.pageScrollTop = 0;
    applyChrome();
    renderSidebar();
    renderHeader();
    renderPage(true);
    el.pageScroll.scrollTop = 0;
    syncURL();
  }

  function closeHardwareDetail() {
    state.detail = null;
    state.pageScrollTop = 0;
    renderHeader();
    renderPage(false);
    el.pageScroll.scrollTop = 0;
    syncURL();
  }

  function activatePage(page) {
    if (page === "network" && state.networkBackend === "none") return;
    state.page = page;
    state.detail = null;
    state.compactHome = false;
    state.running = true;
    state.appOpen = true;
    state.dockCloseId = null;
    state.netMenu = false;
    state.pageScrollTop = 0;
    renderAll(false);
    el.pageScroll.scrollTop = 0;
    animateAppIn();
  }

  // ---------------------------------------------------------------------------
  // Actions
  // ---------------------------------------------------------------------------

  function chooseTheme(theme) {
    if (state.theme === theme) return;
    state.theme = theme;
    applyChrome();
    renderAll(false);
    showToast(t("toast.theme", { name: themeLabel() }));
  }

  function chooseWallpaper(id) {
    if (state.wallpaper === id) return;
    state.wallpaper = id;
    applyChrome();
    renderAll(false);
    showToast(t("toast.wallpaper", { name: wallpaperLabel() }));
  }

  function chooseLanguage(lang) {
    if (state.lang === lang) return;
    state.lang = lang;
    renderAll(false);
    syncURL();
  }

  function setBrightness(value, persist) {
    state.brightness = clamp(value, 5, 100);
    const range = document.getElementById("brightnessRange");
    const label = document.getElementById("brightValue");
    if (range) {
      range.value = String(state.brightness);
      range.style.setProperty("--pct", `${state.brightness}%`);
    }
    if (label) label.textContent = String(state.brightness);
    if (persist) {
      syncURL();
      showToast(t("toast.brightness", { v: state.brightness }));
    }
  }

  function toggleWired() {
    state.wiredConnected = !state.wiredConnected;
    renderAll(false);
    showToast(t(state.wiredConnected ? "network.wiredConnected" : "network.wiredDisconnected"));
  }

  // ---------------------------------------------------------------------------
  // Events
  // ---------------------------------------------------------------------------

  function onSidebarClick(event) {
    if (event.target.closest("[data-action=\"app-about\"]")) {
      openAppAbout();
      return;
    }
    const button = event.target.closest("[data-page]");
    if (!button) return;
    const page = button.dataset.page;
    if (page === state.page) {
      if (page === "hardware" && state.detail) closeHardwareDetail();
      return;
    }
    setPage(page);
  }

  function onHeaderClick(event) {
    const action = event.target.closest("[data-action]");
    if (!action) return;
    if (action.dataset.action === "minimize") minimizeApp();
    else if (action.dataset.action === "close") closeApp();
  }

  function onTopRightEnter() {
    if (state.modal) return;
  }

  function onPageClick(event) {
    const target = event.target;
    const nav = target.closest("[data-page]");
    if (nav && isCompact() && state.compactHome) {
      setPage(nav.dataset.page);
      return;
    }

    if (target.closest('[data-action="cast-toggle"]')) {
      state.castEnabled = !state.castEnabled;
      renderPage(false);
      syncURL();
      showToast(t(state.castEnabled ? "cast.started" : "cast.stoppedToast"));
      return;
    }

    const hwDetail = target.closest("[data-hw-detail]");
    if (hwDetail) {
      openHardwareDetail(hwDetail.dataset.hwDetail);
      return;
    }

    if (target.closest("[data-hw-back]")) {
      closeHardwareDetail();
      return;
    }

    const orientation = target.closest("[data-orientation]");
    if (orientation) {
      state.savedRotation = Number(orientation.dataset.orientation);
      renderPage(false);
      updatePanel();
      syncURL();
      return;
    }

    if (target.closest("[data-orientation-apply]")) {
      state.rotation = state.savedRotation;
      renderPage(false);
      updatePanel();
      syncURL();
      showToast(t("display.applied"));
      return;
    }

    const themeChoice = target.closest("[data-theme-choice]");
    if (themeChoice) {
      chooseTheme(themeChoice.dataset.themeChoice);
      return;
    }

    const wallChoice = target.closest("[data-wallpaper]");
    if (wallChoice) {
      chooseWallpaper(wallChoice.dataset.wallpaper);
      return;
    }

    const langChoice = target.closest("[data-lang-choice]");
    if (langChoice) {
      chooseLanguage(langChoice.dataset.langChoice);
      return;
    }

    if (target.closest("[data-kebab]")) {
      state.netMenu = !state.netMenu;
      renderPage(false);
      return;
    }

    const netAction = target.closest("[data-net-action]");
    if (netAction) {
      if (netAction.dataset.netAction === "disconnect") disconnectWifi();
      else if (netAction.dataset.netAction === "forget") {
        const net = currentNetwork();
        if (net) openForgetModal(net);
      }
      return;
    }

    const connect = target.closest("[data-connect]");
    if (connect) {
      const net = networkById(connect.dataset.connect);
      if (net) connectNetwork(net);
      return;
    }

    if (target.closest("[data-scan]")) {
      scanNetworks();
      return;
    }

    if (target.closest("[data-net-tab]")) {
      state.netTab = target.closest("[data-net-tab]").dataset.netTab;
      state.netMenu = false;
      renderPage(false);
      syncURL();
      return;
    }

    if (target.closest("[data-wired-toggle]")) {
      toggleWired();
      return;
    }

    if (!target.closest(".kebab-wrap") && state.netMenu) {
      state.netMenu = false;
      renderPage(false);
    }
  }

  function onPageInput(event) {
    const range = event.target.closest("#brightnessRange");
    if (range) setBrightness(Number(range.value), false);
  }

  function onPageChange(event) {
    const range = event.target.closest("#brightnessRange");
    if (range) setBrightness(Number(range.value), true);
  }

  function onModalClick(event) {
    const target = event.target;

    if (target.closest("[data-modal-close]")) {
      if (state.appAbout) closeAppAbout();
      else closeModal();
      return;
    }

    if (target.closest("[data-modal-forget]")) {
      submitForget();
      return;
    }

    if (target.closest("[data-modal-connect]")) {
      submitConnect();
      return;
    }

    if (target.closest("[data-eye]")) {
      state.showPassword = !state.showPassword;
      renderModal();
      focusPassword();
      return;
    }

    if (target.closest("[data-kb-shift]")) {
      onKeyboardKey("shift");
      return;
    }

    if (target.closest("[data-kb-backspace]")) {
      onKeyboardKey("backspace");
      return;
    }

    if (target.closest("[data-kb-layer]")) {
      onKeyboardKey("layer");
      return;
    }

    const key = target.closest("[data-key]");
    if (key) onKeyboardKey(key.dataset.key);
  }

  function onModalInput(event) {
    if (event.target.id !== "wifiPassword") return;
    state.password = event.target.value;
    if (state.modalError) {
      state.modalError = "";
      const wrap = event.target.closest(".field-wrap");
      if (wrap) wrap.classList.remove("is-error");
      const err = el.modalRoot.querySelector(".error-text");
      if (err) err.remove();
    }
  }

  function onKeyDown(event) {
    if (!state.modal) return;
    if (event.key === "Escape") {
      event.preventDefault();
      closeModal();
    } else if (event.key === "Enter" && state.modal.type === "connect") {
      event.preventDefault();
      submitConnect();
    }
  }

  function onPanelClick(event) {
    const button = event.target.closest("[data-control] button");
    if (!button) return;
    const control = button.closest("[data-control]").dataset.control;
    const value = button.dataset.value;

    switch (control) {
      case "lang":
        state.lang = value;
        renderAll(false);
        syncURL();
        break;
      case "theme":
        state.theme = value;
        applyChrome();
        renderAll(false);
        break;
      case "page":
        activatePage(value);
        break;
      case "view":
        if (value === "desktop") minimizeApp();
        else openApp("settings");
        break;
      case "network":
        state.networkBackend = value;
        if (value === "none" && state.page === "network") state.page = "display";
        renderAll(false);
        break;
      case "backlight":
        state.backlight = value === "on";
        renderHeader();
        renderPage(false);
        syncURL();
        break;
      case "swap":
        state.hw.swapEnabled = value === "on";
        state.hw.swapTotal = state.hw.swapEnabled ? 4.0 : 0;
        state.hw.swapUsed = state.hw.swapEnabled ? 1.2 : 0;
        renderPage(false);
        syncURL();
        break;
      case "dock":
        state.dockStress = value === "12";
        state.dockCloseId = null;
        renderDesktop();
        syncURL();
        break;
      case "controls":
        state.forceControls = value === "on" && state.mouse;
        applyChrome();
        syncURL();
        break;
      case "mouse":
        state.mouse = value === "mouse";
        if (!state.mouse) state.forceControls = false;
        applyChrome();
        updateMetrics();
        syncURL();
        break;
      default:
        break;
    }
    updatePanel();
  }

  function onDesktopClick(event) {
    if (event.target.closest("[data-dock-close]")) {
      closeApp();
      return;
    }
    const dockItem = event.target.closest(".dock-item");
    if (dockItem) {
      if (suppressDockClick) return;
      if (state.dockCloseId) {
        state.dockCloseId = null;
        renderDesktop();
        return;
      }
      const id = dockItem.dataset.appId;
      if (id === "settings" && state.running && !state.appOpen) openApp("settings");
      else openApp(id);
      return;
    }
    if (state.dockCloseId) {
      state.dockCloseId = null;
      renderDesktop();
      return;
    }
    const desktopApp = event.target.closest("[data-open-app]");
    if (desktopApp) openApp(desktopApp.dataset.openApp);
  }

  function onScreenClick(event) {
    if (event.target.closest(".dock")) return;
    if (state.dockCloseId) {
      state.dockCloseId = null;
      renderDesktop();
    }
  }

  function onReset() {
    const url = new URL(window.location.href);
    url.search = "";
    window.location.href = url.toString();
  }

  // ---------------------------------------------------------------------------
  // Gestures
  // ---------------------------------------------------------------------------

  function gestureStart(event) {
    if (!state.appOpen) return;
    if (event.pointerType === "mouse" && event.button !== 0) return;
    if (gesture) return;
    const rect = el.screen.getBoundingClientRect();
    const x = event.clientX - rect.left;
    const y = event.clientY - rect.top;
    let mode = null;
    if (y >= rect.height - 26) mode = "home";
    else if (x <= 24) mode = "back-left";
    else if (x >= rect.width - 24) mode = "back-right";
    if (!mode) return;
    gesture = {
      mode,
      pointerId: event.pointerId,
      x0: x,
      y0: y,
      x,
      y,
      rect,
      active: false,
      progress: 0,
    };
  }

  function gestureMove(event) {
    if (!gesture || event.pointerId !== gesture.pointerId) return;
    const { rect, mode, x0, y0 } = gesture;
    gesture.x = event.clientX - rect.left;
    gesture.y = event.clientY - rect.top;
    const dx = gesture.x - x0;
    const dy = gesture.y - y0;

    if (mode === "home") {
      const rise = -dy;
      if (!gesture.active && rise > 14 && rise > Math.abs(dx)) gesture.active = true;
      if (!gesture.active) return;
      gesture.progress = clamp(rise / 96, 0, 1);
    } else {
      const inward = mode === "back-left" ? dx : -dx;
      if (!gesture.active && inward > 12 && inward > Math.abs(dy)) gesture.active = true;
      if (!gesture.active) return;
      gesture.progress = clamp(inward / 86, 0, 1);
    }
    showGestureHint(mode, gesture.progress);
  }

  function gestureEnd(event) {
    if (!gesture) return;
    if (event && event.pointerId !== gesture.pointerId) return;
    const { mode, active, progress } = gesture;
    gesture = null;
    hideGestureHint();
    if (!active) return;
    if (progress < 0.78) return;
    if (mode === "home") minimizeApp();
    else backAction();
  }

  function showGestureHint(mode, progress) {
    const label = el.gesture.querySelector(".gesture-label");
    const fill = el.gesture.querySelector(".gesture-track i");
    el.gesture.classList.toggle("is-back", mode !== "home");
    el.gesture.classList.toggle("is-back-left", mode === "back-left");
    el.gesture.classList.toggle("is-back-right", mode === "back-right");
    el.gesture.classList.add("is-active");
    if (label) label.textContent = t(mode === "home" ? "gesture.home" : "gesture.back");
    if (fill) fill.style.width = `${Math.round(progress * 100)}%`;
  }

  function hideGestureHint() {
    el.gesture.classList.remove("is-active");
  }

  function initGestures() {
    el.screen.addEventListener("pointerdown", gestureStart);
    window.addEventListener("pointermove", gestureMove, { passive: true });
    window.addEventListener("pointerup", gestureEnd);
    window.addEventListener("pointercancel", gestureEnd);
  }

  // ---------------------------------------------------------------------------
  // Boot
  // ---------------------------------------------------------------------------

  function bindStaticEvents() {
    el.sidebar.addEventListener("click", onSidebarClick);
    el.compactBack.addEventListener("click", compactBack);
    el.compactInfo.addEventListener("click", openAppAbout);
    el.topRight.addEventListener("click", onHeaderClick);
    el.topRight.addEventListener("mouseenter", onTopRightEnter);
    el.page.addEventListener("click", onPageClick);
    el.page.addEventListener("input", onPageInput);
    el.page.addEventListener("change", onPageChange);
    el.pageScroll.addEventListener("wheel", (event) => {
      if (state.dockCloseId) {
        state.dockCloseId = null;
        renderDesktop();
      }
      if (event.ctrlKey) event.preventDefault();
    }, { passive: false });
    el.modalRoot.addEventListener("click", onModalClick);
    el.modalRoot.addEventListener("input", onModalInput);
    el.desktop.addEventListener("click", onDesktopClick);
    el.screen.addEventListener("click", onScreenClick);
    document.getElementById("presetOptions").addEventListener("click", (event) => {
      const button = event.target.closest("button[data-preset]");
      if (!button) return;
      selectPreset(button.dataset.preset);
    });
    document.querySelector(".panel").addEventListener("click", onPanelClick);
    el.resetBtn.addEventListener("click", onReset);
    window.addEventListener("keydown", onKeyDown);
    let lastScreenKey = "";
    window.addEventListener("resize", () => {
      if (!el.screen.clientWidth) return;
      const key = `${el.screen.clientWidth}x${el.screen.clientHeight}`;
      if (key === lastScreenKey) return;
      lastScreenKey = key;
      renderDesktop();
      layout();
    });
  }

  function init() {
    if (el.compactInfo) el.compactInfo.innerHTML = icon("info", 24, 1.8);
    document.querySelectorAll(".win-controls button").forEach((button) => {
      const name = button.dataset.action === "minimize" ? "minus" : "close";
      button.innerHTML = icon(name, 24, 2);
    });
    parseParams();
    bindStaticEvents();
    initGestures();
    renderAll(false);
    updateMetrics();
    layout();
    syncPresetButtons();
    if (el.soloLink) {
      const solo = new URL(window.location.href);
      solo.searchParams.set("solo", "1");
      el.soloLink.href = solo.toString();
    }
  }

  init();
})();
