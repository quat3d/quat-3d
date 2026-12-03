#!/usr/bin/env python3
"""Syntax + warning check of engine translation units WITHOUT vcpkg
(scripts/check-compile.sh is the entry point; docs/DEVELOPMENT.md,
"Compile-checking without vcpkg").

Each file is compiled with -fsyntax-only exactly as the CMake targets that
build it compile it: the flags, definitions and include directories come
from compile_commands.json. That database comes from configuring the real
project in build/check-compile with header-only stand-ins for the vcpkg
packages (scripts/check-compile/stub-packages.cmake over the dependency
clones in DEPS), so a file is checked once per target that compiles it (the
application layer for the game, quat-player and quat-player-shipping) and an
include its target cannot resolve fails here as it does in CI (#241: a
blanket -Isrc used to hide those). Catches compile errors and warnings, not
link errors or test failures.

Environment:
  DEPS               dependency clones (default ~/deps)
  EXTRA_FLAGS        extra compiler flags, appended to every command
  COMPILE_COMMANDS   use this compile_commands.json instead of configuring
                     (a real build's, or a test fixture)
  CHECK_BUILD_DIR    where to configure (default build/check-compile)
  CHECK_CMAKE_ARGS   extra configure arguments, e.g. -DENGINE_PROFILE=ON
                     (use another CHECK_BUILD_DIR per configuration)
  CHECK_JOBS         parallel compiles (default: CPU count)
"""

import concurrent.futures
import json
import os
import pathlib
import re
import shlex
import shutil
import subprocess
import sys


def repo_root() -> pathlib.Path:
    out = subprocess.run(["git", "rev-parse", "--show-toplevel"], capture_output=True,
                         text=True, check=False)
    if out.returncode != 0:
        sys.exit("check-compile: not inside the quat-3d git checkout")
    return pathlib.Path(out.stdout.strip())


def configure(root: pathlib.Path) -> pathlib.Path:
    """Configures (or refreshes) the stand-in build; returns its database."""
    deps = pathlib.Path(os.environ.get("DEPS", pathlib.Path.home() / "deps")).expanduser()
    if not deps.is_dir():
        sys.exit(f"check-compile: no dependency clones in {deps} (set DEPS; "
                 "docs/DEVELOPMENT.md, \"Compile-checking without vcpkg\")")
    build = pathlib.Path(os.environ.get("CHECK_BUILD_DIR", root / "build" / "check-compile"))
    database = build / "compile_commands.json"
    ninja = shutil.which("ninja")
    if ninja and (build / "build.ninja").is_file() and database.is_file():
        # Ninja's own rule re-runs CMake when a CMakeLists.txt or a globbed
        # directory changed, and does nothing otherwise.
        refresh = subprocess.run([ninja, "-C", str(build), "build.ninja"],
                                 capture_output=True, text=True, check=False)
        if refresh.returncode == 0:
            return database
    # slangc is only found, never run: any existing file stands in for it.
    slangc = shutil.which("slangc") or sys.executable
    args = [
        "cmake", "-S", str(root), "-B", str(build),
        "-DCMAKE_CXX_COMPILER=clang++",
        "-DCMAKE_CXX_FLAGS=-stdlib=libc++",
        "-DCMAKE_EXE_LINKER_FLAGS=-stdlib=libc++",
        "-DCMAKE_BUILD_TYPE=Debug",
        "-DCMAKE_EXPORT_COMPILE_COMMANDS=ON",
        "-DENGINE_PROFILE=OFF",
        "-DENGINE_EDITOR=ON",
        "-DFETCHCONTENT_FULLY_DISCONNECTED=ON",
        f"-DSLANGC_EXECUTABLE={slangc}",
        f"-DQUAT_CHECK_DEPS={deps}",
        f"-DCMAKE_PROJECT_INCLUDE_BEFORE={root / 'scripts/check-compile/stub-packages.cmake'}",
    ]
    if ninja and not (build / "CMakeCache.txt").is_file():
        args += ["-G", "Ninja"]
    args += shlex.split(os.environ.get("CHECK_CMAKE_ARGS", ""))
    out = subprocess.run(args, capture_output=True, text=True, check=False)
    if out.returncode != 0 or not database.is_file():
        sys.stderr.write(out.stdout + out.stderr)
        sys.exit(f"check-compile: configuring {build} with the stand-in packages failed")
    return database


def target_of(arguments: list[str]) -> str:
    """The CMake target an entry belongs to, from its object path."""
    for i, arg in enumerate(arguments[:-1]):
        if arg == "-o":
            found = re.search(r"CMakeFiles/([^/]+)\.dir/", arguments[i + 1])
            if found:
                return found.group(1)
    return "?"


def syntax_command(entry: dict, extra: list[str]) -> list[str]:
    """The entry's compile command with -fsyntax-only instead of an object."""
    arguments = entry.get("arguments") or shlex.split(entry["command"])
    result = []
    skip = False
    for arg in arguments:
        if skip:
            skip = False
            continue
        if arg in ("-o", "-MF", "-MT", "-MQ"):
            skip = True
            continue
        if arg in ("-c", "-MD", "-MMD"):
            continue
        result.append(arg)
    return result[:1] + ["-fsyntax-only"] + result[1:] + extra


def check(entry: dict, extra: list[str]) -> str:
    command = syntax_command(entry, extra)
    out = subprocess.run(command, cwd=entry.get("directory"), capture_output=True, text=True,
                         check=False)
    text = (out.stdout + out.stderr).strip()
    if out.returncode != 0 and not text:
        text = f"compiler exited with {out.returncode}"
    return text


def main(files: list[str]) -> int:
    root = repo_root()
    os.chdir(root)
    database = os.environ.get("COMPILE_COMMANDS")
    database = pathlib.Path(database) if database else configure(root)
    entries: dict[str, list[dict]] = {}
    for entry in json.loads(database.read_text(encoding="utf-8")):
        path = pathlib.Path(entry["file"])
        if not path.is_absolute():
            path = pathlib.Path(entry.get("directory", ".")) / path
        entries.setdefault(os.path.realpath(path), []).append(entry)
    extra = shlex.split(os.environ.get("EXTRA_FLAGS", ""))

    jobs = []  # (label, entry), in argument order
    failed = False
    for name in files:
        found = entries.get(os.path.realpath(name))
        if not found:
            print(f"== {name}: no target in {database} compiles it")
            failed = True
            continue
        seen = set()
        for entry in found:
            key = entry.get("command") or " ".join(entry["arguments"])
            if key in seen:
                continue
            seen.add(key)
            arguments = entry.get("arguments") or shlex.split(entry["command"])
            label = name if len(found) == 1 else f"{name} ({target_of(arguments)})"
            jobs.append((label, entry))

    workers = int(os.environ.get("CHECK_JOBS", os.cpu_count() or 1))
    with concurrent.futures.ThreadPoolExecutor(max_workers=max(1, workers)) as pool:
        results = pool.map(lambda job: check(job[1], extra), jobs)
        for (label, _), text in zip(jobs, results):
            if text:
                print(f"== {label}")
                print("\n".join(text.splitlines()[:40]))
                failed = True
            else:
                print(f"ok {label}")
            sys.stdout.flush()
    return 1 if failed else 0


if __name__ == "__main__":
    if len(sys.argv) < 2 or sys.argv[1] in ("-h", "--help"):
        print(__doc__)
        print("usage: scripts/check-compile.sh <file.cpp>...")
        sys.exit(0 if len(sys.argv) >= 2 else 2)
    sys.exit(main(sys.argv[1:]))
