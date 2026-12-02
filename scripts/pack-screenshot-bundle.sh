#!/usr/bin/env bash
# Packs what scripts/ci-screenshots.sh needs to render CI's scenes on a
# Modal GPU (tools/modal/gpu_tests.py --screenshots; ROADMAP S11.5): the
# tracked tree, build/release/game, cooked/, and the showcase assets the CI
# caches restore (polyhaven downloads, cooked models, terrain sets), plus
# gpu-tests-bundle.json naming the checkout's absolute path. The game finds
# assets/ and cooked/ through the source-tree path compiled into it, so the
# runner unpacks the bundle at that same path.
#
# Usage: scripts/pack-screenshot-bundle.sh <out.tar>
set -euo pipefail

out="${1:?usage: pack-screenshot-bundle.sh <out.tar>}"
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"

game=build/release/game
[ -x "$game" ] || { echo "pack-screenshot-bundle: no $game" >&2; exit 1; }
[ -d cooked/shaders ] || { echo "pack-screenshot-bundle: no cooked/shaders" >&2; exit 1; }

manifest="gpu-tests-bundle.json"
python3 -I - "$ROOT" "$(git rev-parse HEAD)" "$game" > "$manifest" <<'EOF'
import json, sys
root, sha, game = sys.argv[1:4]
print(json.dumps({"version": 1, "kind": "screenshots", "root": root, "sha": sha,
                  "game": game}))
EOF

list="$(mktemp)"
trap 'rm -f "$list" "$ROOT/$manifest"' EXIT
git ls-files -z > "$list"
tar --null -T "$list" -cf "$out"
# The showcase assets the CI caches restore (untracked; absent ones skip).
extra=()
for d in assets/meshes/polyhaven assets/textures/polyhaven assets/hdri/polyhaven \
         assets/terrain/sets; do
  [ -e "$d" ] && extra+=("$d")
done
tar -rf "$out" "$game" cooked "$manifest" "${extra[@]}"
ls -l "$out"
