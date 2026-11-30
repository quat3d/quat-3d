#!/usr/bin/env python3
"""Every version string in the repository matches the engine version (#252).

The engine version is `project(quat_3d VERSION X.Y.Z)` in CMakeLists.txt. A
release bump must change every other place that states it, and this check
fails, naming the file, when one disagrees:

  vcpkg.json                                         "version-string"   X.Y.Z
  tools/quat-mcp/Cargo.toml                          [package] version  X.Y.Z
  tools/quat-mcp/Cargo.lock                          quat-mcp's entry   X.Y.Z
  tools/quat-mcp/plugin/.claude-plugin/plugin.json   "version"          X.Y.Z
  games/*/game.json  (the bundled sample games)      "version"          X.Y.Z
  find_package(quat3d X.Y ...) in README.md, docs/*.md (not docs/releases or
  docs/design), examples/**/CMakeLists.txt, games/**/CMakeLists.txt:  X.Y
  "engine": "<range>" examples in README.md and docs/*.md (game.json's
  format-2 engine range, e.g. ">=0.2,<0.3"):  must accept X.Y.Z

examples/sdk-consumer/game.json keeps its own version (0.1.0) on purpose: it
is an SDK test fixture, never packaged or released, so no archive is named
from it. Its "engine" range, like every in-tree game's, must still accept the
engine (the GameProjectFormat2.InTreeGamesAcceptThisEngine test).

The sample games ship in every release as <slug>-<version>-<os> archives, so
they carry the engine version (v0.2.0 shipped coin-collector-0.1.0-*). The
in-tree games' "engine" ranges are checked by the
GameProjectFormat2.InTreeGamesAcceptThisEngine test.

  scripts/check-versions.py [--root DIR] [--expect VERSION]
  scripts/check-versions.py --self-test

--expect also requires the engine version to equal VERSION's MAJOR.MINOR.PATCH
core ("v0.3.0-rc.1" and "0.3.0" both expect 0.3.0): release.yml passes the
tag. Exit status: 0 consistent, 1 a mismatch (one line per problem), 2 usage.
"""

from __future__ import annotations

import argparse
import json
import re
import shutil
import sys
import tempfile
from pathlib import Path

VERSION = re.compile(r"^(\d+)\.(\d+)\.(\d+)(?:-[0-9A-Za-z.-]+)?$")
# A numeric version argument only: placeholders such as "0.N" are prose.
# Only values that look like a version range ("engine": "quat-3d" in an RPC
# reply is something else).
ENGINE_RANGE = re.compile(r'"engine"\s*:\s*"([<>=]*\s*\d[^"]*)"')
COMPARATOR = re.compile(r"^(>=|<=|>|<|=)?\s*(\d+)\.(\d+)(?:\.(\d+))?$")


def range_accepts(spec: str, version: str) -> bool | None:
    """Whether a game.json "engine" range (comma-separated comparators on
    MAJOR.MINOR[.PATCH], engine_range.cpp) holds for version; None if the
    range does not parse."""
    v = tuple(int(x) for x in version.split("."))
    for part in spec.split(","):
        m = COMPARATOR.match(part.strip())
        if not m:
            return None
        op = m.group(1) or "="
        want = (int(m.group(2)), int(m.group(3)), int(m.group(4) or 0))
        if m.group(4) is None and op == "=":
            ok = v[:2] == want[:2]
        else:
            ok = {">=": v >= want, "<=": v <= want, ">": v > want,
                  "<": v < want, "=": v == want}[op]
        if not ok:
            return False
    return True


FIND_PACKAGE = re.compile(r"find_package\(\s*quat3d\s+(\d+(?:\.\d+)*)(?=[\s)])")


def engine_version(root: Path) -> str:
    text = (root / "CMakeLists.txt").read_text(encoding="utf-8")
    m = re.search(r"project\(\s*quat_3d\s+VERSION\s+(\d+\.\d+\.\d+)", text)
    if not m:
        raise ValueError("CMakeLists.txt: no project(quat_3d VERSION X.Y.Z)")
    return m.group(1)


def json_field(path: Path, key: str) -> str | None:
    doc = json.loads(path.read_text(encoding="utf-8"))
    value = doc.get(key) if isinstance(doc, dict) else None
    return value if isinstance(value, str) else None


