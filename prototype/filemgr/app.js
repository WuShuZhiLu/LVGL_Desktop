/* ldesk file manager prototype — state, rendering and interaction.
   This is a design artifact: the filesystem is fake and all data is local. */

/* Only two layout classes. The extra entries are orientation and
   resolution samples, not additional classes. */
const PRESETS = {
  smallPortrait: {
    w: 480, h: 800, mode: "compact", orientation: "portrait",
    name: "small · 480 × 800",
    logical: "small · logical 480 × 800",
  },
  small: {
    w: 800, h: 480, mode: "compact", orientation: "landscape",
    name: "small · 800 × 480",
    logical: "small · logical 800 × 480"
  },
  default: {
    w: 800, h: 600, mode: "default", orientation: "landscape",
    name: "default · 800 × 600",
    logical: "default · logical 800 × 600"
  },
  defaultPortrait: {
    w: 600, h: 800, mode: "default", orientation: "portrait",
    name: "default · 600 × 800",
    logical: "default · logical 600 × 800"
  },
  defaultLarge: {
    w: 1280, h: 800, mode: "default", orientation: "landscape",
    name: "default · 1280 × 800",
    logical: "default · logical 1280 × 800"
  }
};

const BASE_PLACES = [
  { id: "home", group: "places", path: "~", icon: "home" },
  { id: "root", group: "system", path: "/", icon: "root" }
];

/* These are not guaranteed: a minimal image may only have /home. Production
   adds them only when the directory actually exists on the device. */
const XDG_PLACES = [
  { id: "documents", group: "places", path: "~/Documents", icon: "folder" },
  { id: "pictures", group: "places", path: "~/Pictures", icon: "image" },
  { id: "downloads", group: "places", path: "~/Downloads", icon: "download" }
];

function isFixedPlace(path) {
  if (path === "~" || path === "/") return true;
  return state.xdg && XDG_PLACES.some((place) => place.path === path);
}

function favoritePlaces() {
  return state.favorites
    .filter((favorite) => !isFixedPlace(favorite.path))
    .map((favorite) => ({
      id: "fav:" + favorite.path,
      group: "favorites",
      path: favorite.path,
      icon: "star",
      label: favorite.name
    }));
}

function placesList() {
  const base = state.xdg ? BASE_PLACES.concat(XDG_PLACES) : BASE_PLACES;
  return favoritePlaces().concat(base);
}

function favoriteName(path) {
  if (path === "~") return tr("home");
  if (path === "/") return tr("root");
  const parts = path.split("/").filter(Boolean);
  return parts.length ? parts[parts.length - 1] : path;
}

function isFavorite(path) {
  return state.favorites.some((favorite) => favorite.path === path);
}

const ICONS = {
  chevronLeft: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><path d="M15 5l-7 7 7 7"/></svg>',
  chevronRight: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><path d="M9 5l7 7-7 7"/></svg>',
  menu: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round"><path d="M4 7h16M4 12h16M4 17h16"/></svg>',
  plus: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.2" stroke-linecap="round"><path d="M12 5v14M5 12h14"/></svg>',
  close: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round"><path d="M6 6l12 12M18 6L6 18"/></svg>',
  more: '<svg viewBox="0 0 24 24" fill="currentColor"><circle cx="5" cy="12" r="1.8"/><circle cx="12" cy="12" r="1.8"/><circle cx="19" cy="12" r="1.8"/></svg>',
  folder: '<svg viewBox="0 0 24 24"><path d="M3 7.5a2 2 0 0 1 2-2h4l2 2h8a2 2 0 0 1 2 2v8a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z" fill="currentColor" fill-opacity=".14" stroke="currentColor" stroke-width="1.6" stroke-linejoin="round"/></svg>',
  image: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.5" stroke-linejoin="round"><rect x="4" y="3.5" width="16" height="17" rx="2"/><circle cx="9" cy="9" r="1.6" fill="currentColor" stroke="none"/><path d="M6.5 18l4.5-5 3 3 2.2-2.4L19 18"/></svg>',
  text: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.5" stroke-linejoin="round"><rect x="4" y="3.5" width="16" height="17" rx="2"/><path d="M8 8h8M8 12h8M8 16h5" stroke-linecap="round"/></svg>',
  file: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.5" stroke-linejoin="round"><path d="M6 3.5h8l4 4v13H6z"/><path d="M14 3.5v4h4"/></svg>',
  home: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.7" stroke-linecap="round" stroke-linejoin="round"><path d="M3.5 11L12 4l8.5 7"/><path d="M5.5 10v9h13v-9"/><path d="M9.5 19v-5h5v5"/></svg>',
  download: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.7" stroke-linecap="round" stroke-linejoin="round"><path d="M12 4v11"/><path d="M8 11l4 4 4-4"/><path d="M4.5 18.5h15"/></svg>',
  drive: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.6" stroke-linejoin="round"><rect x="3" y="7" width="18" height="10" rx="2"/><circle cx="17" cy="12" r=".9" fill="currentColor" stroke="none"/><path d="M6 10.5h5"/></svg>',
  lock: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.7" stroke-linejoin="round"><rect x="5" y="10" width="14" height="10" rx="2"/><path d="M8.5 10V7.5a3.5 3.5 0 0 1 7 0V10"/></svg>',
  root: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.6" stroke-linejoin="round"><path d="M12 3.5l7 2.5v5.5c0 4.2-2.8 7.4-7 9-4.2-1.6-7-4.8-7-9V6z"/><path d="M10 9l4 6M14 9l-4 6" stroke-linecap="round"/></svg>',
  arrowUp: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><path d="M12 19V5M6 11l6-6 6 6"/></svg>',
  refresh: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.9" stroke-linecap="round" stroke-linejoin="round"><path d="M19 12a7 7 0 1 1-2.1-5"/><path d="M19 4.5V9h-4.5"/></svg>',
  folderPlus: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.6" stroke-linejoin="round"><path d="M3 7.5a2 2 0 0 1 2-2h4l2 2h8a2 2 0 0 1 2 2v8a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z"/><path d="M12 11v5M9.5 13.5h5" stroke-linecap="round"/></svg>',
  pencil: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.7" stroke-linecap="round" stroke-linejoin="round"><path d="M4 20l4.5-1 10-10a2.1 2.1 0 0 0-3-3l-10 10z"/><path d="M13.5 6.5l4 4"/></svg>',
  trash: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.7" stroke-linecap="round" stroke-linejoin="round"><path d="M4 7h16"/><path d="M9 7V4.5h6V7"/><path d="M6.5 7l.8 13h9.4l.8-13"/><path d="M10 11v5M14 11v5"/></svg>',
  copy: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.7" stroke-linejoin="round"><rect x="8" y="8" width="12" height="12" rx="2"/><path d="M16 8V4H4v12h4"/></svg>',
  filePlus: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.6" stroke-linejoin="round"><path d="M6 3.5h8l4 4v13H6z"/><path d="M14 3.5v4h4"/><path d="M12 11v6M9 14h6" stroke-linecap="round"/></svg>',
  minus: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round"><path d="M6 12h12"/></svg>',
  sort: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round"><path d="M5 7h14M5 12h10M5 17h6"/><path d="M18 15v5M15.5 17.5L18 20l2.5-2.5"/></svg>',
  eye: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.7" stroke-linejoin="round"><path d="M2.5 12s3.5-6 9.5-6 9.5 6 9.5 6-3.5 6-9.5 6-9.5-6-9.5-6z"/><circle cx="12" cy="12" r="2.6"/></svg>',
  star: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.7" stroke-linejoin="round"><path d="M12 3.5l2.6 5.3 5.9.9-4.3 4.1 1 5.8-5.2-2.7-5.2 2.7 1-5.8-4.3-4.1 5.9-.9z"/></svg>',
  starFilled: '<svg viewBox="0 0 24 24" fill="currentColor" stroke="currentColor" stroke-width="1.4" stroke-linejoin="round"><path d="M12 3.5l2.6 5.3 5.9.9-4.3 4.1 1 5.8-5.2-2.7-5.2 2.7 1-5.8-4.3-4.1 5.9-.9z"/></svg>',
  external: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"><path d="M14 4h6v6"/><path d="M20 4l-9 9"/><path d="M19 14v5a1 1 0 0 1-1 1H5a1 1 0 0 1-1-1V6a1 1 0 0 1 1-1h5"/></svg>',
  shield: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.7" stroke-linejoin="round"><path d="M12 3l7 2.5v5.8c0 4-2.8 7-7 8.7-4.2-1.7-7-4.7-7-8.7V5.5z"/><path d="M9 12l2 2 4-4" stroke-linecap="round"/></svg>',
  list: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round"><path d="M4 7h16M4 12h16M4 17h16"/></svg>',
  check: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.2" stroke-linecap="round" stroke-linejoin="round"><path d="M5 12.5l4.5 4.5L19 7.5"/></svg>',
  info: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round"><circle cx="12" cy="12" r="8.5"/><path d="M12 11v6"/><circle cx="12" cy="7.8" r="1" fill="currentColor" stroke="none"/></svg>'
};

