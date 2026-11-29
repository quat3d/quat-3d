#!/usr/bin/env bash
# ci-changes.sh — decide whether a pull request touches anything CI builds.
#
#   <changed paths, one per line> | scripts/ci-changes.sh
#   scripts/ci-changes.sh --self-test
#
# Prints `code=true` or `code=false` (for $GITHUB_OUTPUT) on stdout and one
# summary line on stderr. CI's `changes` job feeds it the PR's files; the four
# required jobs skip (which reports success to branch protection) only on
# `code=false`, so docs-only PRs can enter the merge queue without a build.
#
# The rules mirror the `push` paths filter in .github/workflows/ci.yml, in
# the same order (a later rule wins): everything is code, except Markdown
# anywhere, docs/** and .gitattributes; but tools/quat-mcp/content/**
# (compiled into quat-mcp with include_str!) and THIRD_PARTY_NOTICES.md
# (checked against vcpkg.json) are code again. Keep the two lists in sync.
#
# Fails open: an empty list (no files reported) or GitHub's 3000-file cap on
# the PR files API both count as code, so an uncertain answer builds.
set -euo pipefail

is_code() {
    local p=$1
    case "$p" in
        tools/quat-mcp/content/*|THIRD_PARTY_NOTICES.md) return 0 ;;
        *.md|docs/*|.gitattributes) return 1 ;;
        *) return 0 ;;
    esac
}

if [ "${1:-}" = --self-test ]; then
    fail=0
    check() { # <expected 0|1> <path>
        local got=0
        is_code "$2" || got=1
        if [ "$got" != "$1" ]; then echo "self-test: $2: expected $1, got $got" >&2; fail=1; fi
    }
    check 1 README.md
    check 1 docs/LEARNINGS.md
    check 1 docs/reading/README.md
    check 1 assets/showcase/cinematic/NOTES.md
    check 1 .gitattributes
    check 0 tools/quat-mcp/content/server.md
    check 0 THIRD_PARTY_NOTICES.md
    check 0 src/main.cpp
    check 0 .github/workflows/ci.yml
    check 0 docs.cpp
    check 0 scripts/ci-changes.sh
    out=$(printf '' | "$0" 2>/dev/null)
    [ "$out" = code=true ] || { echo "self-test: empty list: $out" >&2; fail=1; }
    out=$(printf 'README.md\ndocs/STATUS.md\n' | "$0" 2>/dev/null)
    [ "$out" = code=false ] || { echo "self-test: docs-only: $out" >&2; fail=1; }
    out=$(printf 'README.md\nsrc/app/app.cpp\n' | "$0" 2>/dev/null)
    [ "$out" = code=true ] || { echo "self-test: mixed: $out" >&2; fail=1; }
    out=$(seq 3000 | sed 's/$/.md/' | "$0" 2>/dev/null)
    [ "$out" = code=true ] || { echo "self-test: capped list: $out" >&2; fail=1; }
    [ "$fail" = 0 ] && echo "ci-changes self-test: ok" >&2
    exit "$fail"
fi

total=0 code=0 first=""
while IFS= read -r path; do
    [ -n "$path" ] || continue
    total=$((total + 1))
    if is_code "$path"; then
        code=$((code + 1))
        [ -n "$first" ] || first=$path
    fi
done

if [ "$total" -eq 0 ]; then
    echo "ci-changes: no changed files reported; building" >&2
    echo code=true
elif [ "$total" -ge 3000 ]; then
    echo "ci-changes: $total files (the API's cap); building" >&2
    echo code=true
elif [ "$code" -gt 0 ]; then
    echo "ci-changes: $code of $total changed files are code (first: $first)" >&2
    echo code=true
else
    echo "ci-changes: all $total changed files are docs; the build jobs skip" >&2
    echo code=false
fi
