#!/usr/bin/env python3
"""Tests for scripts/check_compile.py (#241): each file is compiled with its
own target's flags and include directories from compile_commands.json, so an
include its target can't resolve fails the check as it fails in CI.

The script used to add -Isrc to every file. `#include "editor/mouse_look.hpp"`
then compiled locally although engine_editor has no src/ include directory,
and the PR failed on every OS in CI (ee9dccc). The fixtures here are tiny
translation units with hand-written compile databases, compiled by whatever
C++ compiler is installed (the check runs each entry's own command).
"""

import json
import os
import pathlib
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[2]
SCRIPT = ROOT / "scripts" / "check_compile.py"
COMPILER = shutil.which("clang++") or shutil.which("g++") or shutil.which("c++")


@unittest.skipUnless(COMPILER, "no C++ compiler on PATH")
class CheckCompileTest(unittest.TestCase):
    def setUp(self):
        self.tmp = pathlib.Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, self.tmp)
        (self.tmp / "src" / "editor").mkdir(parents=True)
        (self.tmp / "src" / "editor" / "mouse_look.hpp").write_text("inline int look() { return 1; }\n")
        self.entries = []

    def source(self, name, text):
        path = self.tmp / "src" / "editor" / name
        path.write_text(text)
        return path

    def compiled_by(self, path, target, *flags):
        # Laid out as CMake writes it, include directory of the target only.
        # ("arguments", not "command": no shell quoting of Windows paths.)
        self.entries.append({
            "directory": str(self.tmp),
            "arguments": [COMPILER, "-std=c++17", *flags, f"-I{self.tmp / 'src' / 'editor'}",
                          "-o", f"src/editor/CMakeFiles/{target}.dir/{path.name}.o",
                          "-c", str(path)],
            "file": str(path),
        })

    def run_check(self, *files):
        database = self.tmp / "compile_commands.json"
        database.write_text(json.dumps(self.entries))
        env = dict(os.environ, COMPILE_COMMANDS=str(database), EXTRA_FLAGS="")
        return subprocess.run([sys.executable, str(SCRIPT), *map(str, files)], cwd=ROOT,
                              env=env, capture_output=True, text=True, check=False)

    def test_an_include_through_a_path_the_target_does_not_export_fails(self):
        # The editor target's include root is src/editor, not src/.
        bad = self.source("editor.cpp", '#include "editor/mouse_look.hpp"\nint f() { return look(); }\n')
        self.compiled_by(bad, "engine_editor")
        out = self.run_check(bad)
        self.assertEqual(out.returncode, 1, out.stdout + out.stderr)
        self.assertIn("editor/mouse_look.hpp", out.stdout)

    def test_an_include_the_target_resolves_passes(self):
        good = self.source("editor.cpp", '#include "mouse_look.hpp"\nint f() { return look(); }\n')
        self.compiled_by(good, "engine_editor")
        out = self.run_check(good)
        self.assertEqual(out.returncode, 0, out.stdout + out.stderr)
        self.assertIn("ok ", out.stdout)

    def test_every_target_that_compiles_a_file_is_checked(self):
        # The application layer is compiled into the game and the players
        # with different definitions; each one is a separate check.
        shared = self.source("shared.cpp", "#ifndef EDITOR\n#error built without the editor\n#endif\n")
        self.compiled_by(shared, "game", "-DEDITOR")
        self.compiled_by(shared, "quat-player")
        out = self.run_check(shared)
        self.assertEqual(out.returncode, 1, out.stdout + out.stderr)
        self.assertIn("(game)", out.stdout)
        self.assertIn("== " + str(shared) + " (quat-player)", out.stdout)
        self.assertIn("built without the editor", out.stdout)

    def test_a_file_no_target_compiles_fails(self):
        orphan = self.source("orphan.cpp", "int g() { return 0; }\n")
        out = self.run_check(orphan)
        self.assertEqual(out.returncode, 1, out.stdout + out.stderr)
        self.assertIn("no target", out.stdout)

    def test_a_warning_fails(self):
        warns = self.source("warns.cpp", "int h(int unused) { return 0; }\n")
        self.compiled_by(warns, "engine_editor", "-Wall", "-Wextra")
        out = self.run_check(warns)
        self.assertEqual(out.returncode, 1, out.stdout + out.stderr)
        self.assertIn("unused", out.stdout)


if __name__ == "__main__":
    unittest.main()
