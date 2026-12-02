#!/usr/bin/env python3
"""Migration proof for #369: the one-file-per-row screenshot table
(scripts/screenshots/*.json, read by scripts/screenshot_rows.py) reproduces
the central table scripts/ci-screenshots.sh held before, byte for byte
(fixtures/screenshot_rows_legacy.py, frozen at master 2a527bd6): every row
string (name, frames, environment with SCENE_TIMEOUT, caption, asset
manifest) in the same order, every scene's check_capture.py arguments, the
shard each row renders in and the HDRIs fetched.

This pins the rows as they were migrated. The first PR that adds, removes
or changes a row deletes this file and fixtures/screenshot_rows_legacy.py
(two PRs deleting them both merge cleanly); keeping the fixture in step
would bring back the central list #369 removed.
"""

import fnmatch
import os
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "scripts"))
sys.path.insert(0, os.path.join(HERE, "fixtures"))
import screenshot_rows  # noqa: E402
import screenshot_rows_legacy as legacy  # noqa: E402


def legacy_checks(name):
    """The check_capture.py words the old loop built for scene `name`."""
    args = ["--editor"] if "editor" in name else []
    for pattern, words in legacy.CASE_CHECKS:
        if fnmatch.fnmatchcase(name, pattern):
            args += words.split()
            break
    return args + legacy.CAPTURE_CHECKS.get(name, "").split()


def legacy_shard(name):
    for i, names in enumerate(legacy.SHARD_SCENES):
        if name in names.split():
            return i + 1
    return len(legacy.SHARD_SCENES) + 1


class MigrationTest(unittest.TestCase):
    def setUp(self):
        self.rows = screenshot_rows.load()
        self.names = [row.split("|", 1)[0] for row in legacy.SCENE_TABLE]

    def test_rows_match_the_old_table(self):
        self.assertEqual([r.table_row() for r in self.rows], legacy.SCENE_TABLE)

    def test_checks_match_the_old_loop(self):
        for row in self.rows:
            with self.subTest(scene=row.name):
                self.assertEqual(row.all_check_args(), legacy_checks(row.name))
        # Every old per-scene check still names a scene.
        for name in legacy.CAPTURE_CHECKS:
            self.assertIn(name, self.names)

    def test_editor_rows_match_the_old_name_rule(self):
        for row in self.rows:
            self.assertEqual(row.editor, "editor" in row.name, row.name)

    def test_shards_match_the_old_lists(self):
        self.assertEqual(screenshot_rows.shard_count(self.rows), len(legacy.SHARD_SCENES) + 1)
        for row in self.rows:
            self.assertEqual(screenshot_rows.shard_of(row, self.rows), legacy_shard(row.name),
                             row.name)
        n = len(legacy.SHARD_SCENES) + 1
        for k in range(1, n + 1):
            picked = [r.name for r in screenshot_rows.select(self.rows, f"{k}/{n}")]
            self.assertEqual(picked, [s for s in self.names if legacy_shard(s) == k])

    def test_hdris_match(self):
        self.assertEqual(screenshot_rows.hdris(self.rows), legacy.HDRIS)


if __name__ == "__main__":
    unittest.main()
