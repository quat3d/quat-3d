#!/usr/bin/env bash
# ci-full-rerun.sh: after a pull request is labelled ci:full, make its CI run
# use the full tier (.github/workflows/ci-full-label.yml runs this).
#
#   GH_TOKEN=... GITHUB_REPOSITORY=owner/repo PR_NUMBER=<n> HEAD_SHA=<sha> \
#       scripts/ci-full-rerun.sh
#   scripts/ci-full-rerun.sh --self-test
#
# The tier is decided once per run, by ci.yml's `changes` job, which reads
# the PR's labels from the API and records its choice as a check-run
# annotation titled "CI tier" (message `full` or `pull_request`). This script
# reads that annotation through the API; it never searches the job's log,
# whose echoed step source contains the very strings the step prints. The
# script works on the PR's current head (read from
# the API, not the event: a push after the label makes the event's head
# stale, and that push's own run reads the label anyway), and on that head's
# ci.yml run for this PR:
#   - no run yet, or its Changes job has not started (no job yet, or queued
#     or waiting for a runner): nothing to do, `changes` reads the label
#     when it starts. Runners are often busy, so waiting here for a queued
#     job only held this job's runner and timed out (#421, #425);
#   - its Changes job running: wait (briefly: it takes seconds) for it, then
#     decide, since it may have read the labels before this one was added;
#   - Changes chose the full tier already: nothing to do (when its tier
#     cannot be read, the script says so and treats the run as not full);
#   - the run has finished: re-run all of it (a re-run replays the original
#     event, so it is still a pull_request run with the same required check
#     names, and `changes` reads the labels again);
#   - the run is still going: cancel it, wait for the cancel to land, then
#     re-run it.
# Re-running the same run is why this is not a `labeled` trigger on ci.yml
# itself: a second run for the same commit whose jobs skip (for every other
# label) would report "skipped", which counts as success, under the required
# check names, and could hide the real run's failure.
set -euo pipefail

# Whether a Changes job chose the full tier: yes | no | unknown, from
# whether reading its annotations worked and the messages of those titled
# "CI tier" (one per line). Only an exact `full` counts.
tier_full() { # <fetch ok: 0|1> <messages>
    [ "$1" = 0 ] || { echo unknown; return; }
    if grep -qx 'full' <<<"$2"; then echo yes; return; fi
    if grep -qx 'pull_request' <<<"$2"; then echo no; return; fi
    echo unknown
}

# What to do: none | wait | already-full | rerun | cancel-then-rerun.
#   <run status>      the run's status; empty when there is no run
#   <changes status>  its Changes job's status; empty when it has none yet
#                     (queued, waiting, pending, requested: not started)
#   <changes full>    tier_full's answer for that Changes job
decide() { # <run status> <changes status> <changes full>
    local run=$1 changes=$2 full=$3
    if [ -z "$run" ]; then echo none; return; fi
    if [ "$changes" = completed ] && [ "$full" = yes ]; then echo already-full; return; fi
    if [ "$run" = completed ]; then echo rerun; return; fi
    # Not started yet: it will read the label itself.
    case "$changes" in ""|queued|waiting|pending|requested) echo none; return ;; esac
    if [ "$changes" != completed ]; then echo wait; return; fi
    echo cancel-then-rerun
}

if [ "${1:-}" = --self-test ]; then
    fail=0
    expect() { # <want> <run status> <changes status> <changes full>
        local got
        got=$(decide "$2" "$3" "$4")
        [ "$got" = "$1" ] || { echo "self-test: decide '$2' '$3' '$4': got $got, want $1" >&2; fail=1; }
    }
    expect none "" "" ""
    # The run or its Changes job has not started: it reads the label itself.
    expect none queued "" ""
    expect none in_progress "" ""
    expect none in_progress queued ""
    expect none queued queued ""
    expect none waiting waiting ""
    expect none in_progress pending ""
    expect none in_progress requested ""
    # Changes is running: it may have read the labels before this one.
    expect wait in_progress in_progress ""
    expect wait queued in_progress ""
    expect cancel-then-rerun in_progress completed no
    expect cancel-then-rerun waiting completed no
    expect already-full in_progress completed yes
    expect already-full completed completed yes
    expect rerun completed completed no
    expect rerun completed "" no # finished without classifying (cancelled early)
    expect cancel-then-rerun in_progress completed unknown # tier unreadable
    expect rerun completed completed unknown
    tier() { # <want> <fetch ok> <messages>
        local got
        got=$(tier_full "$2" "$3")
        [ "$got" = "$1" ] || { echo "self-test: tier_full '$2' '$3': got $got, want $1" >&2; fail=1; }
    }
    tier yes 0 "full"
    tier no 0 "pull_request"
    tier unknown 0 ""              # no annotation (a run from before this check)
    tier unknown 1 "full"          # the fetch failed: never "already full"
    # The step's echoed source, had it reached the messages: no exact match.
    tier unknown 0 'echo "labelled ci:full: full tier"'
    # shellcheck disable=SC2016 # the literal source text, unexpanded
    tier unknown 0 'echo "::notice title=CI tier::$tier"'
    [ "$fail" = 0 ] && echo "ci-full-rerun self-test: ok" >&2
    exit "$fail"
