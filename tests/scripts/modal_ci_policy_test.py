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
import os
import pathlib
import sys
import tempfile
import unittest
from decimal import Decimal

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / "tools" / "modal"))
import admission  # noqa: E402
import ci_policy as policy  # noqa: E402
import gpu_guard as guard  # noqa: E402

UTC = dt.timezone.utc


def done(passed=(), failed=(), skipped=()):
    """A Summary of a run that reached gtest's closing line."""
    passed, failed, skipped = list(passed), list(failed), list(skipped)
    return guard.Summary(passed=passed, failed=failed, skipped=skipped,
                         ran=len(passed) + len(failed) + len(skipped))


def judge_done(summary, known, returncode, timed_out=False):
    """judge() for a run whose listing selected exactly the tests that ran."""
    return policy.judge(summary, known, returncode, timed_out, summary.ran)


NOW = dt.datetime(2026, 12, 10, 15, 0, tzinfo=UTC)
SECRETS = {"MODAL_TOKEN_ID": "ak-x", "MODAL_TOKEN_SECRET": "as-y"}


def preflight_with(month_spend, today_spend, gpu="L4", timeout=300,
                   budget=Decimal("25"), daily_floor=Decimal("0.80")):
    """A preflight that runs the real admission (admission.decide) on a
    billing report with these totals and an empty app list."""
    yesterday = NOW.replace(hour=0) - dt.timedelta(days=1)
    rows = [{"object_id": "ap-old", "cost": str(month_spend - today_spend),
             "interval_start": yesterday},
            {"object_id": "ap-today", "cost": str(today_spend),
             "interval_start": NOW.replace(hour=0)}]

    def run():
        pricing = admission.pricing_from_rates(None, [gpu])
        return admission.decide(admission.Request(gpu, timeout), [], rows, NOW, pricing,
                                admission.Limits(budget, daily_floor))
    return run


class ChoosePath(unittest.TestCase):
    def test_runs_on_modal_when_everything_allows_it(self):
        d = policy.choose_path(SECRETS, True, preflight_with(Decimal("3"), Decimal("0.1")))
        self.assertEqual(d.path, policy.MODAL)
        self.assertFalse(d.fallback)
        # L4 at the published floors: $1.08/h for 300 + 180 s.
        self.assertEqual(d.checked.reservation, Decimal("0.1440"))

    def test_monthly_cap_reached_falls_back(self):
        d = policy.choose_path(SECRETS, True, preflight_with(Decimal("24.80"), Decimal("0")))
        self.assertEqual(d.path, policy.LAVAPIPE)
        self.assertIn("cost guard", d.reason)
        self.assertIn("--budget-usd", d.reason)

    def test_pacing_cap_reached_falls_back(self):
        # Mid-month, on budget: the bucket holds at most $0.35 and refills
        # about $0.80 a day; today's $1.20 (drawn at the day's start, the
        # report's resolution) is not refilled by 15:00.
        d = policy.choose_path(SECRETS, True, preflight_with(Decimal("8.20"), Decimal("1.20")))
        self.assertEqual(d.path, policy.LAVAPIPE)
        self.assertIn("pacing bucket", d.reason)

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

    def test_credentials_never_appear_in_a_reason(self):
        env = {"MODAL_TOKEN_ID": "ak-SECRETID123\n", "MODAL_TOKEN_SECRET": " as-SECRETVALUE456 "}

        def leaky():
            raise ValueError("Invalid metadata value: 'ak-SECRETID123\n' and as-SECRETVALUE456")
        d = policy.choose_path(env, True, leaky)
        self.assertEqual(d.path, policy.LAVAPIPE)
        for secret in ("ak-SECRETID123", "as-SECRETVALUE456"):
            self.assertNotIn(secret, d.reason)
            self.assertNotIn(secret, policy.summary_markdown(d, gpu="L4"))
            self.assertNotIn(secret, policy.annotation(d, gpu="L4"))
        # The reason names the type and the failure site, never the message;
        # the message goes, redacted, to the detail only.
        self.assertEqual(d.reason, "guard or billing error: ValueError (the cost guard could "
                                   "not read the billing report or the app list)")
        self.assertIn("<MODAL_TOKEN_ID>", d.detail)
        self.assertIn("<MODAL_TOKEN_SECRET>", d.detail)
        d = policy.after_launch_error(RuntimeError("as-SECRETVALUE456 rejected"), env)
        self.assertNotIn("as-SECRETVALUE456", d.reason)
        self.assertNotIn("rejected", d.reason)
        # The raw value (with its padding) matches first, taking the spaces with it.
        self.assertEqual(d.detail, "RuntimeError:<MODAL_TOKEN_SECRET>rejected")

    def test_a_deadline_is_described_as_one(self):
        d = policy.after_launch_error(TimeoutError("ak-SECRET"), {"MODAL_TOKEN_ID": "ak-SECRET"})
        self.assertEqual(d.reason, "Modal run failed: TimeoutError (the run passed its client "
                                   "deadline, the timeout plus the start-up allowance)")


