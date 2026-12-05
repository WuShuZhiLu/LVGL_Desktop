#!/usr/bin/env bash
# Regenerate the WOFF subsets used by the terminal prototype.
set -euo pipefail

here="$(cd "$(dirname "$0")/.." && pwd)"
root="$(cd "$here/../.." && pwd)"
out="$here/fonts"
text="$(mktemp)"
trap 'rm -f "$text"' EXIT

mkdir -p "$out"
cat "$here/index.html" "$here/app.js" > "$text"

subset() {
  local src="$1" dst="$2"
  python3 -m fontTools.subset "$src" \
    --text-file="$text" \
    --flavor=woff \
    --no-hinting \
    --layout-features='*' \
    --name-IDs='*' \
    --output-file="$out/$dst"
  printf '%-38s %s\n' "$dst" "$(du -h "$out/$dst" | cut -f1)"
}

subset "$root/third_party/lvgl/tests/src/test_files/fonts/noto/NotoSansSC-Regular.ttf" "NotoSansSC-subset.woff"
subset "$root/third_party/lvgl/scripts/built_in_font/Montserrat-Medium.ttf" "Montserrat-Medium-subset.woff"
subset "$root/third_party/lvgl/demos/multilang/assets/fonts/Montserrat-SemiBold.ttf" "Montserrat-SemiBold-subset.woff"
subset "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf" "DejaVuSansMono-subset.woff"
