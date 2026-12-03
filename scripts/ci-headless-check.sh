#!/usr/bin/env bash
# Headless present mode must render exactly what the windowed path renders
# (ROADMAP S11.3, issue #394). Re-renders scenes that scripts/ci-screenshots.sh
# already rendered under Xvfb (kept as full-resolution PPMs with KEEP_PPM),
# this time with HEADLESS=1 (QUAT_HEADLESS=1: no display server, no window
# surface, an offscreen ring of images), and requires byte-identical frames
# (scripts/compare_ppm.py with no tolerance).
#
#   scripts/ci-headless-check.sh GAME_BINARY WINDOWED_DIR OUT_DIR SCENE[:editor]...
#
# ":editor" masks what an editor scene draws from the measured frame time,
# which differs between any two runs (windowed or not): the status bar (the
# bottom 32 rows) and the viewport stats overlay's fps line, at the 1600x900
# default layout of CI's editor rows. Everything else must match exactly.
EDITOR_MASK=(--ignore-bottom 32 --ignore-rect 1060,66,140,30)
#
# Scenes outside this runner's SHARD are skipped (each shard checks the ones
# it rendered). A scene whose windowed capture is missing is reported as a
# warning (the Screenshots step already failed it). Exits 1 when any frame
# differs or the headless render failed, 2 on bad arguments.
set -uo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
[ $# -ge 4 ] || { echo "usage: $0 GAME WINDOWED_DIR OUT_DIR SCENE..." >&2; exit 2; }
GAME=$1
WINDOWED=$2
OUT=$3
shift 3

# The scenes must exist in the table: a renamed or removed one would
# otherwise silently check nothing.
all=$(env -u SHARD "$ROOT/scripts/ci-screenshots.sh" --list) || exit 2
mine=$("$ROOT/scripts/ci-screenshots.sh" --list) || exit 2
scenes=""
declare -A masked=()
for arg in "$@"; do
  scene=${arg%%:*}
  case "$arg" in
    "$scene") masked[$scene]=0 ;;
    "$scene:editor") masked[$scene]=1 ;;
    *) echo "::error title=Headless check::$arg: expected SCENE or SCENE:editor"; exit 2 ;;
  esac
  if ! grep -qxF "$scene" <<<"$all"; then
    echo "::error title=Headless check::$scene is not a scene of scripts/ci-screenshots.sh"
    exit 1
  fi
  if grep -qxF "$scene" <<<"$mine"; then scenes="$scenes $scene"; fi
done
scenes="${scenes# }"
if [ -z "$scenes" ]; then
  echo "No headless-check scene in shard ${SHARD:-1/1}"
  exit 0
fi

# The render's own failures show up below as a missing capture.
GITHUB_STEP_SUMMARY="" HEADLESS=1 KEEP_PPM="$scenes" SCENES="$scenes" \
  "$ROOT/scripts/ci-screenshots.sh" "$GAME" "$OUT" >/dev/null || true
status=0
for scene in $scenes; do
  if [ ! -f "$WINDOWED/$scene.ppm" ]; then
    echo "::warning title=Headless check::$scene: no windowed capture (see the Screenshots step)"
    continue
  fi
  if [ ! -f "$OUT/$scene.ppm" ]; then
    echo "::error title=Headless check::$scene: the headless render produced no frame ($OUT/$scene.log)"
    grep -v -e '__unw_add_dynamic_fde' "$OUT/$scene.log" 2>/dev/null | tail -n 30
    status=1
    continue
  fi
  mask=()
  [ "${masked[$scene]}" = 1 ] && mask=("${EDITOR_MASK[@]}")
  if ! result=$(python3 "$ROOT/scripts/compare_ppm.py" "$WINDOWED/$scene.ppm" "$OUT/$scene.ppm" \
                 "${mask[@]}"); then
    echo "::error title=Headless frame differs::$scene: $result"
    status=1
  else
    echo "$scene: headless = windowed ($result)"
  fi
done
exit "$status"