const state = {
  preset: "small",
  mouse: true,
  theme: "dark",
  lang: "zh",
  root: false,
  rootPending: false,
  hw: false,
  xdg: false,
  favorites: [],
  cwd: "~",
  history: ["~"],
  historyIndex: 0,
  selected: null,
  hidden: false,
  overlay: null,          // places | preview | create | newfolder | newfile | rename | rootconfirm | deleteconfirm
  createKind: null,
  renameType: null,
  previewName: null,
  name: "",
  renameTarget: null,
  deleteName: null,
  error: "",
  previewMenu: false,
  listMenu: false,
  solo: false
};
window.state = state;

const screen = document.getElementById("screen");
const app = document.getElementById("app");
const overlayRoot = document.getElementById("overlayRoot");
const device = document.getElementById("device");
const deviceWrap = document.getElementById("deviceWrap");
const toastEl = document.getElementById("toast");

/* --------------------------------------------------------------- utilities */

function tr(key, vars) {
  let value = (I18N[state.lang] && I18N[state.lang][key]) || I18N.zh[key] || key;
  if (vars) {
    for (const [name, replacement] of Object.entries(vars)) {
      value = value.replaceAll("{" + name + "}", replacement);
    }
  }
  return value;
}

function escapeHTML(value) {
  return String(value)
    .replaceAll("&", "&amp;")
    .replaceAll("<", "&lt;")
    .replaceAll(">", "&gt;")
    .replaceAll('"', "&quot;");
}

function icon(name, cls) {
  return `<span class="ic ${cls || ""}">${ICONS[name] || ""}</span>`;
}

function iconButton(action, iconName, extra) {
  return `<button type="button" class="icon-btn ${extra || ""}" data-action="${action}" aria-label="${action}">${icon(iconName)}</button>`;
}

function preset() { return PRESETS[state.preset]; }
function isPointer() { return state.mouse; }
function isWide() { return !isCompact() && preset().w >= 1000; }
function isCompact() { return preset().mode === "compact"; }

function canBack() { return state.historyIndex > 0; }
function canForward() { return state.historyIndex < state.history.length - 1; }
function canUp() { return parentOf(state.cwd) !== null; }
function resetHistory(path) {
  state.history = [path];
  state.historyIndex = 0;
}

function entries() {
  const bucket = FS[state.cwd];
  if (!bucket) return [];
  return bucket.entries.filter((entry) => state.hidden || !entry.hidden);
}

function folderPathFor() {
  return state.cwd;
}

function parentOf(path) {
  if (!path || path === "~" || path === "/") return null;
  if (path.startsWith("~/")) {
    const rest = path.slice(2);
    if (!rest.includes("/")) return "~";
    return "~/" + rest.slice(0, rest.lastIndexOf("/"));
  }
  if (path.startsWith("/")) {
    const rest = path.slice(1);
    if (!rest.includes("/")) return "/";
    return "/" + rest.slice(0, rest.lastIndexOf("/"));
  }
  return null;
}

function prettyPath(path) {
  if (path === "~") return tr("home");
  if (path === "/") return tr("root");
  if (path.startsWith("~/")) {
    return tr("home") + " / " + path.slice(2).split("/").join(" / ");
  }
  return path;
}

function pathSegments(path) {
  if (path === "~") return [{ label: tr("home"), path: "~" }];
  if (path === "/") return [{ label: tr("root"), path: "/" }];
  if (path.startsWith("~/")) {
    const parts = path.slice(2).split("/");
    const segments = [{ label: tr("home"), path: "~" }];
    let current = "~";
    for (const part of parts) {
      current += "/" + part;
      segments.push({ label: part, path: current });
    }
    return segments;
  }
  const parts = path.split("/").filter(Boolean);
  const segments = [{ label: "/", path: "/" }];
  let current = "";
  for (const part of parts) {
    current += "/" + part;
    segments.push({ label: part, path: current });
  }
  return segments;
}

function isUserPath(path) {
  return path === "~" || path.startsWith("~/") || path.startsWith("/run/media/");
}

function fmtSize(bytes) {
  if (!bytes) return "—";
  if (bytes < 1024) return `${bytes} B`;
  if (bytes < 1024 * 1024) return `${(bytes / 1024).toFixed(1)} KB`;
  if (bytes < 1024 * 1024 * 1024) return `${(bytes / (1024 * 1024)).toFixed(1)} MB`;
  return `${(bytes / (1024 * 1024 * 1024)).toFixed(1)} GB`;
}

function shortDate(value) {
  if (!value) return "—";
  return value.slice(5);
}

function typeLabel(entry) {
  if (entry.type === "folder") return tr("folder");
  if (entry.type === "image") return tr("image");
  if (entry.type === "text") return tr("text");
  return tr("file");
}

function iconFor(entry) {
  if (entry.type === "folder") return "folder";
  if (entry.type === "image") return "image";
  if (entry.type === "text") return "text";
  return "file";
}

function rowMeta(entry) {
  if (entry.type === "folder") {
    const bucket = FS[entry.target];
    return bucket ? `${tr("folder")} · ${tr("items", { n: bucket.entries.length })}`
                  : tr("folder");
  }
  return `${fmtSize(entry.size)} · ${shortDate(entry.mtime)}`;
}

function toast(message) {
  toastEl.textContent = message;
  toastEl.classList.add("is-on");
  clearTimeout(toast._timer);
  toast._timer = setTimeout(() => toastEl.classList.remove("is-on"), 1800);
}

function selectedEntry() {
  const list = entries();
  return list.find((entry) => entry.name === state.selected) || null;
}

