#!/usr/bin/env bash
# fetch-pinned.sh — put a pinned download at <dest>, checked against its
# digest, downloading only when no verified copy is there already (#348).
#
# Usage: scripts/fetch-pinned.sh <name> <url> <sha256|sha512> <hex-digest> <dest>
#        scripts/fetch-pinned.sh --self-test   (offline: file:// URLs; CI's
#                                              `changes` job runs it)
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
# FETCH_PINNED_BACKOFF (seconds per attempt, default 15) spaces the attempts;
# FETCH_PINNED_CURL_RETRIES (default 5) and FETCH_PINNED_CURL_DELAY (seconds,
# default 5) tune curl's own retries. The self-test sets all three to 0.
set -euo pipefail

if [ "${1:-}" = --self-test ]; then
  self=$0
  tmp=$(mktemp -d)
  trap 'rm -rf "$tmp"' EXIT
  export FETCH_PINNED_BACKOFF=0 FETCH_PINNED_CURL_RETRIES=0 FETCH_PINNED_CURL_DELAY=0 GITHUB_STEP_SUMMARY=
  fail=0
  bad() { echo "fetch-pinned self-test: $*" >&2; fail=1; }
  printf 'pinned payload\n' > "$tmp/src"
  digest() { # <bits> <file>
    if command -v "sha$1sum" >/dev/null 2>&1; then "sha$1sum" "$2"; else shasum -a "$1" "$2"; fi | cut -d' ' -f1
  }
  sha=$(digest 256 "$tmp/src")
  url="file://$tmp/src"
  dest="$tmp/out/file"
  run() { "$self" t "$@" >/dev/null 2>&1; }

  # 1. Miss: downloaded, verified, in place, no .part left.
  run "$url" sha256 "$sha" "$dest" || bad "miss: exit $?"
  cmp -s "$tmp/src" "$dest" || bad "miss: <dest> differs from the source"
  [ ! -e "$dest.part" ] || bad "miss: .part left behind"
  # 2. Hit: a matching <dest> is used without touching the URL (it is gone).
  run "file://$tmp/missing" sha256 "$sha" "$dest" || bad "hit: exit $? (it downloaded?)"
  # 3. Poisoned <dest>: replaced by the verified download.
  printf 'poison\n' > "$dest"
  run "$url" sha256 "$sha" "$dest" || bad "poisoned: exit $?"
  cmp -s "$tmp/src" "$dest" || bad "poisoned: <dest> was not replaced"
  # 4. Wrong pin: exit 1; neither <dest> nor .part is left, even if a
  #    (poisoned) <dest> was there before.
  wrong=$(printf '%064d' 0)
  printf 'poison\n' > "$dest"
  st=0; run "$url" sha256 "$wrong" "$dest" || st=$?
  [ "$st" = 1 ] || bad "wrong pin: exit $st, want 1"
  [ ! -e "$dest" ] || bad "wrong pin: <dest> left behind"
  [ ! -e "$dest.part" ] || bad "wrong pin: .part left behind"
  # 5. Failed download: exit 1, nothing left.
  st=0; run "file://$tmp/missing" sha256 "$sha" "$dest" || st=$?
  [ "$st" = 1 ] || bad "failed download: exit $st, want 1"
  if [ -e "$dest" ] || [ -e "$dest.part" ]; then bad "failed download: file left behind"; fi
  # 6. Bad arguments: exit 2.
  st=0; run "$url" md5 "$sha" "$dest" || st=$?
  [ "$st" = 2 ] || bad "bad algo: exit $st, want 2"
  st=0; run "$url" sha256 "not-hex" "$dest" || st=$?
  [ "$st" = 2 ] || bad "bad digest: exit $st, want 2"
  st=0; "$self" too few >/dev/null 2>&1 || st=$?
  [ "$st" = 2 ] || bad "usage: exit $st, want 2"
  # 7. sha512 path.
  sha512=$(digest 512 "$tmp/src")
  rm -f "$dest"
  run "$url" sha512 "$sha512" "$dest" || bad "sha512: exit $?"
  [ "$fail" = 0 ] && echo "fetch-pinned self-test: ok" >&2
  exit "$fail"
fi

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
  if curl -fsSL --retry "${FETCH_PINNED_CURL_RETRIES:-5}" --retry-all-errors \
       --retry-delay "${FETCH_PINNED_CURL_DELAY:-5}" -o "$part" "$url"; then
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
  [ "$attempt" = "$attempts" ] || sleep $((attempt * ${FETCH_PINNED_BACKOFF:-15}))
done
echo "fetch-pinned: $name: giving up on $url after $attempts attempts" >&2
exit 1