fi

: "${GITHUB_REPOSITORY:?}" "${PR_NUMBER:?}" "${HEAD_SHA:?}"
repo="repos/$GITHUB_REPOSITORY"
api="$repo/actions"

# Every API call below fails the job on error (set -e): an error must never
# read as "no run".
head=$(gh api "$repo/pulls/$PR_NUMBER" --jq .head.sha)
if [ "$head" != "$HEAD_SHA" ]; then
    echo "The PR's head moved to $head after the label (event head $HEAD_SHA): that push's run reads the label itself."
    exit 0
fi

run_id="" run_status="" changes_id="" changes_status="" changes_full=unknown
lookup() {
    local latest
    latest=$(gh api "$api/workflows/ci.yml/runs?event=pull_request&head_sha=$head&per_page=20" \
        --jq "[.workflow_runs[] | select(any(.pull_requests[]?; .number == $PR_NUMBER))][0] // {}
              | \"\(.id // \"\") \(.status // \"\")\"")
    run_id="" run_status=""
    read -r run_id run_status <<<"$latest" || true
    changes_id="" changes_status="" changes_full=unknown
    [ -n "$run_id" ] || return 0
    local job
    job=$(gh api "$api/runs/$run_id/jobs?per_page=100" \
        --jq '[.jobs[] | select(.name == "Changes")][0] // {} | "\(.id // "") \(.status // "")"')
    read -r changes_id changes_status <<<"$job" || true
    [ "$changes_status" = completed ] || return 0
    # A job's id is its check run's id.
    local messages ok=0
    messages=$(gh api "$repo/check-runs/$changes_id/annotations" \
        --jq '.[] | select(.title == "CI tier") | .message') || ok=1
    changes_full=$(tier_full "$ok" "$messages")
    if [ "$changes_full" = unknown ]; then
        echo "Could not read the tier of Changes job $changes_id (no \"CI tier\" annotation, or the API failed): treating the run as not full."
    fi
}

# Wait (up to 2 minutes; the job takes seconds) while the run's Changes job
# is running. This job holds a runner meanwhile, so the wait stays short.
for _ in $(seq 24); do
    lookup
    action=$(decide "$run_status" "$changes_status" "$changes_full")
    [ "$action" = wait ] || break
    sleep 5
done
echo "CI run for $head (PR #$PR_NUMBER): ${run_id:-none} (${run_status:-}, Changes ${changes_status:-not started}, full tier: $changes_full): $action"
case "$action" in
    none)
        echo "No run yet, or its Changes job has not started: it reads the ci:full label itself."
        exit 0
        ;;
    already-full)
        echo "That run already uses the full tier."
        exit 0
        ;;
    wait)
        echo "::error::run $run_id's Changes job was still running after 2 minutes; re-run it by hand"
        exit 1
        ;;
    cancel-then-rerun)
        # 409: the run finished between the lookup and the cancel; it can be
        # re-run as it is.
        if ! out=$(gh api -X POST "$api/runs/$run_id/cancel" 2>&1); then
            grep -q 'HTTP 409' <<<"$out" || { echo "$out" >&2; exit 1; }
            echo "Run $run_id finished before it could be cancelled."
        fi
        # A cancel takes effect when each job stops; a re-run is refused
        # until the whole run has completed.
        for _ in $(seq 60); do
            run_status=$(gh api "$api/runs/$run_id" --jq .status)
            [ "$run_status" = completed ] && break
            sleep 5
        done
        if [ "$run_status" != completed ]; then
            echo "::error::run $run_id did not finish cancelling within 5 minutes; re-run it by hand"
            exit 1
        fi
        ;;
esac
# A push while this waited makes the run stale: leave it to that push's run.
if [ "$(gh api "$repo/pulls/$PR_NUMBER" --jq .head.sha)" != "$head" ]; then
    echo "The PR's head moved while this ran: that push's run reads the label itself."
    exit 0
fi
gh api -X POST "$api/runs/$run_id/rerun" >/dev/null
echo "Re-running $GITHUB_SERVER_URL/$GITHUB_REPOSITORY/actions/runs/$run_id at the full tier."
