#!/usr/bin/env python3
"""Structure checks for .github/workflows/ci.yml's Windows jobs.

The Windows GPU suite (lavapipe + validation layer) runs as three GoogleTest
shards on the full tier, because unsharded it reached its 1800 s ctest
timeout as runner speed varied. These checks keep the parts that are easy to
break in an edit: the required check names still exist as plain job names,
the aggregate job needs every shard, the shard count in the matrix is the
count GoogleTest is told, each shard keeps the per-test watchdog and a
whole-run timeout with headroom, and the work that must happen once (CPU
tests, SDK check, vcpkg cache save) is pinned to one shard.
"""

import pathlib
import re
import unittest

try:
    import yaml
except ImportError:  # pragma: no cover - the CI images ship PyYAML
    yaml = None

CI = pathlib.Path(__file__).resolve().parents[2] / ".github" / "workflows" / "ci.yml"

# The checks branch protection (the master ruleset) requires.
REQUIRED_CHECKS = (
    "Linux (clang + libc++, lavapipe)",
    "Windows (MSVC, lavapipe)",
    "macOS (Apple clang, MoltenVK)",
    "quat-mcp (Rust fmt, clippy, tests)",
)


@unittest.skipUnless(yaml, "PyYAML is not installed")
class WindowsShards(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.jobs = yaml.safe_load(CI.read_text(encoding="utf-8"))["jobs"]
        cls.shards = cls.jobs["windows-shards"]
        cls.steps = {step.get("name"): step for step in cls.shards["steps"]}

    def test_required_checks_are_plain_job_names(self):
        # A templated name (matrix, expression) would never match the ruleset.
        names = [job.get("name") for job in self.jobs.values()]
        for check in REQUIRED_CHECKS:
            self.assertEqual(names.count(check), 1, check)

    def test_the_required_windows_check_needs_every_shard(self):
        windows = next(j for j in self.jobs.values() if j.get("name") == "Windows (MSVC, lavapipe)")
        self.assertIn("windows-shards", windows["needs"])
        self.assertEqual(windows["if"], "always()")
        script = windows["steps"][0]["run"]
        self.assertIn("needs.windows-shards.result", windows["steps"][0]["env"]["SHARDS"])
        self.assertIn('"$SHARDS" = success', script)

    def test_full_tier_runs_three_shards_and_pull_requests_one(self):
        strategy = self.shards["strategy"]
        self.assertIs(strategy["fail-fast"], False)
        lists = re.findall(r"'(\[[^']*\])'", strategy["matrix"]["shard"])
        self.assertEqual(sorted(lists, key=len), ["[1]", "[1, 2, 3]"])
        self.assertIn("needs.changes.outputs.full", strategy["matrix"]["shard"])
        self.assertIn("matrix.shard", self.shards["name"])
        self.assertIn("strategy.job-total", self.shards["name"])

    def test_gpu_step_shards_with_googletest(self):
        gpu = self.steps["Tests (GPU on lavapipe, validation layer)"]
        env = gpu["env"]
        self.assertEqual(env["SHARD"], "${{ matrix.shard }}")
        self.assertEqual(env["SHARDS"], "${{ strategy.job-total }}")
        self.assertIn("$env:GTEST_TOTAL_SHARDS = $env:SHARDS", gpu["run"])
        self.assertIn("$env:GTEST_SHARD_INDEX = [int]$env:SHARD - 1", gpu["run"])
        # The per-test watchdog stays; the whole shard has headroom under the
        # old single-run limit and its duration is reported.
        self.assertEqual(int(env["QUAT_TEST_TIMEOUT"]), 700)
        timeout = int(re.search(r"--timeout (\d+)", gpu["run"]).group(1))
        self.assertLessEqual(timeout, 1500)
        self.assertGreater(timeout, int(env["QUAT_TEST_TIMEOUT"]))
        self.assertIn("::notice title=Windows GPU shard", gpu["run"])
        self.assertIn("exit $code", gpu["run"])

    def test_once_per_run_work_is_on_shard_one(self):
        for name in ("Tests (CPU)", "SDK (install + consumer)", "Save vcpkg binary cache"):
            self.assertIn("matrix.shard == 1", self.steps[name]["if"], name)
        logs = self.steps["Upload logs on failure"]["with"]["name"]
        self.assertIn("matrix.shard", logs)  # one artifact name per shard


if __name__ == "__main__":
    unittest.main()
