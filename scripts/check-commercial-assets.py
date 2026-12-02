#!/usr/bin/env python3
"""No commercially licensed asset is ever committed (#338).

asset_import can import a pack the owner bought under a declared commercial
licence (the Fab Standard License, a store's "royalty free" licence). Games
may use such assets, but their files are not redistributable, so they must
never be committed to this repository, the SDK samples or any public game
repository. Every such import has a provenance.json with
"redistributable": false at the root of its folder, and a .gitignore that
keeps the folder out of version control. `git add -f` gets past a
.gitignore; this check does not.

It fails, naming each file, when a tracked file:
  - lies in a folder whose provenance.json (in the working tree) does not
    say "redistributable": true, when it has the key, or cannot be parsed;
  - is such a provenance.json itself;
  - has the SHA-256 and size of a line in assets/.restricted-hashes, the
    committed registry asset_import appends every commercial import's files
    to. The import folder and its provenance.json exist only on the
    importer's machine; the registry is what lets a fresh clone (CI) catch
    a file added with `git add -f` without them;
  - is an FBX file (FBX sources are converted to GLB on import; commit the
    GLB of an open-licence asset, never the FBX).

Outside a git work tree (an unpacked SDK or sample folder) every file counts
as tracked.

  scripts/check-commercial-assets.py [--root DIR]
  scripts/check-commercial-assets.py --self-test
"""

from __future__ import annotations

import argparse
import hashlib
import json
import subprocess
import sys
import tempfile
from pathlib import Path, PurePosixPath

MAX_PROVENANCE_BYTES = 16 * 1024 * 1024
REGISTRY = "assets/.restricted-hashes"
MAX_REGISTRY_BYTES = 64 * 1024 * 1024


def tracked_files(root: Path) -> list[str] | None:
    """Files in git's index under `root` ('/' separators), or None outside git."""
    try:
        out = subprocess.run(
            ["git", "-C", str(root), "ls-files", "-z", "--cached"],
            check=True,
            capture_output=True,
        ).stdout
    except (OSError, subprocess.CalledProcessError):
        return None
    return [p for p in out.decode("utf-8", "surrogateescape").split("\0") if p]


def all_files(root: Path) -> list[str]:
    return sorted(
        p.relative_to(root).as_posix()
        for p in root.rglob("*")
        if p.is_file() and ".git" not in p.relative_to(root).parts
    )


