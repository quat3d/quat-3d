#!/usr/bin/env python3
"""Tests for tools/modal/admission.py: lease admission over Modal's app list,
per-app reconciliation of the billing report, token-bucket pacing, and the
client-side deadline (reviews of #406 and #407: B2, B3, C1). No network, no
Modal client: app lists and report rows are fakes in the shapes
`modal app list --json` and `Workspace.billing.report` produce.
"""

import datetime as dt
import itertools
import pathlib
import sys
import time
import unittest
from decimal import Decimal

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / "tools" / "modal"))
import admission  # noqa: E402
import gpu_guard as guard  # noqa: E402

UTC = dt.timezone.utc
NOW = dt.datetime(2026, 12, 10, 15, 0, tzinfo=UTC)
PRICING = admission.pricing_from_rates(None, ["L4"])  # the published floors: L4 $1.08/h
LIMITS = admission.Limits(Decimal("25"), Decimal("0.80"))
# A bucket that doesn't limit, for checks of the other limits.
ROOMY = admission.Limits(Decimal("25"), Decimal("0.80"), burst_usd=Decimal("5"))
L4_300 = Decimal("0.1440")  # $1.08/h * (300 + 180) s


def at(minutes_ago: float) -> str:
    return (NOW - dt.timedelta(minutes=minutes_ago)).isoformat()


def live(app_id, minutes_ago=1.0, name="quat-gpu-tests-l4-t300", state="ephemeral"):
    return {"app_id": app_id, "description": name, "state": state, "tasks": "0",
            "created_at": at(minutes_ago), "stopped_at": None}


def stopped(app_id, created_ago, stopped_ago, name="quat-gpu-tests-l4-t300"):
    return {"app_id": app_id, "description": name, "state": "stopped", "tasks": "0",
            "created_at": at(created_ago), "stopped_at": at(stopped_ago)}


def row(object_id, cost, day=NOW):
    return {"object_id": object_id, "cost": Decimal(cost),
            "interval_start": day.replace(hour=0, minute=0)}


def decide(apps, rows=(), request=admission.Request("L4", 300), limits=LIMITS, now=NOW):
    return admission.decide(request, apps, list(rows), now, PRICING, limits)


class Names(unittest.TestCase):
    def test_app_names_carry_gpu_and_timeout(self):
        self.assertEqual(admission.app_name("L4", 300), "quat-gpu-tests-l4-t300")
        self.assertEqual(admission.parse_app_name("quat-gpu-tests-l4-t300"), ("L4", 300))
        self.assertEqual(admission.parse_app_name("quat-gpu-tests-a100-80gb-t600"),
                         ("A100-80GB", 600))
        for other in ("quat-gpu-tests", "quat-gpu-tests-l4", "quat-gpu-tests-l4-t9",
                      "quat-gpu-tests-l4-t99999", "something-else", ""):
            self.assertIsNone(admission.parse_app_name(other), other)

    def test_reservation_has_no_restart_factor(self):
        self.assertEqual(PRICING.reservation("L4", 300), L4_300)
        self.assertEqual(PRICING.reservation("L4", 360), Decimal("0.1620"))


