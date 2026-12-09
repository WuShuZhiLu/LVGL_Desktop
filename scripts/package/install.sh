#!/bin/sh
# 包内安装:在板机本地执行,只安装包内新内容
# 清除旧版本内容用 clean.sh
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

# ---- 二进制 ----
cp -f "$PKG_FILES/bin/ldesk" "$PKG_FILES/bin/ldesk-app-host" "$PKG_FILES/bin/ldesk-cast" "$REMOTE_BIN/"
chmod +x "$REMOTE_BIN/ldesk" "$REMOTE_BIN/ldesk-app-host" "$REMOTE_BIN/ldesk-cast"

# ---- 配置与资源 ----
cp -f "$PKG_FILES/conf/ldesk.ini" "$PKG_FILES/conf/zlog.conf" "$REMOTE_CONF/"
if [ -d "$PKG_FILES/conf/boards" ]
then
    cp -f "$PKG_FILES/conf/boards/"*.ini "$REMOTE_CONF/boards/"
fi
if [ -d "$PKG_FILES/opt/ldesk/lang" ]
then
    mkdir -p "$REMOTE_LANG"
    cp -f "$PKG_FILES/opt/ldesk/lang/"*.ini "$REMOTE_LANG/"
fi
if [ -d "$PKG_FILES/opt/ldesk/wallpapers" ]
then
    mkdir -p "$REMOTE_WALLPAPERS"
    cp -f "$PKG_FILES/opt/ldesk/wallpapers/"* "$REMOTE_WALLPAPERS/"
fi
if [ -d "$PKG_FILES/opt/ldesk/fonts" ]
then
    mkdir -p "$REMOTE_FONTS"
    cp -f "$PKG_FILES/opt/ldesk/fonts/"* "$REMOTE_FONTS/"
fi
if [ -d "$PKG_FILES/opt/ldesk/lib" ]
then
    mkdir -p "$REMOTE_LIB"
    # Remove stale device libs from older ldesk packages. The board image owns
    # RGA/MPP; the product lib dir is for our bundled third-party runtime.
    rm -f "$REMOTE_LIB"/librga.so* "$REMOTE_LIB"/librockchip_mpp.so* \
          "$REMOTE_LIB"/librockchip_vpu.so*
    cp -a "$PKG_FILES/opt/ldesk/lib/." "$REMOTE_LIB/"
fi

# Make /opt/ldesk/lib part of the system loader search path. The loader checks
# this before its normal system dirs; missing libs still fall through to the
# board image.
if command -v ldconfig >/dev/null 2>&1
then
    mkdir -p /etc/ld.so.conf.d
    printf '%s\n' "$REMOTE_LIB" > /etc/ld.so.conf.d/ldesk.conf
    ldconfig
fi
# libinput 1.20 硬编码 /usr/share/libinput;没有 quirks 会报 data files 缺失。
# .ldesk-quirks 标记本目录下的 quirk 文件由本产品安装。
if [ -d "$PKG_FILES/share/libinput" ]
then
    mkdir -p "$REMOTE_QUIRKS"
    cp -f "$PKG_FILES/share/libinput/"*.quirks "$REMOTE_QUIRKS/"
    : > "$REMOTE_QUIRKS/.ldesk-quirks"
fi

# ---- 应用 ----
cp -R "$PKG_FILES/apps/." "$APPS_DIR/"

echo "install ok: $REMOTE_BIN/ldesk $REMOTE_BIN/ldesk-app-host $REMOTE_BIN/ldesk-cast"
