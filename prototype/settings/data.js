/* ldesk settings prototype — static data and line icons. */
(() => {
  "use strict";

  const NAV = [
    { id: "display", icon: "display" },
    { id: "theme", icon: "theme" },
    { id: "wallpaper", icon: "wallpaper" },
    { id: "language", icon: "language" },
    { id: "hardware", icon: "hardware" },
    { id: "network", icon: "network" },
    { id: "about", icon: "about" },
    { id: "debug", icon: "debug" },
  ];

  const WALLPAPERS = [
    { id: "tide", file: "wallpapers/tide.jpg", size: "1600 × 960", tone: "dark" },
    { id: "blue-rose", file: "wallpapers/blue-rose.jpg", size: "1600 × 960", tone: "dark" },
    { id: "clay", file: "wallpapers/clay.jpg", size: "1600 × 960", tone: "light" },
    { id: "moss", file: "wallpapers/moss.jpg", size: "1600 × 960", tone: "dark" },
  ];

  const NETWORKS = [
    { id: "ldesk", ssid: "LDESK-5G", secure: true, level: 4 },
    { id: "studio", ssid: "Studio-2.4G", secure: true, level: 3 },
    { id: "guest", ssid: "LDESK-Guest", secure: false, level: 4 },
    { id: "tp", ssid: "TP-LINK_7F2A", secure: true, level: 2 },
  ];

  const WIFI_INFO = {
    ip: "192.168.31.42",
    gateway: "192.168.31.1",
    dns: "192.168.31.1",
    mac: "A4:7B:9D:2E:61:0C",
  };

  const WIRED_INFO = {
    ip: "192.168.31.2",
    gateway: "192.168.31.1",
    dns: "223.5.5.5",
    mac: "A4:7B:9D:2E:61:0D",
  };

  const CPU_CORES = [
    { id: "c0", cluster: "big", label: "C0", freq: "2.26 GHz", usage: 34 },
    { id: "c1", cluster: "big", label: "C1", freq: "2.26 GHz", usage: 30 },
    { id: "c2", cluster: "big", label: "C2", freq: "2.26 GHz", usage: 26 },
    { id: "c3", cluster: "big", label: "C3", freq: "2.26 GHz", usage: 29 },
    { id: "c4", cluster: "little", label: "C4", freq: "1.80 GHz", usage: 18 },
    { id: "c5", cluster: "little", label: "C5", freq: "1.80 GHz", usage: 16 },
    { id: "c6", cluster: "little", label: "C6", freq: "1.80 GHz", usage: 14 },
    { id: "c7", cluster: "little", label: "C7", freq: "1.80 GHz", usage: 17 },
  ];

  /* Mali-G610 kbase exposes total busy/frequency, not per-core busy on the
     kernels checked so far. Keep the rows as a capability slot; unavailable
     cores show "—" instead of invented values. */
  const GPU_CORES = [
    { id: "g0", label: "C0", freq: "1.0 GHz", usage: 18, available: false },
    { id: "g1", label: "C1", freq: "1.0 GHz", usage: 12, available: false },
    { id: "g2", label: "C2", freq: "1.0 GHz", usage: 9, available: false },
    { id: "g3", label: "C3", freq: "1.0 GHz", usage: 6, available: false },
  ];

  const NPU_CORES = [
    { id: "n0", label: "C0", freq: "1.0 GHz", usage: 7 },
    { id: "n1", label: "C1", freq: "1.0 GHz", usage: 4 },
    { id: "n2", label: "C2", freq: "1.0 GHz", usage: 2 },
  ];

  /* RK3588 TS-ADC has seven channels (TOP/SoC, big core 0, big core 1,
     little core, CENTER, GPU, NPU). The final list is whatever the device
     tree exposes in /sys/class/thermal; missing zones are skipped or "—". */
  const TEMP_ZONES = [
    { id: "soc", label: "SoC", temp: 48, limit: 85 },
    { id: "big0", label: "A76-0", temp: 47, limit: 85 },
    { id: "big1", label: "A76-1", temp: 46, limit: 85 },
    { id: "little", label: "A55", temp: 43, limit: 85 },
    { id: "center", label: "Center", temp: 40, limit: 85 },
    { id: "gpu", label: "GPU", temp: 46, limit: 85 },
    { id: "npu", label: "NPU", temp: 45, limit: 85 },
  ];

  /* A storage list is just block devices with an optional mountpoint.
     The UI does not try to decide which one booted; SD, NVMe and USB are
     peers. Rows are generated from /sys/class/block, not hardcoded. */
  /* Detected at runtime in the real app:
       SoC/board  /proc/device-tree/compatible + model (fallback "—")
       OS         /etc/os-release PRETTY_NAME
       kernel     uname().release
       arch       uname().machine
       RAM        /proc/meminfo MemTotal
       CPU        /proc/stat cpuN + cpufreq
     This mock matches the reference board; no UI string hardcodes it. */
  const SYSTEM = {
    soc: "RK3588S",
    board: "—",
    os: "Ubuntu 24.04.1 LTS",
    kernel: "6.1.57-rockchip",
    arch: "aarch64",
    ramGb: 8,
    cpuCores: 8,
    cpuMaxFreq: "2.26 GHz",
    gpuName: "Mali-G610 MC4",
    gpuFreq: "1.0 GHz",
    npuName: "RKNN NPU",
    npuDesc: "6 TOPS",
    npuFreq: "1.0 GHz",
  };

  const STORAGE_DEVICES = [
    {
      id: "nvme", kind: "NVMe", name: "Fanxiang S500 Pro", model: "NVMe SSD",
      dev: "/dev/nvme0n1p2", mount: "/", fs: "ext4",
      used: 21.4, total: 64, removable: false,
    },
    {
      id: "sd", kind: "SD", name: "SanDisk Extreme", model: "SDXC",
      dev: "/dev/mmcblk1p1", mount: "/boot", fs: "vfat",
      used: 0.3, total: 32, removable: true,
    },
    {
      id: "usb", kind: "USB", name: "Samsung BAR", model: "USB 3.1",
      dev: "/dev/sda1", mount: "/media/usb0", fs: "exfat",
      used: 12.8, total: 32, removable: true,
    },
  ];

  const EXTRA_APPS = [
    { id: "music", letter: "M", a: "#5b4b8a", b: "#2d2348" },
    { id: "photos", letter: "P", a: "#2f6f8f", b: "#173849" },
    { id: "weather", letter: "W", a: "#3f719e", b: "#1b3149" },
    { id: "notes", letter: "N", a: "#8a7235", b: "#40331a" },
    { id: "camera", letter: "C", a: "#6d4f57", b: "#35252a" },
    { id: "clock", letter: "T", a: "#4c6250", b: "#243026" },
    { id: "radio", letter: "R", a: "#7a573a", b: "#39291c" },
    { id: "reader", letter: "B", a: "#4e5a77", b: "#252c3c" },
    { id: "store", letter: "S", a: "#3e6d62", b: "#1e342f" },
  ];

  const MARK = `<svg viewBox="0 0 24 24" aria-hidden="true"><rect x="3" y="3" width="8" height="8" rx="2" fill="currentColor"/><rect x="13" y="3" width="8" height="8" rx="2" fill="none" stroke="currentColor" stroke-width="1.6"/><rect x="3" y="13" width="8" height="8" rx="2" fill="none" stroke="currentColor" stroke-width="1.6"/><rect x="13" y="13" width="8" height="8" rx="2" fill="none" stroke="currentColor" stroke-width="1.6"/></svg>`;

  const ICONS = {
    display: `<rect x="3" y="4" width="18" height="13" rx="2"/><path d="M8 21h8M12 17v4"/>`,
    theme: `<circle cx="12" cy="12" r="8.5"/><path d="M12 3.5a8.5 8.5 0 0 0 0 17z" fill="currentColor" stroke="none"/>`,
    wallpaper: `<rect x="3" y="4" width="18" height="16" rx="2"/><circle cx="8.7" cy="9" r="1.6"/><path d="m21 15-4.6-4.6L6 20"/>`,
    language: `<circle cx="12" cy="12" r="9"/><path d="M3 12h18M12 3a14 14 0 0 1 0 18M12 3a14 14 0 0 0 0 18"/>`,
    hardware: `<rect x="6.5" y="6.5" width="11" height="11" rx="2"/><rect x="9.5" y="9.5" width="5" height="5" rx="1"/><path d="M9 2v3M15 2v3M9 19v3M15 19v3M2 9h3M2 15h3M19 9h3M19 15h3"/>`,
    network: `<path d="M2 8.7a15.5 15.5 0 0 1 20 0M5.2 12a10.8 10.8 0 0 1 13.6 0M8.5 15.4a6 6 0 0 1 7 0"/><circle cx="12" cy="19" r="1.1" fill="currentColor" stroke="none"/>`,
    about: `<circle cx="12" cy="12" r="9"/><path d="M12 11v5M12 8h.01"/>`,
    debug: `<rect x="3" y="4" width="18" height="16" rx="2"/><path d="m7 9 3 3-3 3M13 15h4"/>`,
    sun: `<circle cx="12" cy="12" r="3.6"/><path d="M12 2v2.2M12 19.8V22M2 12h2.2M19.8 12H22M4.9 4.9l1.6 1.6M17.5 17.5l1.6 1.6M19.1 4.9l-1.6 1.6M6.5 17.5l-1.6 1.6"/>`,
    image: `<rect x="3" y="4" width="18" height="16" rx="2"/><circle cx="8.5" cy="9" r="1.5"/><path d="m21 15-4-4L6 20"/>`,
    check: `<path d="m5 12 4.2 4.2L19 6.5"/>`,
    lock: `<rect x="5" y="10" width="14" height="10" rx="2"/><path d="M8 10V7a4 4 0 0 1 8 0v3"/>`,
    refresh: `<path d="M20 6v5h-5M4 18v-5h5"/><path d="M6.1 9A7 7 0 0 1 18.7 8M17.9 15A7 7 0 0 1 5.3 16"/>`,
    eye: `<path d="M2.2 12S5.5 5.8 12 5.8 21.8 12 21.8 12 18.5 18.2 12 18.2 2.2 12 2.2 12Z"/><circle cx="12" cy="12" r="3"/>`,
    eyeOff: `<path d="m3 3 18 18M10.6 6.1A10.8 10.8 0 0 1 12 6c6.5 0 9.8 6 9.8 6a18 18 0 0 1-2.4 3M6.7 6.8A18.6 18.6 0 0 0 2.2 12s3.3 6 9.8 6a10.3 10.3 0 0 0 4.5-1"/><path d="M9.9 9.9a3 3 0 0 0 4.2 4.2"/>`,
    backspace: `<path d="M21 6H9l-6 6 6 6h12a1 1 0 0 0 1-1V7a1 1 0 0 0-1-1Z"/><path d="m12 9 6 6M18 9l-6 6"/>`,
    shift: `<path d="m12 3 7 7h-4v7H9v-7H5z"/>`,
    wifi: `<path d="M2.5 8.5a14.5 14.5 0 0 1 19 0M5.7 11.8a10 10 0 0 1 12.6 0M8.9 15.1a5.7 5.7 0 0 1 6.2 0"/><circle cx="12" cy="19" r="1" fill="currentColor" stroke="none"/>`,
    power: `<path d="M12 2v7M6.3 5.8a8 8 0 1 0 11.4 0"/>`,
    plug: `<path d="M9 3v5M15 3v5M7 8h10v3a5 5 0 0 1-10 0zM12 16v5"/>`,
    memory: `<rect x="3" y="7" width="18" height="10" rx="2"/><path d="M7 7v10M11 7v10M15 7v10M19 7v10"/>`,
    storage: `<ellipse cx="12" cy="6" rx="8" ry="3"/><path d="M4 6v12c0 1.7 3.6 3 8 3s8-1.3 8-3V6"/><path d="M4 12c0 1.7 3.6 3 8 3s8-1.3 8-3"/>`,
    close: `<path d="m6 6 12 12M18 6 6 18"/>`,
    minus: `<path d="M6 12h12"/>`,
    info: `<circle cx="12" cy="12" r="8.5"/><path d="M12 11v6"/><circle cx="12" cy="7.8" r="1" fill="currentColor" stroke="none"/>`,
    chevronRight: `<path d="m9 5 7 7-7 7"/>`,
    chevronLeft: `<path d="m15 5-7 7 7 7"/>`,
    more: `<circle cx="5" cy="12" r="1.2" fill="currentColor" stroke="none"/><circle cx="12" cy="12" r="1.2" fill="currentColor" stroke="none"/><circle cx="19" cy="12" r="1.2" fill="currentColor" stroke="none"/>`,
    arrowRight: `<path d="M5 12h14M13 6l6 6-6 6"/>`,
  };

  function icon(name, size = 18, strokeWidth = 1.7) {
    const body = ICONS[name] || "";
    return `<svg viewBox="0 0 24 24" width="${size}" height="${size}" fill="none" stroke="currentColor" stroke-width="${strokeWidth}" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">${body}</svg>`;
  }

  function signal(level) {
    return `<span class="signal" data-level="${level}" aria-hidden="true"><i></i><i></i><i></i><i></i></span>`;
  }

  window.LDESK_DATA = {
    NAV, WALLPAPERS, NETWORKS, WIFI_INFO, WIRED_INFO, EXTRA_APPS,
    CPU_CORES, GPU_CORES, NPU_CORES, TEMP_ZONES, STORAGE_DEVICES, SYSTEM,
    MARK, ICONS, icon, signal,
  };
})();
