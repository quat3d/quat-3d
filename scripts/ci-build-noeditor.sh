#!/usr/bin/env bash
# CI's no-editor build (ci.yml: inside the Linux build job on the pull-request
# tier, its own job on the full tier, #270). Run from the repository root
# after `cmake --preset release` has configured build/release, whose
# vcpkg_installed tree it shares.
#
# The game without the editor layer (and without Tracy) compiles other code
# paths (it broke once unnoticed). Sharing build/release's vcpkg_installed
# tree, no dependency is rebuilt; only `game` and `quat-player` are built.
# Manifest install is off: with ENGINE_PROFILE=OFF the manifest no longer asks
# for the `profiling` feature, and an install would remove Tracy from the
# shared tree under the release build. The same build directory also carries
# ENGINE_DESCRIPTOR_SETS_FALLBACK (additive #ifdef code; the release build
# covers the build without it), so the classic-descriptor-set GPU tests reuse
# its engine libraries instead of compiling them again.
#
# The same build leaves the in-tree samples out (QUAT_BUILD_SAMPLES=OFF,
# ROADMAP G17.1): the engine configures, builds and passes its layering check
# alone, so nothing in it depends on a game.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"
[ -d build/release/vcpkg_installed ] ||
  { echo "ci-build-noeditor: configure build/release first (cmake --preset release)" >&2; exit 2; }

cmake --preset release -B build/release-noeditor -DENGINE_WERROR=ON \
  -DENGINE_PROFILE=OFF -DENGINE_EDITOR=OFF -DQUAT_BUILD_SAMPLES=OFF -DVCPKG_MANIFEST_INSTALL=OFF \
  -DENGINE_DESCRIPTOR_SETS_FALLBACK=ON \
  -DVCPKG_INSTALLED_DIR="$ROOT/build/release/vcpkg_installed" \
  -DCMAKE_C_COMPILER_LAUNCHER=sccache -DCMAKE_CXX_COMPILER_LAUNCHER=sccache
cmake --build build/release-noeditor --target game quat-player
ctest --test-dir build/release-noeditor -R "^layering_check$" --output-on-failure
