#!/usr/bin/env python3
"""Every engine asset the player loads at runtime is shipped with games (#260).

The engine loads some files from a data root's assets/ whatever the game is
(the star catalogue, the default window icon, ...). Those must be in
QUAT3D_RUNTIME_DATA (cmake/Quat3dRuntimeData.cmake), which the SDK install,
quat_add_game() and quat-pack all read; otherwise an SDK-built or packaged game
silently loses the feature. This scans the player's sources (src/app,
src/renderer) for asset paths:

  - path chains:   <anything> / "assets" / "sky" / "bright_stars.qsc"
  - literals:      "assets/audio/weather/thunder.wav"

and fails, naming the source line, for any path that is neither in the list
(or a folder of listed files) nor under one of the folders a game owns:

  assets/input        the game's input action map
  assets/scripts      the game's Lua scripts
  assets/shaders      shader sources (cooked shaders ship separately)
  assets/terrain/sets terrain texture sets: fetched by scripts/fetch-polyhaven.py;
                      quat-pack stages the ones a game's scenes use (#187,
                      docs/game-packaging.md)
  assets/scenes       the engine's demo scenes (the `game` binary only)
  assets/fonts        the editor's fonts (editor builds; quat_add_game copies them)

  scripts/check-runtime-data.py [--root DIR]
  scripts/check-runtime-data.py --self-test
"""

from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

GAME_OWNED = (
    "assets/input",
    "assets/scripts",
    "assets/shaders",
    "assets/terrain/sets",
    "assets/scenes",
    "assets/fonts",
)
SCANNED = ("src/app", "src/renderer")
CHAIN = re.compile(r'"assets"((?:\s*/\s*"[^"\n]+")+)')
CHAIN_PART = re.compile(r'"([^"\n]+)"')
LITERAL = re.compile(r'"(assets/[^"\n]*)"')


def runtime_data(cmake_text: str) -> list[str]:
    # Comments first: they may hold parentheses.
    code = "\n".join(line.split("#", 1)[0] for line in cmake_text.splitlines())
    m = re.search(r"set\(\s*QUAT3D_RUNTIME_DATA(.*?)\)", code, re.S)
    if not m:
        raise ValueError("no set(QUAT3D_RUNTIME_DATA ...) found")
    return m.group(1).split()


def found_paths(source: str) -> list[tuple[int, str]]:
    out = []
    for n, line in enumerate(source.splitlines(), 1):
        code = line.split("//", 1)[0]
        for m in CHAIN.finditer(code):
            parts = CHAIN_PART.findall(m.group(1))
            out.append((n, "/".join(["assets", *parts])))
        for m in LITERAL.finditer(code):
            path = m.group(1).rstrip("/")
            if path != "assets":  # a prefix check such as rfind("assets/"), not a load
                out.append((n, path))
    return out


def covered(path: str, listed: list[str]) -> bool:
    if any(path == f or f.startswith(path + "/") for f in listed):
        return True
    return any(path == g or path.startswith(g + "/") for g in GAME_OWNED)


def check(root: Path) -> list[str]:
    listed = runtime_data((root / "cmake/Quat3dRuntimeData.cmake").read_text(encoding="utf-8"))
    problems = []
    for top in SCANNED:
        for src in sorted((root / top).rglob("*")):
            if src.suffix not in (".cpp", ".hpp", ".h") or not src.is_file():
                continue
            rel = src.relative_to(root).as_posix()
            for n, path in found_paths(src.read_text(encoding="utf-8")):
                if not covered(path, listed):
                    problems.append(f"{rel}:{n}: loads '{path}', which is not in QUAT3D_RUNTIME_DATA "
                                    "(cmake/Quat3dRuntimeData.cmake) nor a game-owned folder")
    return problems


def self_test() -> int:
    listed = runtime_data('set(QUAT3D_RUNTIME_DATA\n    assets/sky/a.qsc   # a (comment)\n'
                          '    assets/branding/png/icon.png)  # trailing (too)\n')
    if listed != ["assets/sky/a.qsc", "assets/branding/png/icon.png"]:
        print(f"self-test: parsed the list as {listed}", file=sys.stderr)
        return 1
    cases = [
        ('x = data_root() / "assets" / "sky" / "a.qsc";', True),
        ('return data_root / "assets" / "branding" / "png" / "icon.png";', True),
        ('return data_root / "assets" / "branding" / "png" / "other.png";', False),
        ('constexpr const char* k = "assets/audio/thunder.wav";', False),
        ('p = project_root / "assets" / "input" / "actions.json";', True),
        ('dir = root_ / "assets" / "terrain" / "sets" / set;', True),
        ('if (path.rfind("assets/", 0) != 0) {', True),
        ('// "assets/commented/out.bin"', True),
        ('x = data_root() / "assets" / "sky";', True),  # the folder of a listed file
    ]
    failures = 0
    for code, ok in cases:
        got = all(covered(p, listed) for _, p in found_paths(code))
        if got != ok:
            print(f"self-test: {code!r}: covered={got}, want {ok}", file=sys.stderr)
            failures += 1
    if failures == 0:
        print("check-runtime-data self-test: ok", file=sys.stderr)
    return 1 if failures else 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parent.parent)
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()
    if args.self_test:
        return self_test()
    problems = check(args.root)
    for p in problems:
        print(f"check-runtime-data: {p}", file=sys.stderr)
    if problems:
        return 1
    print("check-runtime-data: every engine asset the player loads ships with games")
    return 0


if __name__ == "__main__":
    sys.exit(main())
