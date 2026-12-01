#!/usr/bin/env bash
# fetch-pinned.sh — put a pinned download at <dest>, checked against its
# digest, downloading only when no verified copy is there already (#348).
#
# Usage: scripts/fetch-pinned.sh <name> <url> <sha256|sha512> <hex-digest> <dest>
#   <name>   short label for the log and the job summary (e.g. slang)
#   <dest>   where the file ends up; CI restores <dest>'s directory from
#            actions/cache first, so a warm cache means no download at all
# Needs curl and sha256sum / sha512sum (or shasum).
#
# A file already at <dest> is used only if it matches the digest: a cache
# entry can never substitute a different file. One that does not match is
# reported, deleted and downloaded again. Every download retries (curl's own
# retries for transient HTTP errors, inside three attempts with backoff:
# GitHub's release CDN answered runs with HTTP 500 and 618 for minutes at a
# time), writes to <dest>.part and is moved to <dest> only once verified.
# On GitHub Actions each call appends a line (cache hit / downloaded) to the
# job summary, which is how the tool caches' hit rate is read.
set -euo pipefail

if [ $# -ne 5 ]; then
  echo "usage: $0 <name> <url> <sha256|sha512> <hex-digest> <dest>" >&2
  exit 2
fi
name=$1 url=$2 algo=$3 want=$4 dest=$5
case "$algo" in
  sha256|sha512) ;;
  *) echo "fetch-pinned: unknown digest '$algo' (sha256 or sha512)" >&2; exit 2 ;;
esac
want=$(printf '%s' "$want" | tr '[:upper:]' '[:lower:]')
[[ $want =~ ^[0-9a-f]+$ ]] || { echo "fetch-pinned: $name: no valid $algo digest given" >&2; exit 2; }

digest_of() {
  local bits=${algo#sha}
  if command -v "${algo}sum" >/dev/null 2>&1; then "${algo}sum" "$1"
  else shasum -a "$bits" "$1"; fi | cut -d' ' -f1
}

summary() {
  if [ -n "${GITHUB_STEP_SUMMARY:-}" ]; then
    echo "- \`$name\`: $1 (\`${url##*/}\`)" >> "$GITHUB_STEP_SUMMARY"
  fi
}

mkdir -p "$(dirname "$dest")"
if [ -f "$dest" ]; then
  got=$(digest_of "$dest")
  if [ "$got" = "$want" ]; then
    echo "fetch-pinned: $name: cache hit, $dest verified ($algo $got)"
    summary "cache hit (verified)"
    exit 0
  fi
  echo "::warning title=fetch-pinned::$name: cached $dest has $algo $got, pinned $want; downloading again"
  rm -f "$dest"
fi

part="$dest.part"
attempts=3
for attempt in $(seq 1 "$attempts"); do
  rm -f "$part"
  echo "fetch-pinned: $name: attempt $attempt/$attempts: $url"
  if curl -fsSL --retry 5 --retry-all-errors --retry-delay 5 -o "$part" "$url"; then
    got=$(digest_of "$part")
    if [ "$got" = "$want" ]; then
      mv -f "$part" "$dest"
      echo "fetch-pinned: $name: downloaded and verified ($algo $got)"
      summary "downloaded (cache miss)"
      exit 0
    fi
    echo "fetch-pinned: $name: $algo mismatch: expected $want, got $got" >&2
  else
    echo "fetch-pinned: $name: download failed (curl exit $?)" >&2
  fi
  rm -f "$part"
  [ "$attempt" = "$attempts" ] || sleep $((attempt * 15))
done
echo "fetch-pinned: $name: giving up on $url after $attempts attempts" >&2
exit 1
