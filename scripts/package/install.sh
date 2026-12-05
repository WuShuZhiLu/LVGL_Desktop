#!/bin/sh
# 包内安装:在板机本地执行
# 首次安装和更新覆盖走同一条路径:先清理旧的生成资源,再全量拷贝
if [ "$(id -u)" -ne 0 ] && [ "${LDESK_PKG_NO_SUDO:-0}" != "1" ]
then
    if command -v sudo >/dev/null 2>&1
    then
        exec sudo "$0" "$@"
    fi
    echo "need root privileges: run as root or install sudo" >&2
    exit 1
fi
set -eu
. "$(dirname "$0")/common.sh"

mkdir -p "$REMOTE_BIN" "$REMOTE_CONF/boards" "$APPS_DIR" "$REMOTE_LANG" "$REMOTE_WALLPAPERS" "$REMOTE_FONTS" "$REMOTE_LIB"

# ---- 清理过时资源(只删本产品生成过的路径) ----
rm -f "$REMOTE_CONF/ldesk.conf" \
      "$REMOTE_CONF/wallpaper.jpg" \
      "$REMOTE_CONF/wallpaper.png" \
      "$REMOTE_CONF/wallpaper-800x480.raw" \
      "$REMOTE_CONF/wallpaper-480x800.raw"
rm -rf "$REMOTE_CONF/profiles" "$REMOTE_CONF/panels" "$REMOTE_CONF/lang"
rm -rf /usr/share/ldesk/wallpapers

# ---- 二进制 ----
cp -f "$PKG_FILES/bin/ldesk" "$PKG_FILES/bin/ldesk-app-host" "$REMOTE_BIN/"
chmod +x "$REMOTE_BIN/ldesk" "$REMOTE_BIN/ldesk-app-host"

# ---- 配置与资源 ----
cp -f "$PKG_FILES/conf/ldesk.ini" "$PKG_FILES/conf/zlog.conf" "$REMOTE_CONF/"
if [ -d "$PKG_FILES/conf/boards" ]
then
    cp -f "$PKG_FILES/conf/boards/"*.ini "$REMOTE_CONF/boards/"
fi
if [ -d "$PKG_FILES/opt/ldesk/lang" ]
then
    rm -rf "$REMOTE_LANG"
    mkdir -p "$REMOTE_LANG"
    cp -f "$PKG_FILES/opt/ldesk/lang/"*.ini "$REMOTE_LANG/"
fi
if [ -d "$PKG_FILES/opt/ldesk/wallpapers" ]
then
    rm -rf "$REMOTE_WALLPAPERS"
    mkdir -p "$REMOTE_WALLPAPERS"
    cp -f "$PKG_FILES/opt/ldesk/wallpapers/"* "$REMOTE_WALLPAPERS/"
fi
if [ -d "$PKG_FILES/opt/ldesk/fonts" ]
then
    rm -rf "$REMOTE_FONTS"
    mkdir -p "$REMOTE_FONTS"
    cp -f "$PKG_FILES/opt/ldesk/fonts/"* "$REMOTE_FONTS/"
fi
if [ -d "$PKG_FILES/opt/ldesk/lib" ]
then
    rm -rf "$REMOTE_LIB"
    mkdir -p "$REMOTE_LIB"
    cp -a "$PKG_FILES/opt/ldesk/lib/." "$REMOTE_LIB/"
fi
# libinput 1.20 硬编码 /usr/share/libinput;没有 quirks 会报 data files 缺失。
# 只在目录是本产品创建过的情况下清理旧 quirk,避免覆盖发行版自带数据。
if [ -d "$PKG_FILES/share/libinput" ]
then
    mkdir -p "$REMOTE_QUIRKS"
    if [ -f "$REMOTE_QUIRKS/.ldesk-quirks" ]
    then
        rm -f "$REMOTE_QUIRKS"/*.quirks
    fi
    cp -f "$PKG_FILES/share/libinput/"*.quirks "$REMOTE_QUIRKS/"
    : > "$REMOTE_QUIRKS/.ldesk-quirks"
fi

# ---- 应用:整目录替换,避免残留旧版本资源 ----
rm -rf "$APPS_DIR"
mkdir -p "$APPS_DIR"
cp -R "$PKG_FILES/apps/." "$APPS_DIR/"

echo "install/update ok: $REMOTE_BIN/ldesk $REMOTE_CONF/ldesk.ini"
