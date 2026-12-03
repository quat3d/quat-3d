#!/usr/bin/env bash
# Syntax + warning check of engine translation units WITHOUT vcpkg: compiles
# each given file (paths relative to the repository root) with -fsyntax-only,
# exactly as the CMake targets that build it do (their flags, definitions and
# include directories, from compile_commands.json), against header-only
# clones of the dependencies (see docs/DEVELOPMENT.md, "Compile-checking
# without vcpkg"). Catches compile errors and warnings — not link errors or
# test failures. The work is in scripts/check_compile.py (its docstring lists
# the environment variables: DEPS, EXTRA_FLAGS, COMPILE_COMMANDS, ...).
#
#   scripts/check-compile.sh src/scene/scene.cpp tests/scene/*_test.cpp
#
# DEPS (default ~/deps) must hold: entt, vma, jolt, fastgltf, stb, sdl,
# googletest, miniaudio, imgui, imgui-node-editor (and ine-inc/), imguizmo,
# ktx (KTX-Software), meshoptimizer, earcut (earcut.hpp), simdjson, sol2,
# lua, recast-inc (recastnavigation/ headers), gns (GameNetworkingSockets),
# glm (cloned at the vcpkg-pinned versions), acl and rtm (the tags
# cmake/FetchAcl.cmake pins).
set -u
ROOT="$(git rev-parse --show-toplevel)" || exit 2
exec python3 "$ROOT/scripts/check_compile.py" "$@"
