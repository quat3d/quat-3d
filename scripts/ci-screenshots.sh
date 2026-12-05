#!/usr/bin/env bash
# Renders a fixed set of engine scenes headlessly and converts each final
# frame to PNG (CI's `Screenshots` step; runs locally too).
#
#   scripts/ci-screenshots.sh [GAME_BINARY] [OUT_DIR]
#   scripts/ci-screenshots.sh --list    # the scene names it would render
#
# The scenes are the rows in scripts/screenshots/<scene>.json, one file each
# (fields: scripts/screenshot_rows.py; adding one: docs/DEVELOPMENT.md,
# "Screenshots").
#
# GAME_BINARY defaults to build/release/game, OUT_DIR to screenshots/. Each
# scene runs the game under Xvfb (xvfb-run) on Mesa's lavapipe with audio
# muted, a frame budget (QUAT_MAX_FRAMES + QUAT_SCREENSHOT) and a timeout, so
# a hang fails that scene instead of wedging the job. Writes to OUT_DIR:
#   <scene>.png      the final frame (downscaled 2x when >= 1280 px wide,
#                    except editor scenes: their UI text must stay readable)
#   <scene>.log      the scene's stdout + stderr
#   results.tsv      scene, status (ok / crashed (exit N) / timed out / no image),
#                    seconds, description, the row's timeout in seconds, and
#                    the seconds the game's capture settle waited for
#                    asynchronous work ("-" when it wrote no report;
#                    src/app/capture_settle.hpp; a settle that timed out is a
#                    bad capture) — read by check_capture.py --results (which
#                    warns about ok rows near their timeout, #355) and
#                    ci-publish-screenshots.sh
#   summary.md       the results table, with the log tail of every failure
#   renderer.txt     which renderer drew the frames (scripts/renderer_id.py:
#                    lavapipe, nvidia-l4, ...), from the logs
# summary.md is also appended to $GITHUB_STEP_SUMMARY when set. Exits 1 when
# any scene failed.
#
# Environment: VK_ICD_FILENAMES (default: the first lavapipe manifest found),
# SCENE_TIMEOUT (seconds per scene, default 300; a row may raise its own with
# "timeout"), SCENES (space-separated subset of the scene names), KEEP_PPM
# (space-separated scene names whose full-resolution <scene>.ppm is kept next
# to the PNG: CI's determinism check compares them, scripts/compare_ppm.py),
# CAPTURE_DT (seconds each frame advances, default 8/120 = 1/15 s; a row may
# set its own QUAT_FIXED_DT), SHARD (K/N: render only shard K of N, see the
# rows' "shard" below; CI's full tier renders three shards on parallel
# runners, #270), HEADLESS (1: render in headless present mode,
# QUAT_HEADLESS=1, without Xvfb or a window surface — ROADMAP S11.3; the
# frames are byte-identical to the windowed ones, which
# scripts/ci-headless-check.sh verifies in CI).
set -uo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
# The selected rows (SHARD, SCENES) through scripts/screenshot_rows.py.
rows_py() {
  python3 "$ROOT/scripts/screenshot_rows.py" "$@" --shard "${SHARD:-}" --scenes "${SCENES:-}"
}

# --list: the selected scene names, one per line (CI's Capture checks expect
# a results.tsv row for each).
if [ "${1:-}" = --list ]; then
  rows_py list
  exit
fi

GAME="$(realpath -m -- "${1:-$ROOT/build/release/game}")"
OUT="$(realpath -m -- "${2:-$ROOT/screenshots}")"
TIMEOUT="${SCENE_TIMEOUT:-300}"
# Simulated time per frame. Captures run with a fixed frame time so they are
# reproducible (#128); the engine's default for bounded runs is 1/60 s, but
# these frame counts were chosen when each lavapipe frame (always slower than
# 1/15 s) advanced the simulation by SimClock's 1/15 s cap, so the captures
# keep that span: 90 frames of the physics scene are 6 simulated seconds.
# Auto exposure settles every frame in bounded runs (QUAT_SETTLE_EXPOSURE).
CAPTURE_DT="${CAPTURE_DT:-0.0666667}"