function previewEntry() {
  if (!state.previewName) return null;
  const list = entries();
  return list.find((entry) => entry.name === state.previewName) || null;
}

/* ------------------------------------------------------------------- icons */

function rootChip() {
  return state.root ? `<span class="root-chip">${icon("shield")}${tr("rootOn")}</span>` : "";
}

function placeRow(place, variant) {
  const locked = place.id === "root" && !state.root;
  const selected = !locked && state.cwd === place.path;
  const side = variant === "side";
  const label = place.label || (place.id === "root" ? tr("root")
    : place.id === "home" ? tr("home")
    : place.id === "documents" ? tr("documents")
    : place.id === "pictures" ? tr("pictures")
    : place.id === "downloads" ? tr("downloads")
    : place.id);
  const sub = place.id === "root"
    ? (locked ? tr("rootLocked") : "/")
    : place.path === "~" ? "~" : place.path.replace("~", "~");
  return `
    <button type="button" class="place-row ${side ? "side-row" : ""} ${selected ? "is-selected" : ""}"
            data-place="${escapeHTML(place.id)}" data-place-locked="${locked ? "1" : "0"}">
      <span class="place-icon">${icon(place.icon)}</span>
      <span class="place-main">
        <span class="place-name">${escapeHTML(label)}</span>
        ${side ? "" : `<span class="place-sub">${escapeHTML(sub)}</span>`}
      </span>
      ${locked ? `<span class="place-lock">${icon("lock")}</span>` : ""}
    </button>`;
}

function placesMarkup(includeGroupLabels, variant) {
  const groups = ["places", "devices", "system", "favorites"];
  let html = "";
  for (const group of groups) {
    const items = placesList().filter((place) => place.group === group);
    if (!items.length) continue;
    if (includeGroupLabels) {
      const label = group === "favorites" ? tr("favorites")
        : group === "places" ? tr("places")
        : group === "devices" ? tr("devices") : tr("system");
      html += `<div class="section-label">${label}</div>`;
    }
    html += items.map((place) => placeRow(place, variant)).join("");
  }
  return html;
}

function rootCard() {
  return `
    <button type="button" class="root-card ${state.root ? "is-on" : ""}" data-action="toggle-root">
      <span class="root-copy">
        <strong>${tr("rootMode")}</strong>
        <small>${state.root ? tr("rootModeOn") : tr("rootModeOff")}</small>
      </span>
      <span class="root-switch" aria-hidden="true"></span>
    </button>`;
}

function freeLine() {
  return `<div class="free-line"><span>${tr("free")}</span><span>854.7 GB</span></div>`;
}

/* --------------------------------------------------------------- compact UI */

function compactRows() {
  const list = entries();
  if (!list.length) {
    return `<div class="empty-state">${icon("folder")}<span>${tr("empty")}</span></div>`;
  }
  return list.map((entry, index) => {
    const selected = state.selected === entry.name;
    return `
      <button type="button" class="file-row ${selected ? "is-selected" : ""}"
              data-row="${index}" data-row-type="${entry.type}">
        <span class="row-icon ${entry.type === "folder" ? "" : "is-file"}">${icon(iconFor(entry))}</span>
        <span class="row-main">
          <span class="row-name">${escapeHTML(entry.name)}</span>
          <span class="row-meta">${escapeHTML(rowMeta(entry))}</span>
        </span>
        ${entry.type === "folder" ? `<span class="row-chev">${icon("chevronRight")}</span>` : ""}
      </button>`;
  }).join("");
}

function renderCompact() {
  const count = entries().length;
  return `
    <div class="compact-head">
      ${iconButton("back", "chevronLeft")}
      <div class="path-block">
        <div class="path-line">
          <span class="path">${escapeHTML(prettyPath(state.cwd))}</span>
          ${rootChip()}
        </div>
        <div class="path-meta">
          <span>${tr("items", { n: count })}</span>
          <span class="dot"></span>
          <span>${tr("free")} 854.7 GB</span>
        </div>
      </div>
      ${iconButton("places", "menu")}
      ${iconButton("about-app", "info")}
      ${iconButton("list-menu", "more")}
      ${isPointer() ? windowControlsMarkup() : ""}
    </div>
    <div class="list-card">
      <div class="list-scroll">${compactRows()}</div>
    </div>
    <button type="button" class="fab" data-action="new-action" aria-label="${tr("newAction")}">${icon("plus")}</button>`;
}

/* ------------------------------------------------------------------ desk UI */

function deskSidebar() {
  return `
    <aside class="sidebar">
      <div class="brand">
        <span class="wordmark">
          <svg viewBox="0 0 24 24" aria-hidden="true"><rect x="3" y="3" width="8" height="8" rx="2" fill="currentColor"/><rect x="13" y="3" width="8" height="8" rx="2" fill="none" stroke="currentColor" stroke-width="1.6"/><rect x="3" y="13" width="8" height="8" rx="2" fill="none" stroke="currentColor" stroke-width="1.6"/><rect x="13" y="13" width="8" height="8" rx="2" fill="none" stroke="currentColor" stroke-width="1.6"/></svg>
          LDESK
        </span>
        <h1>${tr("appTitle")}</h1>
      </div>
      <div class="side-scroll">${placesMarkup(true, "side")}</div>
      <div class="side-foot">${rootCard()}${freeLine()}</div>
    </aside>`;
}

function breadcrumbs() {
  return pathSegments(state.cwd).map((segment, index, list) => {
    const current = index === list.length - 1;
    const previous = list[index - 1];
    const separator = index > 0 && previous && previous.label !== "/"
      ? `<span class="crumb-sep">/</span>` : "";
    return `${separator}
      <button type="button" class="crumb ${current ? "is-current" : ""}" data-nav="${escapeHTML(segment.path)}">${escapeHTML(segment.label)}</button>`;
  }).join("");
}

function deskRows() {
  const list = entries();
  if (!list.length) {
    return `<div class="table-empty">${icon("folder")}<span>${tr("empty")}</span></div>`;
  }
  return list.map((entry, index) => {
    const selected = state.selected === entry.name;
    const typeCell = isWide()
      ? `<span class="cell-type">${typeLabel(entry)}</span>` : "";
    return `
      <button type="button" class="file-row ${selected ? "is-selected" : ""}"
              data-row="${index}" data-row-type="${entry.type}">
        <span class="cell-name">
          <span class="row-icon ${entry.type === "folder" ? "" : "is-file"}">${icon(iconFor(entry))}</span>
          <span class="name">${escapeHTML(entry.name)}</span>
        </span>
        <span class="cell-time">${escapeHTML(shortDate(entry.mtime))}</span>
        ${typeCell}
        <span class="cell-size">${entry.type === "folder" ? "—" : escapeHTML(fmtSize(entry.size))}</span>
      </button>`;
  }).join("");
}

function previewEntries() {
  return entries().filter((entry) => entry.type !== "folder");
}

function previewIndex() {
  const list = previewEntries();
  const index = list.findIndex((entry) => entry.name === state.previewName);
  return { list, index: index < 0 ? 0 : index, total: list.length };
}

