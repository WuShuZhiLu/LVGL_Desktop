/* Fake filesystem for the file manager prototype. Sizes are bytes; dates are
   display strings. Folder rows link to another path in `files`. */

const FS = {
  "~": {
    label: "首页",
    entries: [
      { name: "Documents", type: "folder", target: "~/Documents", mtime: "2026-10-30 14:22" },
      { name: "Pictures", type: "folder", target: "~/Pictures", mtime: "2026-12-01 09:18" },
      { name: "Downloads", type: "folder", target: "~/Downloads", mtime: "2026-12-03 08:41" },
      { name: "Projects", type: "folder", target: "~/Projects", mtime: "2026-11-28 17:02" },
      { name: "notes.txt", type: "text", size: 1240, mtime: "2026-11-21 21:40" },
      { name: "tide.jpg", type: "image", size: 267000, mtime: "2026-11-30 10:25" },
      { name: "build-notes.md", type: "text", size: 3490, mtime: "2026-12-02 15:07" },
      { name: "ldesk-logo.svg", type: "file", size: 8120, mtime: "2026-10-17 12:03" },
      { name: ".config", type: "folder", target: "~/.config", mtime: "2026-11-20 08:12", hidden: true },
      { name: ".bashrc", type: "text", size: 310, mtime: "2026-09-02 19:31", hidden: true }
    ]
  },
  "~/.config": {
    label: ".config",
    entries: [
      { name: "ldesk", type: "folder", target: "~/Projects/ldesk", mtime: "2026-11-20 08:12", hidden: true }
    ]
  },
  "~/Documents": {
    label: "Documents",
    entries: [
      { name: "Archive", type: "folder", target: "~/Documents/Archive", mtime: "2026-09-12 11:30" },
      { name: "项目计划.md", type: "text", size: 5830, mtime: "2026-11-25 18:12" },
      { name: "硬件清单.txt", type: "text", size: 1090, mtime: "2026-11-18 09:55" },
      { name: "sample.jpg", type: "image", size: 267000, mtime: "2026-12-03 09:55" },
      { name: "release-notes.txt", type: "text", size: 4210, mtime: "2026-12-02 19:08" }
    ]
  },
  "~/Documents/Archive": {
    label: "Archive",
    entries: [
      { name: "2025-review.pdf", type: "file", size: 2480000, mtime: "2026-01-08 16:40" },
      { name: "old-wallpaper.jpg", type: "image", size: 1890000, mtime: "2025-12-19 13:24" }
    ]
  },
  "~/Pictures": {
    label: "Pictures",
    entries: [
      { name: "Screenshots", type: "folder", target: "~/Pictures/Screenshots", mtime: "2026-11-29 20:15" },
      { name: "tide.jpg", type: "image", size: 267000, mtime: "2026-11-30 10:25" },
      { name: "blue-rose.jpg", type: "image", size: 301000, mtime: "2026-11-30 10:25" },
      { name: "panel-photo.png", type: "image", size: 820000, mtime: "2026-11-12 14:06" }
    ]
  },
  "~/Pictures/Screenshots": {
    label: "Screenshots",
    entries: [
      { name: "settings-dark.png", type: "image", size: 460000, mtime: "2026-12-03 09:02" },
      { name: "settings-light.png", type: "image", size: 455000, mtime: "2026-12-03 09:03" },
      { name: "filemgr-list.png", type: "image", size: 512000, mtime: "2026-12-03 10:11" }
    ]
  },
  "~/Downloads": {
    label: "Downloads",
    entries: [
      { name: "ldesk-0.1.0-aarch64.tar", type: "file", size: 18200000, mtime: "2026-12-03 08:41" },
      { name: "firmware.bin", type: "file", size: 65536000, mtime: "2026-11-22 19:30" },
      { name: "release-notes.txt", type: "text", size: 4210, mtime: "2026-12-02 19:08" }
    ]
  },
  "~/Projects": {
    label: "Projects",
    entries: [
      { name: "ldesk", type: "folder", target: "~/Projects/ldesk", mtime: "2026-12-03 09:47" },
      { name: "font-subset", type: "folder", target: "~/Projects/font-subset", mtime: "2026-11-16 12:20" }
    ]
  },
  "~/Projects/ldesk": {
    label: "ldesk",
    entries: [
      { name: "apps", type: "folder", target: "~/Projects/ldesk/apps", mtime: "2026-12-03 09:40" },
      { name: "docs", type: "folder", target: "~/Projects/ldesk/docs", mtime: "2026-12-02 17:54" },
      { name: "README.md", type: "text", size: 8900, mtime: "2026-12-01 10:12" },
      { name: "CMakeLists.txt", type: "text", size: 21300, mtime: "2026-12-02 15:50" }
    ]
  },
  "~/Projects/font-subset": {
    label: "font-subset",
    entries: [
      { name: "subset-notes.txt", type: "text", size: 2100, mtime: "2026-11-16 12:20" }
    ]
  },
  "/": {
    label: "根目录",
    system: true,
    entries: [
      { name: "bin", type: "folder", target: "/bin", mtime: "2026-12-02 08:58", system: true },
      { name: "boot", type: "folder", target: "/boot", mtime: "2026-04-18 18:28", system: true },
      { name: "dev", type: "folder", target: "/dev", mtime: "2026-12-02 11:13", system: true },
      { name: "etc", type: "folder", target: "/etc", mtime: "2026-12-03 08:35", system: true },
      { name: "home", type: "folder", target: "/home", mtime: "2026-08-26 10:47", system: true },
      { name: "lib", type: "folder", target: "/lib", mtime: "2026-12-01 14:55", system: true },
      { name: "lost+found", type: "folder", target: "/lost+found", mtime: "2026-08-26 10:47", system: true },
      { name: "media", type: "folder", target: "/media", mtime: "2026-09-09 22:15", system: true },
      { name: "mnt", type: "folder", target: "/mnt", mtime: "2026-08-26 10:47", system: true },
      { name: "opt", type: "folder", target: "/opt", mtime: "2026-11-28 17:00", system: true },
      { name: "proc", type: "folder", target: "/proc", mtime: "2026-12-03 09:58", system: true },
      { name: "root", type: "folder", target: "/root", mtime: "2026-08-26 10:47", system: true },
      { name: "run", type: "folder", target: "/run", mtime: "2026-12-03 09:58", system: true },
      { name: "sbin", type: "folder", target: "/sbin", mtime: "2026-12-02 08:58", system: true },
      { name: "srv", type: "folder", target: "/srv", mtime: "2026-08-26 10:47", system: true },
      { name: "sys", type: "folder", target: "/sys", mtime: "2026-12-03 09:58", system: true },
      { name: "tmp", type: "folder", target: "/tmp", mtime: "2026-12-03 09:58", system: true },
      { name: "usr", type: "folder", target: "/usr", mtime: "2026-12-02 08:58", system: true },
      { name: "var", type: "folder", target: "/var", mtime: "2026-12-03 09:58", system: true }
    ]
  },
  "/etc": {
    label: "etc",
    system: true,
    entries: [
      { name: "network", type: "folder", target: "/etc/network", mtime: "2026-11-20 09:30", system: true },
      { name: "ssh", type: "folder", target: "/etc/ssh", mtime: "2026-11-20 09:30", system: true },
      { name: "systemd", type: "folder", target: "/etc/systemd", mtime: "2026-12-01 14:55", system: true },
      { name: "fstab", type: "text", size: 720, mtime: "2026-11-18 08:22", system: true },
      { name: "hostname", type: "text", size: 12, mtime: "2026-08-26 10:47", system: true },
      { name: "hosts", type: "text", size: 220, mtime: "2026-10-12 16:44", system: true },
      { name: "os-release", type: "text", size: 380, mtime: "2026-11-18 08:22", system: true }
    ]
  },
  "/etc/network": {
    label: "network",
    system: true,
    entries: [
      { name: "interfaces", type: "text", size: 1250, mtime: "2026-11-20 09:30", system: true }
    ]
  },
  "/etc/ssh": {
    label: "ssh",
    system: true,
    entries: [
      { name: "sshd_config", type: "text", size: 3280, mtime: "2026-11-20 09:30", system: true }
    ]
  },
  "/etc/systemd": {
    label: "systemd",
    system: true,
    entries: [
      { name: "system", type: "folder", target: "/etc/systemd/system", mtime: "2026-12-01 14:55", system: true }
    ]
  },
  "/etc/systemd/system": {
    label: "system",
    system: true,
    entries: [
      { name: "ldesk.service", type: "text", size: 640, mtime: "2026-12-01 14:55", system: true }
    ]
  },
  "/home": {
    label: "home",
    system: true,
    entries: [
      { name: "wushuzhilu", type: "folder", target: "~", mtime: "2026-12-01 14:56", system: true }
    ]
  }
};