# The rows: one JSON file per scene in scripts/screenshots/<scene>.json
# (#369), read through scripts/screenshot_rows.py, which documents the
# fields (frames, env, caption, timeout, assets manifest, editor, capture
# checks, CI shard, HDRIs, notes) and validates them. Frame counts (each
# frame CAPTURE_DT = 1/15 s of simulated time): TAA history settles within
# ~30 frames (auto exposure settles every frame); the GPU terrain tile (513^2,
# 200 erosion steps, async readback) needs a few frames to arrive, and the
# physics scene needs simulated seconds to fall. Editor rows run at 1600x900
# from the default layout (QUAT_EDITOR_LAYOUT; scripts/editor-screenshots.sh
# captures more editor states) and are never downscaled. A scene built from
# downloaded assets names its manifest: the row is skipped (not failed) when
# scripts/fetch-polyhaven.py --check finds the assets missing, e.g. because
# Poly Haven was unreachable.
#
# Shards for SHARD=K/N (#270): shard K < N renders the rows whose file says
# "shard": K, the last shard every row that names none, so a new row lands
# there unless it is placed. N is the largest shard a row names plus one (CI's
# matrix must agree; the helper refuses any other N but 1). Balanced by each
# scene's measured capture time (#606: scripts/screenshot_shards.py plans it
# from scripts/screenshot_timings.json, longest scene first onto the least
# loaded shard, the determinism scenes counted twice; runners vary ~1.5x).
# The last shard keeps the five time-of-day rows together,
# so its own order check sees them all (ci-screenshots-merge.sh also
# re-checks the order over every shard's rows), and renders the determinism
# scenes twice.

die() { echo "ci-screenshots: $*" >&2; exit 2; }

[ -x "$GAME" ] || die "game binary not found or not executable: $GAME"
HEADLESS="${HEADLESS:-0}"
case "$HEADLESS" in 0|1) ;; *) die "HEADLESS='$HEADLESS': expected 0 or 1" ;; esac
# How each scene's game is started: under Xvfb with SDL's X11 driver, or in
# headless present mode (no display server at all).
if [ "$HEADLESS" = 1 ]; then
  launch=(env -u DISPLAY -u SDL_VIDEO_DRIVER QUAT_HEADLESS=1)
  mode_note="in headless present mode (QUAT_HEADLESS=1, no window surface)"
else
  command -v xvfb-run >/dev/null || die "xvfb-run not found (apt install xvfb)"
  launch=(xvfb-run -a -s "-screen 0 1920x1080x24" env SDL_VIDEO_DRIVER=x11)
  mode_note="under Xvfb"
fi
command -v python3 >/dev/null || die "python3 not found"
if [ -z "${VK_ICD_FILENAMES:-}" ]; then
  icd="$(find /usr/share/vulkan/icd.d -name 'lvp_icd*.json' 2>/dev/null | sort | head -n1)"
  [ -n "$icd" ] || die "no lavapipe ICD in /usr/share/vulkan/icd.d (apt install mesa-vulkan-drivers)"
  export VK_ICD_FILENAMES="$icd"
fi
rows="$(rows_py rows)" || die "invalid screenshot rows (scripts/screenshots/)"
hdris="$(rows_py hdris)" || die "invalid screenshot rows (scripts/screenshots/)"
mkdir -p "$OUT" || die "cannot create $OUT"
# A download failure is not fatal: the HDRI scene then renders the procedural
# sky and its log says why.
while IFS= read -r -u 3 hdri; do
  [ -n "$hdri" ] || continue
  # shellcheck disable=SC2086 # "<id> <resolution>"
  "$ROOT/scripts/fetch-hdri.sh" $hdri >/dev/null || echo "::warning::could not fetch HDRI $hdri"
done 3<<<"$hdris"

# The last $2 lines of log $1.
log_tail() {
  tail -n "$2" "$1"
}

# PPM width from the header the engine writes ("P6\n<w> <h>\n255\n").
ppm_width() {
  local magic w _
  { read -r magic && read -r w _; } <"$1" || return 1
  [ "$magic" = "P6" ] || return 1
  printf '%s' "$w"
}

# The runner's CPU model: lavapipe's LLVM JIT picks code by CPU features, so
# runs on different hosts can differ by a few levels. Recorded in host.txt
# (uploaded with the shard) and the summary, to tell host noise from a real
# nondeterminism.
host_cpu="$(grep -m1 'model name' /proc/cpuinfo 2>/dev/null | sed 's/^[^:]*: *//')"
[ -n "$host_cpu" ] || host_cpu="unknown CPU"
printf '%s\n' "$host_cpu" >"$OUT/host.txt"
results="$OUT/results.tsv"
summary="$OUT/summary.md"
: >"$results"
: >"$OUT/luma.tsv"
{
  echo "## Screenshots"
  echo
  echo "Rendered $mode_note (\`scripts/ci-screenshots.sh\`, ${TIMEOUT} s timeout per scene unless a scene sets more); the renderer is below."
  echo
  echo "Host: ${host_cpu} (lavapipe JIT code depends on the CPU; compare it when a row moves by a few levels with no render change)."
  echo
  echo "| Scene | Result | Time | Setup |"
  echo "|---|---|---|---|"
} >"$summary"
failures=""
failed=0