class Admission(unittest.TestCase):
    def test_an_idle_workspace_admits(self):
        ok = decide([])
        self.assertEqual((ok.reservation, ok.ahead), (L4_300, 0))

    def test_live_runs_reserve_their_worst_case_instead_of_refusing(self):
        ok = decide([live("ap-a", 2)])
        self.assertEqual(ok.ahead, 1)
        self.assertIn("reserve $0.1440", ok.lines[0])

    def test_an_app_it_cannot_price_refuses(self):
        for name in ("someone-elses-app", "quat-gpu-tests"):
            with self.assertRaisesRegex(guard.GuardError, "can't price"):
                decide([live("ap-x", 1, name=name)])
        # ... but only while it is live.
        decide([stopped("ap-x", 30, 25, name="someone-elses-app")], limits=ROOMY)

    def test_concurrency_cap(self):
        three = [live(f"ap-{i}", 5 - i) for i in range(3)]
        with self.assertRaisesRegex(guard.GuardError, "at most 3 at once"):
            decide(three, limits=ROOMY)
        decide(three[:2], limits=ROOMY)

    def test_verify_counts_only_the_runs_ahead(self):
        apps = [live("ap-1", 3), live("ap-2", 2), live("ap-3", 1), live("ap-4", 0.5)]
        # The precheck would refuse (4 live), but ap-2 has one run ahead of it.
        ok = decide(apps, request=admission.Request("L4", 300, "ap-2"), limits=ROOMY)
        self.assertEqual(ok.ahead, 1)
        with self.assertRaisesRegex(guard.GuardError, "at most 3"):
            decide(apps, request=admission.Request("L4", 300, "ap-4"), limits=ROOMY)

    def test_equal_creation_times_order_by_app_id(self):
        apps = [live("ap-b", 1), live("ap-a", 1)]
        self.assertEqual(decide(apps, request=admission.Request("L4", 300, "ap-a")).ahead, 0)
        self.assertEqual(decide(apps, request=admission.Request("L4", 300, "ap-b")).ahead, 1)

    def test_its_own_app_must_be_live(self):
        with self.assertRaisesRegex(guard.GuardError, "not live"):
            decide([live("ap-1")], request=admission.Request("L4", 300, "ap-2"))

    def test_monthly_cap_counts_report_unreported_and_reservations(self):
        rows = [row("ap-old", "24.40", NOW - dt.timedelta(days=3))]
        # 24.40 + 0.50 (unreported floor) + 0.144 > 25.
        with self.assertRaisesRegex(guard.GuardError, "--budget-usd"):
            decide([], rows)
        rows = [row("ap-old", "24.30", NOW - dt.timedelta(days=3))]
        decide([], rows)
        with self.assertRaisesRegex(guard.GuardError, "--budget-usd"):
            decide([live("ap-a", 1)], rows)  # its reservation tips it over


class Reconcile(unittest.TestCase):
    def test_a_stopped_app_the_report_lacks_counts_its_lifetime(self):
        # 60 min of L4 not in the report yet, whatever its age: $1.08.
        app = admission.parse_apps([stopped("ap-a", 180, 120)])[0]
        cost = admission.settled_cost(app, Decimal(0), NOW, PRICING)
        self.assertEqual(cost.quantize(Decimal("0.01")), Decimal("1.08"))

    def test_a_recent_partial_row_counts_the_larger(self):
        app = admission.parse_apps([stopped("ap-a", 40, 10)])[0]  # 30 min: $0.54
        self.assertEqual(admission.settled_cost(app, Decimal("0.10"), NOW, PRICING)
                         .quantize(Decimal("0.01")), Decimal("0.54"))
        self.assertEqual(admission.settled_cost(app, Decimal("0.60"), NOW, PRICING),
                         Decimal("0.60"))

    def test_an_old_reported_app_counts_the_report(self):
        app = admission.parse_apps([stopped("ap-a", 300, 240)])[0]
        self.assertEqual(admission.settled_cost(app, Decimal("0.03"), NOW, PRICING),
                         Decimal("0.03"))

    def test_legacy_runner_apps_are_priced_by_their_gpu(self):
        # Apps of the runner before app names carried the GPU and timeout.
        self.assertEqual(admission.legacy_gpu("quat-gpu-tests-l4"), "L4")
        self.assertEqual(admission.legacy_gpu("quat-gpu-tests"), "L40S")  # dearest allowed
        self.assertIsNone(admission.legacy_gpu("quat-gpu-tests-l4-t300"))  # a current name
        self.assertIsNone(admission.legacy_gpu("other"))
        app = admission.parse_apps([stopped("ap-a", 70, 10, name="quat-gpu-tests-l4")])[0]
        self.assertEqual(admission.settled_cost(app, Decimal(0), NOW, PRICING),
                         PRICING.per_hour("L4"))
        # A live one can't be reserved (unknown timeout): it refuses.
        with self.assertRaisesRegex(guard.GuardError, "can't price"):
            decide([live("ap-b", 1, name="quat-gpu-tests")])

    def test_an_unrecognised_app_is_priced_at_the_dearest_gpu(self):
        app = admission.parse_apps([stopped("ap-x", 70, 10, name="other")])[0]
        cost = admission.settled_cost(app, Decimal(0), NOW, PRICING)
        self.assertEqual(cost, PRICING.dearest)

    def test_unreported_spend_reaches_the_monthly_check(self):
        rows = [row("ap-old", "22.00", NOW - dt.timedelta(days=3))]
        long_run = stopped("ap-big", 200, 20)  # 3 h of L4, not reported: $3.24
        with self.assertRaisesRegex(guard.GuardError, "--budget-usd"):
            decide([long_run], rows)

    def test_unreadable_app_rows_refuse(self):
        for bad in ({"app_id": "", "created_at": at(1)}, {"app_id": "ap", "created_at": None},
                    {"app_id": "ap", "created_at": "yesterday"}):
            with self.assertRaises(guard.GuardError, msg=bad):
                admission.parse_apps([bad])


