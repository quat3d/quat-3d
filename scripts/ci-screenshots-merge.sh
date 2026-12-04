#!/usr/bin/env bash
# Merges the output directories of several scripts/ci-screenshots.sh shards
# (SHARD=K/N, rendered on parallel CI runners, #270) into one directory laid
# out as a single unsharded run would leave it, for the capture checks and
# scripts/ci-publish-screenshots.sh:
#
#   scripts/ci-screenshots-merge.sh OUT_DIR SHARD_DIR...
#
# Copies every shard's PNGs and logs, and writes OUT_DIR/results.tsv with the
# scene rows in scene-table order (`ci-screenshots.sh --list`), then any other
# rows the shards reported, OUT_DIR/luma.tsv and OUT_DIR/summary.md (the
# shards' summaries, with each failed scene's log tail, in shard order) and
# OUT_DIR/renderer.txt (the shards' renderer, or `mixed`). A
# scene no shard reported gets a "no result" row, so the capture checks fail
# for it and the published entry shows it as not rendered instead of leaving
# it out, which read like "no change" (#355). When no shard reported anything
# the table stays empty, so the capture checks report that instead.
# The time-of-day order check (scripts/check_capture_order.py) runs again
# over the merged luma.tsv, whichever shards hold its rows; its row replaces
# the shards' own (which saw only their part of the day). Exits 2 when a
# shard directory has no results.tsv (that shard stopped before rendering;
# the rest are still merged).
set -uo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
die() { echo "ci-screenshots-merge: $*" >&2; exit 2; }
[ "$#" -ge 2 ] || die "usage: ci-screenshots-merge.sh OUT_DIR SHARD_DIR..."
OUT="$1"
shift
mkdir -p "$OUT" || die "cannot create $OUT"

status=0
all="$(mktemp)"
unreported="$(mktemp)"
trap 'rm -f "$all" "$unreported"' EXIT
: >"$OUT/luma.tsv"
: >"$OUT/summary.md"
: >"$OUT/meta.txt"
shopt -s nullglob
for dir in "$@"; do
  if [ ! -f "$dir/results.tsv" ]; then
    echo "ci-screenshots-merge: $dir has no results.tsv" >&2
    status=2
    continue
  fi
  cat "$dir/results.tsv" >>"$all"
  [ -f "$dir/luma.tsv" ] && cat "$dir/luma.tsv" >>"$OUT/luma.tsv"
  [ -f "$dir/meta.txt" ] && { echo "[$(basename "$dir")]"; cat "$dir/meta.txt"; } >>"$OUT/meta.txt"
  [ -f "$dir/summary.md" ] && { cat "$dir/summary.md"; echo; } >>"$OUT/summary.md"
  for f in "$dir"/*.png "$dir"/*.log; do
    cp -- "$f" "$OUT/"
  done
done
shopt -u nullglob

# The whole table: SHARD and SCENES must not narrow the list here.
scenes="$(env -u SHARD -u SCENES "$ROOT/scripts/ci-screenshots.sh" --list)" ||
  die "ci-screenshots.sh --list failed"
{
  while IFS= read -r name; do
    if ! awk -F'\t' -v n="$name" '$1 == n { found = 1; print } END { exit !found }' "$all" &&
       [ -s "$all" ]; then
      printf '%s\t%s\t%s\t%s\t\n' "$name" "no result (no shard reported it)" 0 ""
      echo "- \`$name\`: no result (no shard reported it)" >>"$unreported"
    fi
  done <<<"$scenes"
  awk -F'\t' -v list="$scenes" '
    BEGIN { n = split(list, names, "\n"); for (i = 1; i <= n; i++) known[names[i]] = 1 }
    !($1 in known) && $1 != "time-of-day-order"' "$all"
  if ! order_reason="$(python3 "$ROOT/scripts/check_capture_order.py" "$OUT/luma.tsv" 2>&1)"; then
    printf '%s\t%s\t%s\t%s\n' "time-of-day-order" "bad capture: ${order_reason#check_capture_order: }" 0 \
      "Mean luma must order noon > sunrise, sunset >= twilight > night"
  fi
} >"$OUT/results.tsv"
if [ -s "$unreported" ]; then
  { echo "### Scenes no shard reported"; echo; cat "$unreported"; echo; } >>"$OUT/summary.md"
fi
# One renderer for the merged set, or `mixed` (scripts/renderer_id.py), which
# the look targets refuse: shards on different renderers can't share targets.
renderer_files=()
for dir in "$@"; do renderer_files+=("$dir/renderer.txt"); done
python3 "$ROOT/scripts/renderer_id.py" merge "${renderer_files[@]}" >"$OUT/renderer.txt" ||
  echo unknown >"$OUT/renderer.txt"
echo "ci-screenshots-merge: $(wc -l <"$OUT/results.tsv") rows from $# shard(s) into $OUT"
exit "$status"