def redistributable(provenance: Path) -> bool:
    """Whether a provenance.json allows redistribution (unreadable: no)."""
    try:
        if provenance.stat().st_size > MAX_PROVENANCE_BYTES:
            return False
        doc = json.loads(provenance.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return False
    if not isinstance(doc, dict):
        return False
    value = doc.get("redistributable", True)  # imports before #338: open licences
    return value is True


def registry(root: Path) -> dict[int, dict[str, str]]:
    """assets/.restricted-hashes: size -> {sha256 -> path at import}."""
    path = root / REGISTRY
    out: dict[int, dict[str, str]] = {}
    try:
        if path.stat().st_size > MAX_REGISTRY_BYTES:
            raise SystemExit(f"check-commercial-assets: {REGISTRY} is over {MAX_REGISTRY_BYTES} bytes")
        text = path.read_text(encoding="utf-8", errors="replace")
    except FileNotFoundError:
        return out
    for line in text.splitlines():
        parts = line.split(" ", 2)
        if line.startswith("#") or len(parts) < 2 or len(parts[0]) != 64 or not parts[1].isdigit():
            continue
        out.setdefault(int(parts[1]), {})[parts[0].lower()] = parts[2] if len(parts) > 2 else "?"
    return out


def sha256_of(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def violations(root: Path) -> list[str]:
    files = tracked_files(root)
    if files is None:
        files = all_files(root)
    restricted: dict[str, str | None] = {}
    hashes = registry(root)

    def import_of(folder: PurePosixPath) -> str | None:
        """The restricted import holding `folder`, if any (nearest provenance decides)."""
        key = folder.as_posix()
        if key in restricted:
            return restricted[key]
        result = None
        provenance = root / folder / "provenance.json"
        if provenance.is_file():
            result = None if redistributable(provenance) else key
        elif folder != PurePosixPath("."):
            result = import_of(folder.parent)
        restricted[key] = result
        return result

    out = []
    for f in files:
        path = PurePosixPath(f)
        owner = import_of(path.parent)
        if owner is not None:
            out.append(
                f"{f}: part of '{owner}', imported under a commercial licence "
                "(provenance.json: not redistributable); remove it with "
                "`git rm --cached` and never commit that folder"
            )
        elif path.suffix.lower() == ".fbx":
            out.append(
                f"{f}: FBX source files are never committed; commit the GLB "
                "asset_import converted it to (open licences only)"
            )
        elif hashes and f != REGISTRY:
            # Only files whose size is registered are hashed.
            disk = root / path
            try:
                by_hash = hashes.get(disk.stat().st_size) if disk.is_file() else None
                match = by_hash.get(sha256_of(disk)) if by_hash else None
            except OSError:
                match = None
            if match is not None:
                out.append(
                    f"{f}: the same file as '{match}', imported under a commercial "
                    f"licence ({REGISTRY}); remove it with `git rm --cached`"
                )
    return out


def self_test() -> int:
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        git = ["git", "-C", tmp, "-c", "user.name=t", "-c", "user.email=t@example.com"]
        subprocess.run(git + ["init", "-q"], check=True)

        def write(rel: str, text: str) -> None:
            p = root / rel
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_text(text, encoding="utf-8")

        write("assets/imported/kenney/nature/provenance.json", '{"license": "CC0-1.0"}')
        write("assets/imported/kenney/nature/tree.glb", "glb")
        write("assets/imported/local/army/provenance.json", '{"redistributable": false}')
        write("assets/imported/local/army/.gitignore", "*\n")
        write("assets/imported/local/army/FBX/Soldier.glb", "glb")
        write("assets/imported/local/broken/provenance.json", "{oops")
        write("assets/imported/local/broken/a.png", "png")
        write("assets/models/hero.fbx", "fbx")
        subprocess.run(git + ["add", "assets/imported/kenney"], check=True)
        if violations(root):
            print("self-test: an open import was flagged", file=sys.stderr)
            return 1
        # The .gitignore keeps the bought pack out of a plain `git add`...
        subprocess.run(git + ["add", "assets"], check=True)
        found = violations(root)
        if any("army" in v for v in found):
            print("self-test: the .gitignore did not keep the import out", file=sys.stderr)
            return 1
        # ...but not out of `git add -f`.
        subprocess.run(git + ["add", "-f", "assets/imported/local/army"], check=True)
        found = violations(root)
        want = {
            "assets/imported/local/army/.gitignore",
            "assets/imported/local/army/FBX/Soldier.glb",
            "assets/imported/local/army/provenance.json",
            "assets/imported/local/broken/a.png",
            "assets/imported/local/broken/provenance.json",
            "assets/models/hero.fbx",
        }
        got = {v.split(":", 1)[0] for v in found}
        if got != want:
            print(f"self-test: flagged {sorted(got)}, expected {sorted(want)}", file=sys.stderr)
            return 1
    # A fresh clone (CI): the import folder and its provenance.json are not
    # there, a bought file was committed elsewhere with `git add -f`, and the
    # committed registry names it.
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        git = ["git", "-C", tmp, "-c", "user.name=t", "-c", "user.email=t@example.com"]
        subprocess.run(git + ["init", "-q"], check=True)
        bought = b"glTF" + bytes(range(256)) * 4
        (root / "assets/models").mkdir(parents=True)
        (root / "assets/models/Soldier.glb").write_bytes(bought)
        (root / "assets/models/own.glb").write_bytes(b"glTF" + bytes(300))
        digest = hashlib.sha256(bought).hexdigest()
        (root / REGISTRY).write_text(
            "# header\n"
            f"{digest} {len(bought)} assets/imported/local/army/FBX/Soldier.glb\n",
            encoding="utf-8",
        )
        subprocess.run(git + ["add", "assets"], check=True)
        got = {v.split(":", 1)[0] for v in violations(root)}
        if got != {"assets/models/Soldier.glb"}:
            print(f"self-test: registry check flagged {sorted(got)}", file=sys.stderr)
            return 1
    # A folder outside git (an unpacked SDK sample): every file counts.
    with tempfile.TemporaryDirectory() as tmp:
        plain = Path(tmp)
        (plain / "assets/army").mkdir(parents=True)
        (plain / "assets/army/provenance.json").write_text('{"redistributable": false}')
        (plain / "assets/army/a.glb").write_text("glb")
        if tracked_files(plain) is None and len(violations(plain)) != 2:
            print("self-test: a folder outside git was not scanned", file=sys.stderr)
            return 1
    print("check-commercial-assets: self-test passed")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--root", type=Path, default=Path.cwd())
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()
    if args.self_test:
        return self_test()
    found = violations(args.root.resolve())
    for v in found:
        print(v, file=sys.stderr)
    if found:
        print(
            f"check-commercial-assets: {len(found)} file(s) must not be committed "
            "(docs/asset-import.md, \"Commercial licences\")",
            file=sys.stderr,
        )
        return 1
    print("check-commercial-assets: no commercially licensed or FBX source file is committed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
