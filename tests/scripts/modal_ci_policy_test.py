#!/usr/bin/env python3
"""Tests for tools/modal/ci_policy.py and the daily pacing cap in
tools/modal/gpu_guard.py: which path a CI run takes (a Modal GPU, or the
lavapipe fallback) and how the job reports it. No network, no Modal client.

The owner's rule: budget or infrastructure never fails or blocks a pull
request or a merge. The monthly cap, today's pacing cap, a guard or billing
error, missing credentials and a missing bundle all fall back to lavapipe,
and the job says why.
"""

import datetime as dt
import pathlib
import sys
import unittest
from decimal import Decimal

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / "tools" / "modal"))
import ci_policy as policy  # noqa: E402
import gpu_guard as guard  # noqa: E402

UTC = dt.timezone.utc
NOW = dt.datetime(2026, 12, 10, 15, 0, tzinfo=UTC)
SECRETS = {"MODAL_TOKEN_ID": "ak-x", "MODAL_TOKEN_SECRET": "as-y"}


def preflight_with(month_spend, today_spend, estimate=Decimal("0.29"),
                   budget=Decimal("25"), daily_floor=Decimal("0.80")):
    """A preflight that runs the real monthly and daily checks."""
    def run():
        guard.check_budget(month_spend, estimate, budget)
        cap = guard.pacing_cap(budget, month_spend - today_spend, NOW, daily_floor)
        guard.check_daily(today_spend, estimate, cap)
        return {"estimate": estimate, "cap": cap}
    return run


class ChoosePath(unittest.TestCase):
    def test_runs_on_modal_when_everything_allows_it(self):
        d = policy.choose_path(SECRETS, True, preflight_with(Decimal("3"), Decimal("0.1")))
        self.assertEqual(d.path, policy.MODAL)
        self.assertFalse(d.fallback)
        self.assertEqual(d.checked["estimate"], Decimal("0.29"))

    def test_monthly_cap_reached_falls_back(self):
        d = policy.choose_path(SECRETS, True, preflight_with(Decimal("24.80"), Decimal("0")))
        self.assertEqual(d.path, policy.LAVAPIPE)
        self.assertIn("cost guard", d.reason)
        self.assertIn("--budget-usd", d.reason)

    def test_pacing_cap_reached_falls_back(self):
        # Mid-month, on budget: today's cap is about $0.80 and $0.60 is spent.
        d = policy.choose_path(SECRETS, True, preflight_with(Decimal("7.60"), Decimal("0.60")))
        self.assertEqual(d.path, policy.LAVAPIPE)
        self.assertIn("pacing cap", d.reason)

    def test_guard_or_billing_error_falls_back(self):
        def broken():
            raise RuntimeError("billing report: rate limit exceeded")
        d = policy.choose_path(SECRETS, True, broken)
        self.assertEqual(d.path, policy.LAVAPIPE)
        self.assertIn("RuntimeError", d.reason)

        def refused():
            raise guard.GuardError("refusing to start while Modal apps are running: x")
        self.assertEqual(policy.choose_path(SECRETS, True, refused).path, policy.LAVAPIPE)

    def test_secrets_absent_falls_back_without_calling_the_guard(self):
        called = []

        def preflight():
            called.append(1)
        for env in ({}, {"MODAL_TOKEN_ID": "ak-x"}, {"MODAL_TOKEN_ID": " ", "MODAL_TOKEN_SECRET": ""}):
            d = policy.choose_path(env, True, preflight)
            self.assertEqual(d.path, policy.LAVAPIPE, env)
            self.assertIn("credentials", d.reason)
        self.assertEqual(called, [])

    def test_missing_bundle_falls_back(self):
        d = policy.choose_path(SECRETS, False, preflight_with(Decimal("1"), Decimal("0")))
        self.assertEqual(d.path, policy.LAVAPIPE)
        self.assertIn("bundle", d.reason)

    def test_failure_after_the_guard_falls_back(self):
        d = policy.after_launch_error(TimeoutError("function timed out"))
        self.assertEqual(d.path, policy.LAVAPIPE)
        self.assertIn("TimeoutError", d.reason)


