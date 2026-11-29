#!/usr/bin/env bash
# ci-sccache-stats.sh — CI's `sccache stats` step: the server's hit / miss
# counters, then what its warning log (SCCACHE_ERROR_LOG, set by
# .github/actions/setup-sccache) says about failures, so a run with cache
# read or write errors says why. Never fails the job.
#
# Not failures, so left out of the log excerpt: "read failed NotFound" is
# an ordinary cache miss, and a read-only run (SCCACHE_GHA_RW_MODE=READ_ONLY:
# pull requests, the merge queue) counts every refused store as a "cache
# write error" without logging it.
set -u
sccache --show-stats || true
if [ "${SCCACHE_GHA_RW_MODE:-}" = READ_ONLY ]; then
  echo "(read-only run: its cache write errors are the stores it skipped)"
fi
log="${SCCACHE_ERROR_LOG:-}"
if [ -n "$log" ] && [ -s "$log" ]; then
  misses=$(grep -c 'read failed NotFound' "$log" || true)
  other=$(grep -v 'read failed NotFound' "$log" || true)
  echo "sccache server log: $misses cache-miss lines; other warnings below"
  if [ -n "$other" ]; then
    n=$(printf '%s\n' "$other" | wc -l | tr -d ' ')
    echo "::group::sccache server warnings ($n lines)"
    if [ "$n" -le 60 ]; then
      printf '%s\n' "$other"
    else
      printf '%s\n' "$other" | head -n 20
      echo "... ($((n - 60)) more) ..."
      printf '%s\n' "$other" | tail -n 40
    fi
    echo "::endgroup::"
  fi
fi
exit 0