def cargo_package_version(path: Path) -> str | None:
    section = None
    for line in path.read_text(encoding="utf-8").splitlines():
        line = line.strip()
        if line.startswith("["):
            section = line
            continue
        if section == "[package]":
            m = re.match(r'version\s*=\s*"([^"]*)"', line)
            if m:
                return m.group(1)
    return None


def cargo_lock_version(path: Path, package: str) -> str | None:
    blocks = path.read_text(encoding="utf-8").split("[[package]]")
    for block in blocks:
        name = re.search(r'^name\s*=\s*"([^"]*)"', block, re.M)
        if name and name.group(1) == package:
            version = re.search(r'^version\s*=\s*"([^"]*)"', block, re.M)
            return version.group(1) if version else None
    return None


def find_package_files(root: Path) -> list[Path]:
    files = []
    if (root / "README.md").is_file():
        files.append(root / "README.md")
    docs = root / "docs"
    if docs.is_dir():
        files += sorted(p for p in docs.glob("*.md") if p.is_file())
    for top in ("examples", "games"):
        base = root / top
        if base.is_dir():
            files += sorted(base.rglob("CMakeLists.txt"))
    return files


def check(root: Path, expect: str | None = None) -> list[str]:
    problems: list[str] = []
    try:
        version = engine_version(root)
    except (OSError, ValueError) as e:
        return [str(e)]
    major_minor = ".".join(version.split(".")[:2])

    if expect is not None:
        m = VERSION.match(expect.removeprefix("v"))
        if not m:
            return [f"--expect {expect!r}: not a version"]
        core = ".".join(m.groups())
        if core != version:
            problems.append(f"CMakeLists.txt: project VERSION {version}, but the release is {core}")

    def same(where: str, found: str | None, want: str = version) -> None:
        if found is None:
            problems.append(f"{where}: no version found (want {want})")
        elif found != want:
            problems.append(f"{where}: {found}, but the engine version is {want}")

    def read(rel: str, getter) -> None:
        path = root / rel
        if not path.is_file():
            problems.append(f"{rel}: missing")
            return
        try:
            same(rel, getter(path))
        except (OSError, ValueError) as e:  # json.JSONDecodeError is a ValueError
            problems.append(f"{rel}: cannot read ({e})")

    read("vcpkg.json", lambda p: json_field(p, "version-string"))
    read("tools/quat-mcp/Cargo.toml", cargo_package_version)
    read("tools/quat-mcp/Cargo.lock", lambda p: cargo_lock_version(p, "quat-mcp"))
    read("tools/quat-mcp/plugin/.claude-plugin/plugin.json", lambda p: json_field(p, "version"))
    games = root / "games"
    if games.is_dir():
        for game in sorted(games.glob("*/game.json")):
            read(game.relative_to(root).as_posix(), lambda p: json_field(p, "version"))

    for path in find_package_files(root):
        rel = path.relative_to(root).as_posix()
        for n, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
            for m in FIND_PACKAGE.finditer(line):
                if m.group(1) != major_minor:
                    problems.append(f"{rel}:{n}: find_package(quat3d {m.group(1)}), "
                                    f"but the engine version is {major_minor}")
            if path.suffix == ".md":
                for m in ENGINE_RANGE.finditer(line):
                    accepts = range_accepts(m.group(1), version)
                    if accepts is None:
                        problems.append(f"{rel}:{n}: \"engine\": \"{m.group(1)}\" is not a range")
                    elif not accepts:
                        problems.append(f"{rel}:{n}: \"engine\": \"{m.group(1)}\" rejects the "
                                        f"engine version {version}")
    return problems