function previewBody(entry) {
  if (entry.type === "image" && IMAGE_PATHS[entry.name]) {
    return `<img src="${IMAGE_PATHS[entry.name]}" alt="${escapeHTML(tr("imagePreviewAlt"))}">`;
  }
  if (entry.type === "text") {
    const text = TEXT_SAMPLES[entry.name] !== undefined ? TEXT_SAMPLES[entry.name] : "";
    if (!text) {
      return `
        <div class="preview-unsupported">
          <span class="preview-unsupported-icon">${icon("text")}</span>
          <strong>${tr("emptyFile")}</strong>
          <span class="preview-unsupported-meta">${typeLabel(entry)} · ${fmtSize(entry.size)}</span>
          <button type="button" class="btn primary" data-action="open-file">${tr("openFile")}</button>
        </div>`;
    }
    return `<pre class="preview-text">${escapeHTML(text)}</pre>`;
  }
  return `
    <div class="preview-unsupported">
      <span class="preview-unsupported-icon">${icon("file")}</span>
      <strong>${tr("cannotPreview")}</strong>
      <span class="preview-unsupported-meta">${typeLabel(entry)} · ${fmtSize(entry.size)}</span>
      <button type="button" class="btn primary" data-action="open-file">${tr("openFile")}</button>
    </div>`;
}

function previewDialogMarkup(entry) {
  const info = previewIndex();
  const index = info.index;
  const list = info.list;
  const atFirst = index <= 0;
  const atLast = index >= list.length - 1;
  return `
    <div class="modal-scrim preview-modal-scrim">
      <section class="preview-dialog" aria-label="${tr("preview")}">
        <header class="preview-dialog-head">
          <span class="preview-kind">${icon(iconFor(entry))}</span>
          <div class="preview-title-block">
            <h2>${escapeHTML(entry.name)}</h2>
            <p>${typeLabel(entry)} · ${entry.type === "folder" ? "—" : fmtSize(entry.size)} · ${escapeHTML(entry.mtime)}</p>
          </div>
          <button type="button" class="btn ghost preview-open" data-action="open-file">${tr("openFile")}</button>
          ${iconButton("preview-menu", "more")}
          ${iconButton("close-preview", "close")}
        </header>
        <div class="preview-dialog-body">${previewBody(entry)}</div>
        <footer class="preview-dialog-foot">
          <span class="preview-hint">${isCompact() ? tr("previewHintTouch") : tr("previewHintDesktop")}</span>
          <span class="preview-index">${index + 1} / ${info.total}</span>
          <div class="preview-nav">
            <button type="button" class="preview-arrow" data-action="preview-prev" ${atFirst ? "disabled" : ""} aria-label="${tr("prev")}">${icon("chevronLeft")}</button>
            <button type="button" class="preview-arrow" data-action="preview-next" ${atLast ? "disabled" : ""} aria-label="${tr("next")}">${icon("chevronRight")}</button>
          </div>
        </footer>
      </section>
    </div>`;
}

function compactPreviewMarkup(entry) {
  return `
    <section class="preview-page">
      <header class="preview-head">
        ${iconButton("close-preview", "chevronLeft")}
        <span class="preview-title">${escapeHTML(entry.name)}</span>
        ${iconButton("preview-menu", "more")}
      </header>
      <div class="preview-body">${previewBody(entry)}</div>
      <div class="info-card">
        <div class="info-row"><span class="info-key">${tr("type")}</span><span class="info-val">${typeLabel(entry)}</span></div>
        <div class="info-row"><span class="info-key">${tr("size")}</span><span class="info-val mono">${entry.type === "folder" ? "—" : fmtSize(entry.size)}</span></div>
        <div class="info-row"><span class="info-key">${tr("modified")}</span><span class="info-val mono">${escapeHTML(entry.mtime)}</span></div>
        <div class="info-row"><span class="info-key">${tr("location")}</span><span class="info-val">${escapeHTML(prettyPath(state.cwd))}</span></div>
      </div>
    </section>`;
}

function windowControlsMarkup() {
  return `<div class="win-controls">
    <button type="button" class="win-btn" data-action="minimize" aria-label="${tr("minimize")}">${icon("minus")}</button>
    <button type="button" class="win-btn win-close" data-action="close-app" aria-label="${tr("closeApp")}">${icon("close")}</button>
  </div>`;
}

function renderDesk() {
  const p = preset();
  const narrow = p.w < 700;
  const typeHead = isWide() ? `<span>${tr("colType")}</span>` : "";
  const windowControls = isPointer() ? windowControlsMarkup() : "";
  return `
    ${deskSidebar()}
    <main class="main">
      <header class="desk-head">
        ${iconButton("back", "chevronLeft", canBack() ? "" : "is-off")}
        ${narrow ? "" : iconButton("forward", "chevronRight", canForward() ? "" : "is-off")}
        ${iconButton("up", "arrowUp", canUp() ? "" : "is-off")}
        <div class="breadcrumb">${breadcrumbs()}</div>
        ${rootChip()}
        <div class="head-right">
          ${narrow ? "" : `<span class="count-pill">${tr("items", { n: entries().length })}</span>`}
          <div class="head-actions">
            ${narrow ? "" : iconButton("refresh", "refresh")}
            ${iconButton("new-action", "plus")}
            ${narrow ? "" : iconButton("about-app", "info")}
            ${iconButton("list-menu", "more")}
          </div>
          ${windowControls}
        </div>
      </header>
      <div class="desk-content">
        <div class="file-table">
          <div class="table-head">
            <span>${tr("colName")}</span>
            <span>${tr("colModified")}</span>
            ${typeHead}
            <span>${tr("colSize")}</span>
          </div>
          <div class="table-scroll">${deskRows()}</div>
        </div>
      </div>
    </main>`;
}

/* --------------------------------------------------------------- overlays */

function placesOverlay() {
  return `
    <div class="scrim" data-action="close-overlay"></div>
    <aside class="drawer" aria-label="${tr("placesTitle")}">
      <div class="drawer-head">
        <h2>${tr("appTitle")}</h2>
        ${iconButton("close-overlay", "close")}
      </div>
      <div class="drawer-scroll">${placesMarkup(true, "drawer")}</div>
      <div class="drawer-foot">${rootCard()}${freeLine()}</div>
    </aside>`;
}

function keyboardMarkup() {
  const rows = [
    ["1", "2", "3", "4", "5", "6", "7", "8", "9", "0"],
    ["q", "w", "e", "r", "t", "y", "u", "i", "o", "p"],
    ["a", "s", "d", "f", "g", "h", "j", "k", "l", { key: "__del", label: "DEL", cls: "dim" }],
    ["z", "x", "c", "v", "b", "n", "m", ".", { key: " ", label: tr("space"), cls: "wide-2 dim" }]
  ];
  return `<div class="keyboard">${rows.flat().map((item) => {
    const key = typeof item === "string" ? item : item.key;
    const label = typeof item === "string" ? item : item.label;
    const cls = typeof item === "string" ? "" : item.cls;
    return `<button type="button" class="key ${cls}" data-key="${escapeHTML(key)}">${escapeHTML(label)}</button>`;
  }).join("")}</div>`;
}

function sheetMarkup(title, body, actions, options) {
  const opts = options || {};
  return `
    <div class="modal-scrim">
      <div class="sheet ${opts.narrow ? "narrow" : ""}">
        <div class="sheet-head">
          <h2>${escapeHTML(title)}</h2>
          ${iconButton("close-sheet", "close")}
        </div>
        ${body}
        <div class="sheet-actions">${actions}</div>
      </div>
    </div>`;
}