const TEXT_SAMPLES = {
  "notes.txt": "LDESK 文件管理器\n\n- small(<6\") 使用手机布局\n- default(≥6\") 使用桌面布局\n- 鼠标/键盘和竖屏不改变布局分类\n- 普通模式只显示用户目录\n- Root 模式显示系统目录\n\n预览、位置抽屉、新建文件夹都可以点。\n",
  "build-notes.md": "# Build notes\n\ncmake -S . -B build-sim -DLDESK_BUILD_SIM=ON\ncmake --build build-sim -j4\nctest --test-dir build-sim\n\n# The image preview uses ldesk_image_cover so any\n# aspect ratio is cropped around the center.\n",
  "项目计划.md": "# 文件管理器计划\n\n## 第一阶段\n\n- 浏览、位置、预览\n- 新建文件夹\n- Root 模式\n\n## 第二阶段\n\n- 重命名、删除、复制\n- 缩略图缓存\n- 全量 CJK 字体\n",
  "硬件清单.txt": "RK3588S\n3.5in DSI 480x800, rotation 90\n7in 800x600 test panel\nUSB touch + mouse + keyboard\n",
  "release-notes.txt": "ldesk 0.1.0\n\n- Settings: display/network/about\n- Terminal: tabs, shell, keyboard\n- Files: browse, preview, root mode\n",
  "README.txt": "This is a removable media placeholder. In production this\nfolder is a mounted SD card or USB drive detected from /proc/mounts.\n",
  "README.md": "# ldesk\n\nEmbedded Linux desktop for RK3588S.\n\n## Apps\n\n- settings\n- terminal\n- filemgr\n",
  "CMakeLists.txt": "cmake_minimum_required(VERSION 3.20)\nproject(ldesk C CXX)\n\nadd_subdirectory(src)\nadd_subdirectory(apps)\n",
  "subset-notes.txt": "Font subset notes: ASCII plus the language file glyphs.\nArbitrary filenames still need a full CJK face.\n",
  "fstab": "/dev/root  /  ext4  defaults  0 1\n",
  "hostname": "ldesk\n",
  "hosts": "127.0.0.1 localhost\n127.0.1.1 ldesk\n",
  "os-release": "NAME=\"Ubuntu\"\nVERSION=\"24.04 LTS\"\nID=ubuntu\n",
  "interfaces": "auto lo\niface lo inet loopback\n\nauto eth0\niface eth0 inet dhcp\n",
  "sshd_config": "Port 22\nPermitRootLogin no\nPasswordAuthentication yes\n",
  "ldesk.service": "[Unit]\nDescription=ldesk shell\nAfter=multi-user.target\n\n[Service]\nExecStart=/usr/local/bin/ldesk\nRestart=always\n\n[Install]\nWantedBy=multi-user.target\n"
};

const IMAGE_PATHS = {
  "tide.jpg": "wallpapers/tide.jpg",
  "sample.jpg": "wallpapers/tide.jpg",
  "blue-rose.jpg": "wallpapers/blue-rose.jpg",
  "old-wallpaper.jpg": "wallpapers/blue-rose.jpg",
  "panel-photo.png": "wallpapers/tide.jpg",
  "settings-dark.png": "wallpapers/blue-rose.jpg",
  "settings-light.png": "wallpapers/blue-rose.jpg",
  "filemgr-list.png": "wallpapers/tide.jpg"
};
