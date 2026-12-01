#!/usr/bin/env bash
# fetch-vcpkg-tool.sh — install the vcpkg executable into a vcpkg checkout
# without bootstrap-vcpkg (#308).
#
# Usage: scripts/fetch-vcpkg-tool.sh <vcpkg-root> [<windows-sha512>]
#   <vcpkg-root>      a microsoft/vcpkg checkout at the manifest baseline
#   <windows-sha512>  SHA-512 of vcpkg.exe for that checkout's tool release;
#                     required on Windows (Git Bash), ignored elsewhere
# Needs curl and sha512sum (or shasum).
#
# bootstrap-vcpkg downloads the tool once, without retrying: on Windows its
# tls12-download.exe gave up on a single HTTP 618 from GitHub's release CDN
# and failed the job. This does what the bootstrap does — the release tag
# comes from the checkout's scripts/vcpkg-tool-metadata.txt, so the vcpkg
# commit stays the one pin — but every download retries (curl's own retries
# inside three attempts with backoff), a partial file never reaches
# <vcpkg-root>, and the binary must match its SHA-512 before it is used.
# The metadata publishes the Linux and macOS hashes; vcpkg.exe has none there
# (bootstrap.ps1 checks nothing), so the setup-build action pins it.
set -euo pipefail

if [ $# -lt 1 ] || [ $# -gt 2 ]; then
  echo "usage: $0 <vcpkg-root> [<windows-sha512>]" >&2
  exit 2
fi
root=$1
windows_sha=${2:-}
metadata="$root/scripts/vcpkg-tool-metadata.txt"
[ -f "$metadata" ] || { echo "fetch-vcpkg-tool: no $metadata" >&2; exit 1; }

meta() { sed -n "s/^$1=//p" "$metadata" | tr -d '\r'; }

tag=$(meta VCPKG_TOOL_RELEASE_TAG)
[ -n "$tag" ] || { echo "fetch-vcpkg-tool: no VCPKG_TOOL_RELEASE_TAG in $metadata" >&2; exit 1; }

# Same asset choice as bootstrap-vcpkg.sh / bootstrap.ps1.
case "$(uname -s)/$(uname -m)" in
  Darwin/*)                asset=vcpkg-macos;       sha=$(meta VCPKG_MACOS_SHA);       out=vcpkg ;;
  Linux/x86_64)            asset=vcpkg-glibc;       sha=$(meta VCPKG_GLIBC_SHA);       out=vcpkg ;;
  Linux/aarch64|Linux/arm64) asset=vcpkg-glibc-arm64; sha=$(meta VCPKG_GLIBC_ARM64_SHA); out=vcpkg ;;
  MINGW*/x86_64|MSYS*/x86_64|CYGWIN*/x86_64)
    asset=vcpkg.exe; sha=$windows_sha; out=vcpkg.exe
    [ -n "$sha" ] || { echo "fetch-vcpkg-tool: Windows needs the vcpkg.exe SHA-512 argument" >&2; exit 2; } ;;
  *) echo "fetch-vcpkg-tool: unsupported host $(uname -s)/$(uname -m)" >&2; exit 1 ;;
esac
[ -n "$sha" ] || { echo "fetch-vcpkg-tool: no SHA-512 for $asset in $metadata" >&2; exit 1; }

sha512_of() {
  if command -v sha512sum >/dev/null 2>&1; then sha512sum "$1"
  else shasum -a 512 "$1"; fi | cut -d' ' -f1
}

url="https://github.com/microsoft/vcpkg-tool/releases/download/$tag/$asset"
part="$root/$out.part"
attempts=3
for attempt in $(seq 1 "$attempts"); do
  rm -f "$part"
  echo "fetch-vcpkg-tool: attempt $attempt/$attempts: $url"
  if curl -fsSL --retry 5 --retry-all-errors --retry-delay 5 -o "$part" "$url"; then
    actual=$(sha512_of "$part")
    if [ "$actual" = "$sha" ]; then
      break
    fi
    echo "fetch-vcpkg-tool: $asset SHA-512 mismatch: expected $sha, got $actual" >&2
  else
    echo "fetch-vcpkg-tool: download of $asset failed (curl exit $?)" >&2
  fi
  rm -f "$part"
  if [ "$attempt" = "$attempts" ]; then
    echo "fetch-vcpkg-tool: giving up on $url after $attempts attempts" >&2
    exit 1
  fi
  sleep $((attempt * 15))
done

chmod +x "$part"
mv -f "$part" "$root/$out"
# What `bootstrap-vcpkg -disableMetrics` leaves behind besides the binary.
: > "$root/vcpkg.disable-metrics"
"$root/$out" version --disable-metrics
