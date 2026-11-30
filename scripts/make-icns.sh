#!/usr/bin/env bash
# macOS: AppIcon.icns from the generated icon PNGs (#236), every iconset slot
# filled from the exact-size image (no resampling):
#
#   scripts/make-icns.sh <png-dir> <out.icns>
#
# <png-dir> holds quat-3d-<size>.png for 16, 32, 64, 128, 256, 512 and 1024
# (assets/branding/png, written by scripts/gen-branding-icons.py).
set -euo pipefail
[ $# -eq 2 ] || { echo "usage: $0 <png-dir> <out.icns>" >&2; exit 2; }
src=$1
out=$2
command -v iconutil > /dev/null || { echo "iconutil not found (macOS only)" >&2; exit 1; }
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
set_dir="$work/AppIcon.iconset"
mkdir -p "$set_dir"
for s in 16 32 128 256 512; do
  for f in "$src/quat-3d-$s.png" "$src/quat-3d-$((s * 2)).png"; do
    [ -f "$f" ] || { echo "missing $f (run scripts/gen-branding-icons.py)" >&2; exit 1; }
  done
  cp "$src/quat-3d-$s.png" "$set_dir/icon_${s}x${s}.png"
  cp "$src/quat-3d-$((s * 2)).png" "$set_dir/icon_${s}x${s}@2x.png"
done
mkdir -p "$(dirname "$out")"
iconutil -c icns "$set_dir" -o "$out"
