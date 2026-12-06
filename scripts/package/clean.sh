#!/bin/sh
# 包内清理:在板机本地执行,清除之前版本安装的全部内容(应用数据保留)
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

echo "clean:"
echo "  bin:  $REMOTE_BIN/ldesk $REMOTE_BIN/ldesk-app-host $REMOTE_BIN/ldesk-cast"
echo "  conf: $REMOTE_CONF"
echo "  apps: $APPS_DIR"
echo "  res:  $REMOTE_WALLPAPERS $REMOTE_LANG $REMOTE_FONTS $REMOTE_LIB"

if [ "$YES" != "1" ]
then
    printf 'continue? [y/N] '
    read -r answer
    [ "$answer" = "y" ] || [ "$answer" = "Y" ] || exit 1
fi

rm -f "$REMOTE_BIN/ldesk" "$REMOTE_BIN/ldesk-app-host" "$REMOTE_BIN/ldesk-cast"

# 配置与资源整目录删除
rm -rf "$REMOTE_CONF" "$APPS_DIR"
rm -rf "$REMOTE_WALLPAPERS" "$REMOTE_LANG" "$REMOTE_FONTS" "$REMOTE_LIB"

# 历史版本遗留路径
rm -rf /usr/share/ldesk/wallpapers

# 只移除本产品安装的 quirks 文件,保留发行版自带数据
if [ -f "$REMOTE_QUIRKS/.ldesk-quirks" ]
then
    rm -f "$REMOTE_QUIRKS"/*.quirks "$REMOTE_QUIRKS/.ldesk-quirks"
    rmdir "$REMOTE_QUIRKS" 2>/dev/null || true
fi

echo "clean ok"
