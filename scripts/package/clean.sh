#!/bin/sh
# 包内清理:只移除旧版本安装、当前版本已不再提供的路径。
# 当前版本仍提供的文件由 install.sh 覆盖;完整卸载用 uninstall.sh。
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

echo "clean obsolete:"
echo "  apps: $APPS_DIR/imageviewer $APPS_DIR/mediaplayer"
echo "  res:  /usr/share/ldesk/wallpapers"
echo "  quirks: $REMOTE_QUIRKS"

if [ "$YES" != "1" ]
then
    printf 'continue? [y/N] '
    read -r answer
    [ "$answer" = "y" ] || [ "$answer" = "Y" ] || exit 1
fi

# v0.2.0: 独立的图片查看器/媒体播放器合并为 media。
rm -rf "$APPS_DIR/imageviewer" "$APPS_DIR/mediaplayer"

# 历史版本遗留路径
rm -rf /usr/share/ldesk/wallpapers

# 旧版本安装的 quirks 由 install.sh 重新安装当前集合;
# 只移除本产品安装的文件,保留发行版自带数据。
if [ -f "$REMOTE_QUIRKS/.ldesk-quirks" ]
then
    rm -f "$REMOTE_QUIRKS"/*.quirks "$REMOTE_QUIRKS/.ldesk-quirks"
    rmdir "$REMOTE_QUIRKS" 2>/dev/null || true
fi

echo "clean ok"
