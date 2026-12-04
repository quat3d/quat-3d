#!/usr/bin/env bash
# Packs build/release's engine_tests with everything it reads into one
# tarball, the bundle tools/modal/gpu_tests.py runs on a real GPU
# (docs/DEVELOPMENT.md, "Real GPU on Modal").
#
# engine_tests finds cooked/shaders, assets/shaders and the project root
# through absolute paths compiled into it (tests/CMakeLists.txt), so the
# bundle holds the tracked source tree, cooked/ and the binary at their
# paths relative to the checkout, plus gpu-tests-bundle.json naming the
# checkout's absolute path. The runner unpacks it at that same path.
# When build/release/game exists it is packed too (manifest "game"), for the
# runner's headless scene capture (--capture-frames, ROADMAP S11.3).
#
# Usage: scripts/pack-gpu-tests.sh <out.tar>
set -euo pipefail

out="${1:?usage: pack-gpu-tests.sh <out.tar>}"
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"

tests="$(find build/release -name engine_tests -type f -perm -u+x | head -n1)"
if [ -z "$tests" ]; then
  echo "pack-gpu-tests: no engine_tests under build/release" >&2
  exit 1
fi
if [ ! -d cooked/shaders ]; then
  echo "pack-gpu-tests: cooked/shaders is missing (build the shaders target)" >&2
  exit 1
fi

game=""
[ -x build/release/game ] && game="build/release/game"

manifest="gpu-tests-bundle.json"
python3 -I - "$ROOT" "$tests" "$(git rev-parse HEAD)" "$game" > "$manifest" <<'EOF'
import json, sys
root, tests, sha, game = sys.argv[1:5]
bundle = {"version": 1, "root": root, "tests": tests, "sha": sha}
if game:
    bundle["game"] = game
print(json.dumps(bundle))
EOF

list="$(mktemp)"
trap 'rm -f "$list" "$ROOT/$manifest"' EXIT
git ls-files -z > "$list"
tar --null -T "$list" -cf "$out"
tar -rf "$out" "$tests" ${game:+"$game"} cooked "$manifest"
ls -l "$out"