# gi-room-off's scene: gi_room.json with GI off. A row's env value may name
# OUT_DIR as @OUT@ (scripts/screenshot_rows.py), for scenes written here.
listed="$(rows_py list)" || die "invalid screenshot rows (scripts/screenshots/)"
if grep -qx gi-room-off <<<"$listed"; then
  python3 - "$ROOT/assets/scenes/gi_room.json" "$OUT/gi_room_off.json" <<'PY' || die "gi_room_off.json"
import json, sys
scene = json.load(open(sys.argv[1]))
scene["render_settings"]["gi"]["enabled"] = False
json.dump(scene, open(sys.argv[2], "w"), indent=2)
PY
fi
# gi-room-media(-off) (R15.2): gi_room.json with a fog volume filling the
# room, a glass pane and a blended pane, with GI on and off: the forward
# passes and the froxel fog take the radiance cache's light.
if grep -qx -e gi-room-media -e gi-room-media-off <<<"$listed"; then
  python3 - "$ROOT/assets/scenes/gi_room.json" "$OUT" <<'PY' || die "gi_room_media.json"
import json, os, sys
scene = json.load(open(sys.argv[1]))
scene["entities"] += [
    {"name": "room_fog", "parent": -1,
     "transform": {"position": [0.0, 2.0, 0.0], "scale": [10.0, 4.0, 8.0]},
     "fog_volume": {"shape": "box", "density": 0.12, "albedo": [0.9, 0.9, 0.9],
                    "edge_fade": 0.05, "height_falloff": 0.0}},
    {"name": "glass", "parent": -1,
     "transform": {"position": [1.3, 1.0, 0.4], "scale": [1.6, 1.8, 0.04]},
     "primitive": {"shape": "cube", "color": "#cfe3f0", "roughness": 0.05},
     "material": {"transmission": 1.0}},
    {"name": "blended_pane", "parent": -1,
     "transform": {"position": [-1.0, 1.0, 0.9], "scale": [1.2, 1.4, 0.04]},
     "primitive": {"shape": "cube", "color": "#e0a04099", "roughness": 0.6}},
]
json.dump(scene, open(os.path.join(sys.argv[2], "gi_room_media.json"), "w"), indent=2)
scene["render_settings"]["gi"]["enabled"] = False
json.dump(scene, open(os.path.join(sys.argv[2], "gi_room_media_off.json"), "w"), indent=2)
PY
fi

# The parallax rows' variants of parallax_courtyard.json (R28): relief off
# (render_settings.parallax.enabled false) and a grazing close-up of the wall
# foot and the cobbles, each on and off, for the owner's before / after.
if grep -qE '^parallax-(courtyard-off|closeup|closeup-off)$' <<<"$listed"; then
  python3 - "$ROOT/assets/scenes/parallax_courtyard.json" "$OUT" <<'PY' || die "parallax variants"
import copy, json, os, sys
base = json.load(open(sys.argv[1]))
def variant(name, relief, camera=None):
    scene = copy.deepcopy(base)
    scene["render_settings"]["parallax"] = {"enabled": relief}
    if camera is not None:
        cam = next(e for e in scene["entities"] if e.get("name") == "Camera")
        cam["transform"]["position"], cam["transform"]["look_at"] = camera
    json.dump(scene, open(os.path.join(sys.argv[2], name), "w"), indent=2)
closeup = ([0.3, 0.45, -2.1], [-2.5, 0.15, -2.95])
variant("parallax_courtyard_off.json", False)
variant("parallax_closeup.json", True, closeup)
variant("parallax_closeup_off.json", False, closeup)
PY
fi