def self_test() -> int:
    def tree(base: Path, version: str = "1.4.2") -> None:
        mm = ".".join(version.split(".")[:2])
        (base / "tools/quat-mcp/plugin/.claude-plugin").mkdir(parents=True)
        (base / "games/sample").mkdir(parents=True)
        (base / "examples/consumer").mkdir(parents=True)
        (base / "docs/releases").mkdir(parents=True)
        (base / "CMakeLists.txt").write_text(f"project(quat_3d\n    VERSION {version}\n)\n")
        (base / "vcpkg.json").write_text(json.dumps({"version-string": version}))
        (base / "tools/quat-mcp/Cargo.toml").write_text(
            f'[package]\nname = "quat-mcp"\nversion = "{version}"\n\n'
            '[dependencies]\nserde = { version = "1" }\n')
        (base / "tools/quat-mcp/Cargo.lock").write_text(
            '[[package]]\nname = "serde"\nversion = "1.0.0"\n\n'
            f'[[package]]\nname = "quat-mcp"\nversion = "{version}"\n')
        (base / "tools/quat-mcp/plugin/.claude-plugin/plugin.json").write_text(
            json.dumps({"version": version}))
        (base / "games/sample/game.json").write_text(json.dumps({"version": version}))
        (base / "README.md").write_text(f"find_package(quat3d {mm} CONFIG REQUIRED)\n"
                                        "Prose: `find_package(quat3d 0.N CONFIG)`.\n")
        (base / "examples/consumer/CMakeLists.txt").write_text(f"find_package(quat3d {mm} CONFIG)\n")
        (base / "docs/game-modules.md").write_text(
            f'{{"engine": ">={mm},<{version.split(".")[0]}.{int(version.split(".")[1]) + 1}"}}\n')
        # History and design notes keep the versions they were written for.
        (base / "docs/releases/v0.1.0.md").write_text("find_package(quat3d 0.1 CONFIG)\n")

    breaks = {
        "vcpkg.json": lambda b: (b / "vcpkg.json").write_text('{"version-string": "1.4.1"}'),
        "Cargo.toml": lambda b: (b / "tools/quat-mcp/Cargo.toml").write_text(
            '[package]\nversion = "1.3.0"\n'),
        "Cargo.lock": lambda b: (b / "tools/quat-mcp/Cargo.lock").write_text(
            '[[package]]\nname = "quat-mcp"\nversion = "1.4.0"\n'),
        "plugin.json": lambda b: (b / "tools/quat-mcp/plugin/.claude-plugin/plugin.json")
        .write_text('{"version": "0.1.0"}'),
        "game.json": lambda b: (b / "games/sample/game.json").write_text('{"version": "0.1.0"}'),
        "README.md": lambda b: (b / "README.md").write_text("find_package(quat3d 1.3 CONFIG)\n"),
        "examples": lambda b: (b / "examples/consumer/CMakeLists.txt").write_text(
            "find_package(quat3d 1.5)\n"),
        "docs": lambda b: (b / "docs/sdk.md").write_text("find_package(quat3d 0.9 CONFIG)\n"),
        "engine range": lambda b: (b / "docs/game-modules.md").write_text(
            '{"engine": ">=0.1,<0.2"}\n'),
    }
    failures = 0
    for spec, version, want in [(">=0.2,<0.3", "0.2.5", True), (">=0.2,<0.3", "0.3.0", False),
                                ("0.2", "0.2.9", True), ("=0.2.1", "0.2.2", False),
                                (">0.1.0, <=1.0", "1.0.0", True), ("~0.2", "0.2.0", None)]:
        if range_accepts(spec, version) is not want:
            print(f"self-test: range {spec!r} on {version}: want {want}", file=sys.stderr)
            failures += 1
    scratch = Path(tempfile.mkdtemp(prefix="check-versions-"))
    try:
        good = scratch / "good"
        tree(good)
        if problems := check(good):
            print(f"self-test: a consistent tree failed: {problems}", file=sys.stderr)
            failures += 1
        if check(good, expect="v1.4.2-rc.1") or check(good, expect="1.4.2"):
            print("self-test: --expect of the same version failed", file=sys.stderr)
            failures += 1
        if not check(good, expect="v1.5.0"):
            print("self-test: --expect of another version passed", file=sys.stderr)
            failures += 1
        for name, damage in breaks.items():
            bad = scratch / name.replace(".", "_")
            tree(bad)
            damage(bad)
            problems = check(bad)
            if not problems:
                print(f"self-test: a wrong {name} passed", file=sys.stderr)
                failures += 1
    finally:
        shutil.rmtree(scratch, ignore_errors=True)
    if failures == 0:
        print("check-versions self-test: ok", file=sys.stderr)
    return 1 if failures else 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parent.parent)
    parser.add_argument("--expect", help="the release version (a tag such as v0.3.0 works)")
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()
    if args.self_test:
        return self_test()
    problems = check(args.root, args.expect)
    for p in problems:
        print(f"check-versions: {p}", file=sys.stderr)
    if problems:
        print("check-versions: update every version string together (docs/RELEASING.md)",
              file=sys.stderr)
        return 1
    print(f"check-versions: every version string says {engine_version(args.root)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
