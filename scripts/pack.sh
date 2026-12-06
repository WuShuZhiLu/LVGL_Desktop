#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# @file    pack.sh
# @brief   把构建产物 + 配置 + 包内安装/更新/卸载脚本打成普通 tar(无 gzip 依赖)
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
VERSION="$(sed -n 's/^project(ldesk VERSION \([0-9][0-9.]*\).*/\1/p' "$ROOT/CMakeLists.txt")"
VERSION="${VERSION:-0.2.0}"
BUILD_DIR="$ROOT/build"
ARCH="aarch64"
DIST_DIR="$ROOT/dist"
NAME="ldesk-${VERSION}-${ARCH}"
STAGE="$(mktemp -d /tmp/ldesk-pack-XXXXXX)"
trap 'rm -rf "$STAGE"' EXIT

for file in "$BUILD_DIR/ldesk" "$BUILD_DIR/ldesk-app-host" "$BUILD_DIR/ldesk-cast" \
            "$BUILD_DIR/apps/terminal/libterminal.so" \
            "$BUILD_DIR/apps/settings/libsettings.so" \
            "$BUILD_DIR/apps/filemgr/libfilemgr.so" \
            "$BUILD_DIR/apps/imageviewer/libimageviewer.so" \
            "$BUILD_DIR/apps/mediaplayer/libmediaplayer.so"
do
    if [[ ! -e "$file" ]]
    then
        echo "missing build artifact: $file" >&2
        echo "build first: ./configure ... && cmake --build build" >&2
        exit 1
    fi
done

PKG="$STAGE/$NAME"
mkdir -p "$PKG/files/bin" \
         "$PKG/files/apps" \
         "$PKG/files/conf/profiles" \
         "$PKG/files/conf/panels" \
         "$PKG/docs"

cp "$BUILD_DIR/ldesk" "$BUILD_DIR/ldesk-app-host" "$BUILD_DIR/ldesk-cast" "$PKG/files/bin/"
for app in terminal settings filemgr imageviewer mediaplayer
do
    mkdir -p "$PKG/files/apps/$app"
    cp -r "$BUILD_DIR/apps/$app/." "$PKG/files/apps/$app/"
done
cp "$ROOT/conf/ldesk.ini" "$ROOT/conf/zlog.conf" "$PKG/files/conf/"
mkdir -p "$PKG/files/conf/boards"
cp "$ROOT/conf/boards/"*.ini "$PKG/files/conf/boards/"
mkdir -p "$PKG/files/opt/ldesk/lang" "$PKG/files/opt/ldesk/wallpapers" \
         "$PKG/files/opt/ldesk/fonts" "$PKG/files/opt/ldesk/lib"
cp "$ROOT/conf/lang/"*.ini "$PKG/files/opt/ldesk/lang/"
cp "$ROOT/resources/wallpapers/"* "$PKG/files/opt/ldesk/wallpapers/"
cp "$ROOT/resources/fonts/"*.ttf "$PKG/files/opt/ldesk/fonts/"
cp "$ROOT/resources/fonts/"*.txt "$PKG/files/opt/ldesk/fonts/"
cp -a "$ROOT/resources/libinput/arm64/." "$PKG/files/opt/ldesk/lib/"
# libinput 1.20 hard-codes /usr/share/libinput; the quirks must ship with it.
mkdir -p "$PKG/files/share/libinput"
cp "$ROOT/resources/libinput/quirks/"*.quirks "$PKG/files/share/libinput/"

cp "$ROOT/scripts/package/common.sh" \
   "$ROOT/scripts/package/install.sh" \
   "$ROOT/scripts/package/clean.sh" \
   "$ROOT/scripts/package/uninstall.sh" \
   "$ROOT/scripts/ppm2png.py" \
   "$PKG/"
chmod +x "$PKG/common.sh" "$PKG/install.sh" "$PKG/clean.sh" "$PKG/uninstall.sh"

cp "$ROOT/deploy.ini" "$PKG/"
cp "$ROOT/docs/HARDWARE_TEST.md" "$ROOT/docs/BUILD.md" "$PKG/docs/"
cp "$ROOT/README.md" "$PKG/"
echo "$VERSION" > "$PKG/VERSION"

mkdir -p "$DIST_DIR"
# 固定时间戳与顺序,保证相同源码得到相同哈希(便于验证)
find "$STAGE" -exec touch -t 202001010000 {} +
tar --sort=name --owner=0 --group=0 --numeric-owner \
    -cf "$DIST_DIR/$NAME.tar" -C "$STAGE" "$NAME"
( cd "$DIST_DIR" && sha256sum "$NAME.tar" > "$NAME.tar.sha256" )

echo "package: $DIST_DIR/$NAME.tar"
echo "sha256:  $DIST_DIR/$NAME.tar.sha256"
echo
tar -tf "$DIST_DIR/$NAME.tar" | sed -n '1,30p'
