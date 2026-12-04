#!/usr/bin/env python3
"""Tests for scripts/screenshot_shards.py (#606): the CI screenshot shards are
balanced by each scene's measured capture time.

The assignment function is longest-processing-time first with the
determinism scenes counted twice and the time-of-day rows on the last shard;
every scene is assigned exactly once, every row has a measured time
(scripts/screenshot_timings.json), and the committed shards' slowest is
within 10 % of the fastest under those times. `screenshot_shards.py apply`
rewrites the rows' "shard" fields when it is not.
"""

import json
import os
import re
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "scripts"))
import screenshot_rows  # noqa: E402
import screenshot_shards as shards  # noqa: E402


class PlanTest(unittest.TestCase):
    def test_every_scene_is_assigned_exactly_once(self):
        names = [f"s{i}" for i in range(10)]
        out = shards.plan(names, {n: 10 + i for i, n in enumerate(names)}, 3, last_together=())
        self.assertEqual(sorted(out), sorted(names))
        self.assertTrue(all(1 <= k <= 3 for k in out.values()))

    def test_longest_first_onto_the_least_loaded_shard(self):
        timings = {"a": 100, "b": 60, "c": 50, "d": 40, "e": 30, "f": 20}
        out = shards.plan(list(timings), timings, 2, last_together=())
        # 100 | 60 -> 2; 50 -> 2 (60 < 100); 40 -> 1 (100 vs 110) ... greedy by hand:
        # a:1(100) b:2(60) c:2(110) d:1(140) e:2(140) f:1(160)
        self.assertEqual(out, {"a": 1, "b": 2, "c": 2, "d": 1, "e": 2, "f": 1})
        self.assertEqual(shards.loads(out, list(timings), timings, 2), [160.0, 140.0])

    def test_the_plan_is_deterministic_under_ties(self):
        timings = {"a": 10, "b": 10, "c": 10, "d": 10}
        first = shards.plan(list(timings), timings, 2, last_together=())
        self.assertEqual(first, shards.plan(list(reversed(list(timings))), timings, 2,
                                            last_together=()))
        self.assertEqual(first, {"a": 1, "b": 2, "c": 1, "d": 2})

    def test_determinism_scenes_count_twice(self):
        timings = {"vista": 100, "x": 100, "y": 100}
        cost = shards.costs(["vista", "x", "y"], timings)
        self.assertEqual(cost, {"vista": 200, "x": 100, "y": 100})
        out = shards.plan(["vista", "x", "y"], timings, 2, last_together=())
        # vista alone (200) against x and y (100 + 100).
        self.assertEqual(shards.loads(out, ["vista", "x", "y"], timings, 2), [200.0, 200.0])

    def test_a_scene_without_a_timing_costs_the_median(self):
        cost = shards.costs(["a", "b", "new"], {"a": 10, "b": 30, "gone": 50})
        self.assertEqual(cost["new"], 30)

    def test_the_pinned_scenes_stay_on_the_last_shard(self):
        names = ["noon", "night", "big", "small"]
        out = shards.plan(names, {"noon": 5, "night": 5, "big": 100, "small": 10}, 3,
                          last_together=("noon", "night"))
        self.assertEqual((out["noon"], out["night"]), (3, 3))
        # The big scene does not join them while others are emptier.
        self.assertNotEqual(out["big"], 3)


