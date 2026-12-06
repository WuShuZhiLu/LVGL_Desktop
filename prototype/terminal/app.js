/* ldesk terminal prototype — static, no framework, no network. */

/* Only two layout classes. The extra entries are orientation and
   resolution samples, not additional classes. */
const PRESETS = {
  smallPortrait: {
    w: 480, h: 800, mode: "compact", orientation: "portrait",
    name: "small · 480 × 800",
    logical: "small · logical 480 × 800",
    metric: "28 px 标题 · 20 px 等宽 · 72 px 目标 · 64 px 输入行 · 200 px 键盘"
  },
  small: {
    w: 800, h: 480, mode: "compact", orientation: "landscape",
    name: "small · 800 × 480",
    logical: "small · logical 800 × 480",
    metric: "28 px 标题 · 20 px 等宽 · 72 px 目标 · 64 px 输入行 · 200 px 键盘"
  },
  default: {
    w: 800, h: 600, mode: "default", orientation: "landscape",
    name: "default · 800 × 600",
    logical: "default · logical 800 × 600",
    metric: "16 px 正文 · 14 px 等宽 · 44 px 控制 · 52 px 输入行"
  },
  defaultPortrait: {
    w: 600, h: 800, mode: "default", orientation: "portrait",
    name: "default · 600 × 800",
    logical: "default · logical 600 × 800",
    metric: "16 px 正文 · 14 px 等宽 · 44 px 控制 · 52 px 输入行"
  },
  defaultLarge: {
    w: 1280, h: 800, mode: "default", orientation: "landscape",
    name: "default · 1280 × 800",
    logical: "default · logical 1280 × 800",
    metric: "28 px 标题 · 20 px 等宽 · 48 px 控制 · 56 px 输入行"
  }
};

const TEXT = {
  zh: {
    title: "终端", tab: "终端", newTab: "新建终端", run: "运行", keyboard: "键盘", hide: "收起",
    placeholder: "输入命令…", welcome: "输入命令并按回车运行。",
    running: "运行中", meta: "sh", cwdHome: "~", notFound: "未找到命令",
    exit: "退出码", about: "关于终端", version: "版本", close: "关闭"
  },
  en: {
    title: "Terminal", tab: "Terminal", newTab: "New terminal", run: "Run", keyboard: "Keyboard", hide: "Hide",
    placeholder: "Type a command…", welcome: "Type a command and press Enter.",
    running: "running", meta: "sh", cwdHome: "~", notFound: "command not found",
    exit: "exit", about: "About Terminal", version: "Version", close: "Close"
  }
};

const state = {
  preset: "small",
  mouse: true,
  theme: "dark",
  lang: "zh",
  active: 0,
  tabs: [],
  keyboard: false,
  input: "",
  running: false,
  cwd: "~",
  shift: false,
  about: false
};

const screen = document.getElementById("screen");
const device = document.getElementById("device");
const deviceWrap = document.getElementById("deviceWrap");

function t(key) {
  const value = TEXT[state.lang][key];
  return value !== undefined ? value : key;
}

function newTab() {
  return {
    cwd: "~",
    lines: []
  };
}

function tabName(index) {
  return `${t("tab")} ${index + 1}`;
}

const HEADER_ICONS = {
  info: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" aria-hidden="true"><circle cx="12" cy="12" r="8.5"/><path d="M12 11v6"/><circle cx="12" cy="7.8" r="1" fill="currentColor" stroke="none"/></svg>',
  minus: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" aria-hidden="true"><path d="M6 12h12"/></svg>',
  close: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" aria-hidden="true"><path d="m6 6 12 12M18 6 6 18"/></svg>',
};

function activeTab() {
  return state.tabs[state.active];
}

