#!/usr/bin/env python3
"""Tests for tools/modal/gpu_guard.py, the pure logic of the real-GPU runner
(tools/modal/gpu_tests.py): argument rules, the cost guard, the CI artifact
choice and the gtest summary. No network, no Modal client.

The guard protects the owner's Modal credit: a run starts only when this
month's spend plus the run's worst case (every resource for the whole
timeout plus start-up) stays under --budget-usd, and only on an L4 unless
another GPU is asked for explicitly.
"""

import datetime as dt
import importlib.util
import pathlib
import sys
import unittest
from decimal import Decimal

SCRIPT = pathlib.Path(__file__).resolve().parents[2] / "tools" / "modal" / "gpu_guard.py"
SPEC = importlib.util.spec_from_file_location("gpu_guard", SCRIPT)
guard = importlib.util.module_from_spec(SPEC)
sys.modules["gpu_guard"] = guard  # dataclasses resolve annotations through it
SPEC.loader.exec_module(guard)

RATES_JSON = {
    "gpu_hour_cost_l4": "0.80000",
    "gpu_hour_cost_a10g": "1.10000",
    "gpu_hour_cost_a100_80gb": "2.50000",
    "cpu_hour_cost": "0.04730",
    "mem_gib_hour_cost": "0.00800",
}


class Args(unittest.TestCase):
    def test_defaults(self):
        a = guard.parse_args([])
        self.assertEqual(a.gpu, "L4")
        self.assertEqual(a.timeout, 600)
        self.assertEqual(a.budget_usd, Decimal("25"))
        self.assertEqual(a.filter, "Gpu*")
        self.assertFalse(a.no_validation)

    def test_other_gpu_needs_explicit_flag(self):
        for gpu in ("H100", "A100-80GB", "T4"):
            with self.assertRaises(guard.GuardError, msg=gpu):
                guard.parse_args(["--gpu", gpu])
        self.assertEqual(guard.parse_args(["--gpu", "H100", "--allow-gpu"]).gpu, "H100")
        # The allowlist: L4 for tests, A10G for profiling, L40S; case-insensitive.
        for gpu in ("L4", "A10G", "L40S", "a10g"):
            self.assertEqual(guard.parse_args(["--gpu", gpu]).gpu, gpu.upper())

    def test_one_gpu_only(self):
        with self.assertRaises(guard.GuardError):
            guard.parse_args(["--gpu", "L4:2"])

    def test_timeout_bounds(self):
        for bad in ("0", "59", "3601", "-5"):
            with self.assertRaises(guard.GuardError, msg=bad):
                guard.parse_args(["--timeout", bad])
        self.assertEqual(guard.parse_args(["--timeout", "900"]).timeout, 900)

    def test_budget_must_be_positive_and_finite(self):
        for bad in ("0", "-1", "NaN", "Infinity"):
            with self.assertRaises(guard.GuardError, msg=bad):
                guard.parse_args(["--budget-usd", bad])

    def test_filter_is_a_plain_gtest_pattern(self):
        self.assertEqual(guard.parse_args(["--filter", "GpuGi*:ProbeGrid.*"]).filter,
                         "GpuGi*:ProbeGrid.*")
        with self.assertRaises(guard.GuardError):
            guard.parse_args(["--filter", "Gpu*; rm -rf /"])

    def test_sources_are_exclusive(self):
        with self.assertRaises(SystemExit):
            guard.parse_args(["--run-id", "1", "--bundle", "x.tar"])


class Cost(unittest.TestCase):
    def test_rates_are_per_gpu(self):
        l4 = guard.estimate_usd(guard.rates_for("L4", RATES_JSON), 600, 4.0, 8)
        a10g = guard.estimate_usd(guard.rates_for("A10G", RATES_JSON), 600, 4.0, 8)
        self.assertGreater(a10g, l4)

    def test_rates_from_report(self):
        r = guard.rates_for("L4", RATES_JSON)
        self.assertEqual(r.gpu_hour, Decimal("0.80000"))
        self.assertEqual(r.source, "modal billing rates")
        self.assertEqual(guard.rates_for("A100-80GB", RATES_JSON).gpu_hour, Decimal("2.50000"))

    def test_rates_fall_back_when_missing_or_malformed(self):
        r = guard.rates_for("L4", None)
        self.assertEqual(r.gpu_hour, Decimal("0.80"))
        self.assertEqual(r.source, "fallback constants")
        r = guard.rates_for("L4", {**RATES_JSON, "cpu_hour_cost": "n/a"})
        self.assertEqual(r.cpu_core_hour, guard.FALLBACK_CPU_CORE_HOUR_USD)
        self.assertEqual(r.source, "fallback constants")
        r = guard.rates_for("L4", {**RATES_JSON, "gpu_hour_cost_l4": "-1"})
        self.assertEqual(r.gpu_hour, Decimal("0.80"))

    def test_unknown_gpu_without_rate_refuses(self):
        with self.assertRaises(guard.GuardError):
            guard.rates_for("B999", RATES_JSON)

    def test_estimate_is_worst_case(self):
        r = guard.rates_for("L4", RATES_JSON)
        # (0.80 + 4 * 0.0473 + 8 * 0.008) $/h * (600 + 180) s
        expected = (Decimal("0.80") + 4 * Decimal("0.0473") + 8 * Decimal("0.008")) \
            * Decimal(780) / Decimal(3600)
        got = guard.estimate_usd(r, 600, 4.0, 8)
        self.assertAlmostEqual(float(got), float(expected), places=4)
        self.assertGreater(guard.estimate_usd(r, 1200, 4.0, 8), got)

    def test_budget_guard(self):
        ok = guard.check_budget(Decimal("1.00"), Decimal("0.25"), Decimal("25"))
        self.assertIn("budget ok", ok)
        # Exactly at the cap is allowed; a cent over is not.
        guard.check_budget(Decimal("24.75"), Decimal("0.25"), Decimal("25"))
        with self.assertRaises(guard.GuardError):
            guard.check_budget(Decimal("24.76"), Decimal("0.25"), Decimal("25"))

    def test_total_cost(self):
        rows = [{"cost": Decimal("0.00068613")}, {"cost": "0.5"}]
        self.assertEqual(guard.total_cost(rows), Decimal("0.50068613"))
        self.assertEqual(guard.total_cost([]), Decimal(0))
        with self.assertRaises(guard.GuardError):
            guard.total_cost([{"description": "no cost"}])

    def test_month_bounds_cover_today(self):
        start, end = guard.month_bounds(dt.datetime(2026, 12, 2, 7, 5, tzinfo=dt.timezone.utc))
        self.assertEqual(start, dt.datetime(2026, 12, 1, tzinfo=dt.timezone.utc))
        self.assertEqual(end, dt.datetime(2027, 1, 1, tzinfo=dt.timezone.utc))
        start, end = guard.month_bounds(dt.datetime(2027, 2, 28, 23, 59, tzinfo=dt.timezone.utc))
        self.assertEqual((start.month, end.month), (2, 3))


