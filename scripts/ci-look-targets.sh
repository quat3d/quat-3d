#!/usr/bin/env bash
# Checks every capture of a (merged) scripts/ci-screenshots.sh output
# directory against its look target, tests/looks/<scene>.json (ROADMAP S10;
# scripts/look_targets.py, docs/DEVELOPMENT.md "Look targets"):
#
#   scripts/ci-look-targets.sh OUT_DIR
#
# 1. Installs scripts/requirements-looks.txt into a virtual environment
#    (LOOKS_VENV, default $RUNNER_TEMP/looks-venv or .venv-looks) unless
#    its python already imports them.
# 2. Runs tests/scripts/look_targets_test.py with the packages required.
# 3. Reads the run's renderer from OUT_DIR/renderer.txt (lavapipe when
#    absent) and fetches each of that renderer's targets' references from the
#    ci-screenshots branch: with
#    REFS_REV set (a local clone, e.g. origin/ci-screenshots) through git;
#    otherwise through the GitHub contents API (gh, GH_TOKEN,
#    GITHUB_REPOSITORY), the store path first, then the run's own copy.
# 4. Rewrites OUT_DIR/results.tsv (a failed look becomes "bad look: ...",
#    which the capture checks fail) and writes OUT_DIR/looks.md (every
#    check with its measured value and band), looks.tsv and
#    looks-summary.tsv (scene, look, checks passed, FLIP mean: the publish
#    job's column); appends looks.md to $GITHUB_STEP_SUMMARY when set.
# Prints each phase's wall time. Exits non-zero only when the check could
# not run (packages, tests, a bad target directory); failed looks live in
# results.tsv.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OUT="${1:?usage: ci-look-targets.sh OUT_DIR}"
[ -f "$OUT/results.tsv" ] || { echo "ci-look-targets: no $OUT/results.tsv" >&2; exit 2; }
if [ -n "${RUNNER_TEMP:-}" ]; then VENV="${LOOKS_VENV:-$RUNNER_TEMP/looks-venv}"
else VENV="${LOOKS_VENV:-$ROOT/.venv-looks}"; fi
start=$SECONDS
phase() { echo "ci-look-targets: $1 ($((SECONDS - start)) s)"; }

if ! "$VENV/bin/python" -c "import flip_evaluator, numpy, PIL, scipy, skimage" 2>/dev/null; then
  python3 -m venv "$VENV"
  "$VENV/bin/python" -m pip install --quiet --disable-pip-version-check --retries 5 --timeout 60 \
    -r "$ROOT/scripts/requirements-looks.txt"
fi
PY="$VENV/bin/python"
phase "packages ready"

QUAT_LOOKS_REQUIRE_DEPS=1 "$PY" "$ROOT/tests/scripts/look_targets_test.py" 2>&1 | tail -n 3
phase "tests passed"

# The run's renderer (scripts/renderer_id.py, written by ci-screenshots.sh and
# the shard merge): only its targets (tests/looks/<renderer>/, lavapipe's in
# tests/looks/) are fetched and checked. Older outputs without the file were
# all lavapipe's.
renderer="$(cat "$OUT/renderer.txt" 2>/dev/null || echo lavapipe)"
echo "ci-look-targets: renderer $renderer"

refs_args=()
if [ -n "${REFS_REV:-}" ]; then
  refs_args=(--refs-rev "$REFS_REV")
else
  : "${GITHUB_REPOSITORY:?set GITHUB_REPOSITORY (and GH_TOKEN), or REFS_REV}"
  REFS="$(mktemp -d)"
  trap 'rm -rf "$REFS"' EXIT
  export REFS GITHUB_REPOSITORY
  # fetch <store path> <run path>: the first that the branch holds. A 404
  # moves on to the next path at once (a store path is missing until the
  # publish job stores it); any other error is retried.
  fetch() {
    local path attempt err
    for path in "$1" "$2"; do
      mkdir -p "$REFS/$(dirname "$path")"
      for attempt in 1 2 3; do
        if err="$(gh api -H "Accept: application/vnd.github.raw" \
             "repos/$GITHUB_REPOSITORY/contents/$path?ref=ci-screenshots" 2>&1 >"$REFS/$path.part")"; then
          mv "$REFS/$path.part" "$REFS/$path"
          return 0
        fi
        case "$err" in *"HTTP 404"*) break ;; esac
        sleep "$attempt"
      done
      rm -f "$REFS/$path.part"
    done
    echo "ci-look-targets: reference not on ci-screenshots: $1 or $2" >&2
  }
  export -f fetch
  "$PY" "$ROOT/scripts/look_targets.py" refs --renderer "$renderer" | xargs -r -P 8 -n 2 bash -c 'fetch "$1" "$2"' _
  refs_args=(--refs "$REFS")
  phase "references fetched"
fi

"$PY" "$ROOT/scripts/look_targets.py" check --renderer "$renderer" --images "$OUT" \
  --results "$OUT/results.tsv" \
  --report "$OUT/looks.md" --tsv "$OUT/looks.tsv" --summary "$OUT/looks-summary.tsv" \
  "${refs_args[@]}"
phase "targets checked"
if [ -n "${GITHUB_STEP_SUMMARY:-}" ]; then cat "$OUT/looks.md" >>"$GITHUB_STEP_SUMMARY"; fi