# scripts/screenshot_rows.py rows: name|frames|timeout|editor|checks|env|
# assets|caption, the selected rows in table order.
while IFS='|' read -r -u 3 name frames row_timeout editor row_checks scene_env manifest description; do
  [ -n "$name" ] || continue
  scene_env=${scene_env//@OUT@/$OUT}
  if [ -n "$manifest" ] &&
     ! python3 "$ROOT/scripts/fetch-polyhaven.py" --check "$ROOT/$manifest" >"$OUT/$name.log" 2>&1; then
    echo "::warning title=Screenshot $name skipped::assets of $manifest not fetched (scripts/fetch-polyhaven.py)"
    printf '%s\t%s\t%s\t%s\t\n' "$name" "skipped (assets not fetched)" 0 "$description" >>"$results"
    echo "| \`$name\` | skipped: assets not fetched | 0 s | \`$scene_env\` |" >>"$summary"
    continue
  fi
  row_timeout="${row_timeout:-$TIMEOUT}"
  # The capture's settle limit stays well inside the row's timeout, so a
  # settle that runs out still writes its report ("still pending: ...")
  # before the kill: a third of the row, at most the game's 120 s default.
  # An exported QUAT_SETTLE_TIMEOUT_S or the row's own env wins.
  settle_s=$((row_timeout / 3 < 120 ? row_timeout / 3 : 120))
  settle_s="${QUAT_SETTLE_TIMEOUT_S:-$settle_s}"
  ppm="$OUT/$name.ppm"
  png="$OUT/$name.png"
  log="$OUT/$name.log"
  rm -f "$ppm" "$png" "$ppm.settle.tsv"
  echo "::group::scene $name ($frames frames${scene_env:+, $scene_env})"
  start=$SECONDS
  # shellcheck disable=SC2086 # scene_env is a list of VAR=value words
  "${launch[@]}" QUAT_NO_AUDIO=1 QUAT_NO_VSYNC=1 QUAT_NON_FINITE_CHECK=1 \
      QUAT_MAX_FRAMES="$frames" QUAT_FIXED_DT="$CAPTURE_DT" QUAT_SCREENSHOT="$ppm" \
      QUAT_SETTLE_TIMEOUT_S="$settle_s" $scene_env \
    timeout --kill-after=15 "$row_timeout" "$GAME" >"$log" 2>&1
  code=$?
  elapsed=$((SECONDS - start))
  log_tail "$log" 20
  echo "::endgroup::"

  # The game's capture settle (src/app/capture_settle.hpp): seconds it held
  # the captured frame for asynchronous work, and whether it gave up.
  settle_s="-"
  settle_timed_out=0
  settle_pending=""
  if [ -f "$ppm.settle.tsv" ]; then
    IFS=$'\t' read -r settle_s _held settle_timed_out settle_pending \
      < <(sed -n 2p "$ppm.settle.tsv") || true
    rm -f "$ppm.settle.tsv"
  fi

  if [ "$code" -eq 124 ] || [ "$code" -eq 137 ]; then
    status="timed out"
  elif [ "$code" -ne 0 ]; then
    status="crashed (exit $code)"
  elif [ ! -s "$ppm" ]; then
    status="no image"
  elif grep -q '^libunwind: ' "$log"; then
    # lavapipe's JIT registered its unwind tables with LLVM's libunwind
    # instead of libgcc_s (#194; engine_flags' link options in the root
    # CMakeLists.txt keep libgcc_s first).
    status="libunwind errors ($(grep -c '^libunwind: ' "$log") lines, #194)"
  else
    status="ok"
    # scripts/check_capture.py: no exact-black block (a NaN/Inf spreading
    # through the HDR chain) and, for editor scenes, the editor UI really
    # drawn (not blank, uniform or a 3D view without ImGui).
    # Then the row's legacy per-scene flags ("checks" in
    # scripts/screenshots/<scene>.json, each with its reason). Per-scene look
    # checks (exposure, glow, horizon bands) are look targets:
    # tests/looks/<scene>.json, run over the merged shards by
    # scripts/ci-look-targets.sh (ROADMAP S10).
    # shellcheck disable=SC2206 # the checks are option words
    check_args=($row_checks)
    if ! python3 "$ROOT/scripts/check_capture.py" --print-mean "${check_args[@]}" "$ppm" \
        >>"$log" 2>&1; then
      status="bad capture: $(grep '^check_capture:' "$log" | tail -n1 | sed 's/^[^:]*: [^:]*: //')"
    fi
    # Captured before its asynchronous work landed (QUAT_SETTLE_TIMEOUT_S).
    if [ "$status" = "ok" ] && [ "$settle_timed_out" = 1 ]; then
      status="bad capture: settle timed out after ${settle_s} s, still pending: ${settle_pending}"
    fi
    # Mean luma per row for the time-of-day order check after the loop.
    mean="$(grep '^mean_luma ' "$log" | tail -n1 | cut -d' ' -f2)"
    [ -n "$mean" ] && printf '%s\t%s\n' "$name" "$mean" >>"$OUT/luma.tsv"
    width="$(ppm_width "$ppm")" || width=0
    factor=1
    # Editor captures stay at full size: halved, the panels' text is
    # unreadable. The window is a fixed 1280x720 for now.
    # TODO(E8, #52): once it lands, render the editor row with E8's startup
    # hooks (QUAT_WINDOW_SIZE=1600x900, QUAT_EDITOR_LAYOUT=default, or its
    # scripts/editor-screenshots.sh) instead of the default window.
    [ "$editor" = 0 ] && [ "$width" -ge 1280 ] && factor=2
    if ! python3 "$ROOT/scripts/ppm_to_png.py" "$ppm" "$png" --downscale "$factor" >>"$log" 2>&1; then
      status="no image (PPM conversion failed)"
    fi
    case " ${KEEP_PPM:-} " in *" $name "*) ;; *) rm -f "$ppm" ;; esac
  fi

  # QUAT_NON_FINITE_CHECK=1: the engine logs when its bloom / TAA guards had
  # to replace NaN/Inf values (a source upstream to fix, issue #45).
  if grep -q '^\[warn\] non-finite' "$log"; then
    echo "::warning title=Non-finite values in $name::$(grep -m1 '^\[warn\] non-finite' "$log")"
  fi
  printf '%s\t%s\t%s\t%s\t%s\t%s\n' "$name" "$status" "$elapsed" "$description" "$row_timeout" \
    "$settle_s" >>"$results"
  if [ "$status" != "ok" ]; then
    failed=1
    echo "::error title=Screenshot $name::$status after ${elapsed} s (log: $name.log)"
    failures+=$'\n'"<details><summary><code>$name</code>: $status — last 40 log lines</summary>"$'\n\n```\n'
    # A fence inside the log would end the code block early.
    # shellcheck disable=SC2016
    failures+="$(log_tail "$log" 40 | sed 's/```/` ` `/g')"
    failures+=$'\n```\n</details>\n'
  fi
  echo "| \`$name\` | $status | ${elapsed} s | \`${scene_env:-(defaults)}\` |" >>"$summary"