function nameSheet(mode) {
  const renaming = mode === "rename";
  const creatingFile = mode === "newfile" ||
    (renaming && state.renameType && state.renameType !== "folder");
  const title = renaming ? tr("rename")
    : creatingFile ? tr("newFile") : tr("newFolder");
  const placeholder = creatingFile
    ? (renaming ? tr("fileName") : tr("fileNamePlaceholder"))
    : tr("folderName");
  const hints = [];
  if (state.hw) hints.push(tr("newFolderHint"));
  const body = `
    <input class="text-input" id="folderInput" type="text"
           value="${escapeHTML(state.name)}"
           placeholder="${placeholder}" autocomplete="off" spellcheck="false">
    ${state.error ? `<div class="sheet-error">${escapeHTML(state.error)}</div>` : ""}
    ${!state.hw ? keyboardMarkup() : ""}
    ${hints.map((hint) => `<div class="hint-line">${icon("shield")}${escapeHTML(hint)}</div>`).join("")}`;
  const actions = `
    <button type="button" class="btn secondary" data-action="close-sheet">${tr("cancel")}</button>
    <button type="button" class="btn primary" data-action="submit-sheet">${renaming ? tr("rename") : tr("create")}</button>`;
  return sheetMarkup(title, body, actions);
}

function rootConfirmSheet() {
  const body = `
    <p class="sheet-copy">${tr("rootConfirmBody")}</p>`;
  const actions = `
    <button type="button" class="btn secondary" data-action="close-sheet">${tr("cancel")}</button>
    <button type="button" class="btn primary" data-action="root-confirm">${tr("rootConfirmAction")}</button>`;
  return sheetMarkup(tr("rootConfirmTitle"), body, actions, { narrow: true });
}

function aboutSheet() {
  const body = `
    <div class="about-app">
      <strong>${tr("appTitle")}</strong>
      <span>v0.1.0</span>
    </div>`;
  const actions = `
    <button type="button" class="btn primary" data-action="close-sheet">${tr("close")}</button>`;
  return sheetMarkup(tr("aboutApp"), body, actions, { narrow: true });
}

function deleteSheet() {
  const body = `<p class="sheet-copy">${tr("deleteBody")} <strong>${escapeHTML(state.deleteName || "")}</strong></p>`;
  const actions = `
    <button type="button" class="btn secondary" data-action="close-sheet">${tr("cancel")}</button>
    <button type="button" class="btn danger" data-action="delete-confirm">${tr("delete")}</button>`;
  return sheetMarkup(tr("deleteTitle"), body, actions, { narrow: true });
}

function menuMarkup(items, kind) {
  return `
    <div class="menu-scrim" data-action="close-menu"></div>
    <div class="menu-pop" data-menu-kind="${kind}">
      ${items.map((item) => `
        <button type="button" class="menu-item ${item.danger ? "is-danger" : ""}" data-action="${item.action}">
          ${icon(item.icon)}<span>${item.label}</span>
        </button>`).join("")}
    </div>`;
}

function actionSheetMarkup(title, items) {
  return `
    <div class="action-scrim">
      <div class="action-sheet">
        <div class="action-handle" aria-hidden="true"></div>
        <div class="action-title">${escapeHTML(title)}</div>
        ${items.map((item) => `
          <button type="button" class="action-row ${item.danger ? "is-danger" : ""}" data-action="${item.action}">
            ${icon(item.icon)}<span>${item.label}</span>
          </button>`).join("")}
        <button type="button" class="action-cancel" data-action="close-menu">${tr("cancel")}</button>
      </div>
    </div>`;
}

function closeMenus() {
  state.listMenu = false;
  state.previewMenu = false;
  if (state.overlay === "create") state.overlay = null;
  render();
}

function createMenuMarkup() {
  const items = [
    { action: "create-folder", icon: "folderPlus", label: tr("newFolder") },
    { action: "create-file", icon: "filePlus", label: tr("newFile") }
  ];
  return isCompact() ? actionSheetMarkup(tr("newAction"), items)
                     : menuMarkup(items, "create");
}

function listMenuMarkup() {
  const favorite = isFavorite(state.cwd);
  const items = [];
  if (!isFixedPlace(state.cwd)) {
    items.push({
      action: favorite ? "unfavorite" : "favorite",
      icon: favorite ? "starFilled" : "star",
      label: favorite ? tr("removeFavorite") : tr("addFavorite")
    });
  }
  items.push(
    { action: "refresh", icon: "refresh", label: tr("refresh") },
    { action: "sort", icon: "sort", label: tr("sortBy") },
    {
      action: "hidden",
      icon: "eye",
      label: state.hidden ? tr("hideHidden") : tr("showHidden")
    },
    { action: "copy-path", icon: "copy", label: tr("copyPath") }
  );
  return isCompact() ? actionSheetMarkup(tr("moreActions"), items)
                     : menuMarkup(items, "list");
}

function previewMenuMarkup() {
  const items = [
    { action: "rename", icon: "pencil", label: tr("rename") },
    { action: "copy-path", icon: "copy", label: tr("copyPath") },
    { action: "delete", icon: "trash", label: tr("delete"), danger: true }
  ];
  return isCompact() ? actionSheetMarkup(tr("moreActions"), items)
                     : menuMarkup(items, "preview");
}

function renderOverlays() {
  let html = "";
  if (state.overlay === "places") html += placesOverlay();
  if (state.overlay === "preview") {
    const entry = previewEntry();
    if (entry) html += isCompact() ? compactPreviewMarkup(entry)
                                   : previewDialogMarkup(entry);
  }
  if (state.overlay === "create") html += createMenuMarkup();
  if (state.overlay === "newfolder") html += nameSheet("newfolder");
  if (state.overlay === "newfile") html += nameSheet("newfile");
  if (state.overlay === "rename") html += nameSheet("rename");
  if (state.overlay === "rootconfirm") html += rootConfirmSheet();
  if (state.overlay === "deleteconfirm") html += deleteSheet();
  if (state.overlay === "about") html += aboutSheet();
  if (state.previewMenu) html += previewMenuMarkup();
  if (state.listMenu) html += listMenuMarkup();
  overlayRoot.innerHTML = html;
}

function render() {
  const p = preset();
  screen.dataset.preset = state.preset;
  screen.dataset.orientation = p.orientation || (p.h > p.w ? "portrait" : "landscape");
  screen.dataset.mode = p.mode;
  screen.dataset.mouse = state.mouse ? "1" : "0";
  screen.dataset.theme = state.theme;
  screen.dataset.lang = state.lang;
  screen.dataset.overlay = state.overlay || "";
  if (!isPointer()) screen.classList.remove("force-controls");
  screen.style.setProperty("--w", p.w + "px");
  screen.style.setProperty("--h", p.h + "px");

  app.innerHTML = isCompact() ? renderCompact() : renderDesk();
  renderOverlays();
  bindControls();
  updateURL();
  updateMetrics();
  requestAnimationFrame(layout);
}

/* --------------------------------------------------------------- behaviour */

