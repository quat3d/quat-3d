#!/usr/bin/env bash
# Frame-sequence capture, end to end through Application (ROADMAP S11.6, #455):
# a headless run with QUAT_SCREENSHOT_SEQUENCE=0:3 must write exactly
# frame_00000..3.ppm, say so, and exit 0, and frame_00003 must be byte-identical
# to the single capture of a QUAT_MAX_FRAMES=4 run. That catches a sequence
# index off by one, a readback slot collected too early or never, and a last
# frame not flushed before the run ends, none of which the writer's own GPU
# tests (their own frame loop) can see. Also checks the two refusals that must
# stop a run before it renders: a missing output directory and a malformed range.
#
#   scripts/ci-sequence-check.sh GAME_BINARY OUT_DIR
#
# Uses the `noon` scene (frozen world clock). The settle wait is off for both
# runs (QUAT_SETTLE_TIMEOUT_S=0): a single capture settles before frame 3 and a
# sequence before frame 0, and a hold advances the render-frame index (TAA
# jitter), so the two agree only when nothing is pending.
# Exits 1 on a failed check, 2 on bad arguments.
set -uo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
[ $# -eq 2 ] || { echo "usage: $0 GAME OUT_DIR" >&2; exit 2; }
GAME=$1
OUT=$2
[ -x "$GAME" ] || { echo "::error title=Sequence check::game binary not found: $GAME"; exit 2; }
if [ -z "${VK_ICD_FILENAMES:-}" ]; then
  icd="$(find /usr/share/vulkan/icd.d -name 'lvp_icd*.json' 2>/dev/null | sort | head -n1)"
  [ -n "$icd" ] || { echo "::error title=Sequence check::no lavapipe ICD"; exit 2; }
  export VK_ICD_FILENAMES="$icd"
fi
rm -rf "$OUT"
mkdir -p "$OUT/seq" || exit 2

fail() { echo "::error title=Sequence check::$1"; status=1; }
status=0

run() { # log, then VAR=value words..., runs the game headless on `noon`
  local log=$1
  shift
  env -u DISPLAY -u SDL_VIDEO_DRIVER QUAT_HEADLESS=1 QUAT_NO_AUDIO=1 QUAT_NO_VSYNC=1 \
      QUAT_NO_UI=1 QUAT_TIME=2026-06-21T13:52:00+02:00 QUAT_LATLON=48.8566,2.3522 \
      QUAT_TIME_SCALE=0 QUAT_FIXED_DT=0.0666667 QUAT_SETTLE_TIMEOUT_S=0 "$@" \
    timeout --kill-after=15 600 "$GAME" >"$log" 2>&1
}
tail_log() { grep -v -e '__unw_add_dynamic_fde' "$1" 2>/dev/null | tail -n 20; }

# 1. The sequence.
run "$OUT/seq.log" QUAT_SCREENSHOT_SEQUENCE=0:3 QUAT_SCREENSHOT="$OUT/seq/frame_%05d.ppm"
code=$?
if [ $code -ne 0 ]; then fail "the sequence run exited $code"; tail_log "$OUT/seq.log"; fi
grep -q 'wrote 4 frames (0 failed)' "$OUT/seq.log" || {
  fail "the sequence run did not report 'wrote 4 frames (0 failed)'"; tail_log "$OUT/seq.log"; }
files=$(cd "$OUT/seq" && ls | sort | tr '\n' ' ')
want="frame_00000.ppm frame_00001.ppm frame_00002.ppm frame_00003.ppm "
[ "$files" = "$want" ] || fail "sequence files: '$files', expected '$want'"

# 2. The single capture of the same frame.
run "$OUT/single.log" QUAT_MAX_FRAMES=4 QUAT_SCREENSHOT="$OUT/single.ppm"
code=$?
if [ $code -ne 0 ] || [ ! -f "$OUT/single.ppm" ]; then
  fail "the single capture run failed (exit $code)"; tail_log "$OUT/single.log"
elif [ -f "$OUT/seq/frame_00003.ppm" ]; then
  if result=$(python3 "$ROOT/scripts/compare_ppm.py" "$OUT/single.ppm" "$OUT/seq/frame_00003.ppm"); then
    echo "frame_00003 = QUAT_MAX_FRAMES=4 capture ($result)"
  else
    fail "frame_00003 differs from the QUAT_MAX_FRAMES=4 capture: $result"
  fi
fi
# The frames must be frames of a run, not one image written four times.
if [ -f "$OUT/seq/frame_00000.ppm" ] && [ -f "$OUT/seq/frame_00003.ppm" ] &&
   python3 "$ROOT/scripts/compare_ppm.py" "$OUT/seq/frame_00000.ppm" "$OUT/seq/frame_00003.ppm" \
     >/dev/null; then
  fail "frame_00000 equals frame_00003: the sequence repeated one frame"
fi

# 3. Refusals: nothing renders, the exit is non-zero, the reason is on stderr.
run "$OUT/nodir.log" QUAT_SCREENSHOT_SEQUENCE=0:1 QUAT_SCREENSHOT="$OUT/missing/f_%03d.ppm"
code=$?
if [ $code -eq 0 ] || ! grep -q 'does not exist' "$OUT/nodir.log"; then
  fail "a missing output directory must stop the run with a reason (exit $code)"
  tail_log "$OUT/nodir.log"
fi
run "$OUT/badrange.log" QUAT_SCREENSHOT_SEQUENCE=3:1 QUAT_SCREENSHOT="$OUT/seq/g_%03d.ppm"
code=$?
if [ $code -eq 0 ] || ! grep -q 'before the first frame' "$OUT/badrange.log"; then
  fail "a malformed range must stop the run with a reason (exit $code)"
  tail_log "$OUT/badrange.log"
fi
[ $status -eq 0 ] && echo "Frame-sequence check passed"
exit $status
