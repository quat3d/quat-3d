#!/usr/bin/env bash
# ci-full-rerun.sh: after a pull request is labelled ci:full, make its CI run
# use the full tier (.github/workflows/ci-full-label.yml runs this).
#
#   GH_TOKEN=... GITHUB_REPOSITORY=owner/repo HEAD_SHA=<sha> scripts/ci-full-rerun.sh
#   scripts/ci-full-rerun.sh --self-test
#
# The tier is decided once per run, by ci.yml's `changes` job, which reads
# the PR's labels from the API. So a label only needs action when that job has
# already run for the PR's head commit:
#   - no CI run for the commit yet, or its Changes job has not finished:
#     nothing to do, because that run will see the label;
#   - the run has finished: re-run all of it (a re-run replays the original
#     event, so it is still a pull_request run with the same required check
#     names, and `changes` reads the labels again);
#   - the run is still going past Changes: cancel it, wait for the cancel to
#     land, then re-run it.
# Re-running the same run is why this is not a `labeled` trigger on ci.yml
# itself: a second run for the same commit whose jobs skip (for every other
# label) would report "skipped", which counts as success, under the required
# check names, and could hide the real run's failure.
set -euo pipefail

# What to do about the head commit's CI run: none | rerun | cancel-then-rerun.
# <run status> is empty when there is no run; <changes status> is the status
# of its Changes job (empty when it has none yet).
decide() { # <run status> <changes status>
    local run=$1 changes=$2
    if [ -z "$run" ]; then echo none; return; fi
    if [ "$run" = completed ]; then echo rerun; return; fi
    if [ "$changes" != completed ]; then echo none; return; fi
    echo cancel-then-rerun
}

if [ "${1:-}" = --self-test ]; then
    fail=0
    expect() { # <want> <run status> <changes status>
        local got
        got=$(decide "$2" "$3")
        [ "$got" = "$1" ] || { echo "self-test: decide '$2' '$3': got $got, want $1" >&2; fail=1; }
    }
    expect none "" ""
    expect rerun completed completed
    expect rerun completed "" # finished without classifying (e.g. cancelled early)
    expect none queued ""
    expect none in_progress queued
    expect none in_progress in_progress
    expect cancel-then-rerun in_progress completed
    expect cancel-then-rerun waiting completed
    [ "$fail" = 0 ] && echo "ci-full-rerun self-test: ok" >&2
    exit "$fail"
fi

: "${GITHUB_REPOSITORY:?}" "${HEAD_SHA:?}"
api="repos/$GITHUB_REPOSITORY/actions"

# An API error fails the job (set -e): it must not read as "no run".
latest=$(gh api "$api/workflows/ci.yml/runs?event=pull_request&head_sha=$HEAD_SHA&per_page=1" \
    --jq '.workflow_runs[0] // {} | "\(.id // "") \(.status // "")"')
run_id="" run_status=""
read -r run_id run_status <<<"$latest" || true
changes_status=""
if [ -n "$run_id" ]; then
    changes_status=$(gh api "$api/runs/$run_id/jobs?per_page=100" \
        --jq '[.jobs[] | select(.name == "Changes") | .status][0] // ""')
fi

action=$(decide "$run_status" "$changes_status")
echo "CI run for $HEAD_SHA: ${run_id:-none} (${run_status:-}, Changes ${changes_status:-not started}): $action"
case "$action" in
    none)
        echo "That run reads the ci:full label itself."
        exit 0
        ;;
    cancel-then-rerun)
        gh api -X POST "$api/runs/$run_id/cancel" >/dev/null
        # A cancel takes effect when each job stops; a re-run is refused
        # until the whole run has completed.
        for _ in $(seq 60); do
            sleep 5
            run_status=$(gh api "$api/runs/$run_id" --jq .status)
            [ "$run_status" = completed ] && break
        done
        if [ "$run_status" != completed ]; then
            echo "::error::run $run_id did not finish cancelling within 5 minutes; re-run it by hand"
            exit 1
        fi
        ;;
esac
gh api -X POST "$api/runs/$run_id/rerun" >/dev/null
echo "Re-running $GITHUB_SERVER_URL/$GITHUB_REPOSITORY/actions/runs/$run_id at the full tier."
