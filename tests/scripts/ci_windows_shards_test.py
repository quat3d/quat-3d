#!/usr/bin/env python3
"""Structure checks for .github/workflows/ci.yml's Windows jobs.

Windows builds once (windows-build) and, on the full tier, runs the GPU suite
(lavapipe + validation layer) as three GoogleTest shards (windows-gpu) on the
engine_tests windows-build uploads: unsharded, the suite reached its 1800 s
ctest timeout as runner speed varied, and building in every shard made two
of three miss vcpkg's cache. These checks keep the parts that are easy to
break in an edit: the required check names stay plain job names, the
aggregate job passes only when every job it needs passed, the shards run on
the full tier only and download what the build uploads, the shard count is
the count GoogleTest is told, and each shard keeps the per-test watchdog and
a whole-run timeout with headroom.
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

ROOT = pathlib.Path(__file__).resolve().parents[2]
CI = ROOT / ".github" / "workflows" / "ci.yml"
SETUP = ROOT / ".github" / "actions" / "setup-build" / "action.yml"

# The checks branch protection (the master ruleset) requires.
REQUIRED_CHECKS = (
    "Linux (clang + libc++, lavapipe)",
    "Windows (MSVC, lavapipe)",
    "macOS (Apple clang, MoltenVK)",
    "quat-mcp (Rust fmt, clippy, tests)",
)
FULL = "needs.changes.outputs.full != 'false'"


class WindowsJobs(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.jobs = yaml.safe_load(CI.read_text(encoding="utf-8"))["jobs"]
        cls.build = cls.jobs["windows-build"]
        cls.gpu = cls.jobs["windows-gpu"]
        cls.windows = cls.jobs["windows"]
        cls.build_steps = {step.get("name"): step for step in cls.build["steps"]}
        cls.gpu_steps = {step.get("name"): step for step in cls.gpu["steps"]}

    def test_required_checks_are_plain_job_names(self):
        # A templated name (matrix, expression) would never match the ruleset.
        names = [job.get("name") for job in self.jobs.values()]
        for check in REQUIRED_CHECKS:
            self.assertEqual(names.count(check), 1, check)
        self.assertEqual(self.windows["name"], "Windows (MSVC, lavapipe)")

    def test_the_required_windows_check_needs_the_build_and_every_shard(self):
        self.assertEqual(set(self.windows["needs"]), {"changes", "windows-build", "windows-gpu"})
        self.assertEqual(self.windows["if"], "always()")
        env = self.windows["steps"][0]["env"]
        self.assertEqual(env["BUILD"], "${{ needs.windows-build.result }}")
        self.assertEqual(env["GPU"], "${{ needs.windows-gpu.result }}")

    @unittest.skipUnless(shutil.which("bash"), "no bash")
    def test_the_aggregate_passes_only_when_every_needed_job_passed(self):
        script = self.windows["steps"][0]["run"]
        results = ("success", "failure", "cancelled", "skipped", "")
        for code in ("true", "false"):
            for full in ("true", "false"):
                for build in results:
                    for gpu in results:
                        env = dict(os.environ, CODE=code, FULL=full, BUILD=build, GPU=gpu)
                        run = subprocess.run(["bash", "-c", script], env=env, capture_output=True,
                                             text=True, check=False)
                        build_ok = build == "success" or (code == "false" and build == "skipped")
                        want_gpu = code == "true" and full == "true"
                        gpu_ok = gpu == "success" or (not want_gpu and gpu == "skipped")
                        self.assertEqual(run.returncode == 0, build_ok and gpu_ok,
                                         f"CODE={code} FULL={full} BUILD={build!r} GPU={gpu!r}: "
                                         f"{run.stdout}")

    def test_build_runs_cpu_tests_and_sdk_and_uploads_for_the_shards(self):
        for name in ("Tests (CPU)", "SDK (install + consumer)", "Upload engine_tests for the GPU shards"):
            self.assertIn(name, self.build_steps)
        self.assertNotIn("matrix", self.build.get("strategy", {}))
        self.assertNotIn("Tests (GPU on lavapipe, validation layer)", self.build_steps)
        upload = self.build_steps["Upload engine_tests for the GPU shards"]
        self.assertIn(FULL, upload["if"])
        # Also after a failed CPU or SDK test: the GPU results still count.
        self.assertTrue(upload["if"].startswith("always() && steps.build.outcome == 'success'"))
        self.assertEqual(upload["with"]["name"], "windows-gpu-tests-${{ github.run_attempt }}")
        # The job output names what this attempt uploaded, or nothing.
        self.assertEqual(upload["id"], "upload-tests")
        self.assertEqual(self.build["outputs"]["tests"],
                         "${{ steps.upload-tests.outcome == 'success' && "
                         "format('windows-gpu-tests-{0}', github.run_attempt) || '' }}")
        paths = upload["with"]["path"]
        for part in ("tests/*.exe", "tests/*.dll", "CTestTestfile.cmake", "cooked/"):
            self.assertIn(part, paths)
        self.assertEqual(upload["with"]["if-no-files-found"], "error")

    def test_shards_run_on_the_full_tier_from_the_uploaded_build(self):
        self.assertIn("windows-build", self.gpu["needs"])
        self.assertIn(FULL, self.gpu["if"])
        # Gated on what the build uploaded, not on its result: a failed CPU
        # test still runs the GPU suite.
        self.assertIn("needs.windows-build.outputs.tests != ''", self.gpu["if"])
        strategy = self.gpu["strategy"]
        self.assertIs(strategy["fail-fast"], False)
        self.assertEqual(strategy["matrix"]["shard"], [1, 2, 3])
        self.assertIn("matrix.shard", self.gpu["name"])
        self.assertIn("strategy.job-total", self.gpu["name"])
        # A partial re-run ("re-run failed jobs") re-runs a shard, not the
        # build: the shard must download the name the build's attempt
        # output, never the current attempt (#446), and never an empty name
        # (which downloads every artifact of the run).
        download = self.gpu_steps["Download engine_tests"]
        self.assertEqual(download["with"]["name"], "${{ needs.windows-build.outputs.tests }}")
        self.assertNotIn("run_attempt", download["with"]["name"])
        self.assertEqual(download["if"], "needs.windows-build.outputs.tests != ''")
        # No compiler or vcpkg in a shard: the runtime and slangc only.
        setup = self.gpu_steps["Set up the test runtime"]["with"]
        self.assertEqual(setup["toolchain"], "false")
        self.assertEqual(setup["slang"], "true")

    def test_gpu_step_shards_with_googletest(self):
        gpu = self.gpu_steps["Tests (GPU on lavapipe, validation layer)"]
        env = gpu["env"]
        self.assertEqual(env["SHARD"], "${{ matrix.shard }}")
        self.assertEqual(env["SHARDS"], "${{ strategy.job-total }}")
        self.assertIn("$env:GTEST_TOTAL_SHARDS = $env:SHARDS", gpu["run"])
        self.assertIn("$env:GTEST_SHARD_INDEX = [int]$env:SHARD - 1", gpu["run"])
        # The per-test watchdog stays; the whole shard has headroom under the
        # old single-run limit and under the job's, and its duration is
        # reported.
        self.assertEqual(int(env["QUAT_TEST_TIMEOUT"]), 700)
        timeout = int(re.search(r"--timeout (\d+)", gpu["run"]).group(1))
        self.assertLessEqual(timeout, 1500)
        self.assertGreater(timeout, int(env["QUAT_TEST_TIMEOUT"]))
        self.assertLess(timeout, self.gpu["timeout-minutes"] * 60)
        self.assertIn("::notice title=Windows GPU shard", gpu["run"])
        # A bundle without the ctest files must fail, not run nothing.
        self.assertIn("--no-tests=error", gpu["run"])
        self.assertIn("exit $code", gpu["run"])

    def test_setup_build_can_install_slang_without_the_toolchain(self):
        steps = {s.get("name"): s for s in yaml.safe_load(SETUP.read_text(encoding="utf-8"))["runs"]["steps"]}
        for name in ("Restore Slang download", "Slang download", "Slang compiler (Windows)"):
            self.assertIn("inputs.slang == 'true'", steps[name]["if"], name)
        for name in ("Restore vcpkg binary cache", "vcpkg (Windows)"):
            self.assertNotIn("inputs.slang", steps[name]["if"], name)


if __name__ == "__main__":
    unittest.main()
