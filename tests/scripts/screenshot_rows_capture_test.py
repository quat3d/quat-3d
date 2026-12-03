#!/usr/bin/env python3
"""Every editor CI screenshot row runs the editor in capture mode
(QUAT_EDITOR_CAPTURE=1: fixed fps text, Assets panel pinned to
tests/fixtures/editor-capture), so these captures do not depend on machine
speed or on the repository tree. See src/editor/shell/capture_mode.hpp."""

import json
import os
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
ROWS = os.path.join(ROOT, "scripts", "screenshots")


class EditorRowsCapture(unittest.TestCase):
    def test_every_editor_row_sets_capture_mode(self):
        editor_rows = []
        for name in sorted(os.listdir(ROWS)):
            if not name.endswith(".json"):
                continue
            with open(os.path.join(ROWS, name), encoding="utf-8") as f:
                row = json.load(f)
            if row.get("editor"):
                editor_rows.append(name)
                self.assertEqual(row.get("env", {}).get("QUAT_EDITOR_CAPTURE"), "1",
                                 f"{name}: an editor row must set QUAT_EDITOR_CAPTURE=1")
        self.assertGreaterEqual(len(editor_rows), 3)

    def test_fixture_project_exists(self):
        fixture = os.path.join(ROOT, "tests", "fixtures", "editor-capture", "assets")
        self.assertTrue(os.path.isdir(fixture))


if __name__ == "__main__":
    unittest.main()