function navigate(path, push = true) {
  if (!path) return;
  if (!state.root && !isUserPath(path) && path !== "/") {
    state.overlay = "rootconfirm";
    render();
    return;
  }
  if (!FS[path]) {
    toast(tr("noPreview"));
    return;
  }
  const same = state.cwd === path;
  state.cwd = path;
  state.selected = null;
  state.previewName = null;
  state.overlay = null;
  state.createKind = null;
  state.previewMenu = false;
  state.listMenu = false;
  state.error = "";
  if (!same && push) {
    state.history = state.history.slice(0, state.historyIndex + 1);
    state.history.push(path);
    state.historyIndex = state.history.length - 1;
  }
  render();
}

function phoneBack() {
  const parent = parentOf(state.cwd);
  if (parent) navigate(parent);
  else toast(tr("toastExit"));
}

function historyBack() {
  if (!canBack()) return;
  state.historyIndex -= 1;
  state.cwd = state.history[state.historyIndex];
  state.selected = null;
  state.previewName = null;
  state.overlay = null;
  state.previewMenu = false;
  state.listMenu = false;
  render();
}

function historyForward() {
  if (!canForward()) return;
  state.historyIndex += 1;
  state.cwd = state.history[state.historyIndex];
  state.selected = null;
  state.previewName = null;
  state.overlay = null;
  state.previewMenu = false;
  state.listMenu = false;
  render();
}

function goUp() {
  const parent = parentOf(state.cwd);
  if (parent) navigate(parent);
}

function openPlaces() {
  state.overlay = "places";
  state.listMenu = false;
  state.previewMenu = false;
  render();
}

function openPreview(entry) {
  state.selected = entry.name;
  state.previewName = entry.name;
  state.listMenu = false;
  state.previewMenu = false;
  state.overlay = "preview";
  render();
}

function selectOnly(entry) {
  state.selected = entry.name;
  state.previewName = null;
  render();
}

function rowClicked(index, dbl) {
  const entry = entries()[index];
  if (!entry) return;
  if (entry.type === "folder") {
    if (isPointer() && !dbl) {
      selectOnly(entry);
      return;
    }
    if (!state.root && !isUserPath(entry.target) && entry.target !== "/") {
      state.overlay = "rootconfirm";
      render();
      return;
    }
    navigate(entry.target);
    return;
  }
  openPreview(entry);
}

function openCreateMenu() {
  state.overlay = "create";
  state.createKind = null;
  state.name = "";
  state.error = "";
  state.previewMenu = false;
  state.listMenu = false;
  render();
}

function chooseCreate(kind) {
  state.createKind = kind;
  state.overlay = kind === "file" ? "newfile" : "newfolder";
  state.name = "";
  state.error = "";
  render();
  requestAnimationFrame(() => {
    const input = document.getElementById("folderInput");
    if (input) input.focus();
  });
}

function startRename() {
  const entry = previewEntry();
  if (!entry) return;
  state.renameTarget = entry.name;
  state.renameType = entry.type;
  state.name = entry.name;
  state.error = "";
  state.previewMenu = false;
  state.overlay = "rename";
  render();
  requestAnimationFrame(() => {
    const input = document.getElementById("folderInput");
    if (input) {
      input.focus();
      input.select();
    }
  });
}

function startDelete() {
  const entry = previewEntry();
  if (!entry) return;
  state.deleteName = entry.name;
  state.previewMenu = false;
  state.overlay = "deleteconfirm";
  render();
}

function submitSheet() {
  let name = state.name.trim();
  if (!name || name.includes("/") || name === "." || name === "..") {
    state.error = state.lang === "zh" ? "名称不能为空，也不能包含 /" : "Name cannot be empty or contain /";
    render();
    return;
  }
  const list = entries();

  if (state.overlay === "rename") {
    const entry = list.find((item) => item.name === state.renameTarget);
    if (!entry) return;
    if (list.some((item) => item !== entry && item.name === name)) {
      state.error = tr("fileExists");
      render();
      return;
    }
    entry.name = name;
    state.selected = name;
    state.previewName = name;
    state.overlay = "preview";
    state.renameTarget = null;
    toast(tr("renamed"));
    render();
    return;
  }

  const creatingFile = state.overlay === "newfile";
  if (list.some((item) => item.name === name)) {
    state.error = tr("fileExists");
    render();
    return;
  }

  if (creatingFile) {
    const ext = name.includes(".") ? name.split(".").pop().toLowerCase() : "";
    const textExts = ["txt", "md", "ini", "conf", "cfg", "json", "xml", "csv", "log",
                      "sh", "py", "c", "h", "cpp", "hpp", "js", "ts", "css", "html",
                      "yaml", "yml", "toml", "service", "desktop"];
    const imageExts = ["jpg", "jpeg", "png", "webp", "bmp"];
    const type = textExts.includes(ext) ? "text"
      : imageExts.includes(ext) ? "image" : "file";
    const file = { name, type, size: 0, mtime: "刚刚" };
    list.unshift(file);
    if (type === "text") TEXT_SAMPLES[name] = "";
    state.selected = name;
    state.overlay = null;
    state.name = "";
    toast(tr("fileCreated"));
    render();
    return;
  }

  const folder = { name, type: "folder", target: joinPath(state.cwd, name), mtime: "刚刚" };
  list.unshift(folder);
  FS[folder.target] = { label: name, entries: [] };
  state.selected = name;
  state.overlay = null;
  state.name = "";
  toast(tr("toastCreated"));
  render();
}

function joinPath(base, name) {
  if (base === "~") return "~/" + name;
  if (base === "/") return "/" + name;
  return base + "/" + name;
}

function toggleRoot() {
  if (state.root) {
    state.root = false;
    state.overlay = null;
    if (!isUserPath(state.cwd)) state.cwd = "~";
    resetHistory(state.cwd);
    state.selected = null;
    state.previewName = null;
    toast(tr("toastRootOff"));
    render();
  } else {
    state.overlay = "rootconfirm";
    render();
  }
}

function confirmRoot() {
  state.root = true;
  state.rootPending = false;
  state.overlay = null;
  state.selected = null;
  state.previewName = null;
  navigate("/", true);
  toast(tr("toastRoot"));
}

function hideOverlay() {
  state.overlay = null;
  state.rootPending = false;
  state.error = "";
  state.listMenu = false;
  state.previewMenu = false;
  render();
}

function deleteCurrent() {
  const name = state.deleteName;
  const list = entries();
  const index = list.findIndex((item) => item.name === name);
  if (index >= 0) list.splice(index, 1);
  state.overlay = null;
  state.selected = null;
  state.previewName = null;
  toast(tr("deleted"));
  render();
}

function copyPath() {
  const entry = previewEntry() || selectedEntry();
  const path = entry ? joinPath(state.cwd, entry.name) : state.cwd;
  if (navigator.clipboard && navigator.clipboard.writeText) {
    navigator.clipboard.writeText(path).catch(() => {});
  }
  state.previewMenu = false;
  state.listMenu = false;
  toast(tr("toastCopied"));
  render();
}

function handleKey(key) {
  if (key === "__del") {
    state.name = state.name.slice(0, -1);
  } else {
    state.name += key;
  }
  const input = document.getElementById("folderInput");
  if (input) input.value = state.name;
}

function previewStep(delta) {
  const list = previewEntries();
  if (!list.length) return;
  let index = list.findIndex((entry) => entry.name === state.previewName);
  if (index < 0) index = 0;
  index = Math.max(0, Math.min(list.length - 1, index + delta));
  state.previewName = list[index].name;
  state.selected = list[index].name;
  render();
}