class Redact(unittest.TestCase):
    def test_raw_and_stripped_values_are_both_removed(self):
        env = {"MODAL_TOKEN_ID": " ak-abcd\n", "MODAL_TOKEN_SECRET": "as-wxyz"}
        self.assertEqual(policy.redact("x ak-abcd\n y ak-abcd z as-wxyz", env),
                         "x<MODAL_TOKEN_ID> y <MODAL_TOKEN_ID> z <MODAL_TOKEN_SECRET>")

    def test_a_credential_inside_another_is_removed_whole(self):
        env = {"MODAL_TOKEN_ID": "abcd", "MODAL_TOKEN_SECRET": "abcdefgh"}
        out = policy.redact("[abcdefgh] [abcd]", env)
        self.assertEqual(out, "[<MODAL_TOKEN_SECRET>] [<MODAL_TOKEN_ID>]")

    def test_overlapping_and_repeated_matches(self):
        env = {"MODAL_TOKEN_ID": "aaaa"}
        self.assertEqual(policy.redact("aaaaaaaaa", env), "<MODAL_TOKEN_ID><MODAL_TOKEN_ID>a")

    def test_short_or_missing_values_change_nothing(self):
        self.assertEqual(policy.redact("abc ab", {"MODAL_TOKEN_ID": "abc"}), "abc ab")
        self.assertEqual(policy.redact("text", {}), "text")

    def test_values_are_literal_not_patterns(self):
        env = {"MODAL_TOKEN_SECRET": "a.b*c+"}
        self.assertEqual(policy.redact("a.b*c+ axbbc", env), "<MODAL_TOKEN_SECRET> axbbc")


class Detail(unittest.TestCase):
    def test_written_redacted_and_private(self):
        with tempfile.TemporaryDirectory() as tmp:
            env = {"RUNNER_TEMP": tmp, "MODAL_TOKEN_SECRET": "as-SECRET"}
            d = policy.after_launch_error(RuntimeError("as-SECRET bad"), env)
            path = policy.write_detail(d, env)
            self.assertEqual(path, os.path.join(tmp, "modal-ci-detail.txt"))
            self.assertEqual(pathlib.Path(path).read_text(), "RuntimeError: <MODAL_TOKEN_SECRET> bad\n")
            self.assertEqual(os.stat(path).st_mode & 0o777, 0o600)

    def test_nothing_to_write_or_nowhere_to_write_it(self):
        self.assertIsNone(policy.write_detail(policy.Decision(policy.LAVAPIPE, "r"), {}))
        d = policy.after_launch_error(RuntimeError("x"), {})
        self.assertIsNone(policy.write_detail(d, {}))

    def test_credentials_are_stripped(self):
        env = {"MODAL_TOKEN_ID": "ak-x\n", "MODAL_TOKEN_SECRET": "  as-y\r\n", "OTHER": " z "}
        policy.normalise_secrets(env)
        self.assertEqual(env, {"MODAL_TOKEN_ID": "ak-x", "MODAL_TOKEN_SECRET": "as-y", "OTHER": " z "})

    def test_failure_after_the_guard_falls_back(self):
        d = policy.after_launch_error(TimeoutError("function timed out"), {})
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


