#!/usr/bin/env bash
# fetch-moltenvk-release.sh — download a MoltenVK GitHub release's macOS
# dylib and print a Vulkan ICD manifest for it, so the GPU tests can run on a
# MoltenVK other than Homebrew's (VK_ICD_FILENAMES=<printed path>).
#
# Usage: scripts/fetch-moltenvk-release.sh <tag> <work-dir>
#        scripts/fetch-moltenvk-release.sh --list
#   <tag>       a pinned tag (--list prints them), e.g. v1.4.1
#   <work-dir>  the release is unpacked into <work-dir>/<tag>
# Prints the ICD manifest path on the last line of stdout. Needs curl, tar
# and shasum (or sha256sum).
#
# The downloaded tarball must match the SHA-256 pinned below (#73): the
# dylib runs inside the GPU test process, so an unknown tag or a replaced
# release asset is refused. To test a new release, add its tag, asset and
# digest here (the digest GitHub's release API reports for the asset).
set -euo pipefail

repo=KhronosGroup/MoltenVK
# tag | asset | sha256
PINNED=(
  "v1.4.2|MoltenVK-macos.tar|f95765a6229cb7b915990a2890ce12ebe36a730b021545d3d52ae69ce4c4024e"
  "v1.4.1|MoltenVK-macos.tar|5ea0c259df7ded9a275444820f09cced54d6e5a7c7a31d262de62a5cdb7e15cf"
)

if [ "${1:-}" = --list ]; then
    for p in "${PINNED[@]}"; do echo "${p%%|*}"; done
    exit 0
fi
tag=${1:?usage: fetch-moltenvk-release.sh <tag> <work-dir> | --list}
work=${2:?usage: fetch-moltenvk-release.sh <tag> <work-dir> | --list}

asset="" sha=""
for p in "${PINNED[@]}"; do
    IFS='|' read -r t a h <<<"$p"
    if [ "$t" = "$tag" ]; then asset=$a sha=$h; fi
done
if [ -z "$asset" ]; then
    echo "fetch-moltenvk-release: $tag is not pinned (pinned: $("$0" --list | tr '\n' ' '))" >&2
    exit 2
fi

dir="$work/$tag"
rm -rf "$dir"
mkdir -p "$dir"

curl -fsSL --retry 5 --retry-all-errors --retry-delay 5 -o "$dir/$asset" \
    "https://github.com/$repo/releases/download/$tag/$asset"
if command -v sha256sum >/dev/null; then
    got=$(sha256sum "$dir/$asset" | cut -d' ' -f1)
else
    got=$(shasum -a 256 "$dir/$asset" | cut -d' ' -f1)
fi
if [ "$got" != "$sha" ]; then
    echo "fetch-moltenvk-release: $tag $asset SHA-256 mismatch: got $got, pinned $sha" >&2
    rm -f "$dir/$asset"
    exit 1
fi
tar -xf "$dir/$asset" -C "$dir"

dylib=$(find "$dir" -path '*macOS*' -name libMoltenVK.dylib -type f | head -n1)
if [ -z "$dylib" ]; then
    echo "fetch-moltenvk-release: no macOS libMoltenVK.dylib in $repo $tag" >&2
    exit 1
fi
icd="$(dirname "$dylib")/MoltenVK_icd.json"
if [ ! -f "$icd" ]; then
    cat >"$icd" <<'JSON'
{
    "file_format_version": "1.0.0",
    "ICD": {
        "library_path": "./libMoltenVK.dylib",
        "api_version": "1.4.0",
        "is_portability_driver": true
    }
}
JSON
fi
echo "MoltenVK $tag: $dylib" >&2
echo "$icd"
