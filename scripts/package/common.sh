#!/bin/sh
# 包内公共配置读取(在板机本地执行,不做任何 ssh/scp)
PKG_ROOT="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"
PKG_FILES="$PKG_ROOT/files"

REMOTE_BIN=/usr/local/bin
REMOTE_CONF=/etc/ldesk
REMOTE_DATA=/var/lib/ldesk/apps
REMOTE_WALLPAPERS=/opt/ldesk/wallpapers
REMOTE_LANG=/opt/ldesk/lang
REMOTE_FONTS=/opt/ldesk/fonts
REMOTE_LIB=/opt/ldesk/lib
REMOTE_QUIRKS=/usr/share/libinput
APPS_DIR=/opt/ldesk/apps
KEEP_APPS=""
PRUNE_APPS=1
PURGE_CONFIG=0
PURGE_APPS=1
PURGE_DATA=0
YES=0

if [ -f "$PKG_ROOT/deploy.ini" ]
then
    while IFS='=' read -r raw_key raw_value || [ -n "$raw_key" ]
    do
        key="$(printf '%s' "$raw_key" | tr -d ' \t')"
        case "$key" in
            REMOTE_BIN)   REMOTE_BIN="$raw_value" ;;
            REMOTE_CONF)  REMOTE_CONF="$raw_value" ;;
            REMOTE_DATA)  REMOTE_DATA="$raw_value" ;;
            REMOTE_QUIRKS) REMOTE_QUIRKS="$raw_value" ;;
            APPS_DIR)     APPS_DIR="$raw_value" ;;
            KEEP_APPS)    KEEP_APPS="$raw_value" ;;
            PRUNE_APPS)   PRUNE_APPS="$raw_value" ;;
            PURGE_CONFIG) PURGE_CONFIG="$raw_value" ;;
            PURGE_APPS)   PURGE_APPS="$raw_value" ;;
            PURGE_DATA)   PURGE_DATA="$raw_value" ;;
            YES)          YES="$raw_value" ;;
        esac
    done < "$PKG_ROOT/deploy.ini"
fi

is_kept()
{
    app="$1"
    oldIFS="$IFS"
    IFS=','
    for item in $KEEP_APPS
    do
        if [ "$item" = "$app" ]
        then
            IFS="$oldIFS"
            return 0
        fi
    done
    IFS="$oldIFS"
    return 1
}
