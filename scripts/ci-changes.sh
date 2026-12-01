#!/usr/bin/env bash
# ci-changes.sh — decide what a pull request's changed files require of CI.
#
#   <changed paths, one per line> | scripts/ci-changes.sh
#   scripts/ci-changes.sh --self-test
#
# Prints three lines for $GITHUB_OUTPUT on stdout, and one summary line per
# answer on stderr:
#   code=true|false    anything the build or tests read changed. On false the
#                      Windows, macOS and quat-mcp jobs and every Linux job
#                      skip, and the required Linux check (an aggregator over
#                      the Linux jobs, #270) reports success; skips report
#                      success too, so docs-only PRs enter the merge queue
#                      without a build.
#   render=true|false  anything that can change a rendered frame changed: the
#                      Linux screenshot jobs run on a PR only then (the full
#                      tier always renders).
#   rust=true|false    anything quat-mcp builds, tests or checks changed: the
#                      quat-mcp job skips otherwise.
#
# code: the rules mirror the `push` paths filter in .github/workflows/ci.yml,
# in the same order (a later rule wins): everything is code, except Markdown
# anywhere, docs/** and .gitattributes; but tools/quat-mcp/** (its content/
# Markdown is compiled in with include_str!, and its tests read the plugin's
# skills/*/SKILL.md), docs/scripting.md (include_str! too), docs/sdk.md
# and docs/design/cozy-builder.md (read by the sdk_docs_check test) and
# THIRD_PARTY_NOTICES.md (checked against vcpkg.json) are code again. Keep
# the two lists in sync.
#
# render: a code path renders unless it is on the short list below of things
# the CI scenes cannot reach (scripts/ci-screenshots.sh runs `game` with no
# remote endpoint, network session, audio or game project). Unknown paths
# render, so a new directory is covered until someone lists it here.
#
# rust: tools/quat-mcp/**, the engine's remote protocol (src/remote/**,
# include/engine/remote/**), the files quat-mcp's build and tests read from
# outside its crate (docs/scripting.md, .claude-plugin/**), the licence check
# it runs (scripts/rust-notices.py) and CI's own definition.
#
# Fails open: an empty list (no files reported) or GitHub's 3000-file cap on
# the PR files API answers true everywhere, so an uncertain answer builds.
set -euo pipefail

