#!/bin/sh
# 包内卸载:在板机本地执行;应用数据默认保留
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

echo "uninstall:"
echo "  bin:  $REMOTE_BIN/ldesk $REMOTE_BIN/ldesk-app-host $REMOTE_BIN/ldesk-cast"
echo "  conf: $REMOTE_CONF (purge=$PURGE_CONFIG)"
echo "  apps: $APPS_DIR (purge=$PURGE_APPS)"
echo "  data: $REMOTE_DATA (purge=$PURGE_DATA)"

if [ "$YES" != "1" ]
then
    printf 'continue? [y/N] '
    read -r answer
    [ "$answer" = "y" ] || [ "$answer" = "Y" ] || exit 1
fi

rm -f "$REMOTE_BIN/ldesk" "$REMOTE_BIN/ldesk-app-host" "$REMOTE_BIN/ldesk-cast"

if [ "$PURGE_CONFIG" = "1" ]
then
    rm -rf "$REMOTE_CONF" "$REMOTE_WALLPAPERS" "$REMOTE_LANG" "$REMOTE_FONTS" "$REMOTE_LIB"
else
    rm -f "$REMOTE_CONF/ldesk.ini" "$REMOTE_CONF/zlog.conf"
    rm -rf "$REMOTE_LANG" "$REMOTE_WALLPAPERS" "$REMOTE_FONTS" "$REMOTE_LIB"
fi

[ "$PURGE_APPS" = "1" ] && rm -rf "$APPS_DIR"
[ "$PURGE_DATA" = "1" ] && rm -rf "$REMOTE_DATA"

# 只移除本包安装的 quirks 文件,保留发行版自带数据
if [ -d "$PKG_FILES/share/libinput" ] && [ -d "$REMOTE_QUIRKS" ]
then
    for quirk in "$PKG_FILES/share/libinput/"*.quirks
    do
        [ -e "$quirk" ] || continue
        rm -f "$REMOTE_QUIRKS/$(basename "$quirk")"
    done
    rm -f "$REMOTE_QUIRKS/.ldesk-quirks"
    rmdir "$REMOTE_QUIRKS" 2>/dev/null || true
fi

rm -f /etc/ld.so.conf.d/ldesk.conf
if command -v ldconfig >/dev/null 2>&1
then
    ldconfig
fi

echo "uninstall ok"