class Bucket(unittest.TestCase):
    def test_full_bucket_refills_at_the_paced_rate(self):
        per_hour = Decimal("0.80") / 24
        self.assertEqual(admission.bucket_level([], NOW, per_hour, Decimal("0.35")),
                         Decimal("0.3500"))
        level = admission.bucket_level([(NOW - dt.timedelta(hours=3), Decimal("0.35"))], NOW,
                                       per_hour, Decimal("0.35"))
        self.assertEqual(level, Decimal("0.1000"))  # 3 h * $0.0333

    def test_old_draws_are_forgotten(self):
        draws = [(NOW - dt.timedelta(hours=30), Decimal("5"))]
        self.assertEqual(admission.bucket_level(draws, NOW, Decimal("0.03"), Decimal("0.35")),
                         Decimal("0.3500"))

    def test_runs_are_spread_over_the_day(self):
        # Two screenshot runs just now: the bucket admits a third only once
        # it has refilled, not at the next 00:00 UTC.
        recent = [stopped("ap-1", 12, 9), stopped("ap-2", 8, 5)]
        rows = [row("ap-1", "0.10"), row("ap-2", "0.10")]
        with self.assertRaisesRegex(guard.GuardError, "pacing bucket"):
            decide(recent, rows, request=admission.Request("L4", 360))
        later = NOW + dt.timedelta(hours=2)
        decide(recent, rows, request=admission.Request("L4", 360), now=later)

    def test_a_reservation_larger_than_the_burst_fits_a_full_bucket(self):
        ok = decide([], request=admission.Request("L4", 1800))  # $0.594
        self.assertEqual(ok.bucket_after, Decimal("0.0000"))


class Interleaving(unittest.TestCase):
    """Two runs, A and B: each prechecks, creates its app, then verifies. Every
    interleaving of their steps, against a shared fake app list, with limits
    that fit only one of them: the admitted runs always fit the limits, and
    the first app created is always admitted (no livelock)."""

    def run_all(self, limits):
        steps = {"A": ["pre", "create", "verify"], "B": ["pre", "create", "verify"]}
        for order in set(itertools.permutations("AAABBB")):
            apps, created_at, admitted, out = [], {}, [], {}
            pos = {"A": 0, "B": 0}
            clock = [0]
            for who in order:
                step = steps[who][pos[who]]
                pos[who] += 1
                if who in out:
                    continue  # refused earlier: it stopped
                clock[0] += 1
                when = (NOW - dt.timedelta(minutes=10) + dt.timedelta(seconds=clock[0]))
                try:
                    if step == "pre":
                        admission.decide(admission.Request("L4", 300), apps, [], NOW,
                                         PRICING, limits)
                    elif step == "create":
                        created_at[who] = when
                        apps.append({"app_id": f"ap-{who}", "description":
                                     "quat-gpu-tests-l4-t300", "state": "ephemeral",
                                     "created_at": when.isoformat(), "stopped_at": None})
                    else:
                        admission.decide(admission.Request("L4", 300, f"ap-{who}"), apps, [],
                                         NOW, PRICING, limits)
                        admitted.append(who)
                except guard.GuardError:
                    out[who] = step
                    apps = [a for a in apps if a["app_id"] != f"ap-{who}"]  # leaving stops it
            yield order, admitted, created_at

    def check(self, limits):
        for order, admitted, created_at in self.run_all(limits):
            self.assertLessEqual(len(admitted), 1, order)
            self.assertTrue(admitted, f"{order}: nobody admitted (livelock)")
            first = min(created_at, key=created_at.get)
            self.assertEqual(admitted, [first], order)

    def test_concurrency_cap_of_one(self):
        self.check(admission.Limits(Decimal("25"), Decimal("0.80"), max_concurrent=1))

    def test_bucket_with_room_for_one(self):
        # A bucket of $0.20 holds one $0.144 reservation, not two.
        self.check(admission.Limits(Decimal("25"), Decimal("0.80"),
                                    burst_usd=Decimal("0.20")))

    def test_month_with_room_for_one(self):
        limits = admission.Limits(Decimal("0.75"), Decimal("0.10"))
        # $0.50 unreported floor + 0.144 fits $0.75; + 0.288 does not.
        self.check(limits)