is_code() {
    case "$1" in
        tools/quat-mcp/*|THIRD_PARTY_NOTICES.md) return 0 ;;
        docs/scripting.md|docs/sdk.md|docs/design/cozy-builder.md) return 0 ;;
        *.md|docs/*|.gitattributes) return 1 ;;
        *) return 0 ;;
    esac
}

# A code path that cannot change a CI capture. Keep this list short and
# certain: a wrong entry hides a render regression until the merge queue.
is_render() {
    case "$1" in
        # The CI workflow, its shared actions and the capture scripts: a
        # change to them must show it still renders and publishes.
        .github/workflows/ci.yml|.github/actions/*) return 0 ;;
        scripts/ci-changes.sh|scripts/ci-sccache-stats.sh) return 0 ;;
        scripts/ci-screenshots.sh|scripts/ci-publish-screenshots.sh) return 0 ;;
        scripts/ci-screenshots-merge.sh|scripts/ci-look-targets.sh) return 0 ;;
        # Look targets (S10): the checker and the targets the captures meet.
        scripts/look_*.py|scripts/requirements-looks.*|tests/looks/*) return 0 ;;
        tests/scripts/look_targets_test.py|tests/scripts/data/*) return 0 ;;
        scripts/check_capture.py|scripts/compare_ppm.py|scripts/ppm_to_png.py) return 0 ;;
        scripts/fetch-polyhaven.py|scripts/fetch-hdri.sh|scripts/editor-screenshots.sh) return 0 ;;
        # Not reachable from a capture: other workflows and repository
        # settings, the remote-control endpoint (off without QUAT_REMOTE) and
        # its MCP bridge, networking, audio (muted), packaging and game
        # projects, the player executables, samples, the SDK example, tests,
        # the docs that count as code (read by quat-mcp and an SDK check),
        # scripts no capture runs and CMake's test-time check scripts.
        .github/*|.claude-plugin/*) return 1 ;;
        tools/quat-mcp/*|tools/quat-pack/*) return 1 ;;
        src/remote/*|include/engine/remote/*) return 1 ;;
        src/net/*|include/engine/net/*) return 1 ;;
        src/audio/*|include/engine/audio/*) return 1 ;;
        src/pack/*|include/engine/pack/*|src/player/*) return 1 ;;
        games/*|examples/*|packaging/*|tests/*|docs/*) return 1 ;;
        scripts/*) return 1 ;;
        # Test-time check scripts (layering, SDK docs, binary contents).
        cmake/Check*.cmake) return 1 ;;
        THIRD_PARTY_NOTICES.md|LICENSE|CHANGELOG.md) return 1 ;;
        *) return 0 ;;
    esac
}

is_rust() {
    case "$1" in
        tools/quat-mcp/*|src/remote/*|include/engine/remote/*) return 0 ;;
        docs/scripting.md|.claude-plugin/*|scripts/rust-notices.py) return 0 ;;
        .github/workflows/ci.yml|.github/actions/*|scripts/ci-changes.sh) return 0 ;;
        scripts/ci-sccache-stats.sh) return 0 ;;
        *) return 1 ;;
    esac
}

if [ "${1:-}" = --self-test ]; then
    fail=0
    check() { # <predicate> <expected 0|1> <path>
        local got=0
        "$1" "$3" || got=1
        if [ "$got" != "$2" ]; then echo "self-test: $1 $3: expected $2, got $got" >&2; fail=1; fi
    }
    expect() { # <expected output> <description> <paths...>
        local want=$1 what=$2 out
        shift 2
        out=$(printf '%s\n' "$@" | "$0" 2>/dev/null | tr '\n' ' ')
        [ "$out" = "$want" ] || { echo "self-test: $what: got '$out', want '$want'" >&2; fail=1; }
    }
    check is_code 1 README.md
    check is_code 1 docs/LEARNINGS.md
    check is_code 1 docs/reading/README.md
    check is_code 1 docs/remote-control.md
    check is_code 1 assets/showcase/cinematic/NOTES.md
    check is_code 1 .gitattributes
    check is_code 0 tools/quat-mcp/content/server.md
    check is_code 0 tools/quat-mcp/plugin/skills/design-npc/SKILL.md
    check is_code 0 tools/quat-mcp/README.md
    check is_code 0 docs/scripting.md
    check is_code 0 docs/sdk.md
    check is_code 0 docs/design/cozy-builder.md
    check is_code 0 THIRD_PARTY_NOTICES.md
    check is_code 0 src/main.cpp
    check is_code 0 .github/workflows/ci.yml
    check is_code 0 docs.cpp
    check is_code 0 scripts/ci-changes.sh

    check is_render 0 src/renderer/mesh_pass.cpp
    check is_render 0 src/rhi/device.cpp
    check is_render 0 assets/shaders/mesh.slang
    check is_render 0 assets/scenes/mountain_forest.json
    check is_render 0 src/scene/scatter.cpp
    check is_render 0 tests/looks/cinematic.json
    check is_render 0 scripts/look_targets.py
    check is_render 0 scripts/ci-look-targets.sh
    check is_render 1 tests/scripts/check_capture_test.py
    check is_render 0 src/terrain/erosion.cpp
    check is_render 0 src/cook/texture_cook.cpp
    check is_render 0 src/editor/inspector.cpp
    check is_render 0 src/app/app.cpp
    check is_render 0 src/core/log.cpp
    check is_render 0 src/physics/physics_world.cpp
    check is_render 0 include/engine/renderer/render_settings.hpp
    check is_render 0 CMakeLists.txt
    check is_render 0 vcpkg.json
    check is_render 0 ports/tracy/portfile.cmake
    check is_render 0 tools/quat-cook/main.cpp
    check is_render 0 scripts/ci-screenshots.sh
    check is_render 0 scripts/ci-screenshots-merge.sh
    check is_render 1 scripts/ci-linux-tests.sh
    check is_render 0 scripts/check_capture.py
    check is_render 0 scripts/editor-screenshots.sh
    check is_render 0 .github/workflows/ci.yml
    check is_render 0 .github/actions/setup-build/action.yml
    check is_render 0 newdir/thing.cpp
    check is_render 1 src/remote/rpc_server.cpp
    check is_render 1 src/remote/world/scene_commands.cpp
    check is_render 1 include/engine/remote/rpc_server.hpp
    check is_render 1 tools/quat-mcp/src/main.rs
    check is_render 1 src/net/session.cpp
    check is_render 1 src/pack/stage.cpp
    check is_render 1 src/player/main.cpp
    check is_render 1 tests/render/bloom_test.cpp
    check is_render 1 tests/CMakeLists.txt
    check is_render 1 games/coin-collector/src/coin.cpp
    check is_render 1 .github/workflows/release.yml
    check is_render 1 .github/dependabot.yml
    check is_render 1 .github/workflows/ci-full-label.yml
    check is_render 1 scripts/ci-full-rerun.sh
    check is_rust 1 .github/workflows/ci-full-label.yml
    check is_render 1 scripts/package-release.sh
    check is_render 1 cmake/CheckSdkDocs.cmake
    check is_render 0 cmake/CompileShaders.cmake

    check is_rust 0 tools/quat-mcp/Cargo.toml
    check is_rust 0 tools/quat-mcp/content/tools/scene_get.md
    check is_rust 0 tools/quat-mcp/plugin/skills/design-npc/SKILL.md
    check is_rust 0 src/remote/world/scene_commands.cpp
    check is_rust 0 include/engine/remote/rpc_server.hpp
    check is_rust 0 docs/scripting.md
    check is_rust 0 .claude-plugin/marketplace.json
    check is_rust 0 scripts/rust-notices.py
    check is_rust 0 .github/workflows/ci.yml
    check is_rust 0 scripts/ci-sccache-stats.sh
    check is_render 0 scripts/ci-sccache-stats.sh
    check is_rust 1 src/renderer/mesh_pass.cpp
    check is_rust 1 src/app/remote_bridge.cpp
    check is_rust 1 docs/remote-control.md

    expect "code=true render=true rust=true " "empty list" ""
    expect "code=false render=false rust=false " "docs-only" README.md docs/STATUS.md
    expect "code=true render=true rust=false " "mixed docs + renderer" README.md src/app/app.cpp
    expect "code=true render=false rust=true " "remote + MCP" src/remote/world/scene_commands.cpp tools/quat-mcp/src/lib.rs docs/remote-control.md
    expect "code=true render=false rust=false " "tests only" tests/core/log_test.cpp
    expect "code=true render=false rust=false " "the ci:full label workflow" .github/workflows/ci-full-label.yml scripts/ci-full-rerun.sh
    expect "code=true render=false rust=true " "scripting reference" docs/scripting.md
    expect "code=true render=false rust=true " "plugin skill only" tools/quat-mcp/plugin/skills/design-npc/SKILL.md
    mapfile -t capped < <(seq 3000 | sed 's/$/.md/')
    expect "code=true render=true rust=true " "capped list" "${capped[@]}"
    [ "$fail" = 0 ] && echo "ci-changes self-test: ok" >&2
    exit "$fail"
fi

total=0 code=0 render=0 rust=0 first_code="" first_render="" first_rust=""
while IFS= read -r path; do
    [ -n "$path" ] || continue
    total=$((total + 1))
    is_code "$path" || continue
    code=$((code + 1))
    [ -n "$first_code" ] || first_code=$path
    if is_render "$path"; then
        render=$((render + 1))
        [ -n "$first_render" ] || first_render=$path
    fi
    if is_rust "$path"; then
        rust=$((rust + 1))
        [ -n "$first_rust" ] || first_rust=$path
    fi
done

if [ "$total" -eq 0 ] || [ "$total" -ge 3000 ]; then
    echo "ci-changes: $total changed files reported (none, or the API's cap); running everything" >&2
    printf 'code=true\nrender=true\nrust=true\n'
    exit 0
fi

answer() { # <name> <count> <first> <what>
    if [ "$2" -gt 0 ]; then
        echo "ci-changes: $1: $2 of $total changed files $4 (first: $3)" >&2
        echo "$1=true"
    else
        echo "ci-changes: $1: none of the $total changed files $4" >&2
        echo "$1=false"
    fi
}
answer code "$code" "$first_code" "are code"
answer render "$render" "$first_render" "can change a CI capture"
answer rust "$rust" "$first_rust" "affect quat-mcp"