function onAction(action) {
  switch (action) {
    case "back": isCompact() ? phoneBack() : historyBack(); break;
    case "forward": historyForward(); break;
    case "up": goUp(); break;
    case "places": openPlaces(); break;
    case "about-app":
      state.listMenu = false;
      state.previewMenu = false;
      state.overlay = "about";
      render();
      break;
    case "new-action": openCreateMenu(); break;
    case "newfolder": chooseCreate("folder"); break;
    case "create-folder": chooseCreate("folder"); break;
    case "create-file": chooseCreate("file"); break;
    case "list-menu":
      state.listMenu = !state.listMenu;
      state.previewMenu = false;
      render();
      break;
    case "preview-menu":
      state.previewMenu = !state.previewMenu;
      state.listMenu = false;
      render();
      break;
    case "close-menu":
      closeMenus();
      break;
    case "close-overlay":
    case "close-preview":
    case "close-sheet":
    case "sheet-scrim":
      hideOverlay();
      break;
    case "refresh":
      state.listMenu = false;
      state.previewMenu = false;
      toast(tr("refresh"));
      render();
      break;
    case "sort":
      state.listMenu = false;
      toast(tr("sortedByName"));
      render();
      break;
    case "hidden":
      state.listMenu = false;
      state.hidden = !state.hidden;
      toast(state.hidden ? tr("hiddenOn") : tr("hiddenOff"));
      render();
      break;
    case "favorite":
      if (!isFixedPlace(state.cwd) && !isFavorite(state.cwd)) {
        state.favorites.unshift({ path: state.cwd, name: favoriteName(state.cwd) });
        toast(tr("favoriteAdded"));
      }
      state.listMenu = false;
      state.previewMenu = false;
      render();
      break;
    case "unfavorite":
      state.favorites = state.favorites.filter((favorite) => favorite.path !== state.cwd);
      toast(tr("favoriteRemoved"));
      state.listMenu = false;
      state.previewMenu = false;
      render();
      break;
    case "copy-path": copyPath(); break;
    case "toggle-root": toggleRoot(); break;
    case "root-confirm": confirmRoot(); break;
    case "submit-sheet": submitSheet(); break;
    case "rename": startRename(); break;
    case "delete": startDelete(); break;
    case "delete-confirm": deleteCurrent(); break;
    case "preview-prev": previewStep(-1); break;
    case "preview-next": previewStep(1); break;
    case "open-file": toast(tr("toastOpen")); break;
    case "minimize": toast(tr("toastMinimize")); break;
    case "close-app": toast(tr("toastClose")); break;
    default: break;
  }
}

/* --------------------------------------------------------------- controls */

function bindControls() {
  /* Static control listeners are attached once in init(). */
}

function readURL() {
  const params = new URLSearchParams(location.search);
  state.solo = params.get("solo") === "1";
  const p = params.get("preset");
  if (PRESETS[p]) state.preset = p;
  if (params.get("theme") === "light" || params.get("theme") === "dark") state.theme = params.get("theme");
  if (params.get("lang") === "en" || params.get("lang") === "zh") state.lang = params.get("lang");
  state.root = params.get("root") === "1";
  state.mouse = params.get("mouse") !== "0";
  state.hw = params.get("hw") === "1";
  state.xdg = params.get("xdg") === "1";
  const cwd = params.get("cwd");
  if (cwd && FS[cwd] && (state.root || isUserPath(cwd))) state.cwd = cwd;
  const view = params.get("view") || "list";
  const file = params.get("file");
  if (file) {
    state.selected = file;
    state.previewName = file;
  }
  if (view === "places") state.overlay = "places";
  if (view === "create") state.overlay = "create";
  if (view === "newfolder") { state.createKind = "folder"; state.overlay = "newfolder"; }
  if (view === "newfile") { state.createKind = "file"; state.overlay = "newfile"; }
  if (view === "preview") {
    if (!previewEntry()) {
      const list = entries();
      const candidate = list.find((entry) => entry.type === "image")
        || list.find((entry) => entry.type === "text")
        || list.find((entry) => entry.type !== "folder");
      if (candidate) {
        state.selected = candidate.name;
        state.previewName = candidate.name;
      }
    }
    if (state.previewName) state.overlay = "preview";
  }
  resetHistory(state.cwd);
  if (state.solo) document.body.classList.add("solo");
}

function updateURL() {
  const params = new URLSearchParams();
  if (state.solo) params.set("solo", "1");
  params.set("preset", state.preset);
  params.set("theme", state.theme);
  params.set("lang", state.lang);
  if (state.root) params.set("root", "1");
  params.set("hw", state.hw ? "1" : "0");
  if (!state.mouse) params.set("mouse", "0");
  if (state.xdg) params.set("xdg", "1");
  if (state.cwd !== "~") params.set("cwd", state.cwd);
  if (state.overlay === "places") params.set("view", "places");
  else if (state.overlay === "create") params.set("view", "create");
  else if (state.overlay === "newfolder") params.set("view", "newfolder");
  else if (state.overlay === "newfile") params.set("view", "newfile");
  else if (state.overlay === "preview") params.set("view", "preview");
  else params.set("view", "list");
  if (state.previewName) params.set("file", state.previewName);
  const url = location.pathname + "?" + params.toString();
  try { history.replaceState(null, "", url); } catch (error) { /* file: URLs */ }
  const solo = new URL(location.href);
  solo.searchParams.set("solo", "1");
  document.getElementById("soloLink").href = solo.pathname + "?" + solo.searchParams.toString();
}

function updateMetrics() {
  const p = preset();
  const tokens = {
    small: { font: 20, btn: 48, side: 0 },
    smallPortrait: { font: 20, btn: 48, side: 0 },
    default: { font: 16, btn: 44, side: 200 },
    defaultPortrait: { font: 16, btn: 44, side: 200 },
    defaultLarge: { font: 20, btn: 48, side: 260 }
  }[state.preset];
  document.getElementById("metricLine").innerHTML =
    `<strong>${p.name}</strong> · 正文 ${tokens.font}px · 主按钮 ${tokens.btn}px · 侧栏 ${tokens.side}px · ${state.mouse ? "鼠标" : "触摸"}`;
  document.getElementById("sizeChip").textContent = `${p.w} × ${p.h}`;
  document.getElementById("deviceName").textContent = p.name;
  document.getElementById("deviceLogical").textContent = p.logical;
}

function layout() {
  const p = preset();
  if (state.solo) {
    device.style.width = p.w + "px";
    device.style.height = p.h + "px";
    screen.style.transform = "none";
    return;
  }
  const availW = deviceWrap.clientWidth - 4;
  const availH = Math.max(320, window.innerHeight - 220);
  const scale = Math.min(1, availW / (p.w + 18), availH / (p.h + 18));
  device.style.width = (p.w + 18) * scale + "px";
  device.style.height = (p.h + 18) * scale + "px";
  screen.style.transform = `scale(${scale})`;
}