class Deadline(unittest.TestCase):
    def test_a_stalled_call_fails_closed_in_time(self):
        started = time.monotonic()
        with self.assertRaisesRegex(guard.GuardError, "did not answer within 0.2 s"):
            admission.with_deadline(lambda: time.sleep(5), 0.2, "the billing report")
        self.assertLess(time.monotonic() - started, 2)

    def test_results_and_errors_pass_through(self):
        self.assertEqual(admission.with_deadline(lambda: 42, 5, "x"), 42)
        with self.assertRaisesRegex(ValueError, "boom"):
            admission.with_deadline(lambda: (_ for _ in ()).throw(ValueError("boom")), 5, "x")

    def test_modal_app_list_has_a_deadline(self):
        import subprocess

        import gpu_tests
        seen = {}

        def slow_run(cmd, **kw):
            seen.update(kw)
            raise subprocess.TimeoutExpired(cmd, kw.get("timeout"))
        real = gpu_tests.subprocess.run
        gpu_tests.subprocess.run = slow_run
        try:
            with self.assertRaisesRegex(guard.GuardError, "did not answer within"):
                gpu_tests.list_apps()
        finally:
            gpu_tests.subprocess.run = real
        self.assertEqual(seen["timeout"], gpu_tests.APP_LIST_DEADLINE_S)

    def test_billing_calls_have_a_deadline(self):
        import gpu_tests

        class Stalled:
            class billing:  # noqa: N801  (the attribute Modal's Workspace has)
                @staticmethod
                def report(**_):
                    time.sleep(5)

                @staticmethod
                def rates():
                    time.sleep(5)
        real = gpu_tests.BILLING_DEADLINE_S
        gpu_tests.BILLING_DEADLINE_S = 0.2
        try:
            with self.assertRaisesRegex(guard.GuardError, "billing report did not answer"):
                gpu_tests.month_rows(Stalled)
            self.assertIsNone(gpu_tests.billing_rates(Stalled))  # the published floors apply
        finally:
            gpu_tests.BILLING_DEADLINE_S = real


class LaunchVerifiesBeforeAnyContainer(unittest.TestCase):
    """gpu_tests.launch() runs the second check inside app.run(), with the
    app's own id, before the GPU function is called; a refusal there stops
    the app without calling it."""

    def fake_modal(self, events):
        import types

        class Chain:
            def __getattr__(self, _):
                return lambda *a, **k: self

        class Run:
            def __init__(self, app):
                self.app = app

            async def __aenter__(self):
                events.append("app.run")
                self.app.app_id = "ap-mine"

            async def __aexit__(self, *exc):
                events.append("app stopped")

        class Fn:
            class remote_gen:  # noqa: N801  (Modal's attribute)
                @staticmethod
                async def aio(*_a):
                    events.append("container")
                    yield {"kind": "end"}

        class App:
            def __init__(self, name):
                events.append(f"app {name}")
                self.app_id = None
                outer = self
                self.run = types.SimpleNamespace(aio=lambda: Run(outer))

            def function(self, **_):
                return lambda f: Fn()

        import contextlib
        return types.SimpleNamespace(Image=Chain(), App=App,
                                     enable_output=contextlib.nullcontext)

    def launch(self, verify):
        import gpu_tests
        events = []
        args = guard.parse_args(["--bundle", "b.tar", "--timeout", "300"])
        real = (sys.modules.get("modal"), gpu_tests.verify, gpu_tests.suite_remote.decode_result)
        sys.modules["modal"] = self.fake_modal(events)
        gpu_tests.verify = lambda a, c, app_id: (events.append(f"verify {app_id}"), verify())
        gpu_tests.suite_remote.decode_result = lambda items: {"ok": True}
        try:
            return events, gpu_tests.launch(args, pathlib.Path("b.tar"), None)
        except gpu_tests.NotAdmitted:
            return events, None
        finally:
            if real[0] is None:
                sys.modules.pop("modal", None)
            else:
                sys.modules["modal"] = real[0]
            gpu_tests.verify, gpu_tests.suite_remote.decode_result = real[1], real[2]

    def test_admitted(self):
        events, result = self.launch(lambda: None)
        self.assertEqual(result, {"ok": True})
        self.assertEqual(events, ["app quat-gpu-tests-l4-t300", "app.run", "verify ap-mine",
                                  "container", "app stopped"])

    def test_refused_after_acquiring(self):
        import gpu_tests

        def refuse():
            raise gpu_tests.NotAdmitted("2 runs ahead")
        events, result = self.launch(refuse)
        self.assertIsNone(result)
        self.assertNotIn("container", events)
        self.assertEqual(events[-1], "app stopped")


if __name__ == "__main__":
    unittest.main()