ROOT = pathlib.Path(__file__).resolve().parents[2]


class KnownFailures(unittest.TestCase):
    def test_parse(self):
        known = policy.parse_known_failures("# c\n\nGpuA.b #12\n  GpuC.d   #345  \n")
        self.assertEqual(known, {"GpuA.b": "#12", "GpuC.d": "#345"})
        for bad in ("GpuA.b\n", "GpuA.b #x\n", "not a test #1\n", "GpuA.b #1\nGpuA.b #2\n"):
            with self.assertRaises(ValueError, msg=bad):
                policy.parse_known_failures(bad)

    def test_unknown_failure_fails_and_known_one_does_not(self):
        known = {"GpuGi.y": "#389"}
        self.assertTrue(judge_done(done(failed=["GpuGi.y"]), known, 1).ok)
        v = judge_done(done(failed=["GpuGi.y", "GpuNew.x"]), known, 1)
        self.assertFalse(v.ok)
        self.assertEqual((v.unknown, v.known), (["GpuNew.x"], ["GpuGi.y"]))

    def test_crash_or_hang_without_a_failed_test_fails(self):
        self.assertFalse(judge_done(done(passed=["GpuA.b"]), {}, 139).ok)
        self.assertFalse(policy.judge(guard.Summary(passed=["GpuA.b"]), {}, None, True, 1).ok)
        self.assertTrue(judge_done(done(passed=["GpuA.b"]), {}, 0).ok)

    def test_crash_after_a_known_failure_fails(self):
        # Review of #406 (B1): a listed failure, then a segfault or abort.
        known = {"GpuGi.y": "#389"}
        crashed = guard.Summary(passed=["GpuA.b"], failed=["GpuGi.y"])  # no footer
        for code in (-11, 134, 139, -6):
            v = policy.judge(crashed, known, code, False, 30)
            self.assertFalse(v.ok, code)
            self.assertIn("crash or abort", v.problem)

    def test_a_run_without_its_closing_line_fails(self):
        known = {"GpuGi.y": "#389"}
        v = policy.judge(guard.Summary(failed=["GpuGi.y"]), known, 1, False, 30)
        self.assertFalse(v.ok)
        self.assertIn("no closing gtest summary", v.problem)

    def test_fewer_tests_than_selected_fail(self):
        known = {"GpuGi.y": "#389"}
        s = done(passed=["GpuA.b"], failed=["GpuGi.y"])
        v = policy.judge(s, known, 1, False, 30)
        self.assertFalse(v.ok)
        self.assertIn("ran 2 of the 30 selected tests", v.problem)
        self.assertTrue(policy.judge(s, known, 1, False, 2).ok)

    def test_an_unknown_selection_fails(self):
        v = policy.judge(done(passed=["GpuA.b"]), {}, 0, False, None)
        self.assertFalse(v.ok)
        self.assertIn("could not be listed", v.problem)

    def test_listing_and_footer_parse_as_gtest_prints_them(self):
        listing = ("GpuA.\n  One\n  DISABLED_Two\n"
                   "DISABLED_GpuB.\n  Three\n"
                   "Param/GpuC.\n  Four/0  # GetParam() = 1\n  Four/1  # GetParam() = 2\n")
        self.assertEqual(guard.count_listed_tests(listing), 3)
        # --also-run-disabled (#493) runs the DISABLED_ ones too: all five.
        self.assertEqual(guard.count_listed_tests(listing, include_disabled=True), 5)
        self.assertIsNone(guard.count_listed_tests("engine_tests: error while loading"))
        self.assertIsNone(guard.count_listed_tests(""))
        out = ("[ RUN      ] GpuA.One\n[       OK ] GpuA.One (3 ms)\n"
               "[==========] 1 test from 1 test suite ran. (3 ms total)\n")
        s = guard.summarize_gtest(out)
        self.assertEqual((s.passed, s.ran), (["GpuA.One"], 1))
        self.assertEqual(guard.summarize_gtest(
            "[==========] 507 tests from 133 test suites ran. (323431 ms total)").ran, 507)
        self.assertIsNone(guard.summarize_gtest("[ RUN      ] GpuA.One\nSegmentation fault").ran)

    def test_the_repository_list_parses_and_names_real_tests(self):
        known = policy.parse_known_failures(
            (ROOT / "tests" / "gpu_known_failures.txt").read_text(encoding="utf-8"))
        self.assertTrue(known)
        sources = "\n".join(p.read_text(encoding="utf-8", errors="replace")
                            for p in (ROOT / "tests").rglob("*.cpp"))
        for name in known:
            suite, test = name.split(".", 1)
            self.assertRegex(sources, rf"TEST(?:_F|_P)?\(\s*{suite}\s*,\s*{test}\s*\)",
                             f"{name} is listed but no such test exists")


