#!/usr/bin/env bash
# Captures the docked editor headlessly in a fixed set of states (ROADMAP E8:
# real editor screenshots for before/after comparisons and CI).
#
#   scripts/editor-screenshots.sh [GAME_BINARY] [OUT_DIR] [PREFIX]
#
# GAME_BINARY defaults to build/release/game (an ENGINE_EDITOR=ON build),
# OUT_DIR to screenshots/editor, PREFIX to "editor" (files are
# <PREFIX>-<state>.png). Each state runs the game under Xvfb on Mesa's
# lavapipe with QUAT_WINDOW_SIZE (default 1600x900), QUAT_MAX_FRAMES and
# QUAT_SCREENSHOT, which copies the presented swapchain image -- the whole
# editor window with ImGui drawn, not just the scene viewport. The editor's
# startup hooks pick the state: QUAT_EDITOR_SELECT=<entity name> selects an
# entity, QUAT_EDITOR_FOCUS=<panel title>[,<panel title>] brings docked panels
# to the front, QUAT_EDITOR_STATE=palette|build|gizmo=rotate|log,... poses the
# palette, the Build & Export dialog, the gizmo and the Console
# (src/editor/shell/capture_hooks.hpp).
# A saved layout would change the captures, so QUAT_EDITOR_LAYOUT=default
# makes each run start from the default layout without touching the user's.
#
# Environment: VK_ICD_FILENAMES (default: the first lavapipe manifest found),
# CAPTURE_DT (simulated seconds per frame, default 1/15 s as in
# ci-screenshots.sh), EDITOR_SHOT_SIZE (WxH), EDITOR_SHOT_FRAMES (default
# 24), STATES (subset of the state names below), EDITOR_SHOT_ENV (extra
# VAR=value words for every state, e.g. QUAT_EDITOR_THEME=light). Exits 1
# when any state failed.
set -uo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
GAME="$(realpath -m "${1:-$ROOT/build/release/game}")"
OUT="$(realpath -m "${2:-$ROOT/screenshots/editor}")"
PREFIX="${3:-editor}"
SIZE="${EDITOR_SHOT_SIZE:-1600x900}"
FRAMES="${EDITOR_SHOT_FRAMES:-24}"
TIMEOUT="${SCENE_TIMEOUT:-300}"

# state | environment (space-separated VAR=value)
STATE_TABLE=(
  "default|"
  "inspector|QUAT_EDITOR_SELECT=metal_sphere"
  "assets|QUAT_EDITOR_FOCUS=Assets"
  "behaviour|QUAT_EDITOR_SELECT=metal_sphere QUAT_EDITOR_FOCUS=Behaviour"
  "console|QUAT_EDITOR_FOCUS=Console"
  "renderer-console|QUAT_EDITOR_SELECT=metal_sphere QUAT_EDITOR_FOCUS=Renderer,Console QUAT_EDITOR_STATE=log"
  "palette|QUAT_EDITOR_STATE=palette"
  "build-dialog|QUAT_EDITOR_STATE=build"
  "assets-selected|QUAT_EDITOR_FOCUS=Assets QUAT_EDITOR_ASSET=assets/audio/weather/thunder.wav"
  "assets-import|QUAT_EDITOR_FOCUS=Assets QUAT_EDITOR_ASSET=assets/meshes/morph/flapping_bird.gltf"
  "assets-references|QUAT_EDITOR_FOCUS=Assets QUAT_EDITOR_ASSET=assets/audio/weather/thunder.wav QUAT_EDITOR_ASSET_TAB=references"
)

die() { echo "editor-screenshots: $*" >&2; exit 2; }
[ -x "$GAME" ] || die "game binary not found or not executable: $GAME"
command -v xvfb-run >/dev/null || die "xvfb-run not found (apt install xvfb)"
if [ -z "${VK_ICD_FILENAMES:-}" ]; then
  icd="$(find /usr/share/vulkan/icd.d /opt/lavapipe -name 'lvp_icd*.json' 2>/dev/null | sort | head -n1)"
  [ -n "$icd" ] || die "no lavapipe ICD found (apt install mesa-vulkan-drivers)"
  export VK_ICD_FILENAMES="$icd"
fi
mkdir -p "$OUT" || die "cannot create $OUT"
screen_w="${SIZE%x*}"
screen_h="${SIZE#*x}"

failed=0
for row in "${STATE_TABLE[@]}"; do
  IFS='|' read -r state state_env <<<"$row"
  if [ -n "${STATES:-}" ]; then
    case " $STATES " in *" $state "*) ;; *) continue ;; esac
  fi
  ppm="$OUT/$PREFIX-$state.ppm"
  png="$OUT/$PREFIX-$state.png"
  log="$OUT/$PREFIX-$state.log"
  rm -f "$ppm" "$png"
  # shellcheck disable=SC2086 # the env lists are VAR=value words
  xvfb-run -a -s "-screen 0 $((screen_w + 64))x$((screen_h + 64))x24" \
    env SDL_VIDEO_DRIVER=x11 QUAT_NO_AUDIO=1 QUAT_NO_VSYNC=1 QUAT_EDITOR_LAYOUT=default \
        QUAT_WINDOW_SIZE="$SIZE" QUAT_MAX_FRAMES="$FRAMES" QUAT_FIXED_DT="${CAPTURE_DT:-0.0666667}" \
        QUAT_SCREENSHOT="$ppm" \
        $state_env ${EDITOR_SHOT_ENV:-} \
    timeout --kill-after=15 "$TIMEOUT" "$GAME" >"$log" 2>&1
  code=$?
  if [ "$code" -ne 0 ] || [ ! -s "$ppm" ]; then
    echo "editor-screenshots: $state failed (exit $code, log $log)" >&2
    failed=1
    continue
  fi
  python3 "$ROOT/scripts/ppm_to_png.py" "$ppm" "$png" && rm -f "$ppm"
  echo "wrote $png"
done
exit "$failed"
