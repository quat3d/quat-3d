#!/usr/bin/env bash
# ci-sccache-stats.sh — CI's `sccache stats` step: the server's hit / miss
# counters, then the tail of its warning log (SCCACHE_ERROR_LOG, set by
# .github/actions/setup-sccache) when it logged anything, so a run with
# cache read or write errors says why. Never fails the job.
set -u
sccache --show-stats || true
log="${SCCACHE_ERROR_LOG:-}"
if [ -n "$log" ] && [ -s "$log" ]; then
  echo "::group::sccache server log ($(wc -l < "$log") lines; last 60)"
  tail -n 60 "$log"
  echo "::endgroup::"
fi
exit 0