def artifact(aid, name, run_id, branch, created, expired=False):
    return {"id": aid, "name": name, "expired": expired, "created_at": created,
            "workflow_run": {"id": run_id, "head_branch": branch}}


class ArtifactChoice(unittest.TestCase):
    LISTING = [
        artifact(1, "linux-gpu-tests-1", 10, "master", "2026-12-01T00:00:00Z"),
        artifact(2, "linux-gpu-tests-1", 11, "master", "2026-12-02T00:00:00Z"),
        artifact(3, "linux-gpu-tests-2", 11, "master", "2026-12-02T01:00:00Z"),
        artifact(4, "linux-game-1", 12, "master", "2026-12-03T00:00:00Z"),
        artifact(5, "linux-gpu-tests-1", 13, "master", "2026-12-04T00:00:00Z", expired=True),
        artifact(6, "linux-gpu-tests-1", 14, "feat/x", "2026-12-05T00:00:00Z"),
    ]

    def test_newest_unexpired_on_master(self):
        self.assertEqual(guard.pick_artifact(self.LISTING, None, None)["id"], 3)

    def test_by_run_and_branch(self):
        self.assertEqual(guard.pick_artifact(self.LISTING, 10, None)["id"], 1)
        self.assertEqual(guard.pick_artifact(self.LISTING, None, "feat/x")["id"], 6)

    def test_nothing_suitable(self):
        with self.assertRaises(guard.GuardError):
            guard.pick_artifact(self.LISTING, 13, None)  # expired
        with self.assertRaises(guard.GuardError):
            guard.pick_artifact(self.LISTING, 12, None)  # not a test bundle


class SlangPin(unittest.TestCase):
    def test_reads_the_repository_pin(self):
        yml = (SCRIPT.parents[2] / ".github" / "actions" / "setup-build" / "action.yml").read_text()
        version, sha = guard.slang_pin(yml)
        self.assertRegex(version, r"^\d+\.\d+")
        self.assertEqual(len(sha), 64)

    def test_rejects_a_missing_or_malformed_pin(self):
        with self.assertRaises(guard.GuardError):
            guard.slang_pin("inputs:\n")
        bad = ("  slang-version:\n    default: 2025.12; rm -rf /\n"
               "  slang-sha256-linux:\n    default: abc\n")
        with self.assertRaises(guard.GuardError):
            guard.slang_pin(bad)


GTEST_OUTPUT = """\
[==========] Running 3 tests from 2 test suites.
[ RUN      ] GpuDevice.Creates
[       OK ] GpuDevice.Creates (12 ms)
[ RUN      ] GpuDraw.Triangle
tests/render/draw_test.cpp:40: Failure
Vulkan validation error in GpuDraw.Triangle: VUID-vkCmdDraw-None-08600
[  FAILED  ] GpuDraw.Triangle (30 ms)
[ RUN      ] GpuRt.Trace
[  SKIPPED ] GpuRt.Trace (0 ms)
[==========] 3 tests from 2 test suites ran. (50 ms total)
[  PASSED  ] 1 test.
[  FAILED  ] 1 test, listed below:
[  FAILED  ] GpuDraw.Triangle
"""


class GtestSummary(unittest.TestCase):
    def test_counts_each_test_once(self):
        s = guard.summarize_gtest(GTEST_OUTPUT)
        self.assertEqual(s.passed, ["GpuDevice.Creates"])
        self.assertEqual(s.failed, ["GpuDraw.Triangle"])
        self.assertEqual(s.skipped, ["GpuRt.Trace"])
        self.assertEqual(s.validation_errors, 1)
        self.assertIn("1 passed, 1 failed, 1 skipped", s.line())


if __name__ == "__main__":
    unittest.main()