class Pacing(unittest.TestCase):
    def test_days_left_includes_today(self):
        self.assertEqual(guard.days_left_in_month(dt.datetime(2026, 12, 31, 23, tzinfo=UTC)), 1)
        self.assertEqual(guard.days_left_in_month(dt.datetime(2026, 12, 1, tzinfo=UTC)), 31)
        self.assertEqual(guard.days_left_in_month(dt.datetime(2027, 2, 1, tzinfo=UTC)), 28)

    def test_cap_is_the_floor_when_on_budget(self):
        # Day 10, $7.20 spent: $17.80 over 22 days = $0.809 a day.
        cap = guard.pacing_cap(Decimal("25"), Decimal("7.20"), NOW, Decimal("0.80"))
        self.assertAlmostEqual(float(cap), 17.80 / 22, places=3)
        cap = guard.pacing_cap(Decimal("25"), Decimal("10"), NOW, Decimal("0.80"))
        self.assertEqual(cap, Decimal("0.80"))

    def test_unused_budget_raises_the_cap_late_in_the_month(self):
        late = dt.datetime(2026, 12, 30, tzinfo=UTC)
        cap = guard.pacing_cap(Decimal("25"), Decimal("1"), late, Decimal("0.80"))
        self.assertEqual(cap, Decimal("12.0000"))  # $24 over the last two days

    def test_overspent_month_keeps_the_floor_and_the_monthly_check_refuses(self):
        cap = guard.pacing_cap(Decimal("25"), Decimal("30"), NOW, Decimal("0.80"))
        self.assertEqual(cap, Decimal("0.80"))
        with self.assertRaises(guard.GuardError):
            guard.check_budget(Decimal("30"), Decimal("0.29"), Decimal("25"))

    def test_daily_check(self):
        guard.check_daily(Decimal("0.50"), Decimal("0.29"), Decimal("0.80"))
        with self.assertRaises(guard.GuardError):
            guard.check_daily(Decimal("0.52"), Decimal("0.29"), Decimal("0.80"))

    def test_split_today(self):
        rows = [{"cost": Decimal("1.5"), "interval_start": dt.datetime(2026, 12, 9, tzinfo=UTC)},
                {"cost": Decimal("0.25"), "interval_start": dt.datetime(2026, 12, 10, tzinfo=UTC)},
                {"cost": "0.05", "interval_start": dt.datetime(2026, 12, 10, tzinfo=UTC)}]
        self.assertEqual(guard.split_today(rows, NOW), (Decimal("1.80"), Decimal("0.30")))
        with self.assertRaises(guard.GuardError):
            guard.split_today([{"cost": "1"}], NOW)  # no interval start: fail closed

    def test_daily_budget_argument(self):
        self.assertEqual(guard.parse_args([]).daily_budget_usd, Decimal("0.80"))
        for bad in ("0", "-1", "NaN", "26"):
            with self.assertRaises(guard.GuardError, msg=bad):
                guard.parse_args(["--daily-budget-usd", bad])


class Reporting(unittest.TestCase):
    def test_fallback_summary_and_annotation_say_why(self):
        d = policy.Decision(policy.LAVAPIPE, "cost guard: refusing to start: today's spend")
        md = policy.summary_markdown(d, gpu="L4")
        self.assertIn("lavapipe fallback", md)
        self.assertIn("today's spend", md)
        self.assertIn("does not fail the run", md)
        note = policy.annotation(d, gpu="L4")
        self.assertTrue(note.startswith("::notice title=Real-GPU tests::lavapipe fallback"))

    def test_modal_results_with_failures_warn(self):
        s = guard.Summary(passed=["GpuA.x"], failed=["GpuGi.y"], skipped=[])
        d = policy.Decision(policy.MODAL, "cost guard passed")
        md = policy.summary_markdown(d, gpu="L4", summary=s, returncode=1, seconds=68.0,
                                     estimate=Decimal("0.288"), pacing_cap=Decimal("0.80"))
        self.assertIn("Path: Modal L4", md)
        self.assertIn("`GpuGi.y`", md)
        self.assertIn("68.0 s", md)
        self.assertTrue(policy.annotation(d, gpu="L4", summary=s).startswith("::warning"))

    def test_annotation_stays_on_one_line(self):
        d = policy.Decision(policy.LAVAPIPE, "line one\nline two 100%")
        note = policy.annotation(d, gpu="L4")
        self.assertNotIn("\n", note)
        self.assertIn("%0A", note)
        self.assertIn("100%25", note)


if __name__ == "__main__":
    unittest.main()