class Reporting(unittest.TestCase):
    def test_fallback_summary_and_annotation_say_why(self):
        d = policy.Decision(policy.LAVAPIPE, "cost guard: refusing to start: today's spend")
        md = policy.summary_markdown(d, gpu="L4")
        self.assertIn("lavapipe fallback", md)
        self.assertIn("today's spend", md)
        self.assertIn("does not fail the run", md)
        note = policy.annotation(d, gpu="L4")
        self.assertTrue(note.startswith("::notice title=Real-GPU tests::lavapipe fallback"))

    def test_modal_results_report_each_kind_of_result(self):
        known = {"GpuGi.y": "#389", "GpuOld.z": "#390"}
        s = done(passed=["GpuA.x", "GpuOld.z"], failed=["GpuGi.y", "GpuNew.w"])
        v = judge_done(s, known, 1)
        d = policy.Decision(policy.MODAL, "cost guard passed")
        md = policy.summary_markdown(d, gpu="L4", summary=s, returncode=1, seconds=68.0,
                                     estimate=Decimal("0.288"), pacing_cap=Decimal("0.80"),
                                     verdict=v, known=known)
        self.assertIn("Path: Modal L4", md)
        self.assertIn("68.0 s", md)
        self.assertIn("new failure(s)", md)
        self.assertIn("`GpuNew.w`", md)
        self.assertIn("now pass", md)
        self.assertIn("`GpuOld.z` (#390)", md)
        self.assertIn("`GpuGi.y` (#389)", md)
        self.assertTrue(policy.annotation(d, gpu="L4", summary=s, verdict=v).startswith("::error"))

    def test_only_known_failures_pass_and_fixed_ones_warn(self):
        known = {"GpuGi.y": "#389", "GpuOld.z": "#390"}
        d = policy.Decision(policy.MODAL, "cost guard passed")
        s = done(passed=["GpuA.x"], failed=["GpuGi.y"])
        v = judge_done(s, known, 1)
        self.assertTrue(v.ok)
        self.assertTrue(policy.annotation(d, gpu="L4", summary=s, verdict=v).startswith("::notice"))
        s = done(passed=["GpuA.x", "GpuOld.z"])
        v = judge_done(s, known, 0)
        self.assertTrue(v.ok)
        self.assertEqual(v.fixed, ["GpuOld.z"])
        self.assertTrue(policy.annotation(d, gpu="L4", summary=s, verdict=v).startswith("::warning"))

    def test_annotation_stays_on_one_line(self):
        d = policy.Decision(policy.LAVAPIPE, "line one\nline two 100%")
        note = policy.annotation(d, gpu="L4")
        self.assertNotIn("\n", note)
        self.assertIn("%0A", note)
        self.assertIn("100%25", note)


if __name__ == "__main__":
    unittest.main()