class RewriteTest(unittest.TestCase):
    BASE = '{\n  "order": 1,\n  "caption": "A",\n  "notes": [\n    "n"\n  ]\n}\n'

    def test_a_shard_is_added_after_the_caption(self):
        out = shards.with_shard(self.BASE, 2, False)
        self.assertEqual(json.loads(out)["shard"], 2)
        self.assertIn('  "caption": "A",\n  "shard": 2,\n  "notes"', out)

    def test_a_shard_is_replaced_and_removed_for_the_last_shard(self):
        text = shards.with_shard(self.BASE, 1, False)
        self.assertEqual(json.loads(shards.with_shard(text, 2, False))["shard"], 2)
        self.assertNotIn("shard", json.loads(shards.with_shard(text, 3, True)))
        self.assertEqual(shards.with_shard(text, 3, True), self.BASE)

    def test_a_caption_that_ends_the_file(self):
        base = '{\n  "order": 1,\n  "caption": "A"\n}\n'
        text = shards.with_shard(base, 1, False)
        self.assertEqual(json.loads(text), {"order": 1, "caption": "A", "shard": 1})
        # The shard as the last key goes away again without a trailing comma.
        self.assertEqual(shards.with_shard(text, 3, True), base)

    def test_apply_edits_the_files(self):
        with tempfile.TemporaryDirectory() as d:
            for name in ("a", "b"):
                with open(os.path.join(d, name + ".json"), "w", encoding="utf-8") as fh:
                    fh.write(self.BASE.replace('"order": 1,', '"order": 1,\n  "frames": 30,'))
            shards.apply(d, {"a": 1, "b": 2}, 2)
            rows = {r.name: r for r in screenshot_rows.load(d)}
            self.assertEqual((rows["a"].shard, rows["b"].shard), (1, None))


class ResultsTest(unittest.TestCase):
    def test_read_results_keeps_the_ok_rows(self):
        with tempfile.TemporaryDirectory() as d:
            path = os.path.join(d, "results.tsv")
            with open(path, "w", encoding="utf-8") as fh:
                fh.write("a\tok\t12\tdesc\t300\t0.0\nb\tfailed\t99\tdesc\t300\t0.0\n"
                         "c\tok\t0\tdesc\t300\t0.0\nd\tok\tx\tdesc\n")
            self.assertEqual(shards.read_results([path]), {"a": [12]})
            self.assertEqual(shards.read_results([path, path]), {"a": [12, 12]})

    def test_a_scene_takes_its_median_over_the_runs(self):
        self.assertEqual(shards.medians({"a": [100, 300, 110], "b": [10, 20]}), {"a": 110, "b": 15})


class CommittedAssignmentTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.rows = screenshot_rows.load()
        cls.names = [r.name for r in cls.rows]
        cls.timings = shards.load_timings()
        cls.n, cls.have = shards.committed(cls.rows)

    def test_every_row_is_assigned_to_exactly_one_shard(self):
        picked = []
        for k in range(1, self.n + 1):
            picked += [r.name for r in screenshot_rows.select(self.rows, f"{k}/{self.n}")]
        self.assertEqual(sorted(picked), sorted(self.names))

    def test_every_row_has_a_measured_time(self):
        # A new row is placed by the median until its time is measured; the
        # check keeps the table complete ("refresh" from a CI run's results).
        self.assertEqual(sorted(set(self.names) - set(self.timings)), [])
        self.assertEqual(sorted(set(self.timings) - set(self.names)), [],
                         "timings of rows that no longer exist")

    def test_the_slowest_shard_is_within_ten_percent_of_the_fastest(self):
        total = shards.loads(self.have, self.names, self.timings, self.n)
        self.assertLessEqual(max(total) / min(total), 1.10, total)

    def test_the_time_of_day_rows_share_the_last_shard(self):
        for name in shards.TOGETHER_LAST:
            self.assertIn(name, self.names)
            self.assertEqual(self.have[name], self.n, name)

    def test_the_determinism_scenes_are_read_from_ci(self):
        loops = [m.split() for m in shards.DETERMINISM_LOOP.findall(open(shards.CI_YML, encoding="utf-8").read())]
        self.assertTrue(shards.DETERMINISM)
        # The step's two loops (existence check, rendering) name the same scenes.
        for loop in loops[:2]:
            self.assertEqual(sorted(loop), sorted(shards.DETERMINISM))
        for name in shards.DETERMINISM:
            self.assertIn(name, self.names)

    def test_the_plan_for_the_timings_is_balanced_too(self):
        # What `apply` would write balances within 10 % as well (it is what the
        # rows should be refreshed to when this test's neighbour fails).
        want = shards.plan(self.names, self.timings, self.n)
        total = shards.loads(want, self.names, self.timings, self.n)
        self.assertLessEqual(max(total) / min(total), 1.10, total)


if __name__ == "__main__":
    unittest.main()