function fullCwd(cwd) {
  if (cwd === "~") return "/home/ldesk";
  if (cwd === "/") return "/";
  return "/home/ldesk/" + cwd.replace(/^~\//, "");
}

function escapeHTML(value) {
  return String(value)
    .replaceAll("&", "&amp;")
    .replaceAll("<", "&lt;")
    .replaceAll(">", "&gt;")
    .replaceAll('"', "&quot;");
}

function metaText() {
  const tab = activeTab();
  const cwd = tab ? tab.cwd : "~";
  return `${state.running ? t("running") : t("meta")} · ${cwd}`;
}

function keyboardMarkup() {
  if (!state.keyboard) return "";
  const letters = state.shift
    ? ["Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P"]
    : ["q", "w", "e", "r", "t", "y", "u", "i", "o", "p"];
  const row2 = state.shift
    ? ["A", "S", "D", "F", "G", "H", "J", "K", "L"]
    : ["a", "s", "d", "f", "g", "h", "j", "k", "l"];
  const row3 = ["z", "x", "c", "v", "b", "n", "m"];
  const key = (label, value, cls = "") =>
    `<button type="button" class="kbd-key ${cls}" data-key="${escapeHTML(value)}">${escapeHTML(label)}</button>`;
  return `<div class="keyboard" role="group" aria-label="屏幕键盘">
    <div class="kbd-row">
      ${key("1#", "1#")}
      ${letters.map((c) => key(c, c)).join("")}
      ${key("⌫", "backspace", "wide")}
    </div>
    <div class="kbd-row">
      ${key(state.shift ? "ABC" : "ABC", "shift")}
      ${row2.map((c) => key(c, c)).join("")}
      ${key("↵", "enter", "wide")}
    </div>
    <div class="kbd-row">
      ${key("_", "_")}${key("-", "-")}
      ${row3.map((c) => key(c, state.shift ? c.toUpperCase() : c)).join("")}
      ${key(".", ".")}${key(",", ",")}${key(":", ":")}
    </div>
    <div class="kbd-row">
      ${key("⌨", "hide")}${key("←", "left")}
      ${key("", " ", "space")}
      ${key("→", "right")}${key("✓", "enter", "accent")}
    </div>
  </div>`;
}

function transcriptMarkup(tab) {
  if (!tab.lines.length) {
    return `<div class="term-hint"><span>${escapeHTML(t("welcome"))}</span></div>`;
  }
  return tab.lines.map((line) => {
    if (line.type === "spacer") return `<div class="line spacer"></div>`;
    return `<div class="line ${line.type}">${escapeHTML(line.text)}</div>`;
  }).join("");
}

function tabsMarkup() {
  const tabs = state.tabs.map((tab, index) => `
    <button type="button" class="tab ${index === state.active ? "is-active" : ""}"
            data-action="tab" data-index="${index}">
      <span class="tab-text">
        <span class="tab-name">${escapeHTML(tabName(index))}</span>
        <span class="tab-cwd">${escapeHTML(tab.cwd)}</span>
      </span>
      ${state.tabs.length > 1
        ? `<span class="tab-close" role="button" tabindex="-1" data-action="close-tab" data-index="${index}">×</span>`
        : ""}
    </button>`).join("");
  return `<div class="tabs-head">${escapeHTML(t("tab"))}</div>
    ${tabs}
    <button type="button" class="tab-add" data-action="add-tab"
            ${state.tabs.length >= 4 ? "disabled" : ""}>
      <span class="tab-add-icon">+</span>
      <span class="tab-add-label">${escapeHTML(t("newTab"))}</span>
    </button>
    <div class="rail-meta">${escapeHTML(metaText())}</div>`;
}

function aboutMarkup() {
  if (!state.about) return "";
  return `<div class="about-scrim" data-action="close-about">
    <div class="about-sheet" data-action="stop">
      <div class="about-head">
        <h2>${escapeHTML(t("about"))}</h2>
        <button type="button" class="about-close" data-action="close-about">×</button>
      </div>
      <p class="about-name">${escapeHTML(t("title"))}</p>
      <div class="about-row"><span>${escapeHTML(t("version"))}</span><b>v0.1.0</b></div>
      <button type="button" class="about-done" data-action="close-about">${escapeHTML(t("close"))}</button>
    </div>
  </div>`;
}

function termMarkup() {
  const tab = activeTab();
  const pointer = state.mouse;
  const keyword = state.keyboard ? t("hide") : t("keyboard");
  return `
    <div class="term">
      <header class="term-head">
        <span class="mark" aria-hidden="true"><i></i><i></i><i></i><i></i></span>
        <h1 class="term-title">${escapeHTML(t("title"))}</h1>
        <span class="meta">${escapeHTML(metaText())}</span>
        <button type="button" class="info-btn" data-action="about" aria-label="${escapeHTML(t("about"))}">${HEADER_ICONS.info}</button>
        <div class="win-controls" ${pointer ? "" : "hidden"}>
          <button type="button" data-action="min" aria-label="minimize">${HEADER_ICONS.minus}</button>
          <button type="button" data-action="close" aria-label="close">${HEADER_ICONS.close}</button>
        </div>
      </header>
      <div class="tabs">${tabsMarkup()}</div>
      <div class="term-body">
        <div class="term-card ${state.running ? "is-running" : ""}">
          <div class="transcript" id="transcript">${tab ? transcriptMarkup(tab) : ""}</div>
          <div class="input-row">
            <span class="prompt">$</span>
            <input id="cmd" type="text" autocomplete="off" autocapitalize="off"
                   spellcheck="false" placeholder="${escapeHTML(t("placeholder"))}"
                   value="${escapeHTML(state.input)}">
            <button type="button" class="kbd-btn" data-action="kbd-toggle">${escapeHTML(keyword)}</button>
            <button type="button" class="run-btn" data-action="run">${escapeHTML(t("run"))}</button>
          </div>
        </div>
        ${keyboardMarkup()}
      </div>
      ${aboutMarkup()}
    </div>`;
}

function render() {
  screen.dataset.preset = state.preset;
  const p = PRESETS[state.preset];
  screen.dataset.mode = p.mode || "compact";
  screen.dataset.orientation = p.orientation || (p.h > p.w ? "portrait" : "landscape");
  screen.dataset.theme = state.theme;
  screen.dataset.lang = state.lang;
  screen.dataset.mouse = state.mouse ? "1" : "0";
  screen.dataset.pointer = state.mouse ? "1" : "0";
  screen.classList.toggle("kbd-open", state.keyboard);
  screen.classList.toggle("tabs-hidden", state.keyboard && p.mode === "compact");
  screen.innerHTML = termMarkup();

  const transcript = document.getElementById("transcript");
  if (transcript) transcript.scrollTop = transcript.scrollHeight;

  const input = document.getElementById("cmd");
  if (input) {
    input.addEventListener("input", () => { state.input = input.value; });
    input.addEventListener("keydown", (event) => {
      if (event.key === "Enter") {
        event.preventDefault();
        runCommand();
      }
    });
    input.addEventListener("focus", () => {
      if (PRESETS[state.preset].mode === "compact") setKeyboard(true);
    });
  }
  applyScale();
}

function setKeyboard(show) {
  state.keyboard = show;
  const toggle = document.getElementById("kbdToggle");
  if (toggle) toggle.checked = show;
  render();
  if (show) {
    const input = document.getElementById("cmd");
    if (input) input.focus();
  }
}

function appendLine(tab, type, text) {
  tab.lines.push({ type, text });
}

function outputFor(command) {
  const clean = command.trim();
  if (clean === "pwd") return [["out", fullCwd(activeTab().cwd)]];
  if (clean === "ls") {
    return [["out", "Documents  Pictures  Projects  notes.txt"]];
  }
  if (clean.startsWith("echo ")) return [["out", clean.slice(5)]];
  if (clean === "clear" || clean === "cls") {
    activeTab().lines = [];
    return [];
  }
  if (clean === "cd") {
    activeTab().cwd = "~";
    return [];
  }
  if (clean === "cd /") {
    activeTab().cwd = "/";
    return [];
  }
  if (clean.startsWith("cd ")) {
    const target = clean.slice(3).trim();
    if (!target || target === "~") activeTab().cwd = "~";
    else if (target === "..") activeTab().cwd = "~";
    else activeTab().cwd = "~/" + target.replace(/^~\//, "");
    return [];
  }
  if (clean === "help") {
    return [["out", "echo  pwd  ls  cd  clear  exit"]];
  }
  if (clean === "exit" || clean === "logout") {
    return [["dim", "close requested"]];
  }
  return [
    ["err", `sh: 1: ${clean.split(/\s+/)[0]}: ${t("notFound")}`],
    ["meta", `[${t("exit")} 127]`]
  ];
}

function runCommand() {
  if (!activeTab() || state.running) return;
  const command = state.input.trim();
  if (!command) return;
  const tab = activeTab();
  appendLine(tab, "cmd", command);
  state.input = "";
  state.running = true;
  render();
  const result = outputFor(command);
  setTimeout(() => {
    const current = activeTab();
    if (!current) return;
    for (const [type, text] of result) appendLine(current, type, text);
    appendLine(current, "spacer", "");
    state.running = false;
    render();
  }, 260);
}

function addTab() {
  if (state.tabs.length >= 4) return;
  state.tabs.push(newTab());
  state.active = state.tabs.length - 1;
  state.input = "";
  render();
}

function closeTab(index) {
  if (state.tabs.length <= 1) return;
  state.tabs.splice(index, 1);
  if (state.active >= state.tabs.length) state.active = state.tabs.length - 1;
  else if (index < state.active) state.active--;
  state.input = "";
  render();
}

function switchTab(index) {
  if (index < 0 || index >= state.tabs.length) return;
  state.active = index;
  state.input = "";
  render();
}

function applyScale() {
  const preset = PRESETS[state.preset];
  const rect = deviceWrap.getBoundingClientRect();
  const solo = document.body.classList.contains("solo");
  const availW = Math.max(240, (solo ? window.innerWidth - 20 : rect.width - 58));
  const availH = Math.max(240, (solo ? window.innerHeight - 20 : window.innerHeight - 220));
  const scale = Math.min(1, availW / (preset.w + 18), availH / (preset.h + 18));
  device.style.width = `${(preset.w + 18) * scale}px`;
  device.style.height = `${(preset.h + 18) * scale}px`;
  screen.style.transform = `scale(${scale})`;
}

function syncControls() {
  document.querySelectorAll("#presetOptions button").forEach((button) => {
    button.setAttribute("aria-pressed", String(button.dataset.preset === state.preset));
  });
  document.querySelectorAll("#themeOptions button").forEach((button) => {
    button.setAttribute("aria-pressed", String(button.dataset.theme === state.theme));
  });
  document.querySelectorAll("#langOptions button").forEach((button) => {
    button.setAttribute("aria-pressed", String(button.dataset.lang === state.lang));
  });
  const toggle = document.getElementById("kbdToggle");
  if (toggle) toggle.checked = state.keyboard;
  const mouseToggle = document.getElementById("mouseToggle");
  if (mouseToggle) mouseToggle.checked = state.mouse;
  const preset = PRESETS[state.preset];
  document.getElementById("sizeChip").textContent = `${preset.w} × ${preset.h}`;
  document.getElementById("deviceName").textContent = preset.name;
  document.getElementById("deviceLogical").textContent = preset.logical;
  const tokens = {
    small: { font: 20, btn: 48, side: 0 },
    smallPortrait: { font: 20, btn: 48, side: 0 },
    default: { font: 16, btn: 44, side: 200 },
    defaultPortrait: { font: 16, btn: 44, side: 200 },
    defaultLarge: { font: 20, btn: 48, side: 260 }
  }[state.preset];
  document.getElementById("metricLine").textContent =
    `${preset.name} · 正文 ${tokens.font}px · 主按钮 ${tokens.btn}px · 侧栏 ${tokens.side}px · ${state.mouse ? "鼠标" : "触摸"}`;
  document.getElementById("soloLink").href = `?solo=1&preset=${state.preset}&mouse=${state.mouse ? "1" : "0"}&theme=${state.theme}&lang=${state.lang}`;
}

function reset() {
  state.preset = "small";
  state.mouse = true;
  state.theme = "dark";
  state.lang = "zh";
  state.active = 0;
  state.tabs = [newTab()];
  state.keyboard = false;
  state.input = "";
  state.running = false;
  state.about = false;
  syncControls();
  render();
}

screen.addEventListener("click", (event) => {
  const action = event.target.closest("[data-action]");
  if (action) {
    event.preventDefault();
    event.stopPropagation();
    const name = action.dataset.action;
    const index = Number(action.dataset.index !== undefined ? action.dataset.index : -1);
    if (name === "tab") switchTab(index);
    else if (name === "close-tab") closeTab(index);
    else if (name === "add-tab") addTab();
    else if (name === "run") runCommand();
    else if (name === "kbd-toggle") setKeyboard(!state.keyboard);
    else if (name === "about") {
      state.about = true;
      render();
    } else if (name === "close-about") {
      state.about = false;
      render();
    } else if (name === "stop") {
      return;
    } else if (name === "min" || name === "close") {
      appendLine(activeTab(), "dim", "close requested");
      render();
    } else if (name === "key") {
      handleKey(action.dataset.key);
    }
    return;
  }
  if (event.target.id === "cmd") {
    if (PRESETS[state.preset].mode === "compact") setKeyboard(true);
  }
});

function handleKey(key) {
  const input = document.getElementById("cmd");
  if (!input) return;
  if (key === "backspace") {
    input.value = input.value.slice(0, -1);
  } else if (key === "enter") {
    state.input = input.value;
    runCommand();
    return;
  } else if (key === "hide") {
    setKeyboard(false);
    return;
  } else if (key === "shift") {
    state.shift = !state.shift;
    render();
    const next = document.getElementById("cmd");
    if (next) next.focus();
    return;
  } else if (key === "left" || key === "right" || key === "1#") {
    return;
  } else {
    input.value += key;
  }
  state.input = input.value;
  input.focus();
}

document.getElementById("presetOptions").addEventListener("click", (event) => {
  const button = event.target.closest("button[data-preset]");
  if (!button) return;
  state.preset = button.dataset.preset;
  if (PRESETS[state.preset].mode !== "compact") state.keyboard = false;
  syncControls();
  render();
});

document.getElementById("themeOptions").addEventListener("click", (event) => {
  const button = event.target.closest("button[data-theme]");
  if (!button) return;
  state.theme = button.dataset.theme;
  syncControls();
  render();
});

document.getElementById("langOptions").addEventListener("click", (event) => {
  const button = event.target.closest("button[data-lang]");
  if (!button) return;
  state.lang = button.dataset.lang;
  state.tabs.forEach((tab) => {
    if (tab.lines.length >= 2) {
      tab.lines[0] = { type: "dim", text: t("welcome").split("\n")[0] };
      tab.lines[1] = { type: "dim", text: t("welcome").split("\n")[1] };
    }
  });
  syncControls();
  render();
});

document.getElementById("kbdToggle").addEventListener("change", (event) => {
  setKeyboard(event.target.checked);
});

document.getElementById("mouseToggle").addEventListener("change", (event) => {
  state.mouse = event.target.checked;
  syncControls();
  render();
});

document.getElementById("resetBtn").addEventListener("click", reset);
window.addEventListener("resize", applyScale);

const params = new URLSearchParams(location.search);
if (params.get("solo") === "1") document.body.classList.add("solo");
if (params.get("preset") && PRESETS[params.get("preset")]) state.preset = params.get("preset");
state.mouse = params.get("mouse") !== "0";
if (params.get("theme") === "light" || params.get("theme") === "dark") state.theme = params.get("theme");
if (params.get("lang") === "en" || params.get("lang") === "zh") state.lang = params.get("lang");

state.tabs = [newTab()];
syncControls();
render();