# fd 3: the game and the checks inherit stdin and must not eat the rows.
done 3<<<"$rows"

# #211: the day must read as a day across rows (noon > sunrise, sunset >= twilight > night
# in mean luma; scripts/check_capture_order.py, calibrated in
# tests/scripts/check_capture_test.py). A failure is a bad capture of its own.
if ! order_reason="$(python3 "$ROOT/scripts/check_capture_order.py" "$OUT/luma.tsv" 2>&1)"; then
  status="bad capture: ${order_reason#check_capture_order: }"
  printf '%s\t%s\t%s\t%s\n' "time-of-day-order" "$status" 0 \
    "Mean luma must order noon > sunrise, sunset >= twilight > night" >>"$results"
  echo "::error title=Screenshot time-of-day-order::$status"
  echo "| \`time-of-day-order\` | $status | 0 s | — |" >>"$summary"
  failed=1
fi

# Which renderer drew these frames, from the logs' "selected GPU" line
# (scripts/renderer_id.py): look targets and publishing are per renderer
# (tests/looks/<renderer>/, review of #407 C4).
renderer="$(python3 "$ROOT/scripts/renderer_id.py" logs "$OUT")" || renderer=unknown
echo "$renderer" >"$OUT/renderer.txt"
printf '\nRenderer: `%s`\n' "$renderer" >>"$summary"

# meta.txt: which runner rendered this shard, so a row that differs between runs
# of one commit can be traced to its CPU or lavapipe/LLVM build.
{
  printf 'shard\t%s\n' "${SHARD:-all}"
  printf 'cpu\t%s\n' "$(grep -m1 '^model name' /proc/cpuinfo 2>/dev/null | sed 's/^[^:]*: *//')"
  printf 'gpu\t%s\n' "$(grep -h -m1 '^\[rhi\] driver:' "$OUT"/*.log 2>/dev/null | head -1 | sed 's/^\[rhi\] driver: //')"
} >"$OUT/meta.txt"

[ -n "$failures" ] && printf '%s\n' "$failures" >>"$summary"
[ -n "${GITHUB_STEP_SUMMARY:-}" ] && cat "$summary" >>"$GITHUB_STEP_SUMMARY"
exit "$failed"
