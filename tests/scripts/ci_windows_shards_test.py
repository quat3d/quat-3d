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

import os
import pathlib
import re
import shutil
import subprocess
import sys
import unittest

try:
    import yaml
except ImportError:  # pragma: no cover - the CI images ship PyYAML
    # Without PyYAML nothing here can be checked: fail on CI, where it is
    # installed, and report a skip (ctest SKIP_RETURN_CODE 77) elsewhere,
    # instead of an empty pass.
    if os.environ.get("CI"):
        sys.exit("ci_windows_shards: PyYAML is missing on CI")
    print("ci_windows_shards: skipped, PyYAML is not installed")
    sys.exit(77)

CI = pathlib.Path(__file__).resolve().parents[2] / ".github" / "workflows" / "ci.yml"

# The checks branch protection (the master ruleset) requires.
REQUIRED_CHECKS = (
    "Linux (clang + libc++, lavapipe)",
    "Windows (MSVC, lavapipe)",
    "macOS (Apple clang, MoltenVK)",
    "quat-mcp (Rust fmt, clippy, tests)",
)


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
        self.assertIn("needs.windows-shards.result", windows["steps"][0]["env"]["SHARDS"])

    @unittest.skipUnless(shutil.which("bash"), "no bash")
    def test_the_aggregate_passes_only_when_every_needed_shard_passed(self):
        script = next(j for j in self.jobs.values()
                      if j.get("name") == "Windows (MSVC, lavapipe)")["steps"][0]["run"]
        for code in ("true", "false"):
            for shards in ("success", "failure", "cancelled", "skipped", ""):
                env = dict(os.environ, CODE=code, SHARDS=shards)
                result = subprocess.run(["bash", "-c", script], env=env, capture_output=True,
                                        text=True, check=False)
                passes = shards == "success" or (code == "false" and shards == "skipped")
                self.assertEqual(result.returncode == 0, passes,
                                 f"CODE={code} SHARDS={shards!r}: {result.stdout}")

    def test_full_tier_runs_three_shards_and_pull_requests_one(self):
        strategy = self.shards["strategy"]
        self.assertIs(strategy["fail-fast"], False)
        # `full != 'false' && <full tier> || <pull request>`, in that order.
        chosen = re.fullmatch(
            r"\$\{\{ fromJSON\(needs\.changes\.outputs\.full != 'false' && '(\[[^']*\])' "
            r"\|\| '(\[[^']*\])'\) \}\}", strategy["matrix"]["shard"])
        self.assertIsNotNone(chosen, strategy["matrix"]["shard"])
        self.assertEqual(chosen.groups(), ("[1, 2, 3]", "[1]"))
        self.assertIn("matrix.shard", self.shards["name"])
        self.assertIn("strategy.job-total", self.shards["name"])

    def test_gpu_step_shards_with_googletest(self):
        gpu = self.steps["Tests (GPU on lavapipe, validation layer)"]
        # Full tier only: pull requests run the Linux GPU smoke subset.
        self.assertIn("needs.changes.outputs.full != 'false'", gpu["if"])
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
