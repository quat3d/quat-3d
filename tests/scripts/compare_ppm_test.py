#!/usr/bin/env python3
"""Tests for scripts/compare_ppm.py: identical frames pass, any difference
fails unless tolerated, and --ignore-bottom leaves the bottom rows (the
editor's status bar with its measured frame time, ROADMAP S11.3's headless
check) out of the comparison but nothing above them."""

import pathlib
import subprocess
import sys
import tempfile
import unittest

SCRIPT = pathlib.Path(__file__).resolve().parents[2] / "scripts" / "compare_ppm.py"


def write_ppm(path, w, h, pixels):
    path.write_bytes(f"P6\n{w} {h}\n255\n".encode() + bytes(pixels))


def run(*args):
    r = subprocess.run([sys.executable, str(SCRIPT), *map(str, args)], capture_output=True,
                       text=True, check=False)
    return r.returncode, r.stdout + r.stderr


class ComparePpm(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.root = pathlib.Path(self.dir.name)
        self.w, self.h = 4, 5
        self.base = [10] * (self.w * self.h * 3)

    def tearDown(self):
        self.dir.cleanup()

    def pair(self, changed_row):
        a, b = self.root / "a.ppm", self.root / "b.ppm"
        write_ppm(a, self.w, self.h, self.base)
        other = list(self.base)
        other[(changed_row * self.w + 1) * 3] = 200
        write_ppm(b, self.w, self.h, other)
        return a, b

    def test_identical(self):
        a = self.root / "a.ppm"
        write_ppm(a, self.w, self.h, self.base)
        code, out = run(a, a)
        self.assertEqual(code, 0, out)
        self.assertIn("identical", out)

    def test_any_difference_fails(self):
        code, out = run(*self.pair(changed_row=2))
        self.assertEqual(code, 1, out)
        self.assertIn("1 of 20 pixels differ", out)

    def test_ignore_bottom_skips_only_the_bottom_rows(self):
        a, b = self.pair(changed_row=4)  # the last row
        code, out = run(a, b, "--ignore-bottom", 1)
        self.assertEqual(code, 0, out)
        self.assertIn("bottom 1 rows ignored", out)
        a, b = self.pair(changed_row=3)  # just above the ignored strip
        code, out = run(a, b, "--ignore-bottom", 1)
        self.assertEqual(code, 1, out)
        self.assertIn("1 of 16 pixels differ", out)

    def test_ignore_rect_skips_only_that_rectangle(self):
        a, b = self.pair(changed_row=2)  # pixel (1, 2)
        code, out = run(a, b, "--ignore-rect", "1,2,1,1")
        self.assertEqual(code, 0, out)
        self.assertIn("1 rect(s) ignored", out)
        code, out = run(a, b, "--ignore-rect", "2,2,2,1")  # beside it
        self.assertEqual(code, 1, out)
        for bad in ["1,2,1", "a,b,c,d", "-1,0,1,1"]:
            code, _ = run(a, b, "--ignore-rect", bad)
            self.assertEqual(code, 2, bad)

    def test_ignore_bottom_must_not_be_negative(self):
        a, b = self.pair(changed_row=0)
        code, _ = run(a, b, "--ignore-bottom", -1)
        self.assertEqual(code, 2)


if __name__ == "__main__":
    unittest.main()