function syncControlState() {
  document.querySelectorAll("#presetOptions button").forEach((button) => {
    button.setAttribute("aria-pressed", String(button.dataset.preset === state.preset));
  });
  document.querySelectorAll("#viewOptions button").forEach((button) => {
    const active = (state.overlay === button.dataset.view)
      || (button.dataset.view === "list" && !state.overlay);
    button.setAttribute("aria-pressed", String(active));
  });
  document.querySelectorAll("#themeOptions button").forEach((button) => {
    button.setAttribute("aria-pressed", String(button.dataset.theme === state.theme));
  });
  document.querySelectorAll("#langOptions button").forEach((button) => {
    button.setAttribute("aria-pressed", String(button.dataset.lang === state.lang));
  });
  document.getElementById("rootToggle").checked = state.root || state.rootPending;
  document.getElementById("hwToggle").checked = state.hw;
  document.getElementById("mouseToggle").checked = state.mouse;
  document.getElementById("xdgToggle").checked = state.xdg;
}

/* ------------------------------------------------------------------ events */

app.addEventListener("click", (event) => {
  const action = event.target.closest("[data-action]");
  if (action && action.dataset.action) {
    onAction(action.dataset.action);
    return;
  }
  const place = event.target.closest("[data-place]");
  if (place) {
    const placeInfo = placesList().find((item) => item.id === place.dataset.place);
    if (!placeInfo) return;
    if (placeInfo.id === "root" && !state.root) {
      state.overlay = "rootconfirm";
      render();
      return;
    }
    navigate(placeInfo.path);
    return;
  }
  const nav = event.target.closest("[data-nav]");
  if (nav) {
    navigate(nav.dataset.nav);
    return;
  }
  const row = event.target.closest("[data-row]");
  if (row) {
    rowClicked(Number(row.dataset.row), false);
  }
});

app.addEventListener("dblclick", (event) => {
  const row = event.target.closest("[data-row]");
  if (row) rowClicked(Number(row.dataset.row), true);
});

overlayRoot.addEventListener("click", (event) => {
  if (event.target.classList.contains("menu-scrim") ||
      event.target.classList.contains("action-scrim")) {
    closeMenus();
    return;
  }
  if (event.target.classList.contains("modal-scrim")) {
    hideOverlay();
    return;
  }
  const key = event.target.closest("[data-key]");
  if (key) {
    handleKey(key.dataset.key);
    return;
  }
  const place = event.target.closest("[data-place]");
  if (place) {
    const placeInfo = placesList().find((item) => item.id === place.dataset.place);
    if (!placeInfo) return;
    if (placeInfo.id === "root" && !state.root) {
      state.overlay = "rootconfirm";
      render();
      return;
    }
    navigate(placeInfo.path);
    return;
  }
  const action = event.target.closest("[data-action]");
  if (action && action.dataset.action) {
    onAction(action.dataset.action);
  }
});

overlayRoot.addEventListener("input", (event) => {
  if (event.target.id === "folderInput") state.name = event.target.value;
});

overlayRoot.addEventListener("keydown", (event) => {
  if (event.target.id === "folderInput" && event.key === "Enter") {
    event.preventDefault();
    submitSheet();
  }
});

document.addEventListener("keydown", (event) => {
  if (state.overlay === "preview") {
    if (state.previewMenu) {
      if (event.key === "Escape") closeMenus();
      return;
    }
    if (event.key === "Escape") {
      event.preventDefault();
      hideOverlay();
    } else if (event.key === "ArrowLeft" || event.key === "ArrowUp") {
      event.preventDefault();
      previewStep(-1);
    } else if (event.key === "ArrowRight" || event.key === "ArrowDown") {
      event.preventDefault();
      previewStep(1);
    } else if (event.key === "Enter") {
      event.preventDefault();
      toast(tr("toastOpen"));
    }
  } else if (event.key === "Escape" &&
             (state.overlay === "create" || state.overlay === "newfolder" ||
              state.overlay === "newfile" || state.overlay === "rename" ||
              state.overlay === "rootconfirm" || state.overlay === "deleteconfirm")) {
    hideOverlay();
  } else if (event.key === "Escape" && (state.listMenu || state.previewMenu)) {
    closeMenus();
  }
});

document.getElementById("presetOptions").addEventListener("click", (event) => {
  const button = event.target.closest("button[data-preset]");
  if (!button) return;
  state.preset = button.dataset.preset;
  if (state.overlay === "preview" && isWide()) state.overlay = null;
  render();
});

document.getElementById("viewOptions").addEventListener("click", (event) => {
  const button = event.target.closest("button[data-view]");
  if (!button) return;
  const view = button.dataset.view;
  state.listMenu = false;
  state.previewMenu = false;
  if (view === "list") {
    state.overlay = null;
  } else if (view === "places") {
    state.overlay = "places";
  } else if (view === "preview") {
    if (!previewEntry()) {
      const list = entries();
      const candidate = list.find((entry) => entry.type === "image")
        || list.find((entry) => entry.type === "text")
        || list.find((entry) => entry.type !== "folder");
      if (candidate) {
        state.selected = candidate.name;
        state.previewName = candidate.name;
      }
    }
    state.overlay = isWide() ? null : "preview";
  } else if (view === "create") {
    state.overlay = "create";
    state.name = "";
    state.error = "";
  } else if (view === "newfolder") {
    state.createKind = "folder";
    state.overlay = "newfolder";
    state.name = "";
    state.error = "";
  } else if (view === "newfile") {
    state.createKind = "file";
    state.overlay = "newfile";
    state.name = "";
    state.error = "";
  }
  render();
});

document.getElementById("themeOptions").addEventListener("click", (event) => {
  const button = event.target.closest("button[data-theme]");
  if (!button) return;
  state.theme = button.dataset.theme;
  render();
});

document.getElementById("langOptions").addEventListener("click", (event) => {
  const button = event.target.closest("button[data-lang]");
  if (!button) return;
  state.lang = button.dataset.lang;
  render();
});

document.getElementById("rootToggle").addEventListener("change", (event) => {
  if (event.target.checked) {
    state.rootPending = true;
    state.overlay = "rootconfirm";
    render();
  } else {
    state.root = false;
    state.rootPending = false;
    if (!isUserPath(state.cwd)) state.cwd = "~";
    state.overlay = null;
    render();
  }
});

document.getElementById("hwToggle").addEventListener("change", (event) => {
  state.hw = event.target.checked;
  render();
});

document.getElementById("mouseToggle").addEventListener("change", (event) => {
  state.mouse = event.target.checked;
  if (!state.mouse) screen.classList.remove("force-controls");
  render();
});

document.getElementById("xdgToggle").addEventListener("change", (event) => {
  state.xdg = event.target.checked;
  render();
});

document.getElementById("resetBtn").addEventListener("click", () => {
  state.preset = "small";
  state.mouse = true;
  state.theme = "dark";
  state.lang = "zh";
  state.root = false;
  state.rootPending = false;
  state.hw = false;
  state.xdg = false;
  state.favorites = [];
  state.cwd = "~";
  resetHistory("~");
  state.selected = null;
  state.overlay = null;
  state.createKind = null;
  state.renameType = null;
  state.previewName = null;
  state.name = "";
  state.error = "";
  state.listMenu = false;
  state.previewMenu = false;
  render();
});

window.addEventListener("resize", layout);



/* -------------------------------------------------------------------- init */

readURL();
if (state.solo) document.body.classList.add("solo");
render();
syncControlState();

const rootToggle = document.getElementById("rootToggle");
const hwToggle = document.getElementById("hwToggle");
const originalRender = render;
render = function () {
  originalRender();
  syncControlState();
};
/* The wrapper is replaced after initial render; sync once more. */
syncControlState();
