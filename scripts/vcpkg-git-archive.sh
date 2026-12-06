#!/usr/bin/env bash
# vcpkg asset source for cloud sessions whose proxy serves `git clone` of
# public GitHub repositories but refuses GitHub's archive downloads
# (codeload.github.com). vcpkg_from_github fetches
#   https://github.com/<owner>/<repo>/archive/<ref>.tar.gz
# and checks it against the port's SHA-512. GitHub builds those archives with
# `git archive` and `gzip -n`, so fetching the ref and archiving it the same way
# reproduces them byte for byte; the SHA-512 check still guards every file.
# Repositories that put Git LFS objects in their archives (KTX-Software) get
# them from media.githubusercontent.com through a smudge filter, each checked
# against its LFS SHA-256. Any other URL is downloaded as usual.
#
# Usage (docs/DEVELOPMENT.md, "Building in a cloud container"):
#   export X_VCPKG_ASSET_SOURCES="x-script,$PWD/scripts/vcpkg-git-archive.sh {url} {sha512} {dst}"
set -euo pipefail

# Smudge filter mode: git archive pipes each LFS pointer through here.
if [[ ${1-} == --lfs-smudge ]]; then
    owner=$2 repo=$3 ref=$4 path=$5
    pointer=$(cat)
    if [[ $pointer != version\ https://git-lfs.github.com/spec/* ]]; then
        printf '%s' "$pointer"
        exit 0
    fi
    oid=$(sed -n 's/^oid sha256://p' <<<"$pointer")
    enc=$(python3 -I -c 'import sys, urllib.parse; print(urllib.parse.quote(sys.argv[1]))' "$path")
    tmp=$(mktemp)
    trap 'rm -f "$tmp"' EXIT
    curl -fsSL --retry 3 -o "$tmp" "https://media.githubusercontent.com/media/$owner/$repo/$ref/$enc"
    if [[ $(sha256sum "$tmp" | cut -d' ' -f1) != "$oid" ]]; then
        echo "vcpkg-git-archive: LFS object $path does not match its pointer" >&2
        exit 1
    fi
    cat "$tmp"
    exit 0
fi

url=$1 sha512=$2 dst=$3

if [[ $url =~ ^https://github\.com/([^/]+)/([^/]+)/archive/(.+)\.tar\.gz$ ]]; then
    owner=${BASH_REMATCH[1]} repo=${BASH_REMATCH[2]} ref=${BASH_REMATCH[3]}
    ref=${ref#refs/tags/}
    ref=${ref#refs/heads/}
    work=$(mktemp -d)
    trap 'rm -rf "$work"' EXIT
    git -C "$work" init -q
    git -C "$work" remote add origin "https://github.com/$owner/$repo.git"
    GIT_LFS_SKIP_SMUDGE=1 git -C "$work" fetch -q --depth 1 origin "$ref"
    # GitHub names the top directory <repo>-<ref>, dropping a tag's leading
    # "v" before a digit and replacing "/" with "-".
    dir=$ref
    [[ $dir =~ ^v[0-9] ]] && dir=${dir#v}
    dir=${dir//\//-}
    self=$(realpath "$0")
    # git-lfs's global filter.lfs.process would take precedence over the
    # smudge command, so the archive step reads no global or system config
    # (it needs no network: the fetch above has the objects).
    GIT_CONFIG_GLOBAL=/dev/null GIT_CONFIG_NOSYSTEM=1 \
    git -C "$work" -c tar.tar.gz.command="gzip -cn" -c filter.lfs.required=true \
        -c filter.lfs.smudge="'$self' --lfs-smudge '$owner' '$repo' '$ref' %f" \
        archive --format=tar.gz --prefix="$repo-$dir/" FETCH_HEAD > "$dst.part"
else
    curl -fsSL --retry 3 -o "$dst.part" "$url"
fi

actual=$(sha512sum "$dst.part" | cut -d' ' -f1)
if [[ $actual != "$sha512" ]]; then
    echo "vcpkg-git-archive: SHA-512 mismatch for $url" >&2
    echo "  expected $sha512" >&2
    echo "  actual   $actual" >&2
    rm -f "$dst.part"
    exit 1
fi
mv "$dst.part" "$dst"
