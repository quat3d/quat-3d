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
import subprocess
import sys
import unittest
from decimal import Decimal

SCRIPT = pathlib.Path(__file__).resolve().parents[2] / "tools" / "modal" / "gpu_guard.py"
SPEC = importlib.util.spec_from_file_location("gpu_guard", SCRIPT)
guard = importlib.util.module_from_spec(SPEC)
sys.modules["gpu_guard"] = guard  # dataclasses resolve annotations through it
SPEC.loader.exec_module(guard)

UTC = dt.timezone.utc
NOW = dt.datetime(2026, 12, 3, 12, 0, tzinfo=UTC)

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

    def test_budget_has_a_hard_cap_below_the_allowance(self):
        # Room for one worst-case run a session elsewhere starts concurrently.
        self.assertEqual(guard.MAX_BUDGET_USD, Decimal("25"))
        self.assertLess(guard.MAX_BUDGET_USD, guard.MONTHLY_ALLOWANCE_USD)
        self.assertEqual(guard.DEFAULT_BUDGET_USD, guard.MAX_BUDGET_USD)
        self.assertEqual(guard.parse_args(["--budget-usd", "25"]).budget_usd, Decimal("25"))
        for bad in ("25.01", "28", "500"):
            with self.assertRaises(guard.GuardError, msg=bad):
                guard.parse_args(["--budget-usd", bad])

    def test_filter_is_a_plain_gtest_pattern(self):
        self.assertEqual(guard.parse_args(["--filter", "GpuGi*:ProbeGrid.*"]).filter,
                         "GpuGi*:ProbeGrid.*")
        with self.assertRaises(guard.GuardError):
            guard.parse_args(["--filter", "Gpu*; rm -rf /"])

    def test_no_capture_by_default(self):
        a = guard.parse_args([])
        self.assertEqual(a.capture_frames, 0)
        self.assertEqual(a.capture_env, {})

    def test_capture_takes_engine_settings_only(self):
        a = guard.parse_args(["--capture-frames", "30", "--capture-env",
                              "QUAT_SCENE=assets/scenes/gi_room.json",
                              "--capture-env", "QUAT_NO_UI=1"])
        self.assertEqual(a.capture_frames, 30)
        self.assertEqual(a.capture_env, {"QUAT_SCENE": "assets/scenes/gi_room.json",
                                         "QUAT_NO_UI": "1"})
        for bad in ["LD_PRELOAD=/x.so", "VK_ICD_FILENAMES=/x.json", "QUAT_SCENE",
                    "quat_scene=x", "QUAT_HEADLESS=0", "QUAT_SCREENSHOT=/etc/x",
                    "QUAT_MAX_FRAMES=9", "QUAT_SCENE=a\nb"]:
            with self.assertRaises(guard.GuardError, msg=bad):
                guard.parse_args(["--capture-frames", "30", "--capture-env", bad])

    def test_capture_frames_are_bounded(self):
        for bad in ["-1", str(guard.MAX_CAPTURE_FRAMES + 1)]:
            with self.assertRaises(guard.GuardError):
                guard.parse_args(["--capture-frames", bad])
        with self.assertRaises(guard.GuardError):
            guard.parse_args(["--capture-env", "QUAT_NO_UI=1"])  # without a capture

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

    def test_fetched_rates_can_only_raise_the_estimate(self):
        # "0" or a per-second figure under an _hour_ key must not make runs free.
        low = {"gpu_hour_cost_l4": "0.000222", "cpu_hour_cost": "0",
               "mem_gib_hour_cost": "0.0000022"}
        r = guard.rates_for("L4", low)
        self.assertEqual(r.gpu_hour, guard.FALLBACK_GPU_HOUR_USD["L4"])
        self.assertEqual(r.cpu_core_hour, guard.FALLBACK_CPU_CORE_HOUR_USD)
        self.assertEqual(r.mem_gib_hour, guard.FALLBACK_MEM_GIB_HOUR_USD)
        self.assertEqual(guard.rates_for("L4", {"gpu_hour_cost_l4": "9.99"}).gpu_hour,
                         Decimal("9.99"))

    def test_unknown_gpu_without_rate_refuses(self):
        with self.assertRaises(guard.GuardError):
            guard.rates_for("B999", RATES_JSON)

    def test_estimate_is_worst_case(self):
        r = guard.rates_for("L4", RATES_JSON)
        # (0.80 + 4 * 0.05 + 8 * 0.01) $/h (the published floors are above the
        # fetched CPU and memory rates) * (600 + 180) s, twice: one preemption
        # restart.
        expected = (Decimal("0.80") + 4 * Decimal("0.05") + 8 * Decimal("0.01")) \
            * Decimal(780) / Decimal(3600) * 2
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

    def assert_windows_cover(self, now, start, end):
        windows = guard.report_windows(now)
        self.assertEqual(windows[0][0], start)
        self.assertEqual(windows[-1][1], end)  # today included
        for (_, stop), (begin, _) in zip(windows, windows[1:]):
            self.assertEqual(stop, begin)  # contiguous, no gap
        for begin, stop in windows:
            self.assertLessEqual(stop - begin, guard.REPORT_MAX_SPAN)
        return windows

    def test_window_is_the_month_started_a_day_early(self):
        # Mid-month: from the last day of November to the end of today.
        self.assert_windows_cover(dt.datetime(2026, 12, 2, 7, 5, tzinfo=UTC),
                                  dt.datetime(2026, 11, 30, tzinfo=UTC),
                                  dt.datetime(2026, 12, 3, tzinfo=UTC))

    def test_last_minute_of_the_month(self):
        # 23:59 on the 31st: the whole month plus the margin day; 33 days
        # need two report requests.
        w = self.assert_windows_cover(dt.datetime(2026, 12, 31, 23, 59, tzinfo=UTC),
                                      dt.datetime(2026, 11, 30, tzinfo=UTC),
                                      dt.datetime(2027, 1, 1, tzinfo=UTC))
        self.assertEqual(len(w), 2)

    def test_first_minute_of_the_month(self):
        # 00:00 on the 1st: the new month, and the old month's last day
        # through the margin, so a run that straddled midnight is still seen.
        self.assert_windows_cover(dt.datetime(2027, 1, 1, 0, 0, tzinfo=UTC),
                                  dt.datetime(2026, 12, 31, tzinfo=UTC),
                                  dt.datetime(2027, 1, 2, tzinfo=UTC))

    def test_december_to_january(self):
        self.assertEqual(guard.month_window_start(dt.datetime(2027, 1, 15, tzinfo=UTC)),
                         dt.datetime(2026, 12, 31, tzinfo=UTC))
        self.assertEqual(guard.month_window_start(dt.datetime(2026, 12, 15, tzinfo=UTC)),
                         dt.datetime(2026, 11, 30, tzinfo=UTC))
        # Other offsets are normalised to UTC first.
        tz = dt.timezone(dt.timedelta(hours=-8))
        self.assertEqual(guard.month_window_start(dt.datetime(2026, 12, 31, 20, 0, tzinfo=tz)),
                         dt.datetime(2026, 12, 31, tzinfo=UTC))

    def test_ledger_and_reserve_keep_counting_across_the_1st(self):
        # A worst-case run launched at 23:50 on the 31st is still charged at
        # 00:10 on the 1st, before the report has it.
        just_after = dt.datetime(2027, 1, 1, 0, 10, tzinfo=UTC)
        entry = {"started_at": "2026-12-31T23:50:00+00:00", "worst_case_usd": "4.70"}
        self.assertEqual(guard.ledger_pending([entry], just_after), Decimal("4.70"))
        straddler = app("stopped", "2026-12-31 23:50:00+00:00", "2027-01-01 00:05:00+00:00")
        self.assertGreater(guard.lag_allowance([straddler], just_after, Decimal("40")),
                           guard.LAG_RESERVE_MIN_USD)


def app(state, created, stopped=None, desc="quat-gpu-tests"):
    return {"app_id": "ap-x", "description": desc, "state": state,
            "created_at": created, "stopped_at": stopped}


class ConcurrencyAndLag(unittest.TestCase):
    def test_running_or_deployed_apps_refuse_a_launch(self):
        guard.check_no_running_apps([app("stopped", "2026-12-03 11:00:00+00:00",
                                         "2026-12-03 11:01:00+00:00")])
        for state in ("ephemeral", "deployed", "initializing", None):
            with self.assertRaises(guard.GuardError, msg=state):
                guard.check_no_running_apps([app(state, "2026-12-03 11:00:00+00:00")])

    def test_ledger_counts_recent_launches_at_their_worst_case(self):
        entries = [
            {"started_at": "2026-12-03T11:55:00+00:00", "worst_case_usd": "0.46"},
            {"started_at": "2026-12-03T01:00:00+00:00", "worst_case_usd": "0.30"},
            {"started_at": "2026-12-01T12:00:00+00:00", "worst_case_usd": "5.00"},  # > 24 h
        ]
        self.assertEqual(guard.ledger_pending(entries, NOW), Decimal("0.76"))
        # Two sessions on the same spend: the second sees the first's entry.
        spend = Decimal("24.50")
        guard.check_budget(spend, Decimal("0.46"), Decimal("25"))
        with self.assertRaises(guard.GuardError):
            guard.check_budget(spend + guard.ledger_pending(entries[:1], NOW),
                               Decimal("0.46"), Decimal("25"))

    def test_not_launched_marker_frees_its_entry_only(self):
        failed = {"started_at": "2026-12-03T11:50:00+00:00", "worst_case_usd": "0.65"}
        ran = {"started_at": "2026-12-03T11:55:00+00:00", "worst_case_usd": "0.46"}
        marker = {"not_launched": failed["started_at"], "reason": "KeyError: manifest"}
        self.assertEqual(guard.ledger_pending([failed, ran], NOW), Decimal("1.11"))
        self.assertEqual(guard.ledger_pending([failed, ran, marker], NOW), Decimal("0.46"))
        # A marker naming no launch is not trusted: the guard refuses.
        stray = {"not_launched": "2026-12-03T09:00:00+00:00"}
        with self.assertRaises(guard.GuardError):
            guard.ledger_pending([ran, stray], NOW)

    def test_runner_marks_a_launch_that_failed_before_any_app(self):
        # gpu_tests with a fake `modal` whose App() fails: nothing reaches
        # Modal, the error surfaces as NotLaunched and the marker frees the
        # launch's ledger entry.
        import tempfile
        import types
        runner = SCRIPT.parent
        sys.path.insert(0, str(runner))
        saved = sys.modules.get("modal")
        fake = types.ModuleType("modal")

        def broken_app(*_a, **_k):
            raise RuntimeError("client broke")
        fake.App = broken_app
        sys.modules["modal"] = fake
        try:
            import gpu_tests
            with tempfile.TemporaryDirectory() as tmp:
                gpu_tests.CACHE_DIR = pathlib.Path(tmp)
                key = NOW.isoformat()
                with gpu_tests.ledger() as (_entries, append):
                    append({"started_at": key, "worst_case_usd": "0.65"})
                args = guard.parse_args(["--bundle", "b.tar"])
                with self.assertRaises(gpu_tests.NotLaunched):
                    gpu_tests._run_remote(args, pathlib.Path("b.tar"), print)
                gpu_tests.mark_not_launched(key, "client broke")
                with gpu_tests.ledger() as (entries, _append):
                    self.assertEqual(guard.ledger_pending(entries, NOW), Decimal(0))
                    self.assertEqual(len(entries), 2)  # appended, nothing rewritten
        finally:
            sys.path.remove(str(runner))
            if saved is None:
                sys.modules.pop("modal", None)
            else:
                sys.modules["modal"] = saved

    def test_results_stream_back_in_chunks_under_modals_inline_limit(self):
        spec = importlib.util.spec_from_file_location("suite_remote",
                                                      SCRIPT.parent / "suite_remote.py")
        remote = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(remote)
        big = bytes(range(256)) * 20000  # ~5 MB, so several chunks
        result = {"returncode": 0, "log_tail": "ok\n",
                  "capture": {"ppm": b"P6 1 1 255\n\x00\x00\x00"}, "output_tar_gz": big}
        items = list(remote.encode_result(result))
        self.assertGreater(len(items), 3)
        # Sync generator outputs are inlined up to 2 MiB; leave room for framing.
        self.assertTrue(all(len(i) <= remote.STREAM_CHUNK for i in items[1:]))
        self.assertLess(remote.STREAM_CHUNK, 2 * 1024 * 1024)
        self.assertEqual(remote.decode_result(items), result)
        for bad in (items[:-1],                                # short
                    items + [b"x"],                            # long
                    [{"stream": 99, "length": 1}, b"x"],       # unknown version
                    [items[0]] + ["text"] * (len(items) - 1),  # wrong piece type
                    []):
            with self.assertRaises(ValueError):
                remote.decode_result(bad)
        with self.assertRaises(ValueError):
            list(remote.stream("os.system", "true"))

    def test_app_list_runs_the_cli_of_this_interpreter(self):
        # CI installs the client in a venv whose bin/ is not on PATH: a bare
        # `modal` was not found and every CI run fell back to lavapipe.
        sys.path.insert(0, str(SCRIPT.parent))
        try:
            import gpu_tests
            calls = []

            def fake_run(cmd, **_):
                calls.append(cmd)
                return subprocess.CompletedProcess(cmd, 0, stdout="[]", stderr="")
            real = gpu_tests.subprocess.run
            gpu_tests.subprocess.run = fake_run
            try:
                self.assertEqual(gpu_tests.list_apps(), [])
            finally:
                gpu_tests.subprocess.run = real
            self.assertEqual(calls[0][:3], [sys.executable, "-m", "modal"])
            self.assertEqual(calls[0][3:5], ["app", "list"])
        finally:
            sys.path.remove(str(SCRIPT.parent))

    def test_function_options_suit_a_generator_and_stay_locked_down(self):
        sys.path.insert(0, str(SCRIPT.parent))
        try:
            import gpu_tests
            import suite_remote
            opts = gpu_tests.function_options(guard.parse_args(["--bundle", "b.tar"]))
            self.assertNotIn("retries", opts)  # Modal: "Generator Functions do not support retries"
            for key in ("restrict_modal_access", "block_network", "single_use_containers"):
                self.assertIs(opts[key], True, key)
            self.assertEqual(opts["max_containers"], 1)
            try:
                import modal
            except ImportError:
                return  # CI's test job has no Modal client; the checks above still ran
            if getattr(modal, "App", None) is None or not hasattr(modal, "__version__"):
                return  # another test's fake
            # Declaring the function is local: no app, nothing billed.
            modal.App("options-test").function(name="t", **opts)(suite_remote.stream)
        finally:
            sys.path.remove(str(SCRIPT.parent))

    def test_billed_launches_stop_counting_at_their_worst_case(self):
        # NOW is 12:00. A launch whose app stopped over REPORT_LAG ago is in
        # the report: its worst case stops counting. Anything less certain
        # keeps it.
        key = "2026-12-03T10:00:00+00:00"
        entry = {"started_at": key, "worst_case_usd": "0.65"}
        line = {"app_id": "ap-1", "for": key}

        def listed(state, stopped):
            return [{"app_id": "ap-1", "state": state,
                     "created_at": "2026-12-03 10:00:05+00:00", "stopped_at": stopped}]
        settled = listed("stopped", "2026-12-03 10:05:00+00:00")
        self.assertEqual(guard.ledger_pending([entry, line], NOW, settled), Decimal(0))
        for why, entries, apps in (
                ("no app line", [entry], settled),
                ("app not listed", [entry, line], []),
                ("no app list", [entry, line], None),
                ("still running", [entry, line], listed("ephemeral", None)),
                ("no stop time", [entry, line], listed("stopped", None)),
                ("stopped within the lag", [entry, line],
                 listed("stopped", "2026-12-03 11:30:00+00:00")),
                ("a second app not stopped", [entry, line, {"app_id": "ap-2", "for": key}],
                 settled)):
            self.assertEqual(guard.ledger_pending(entries, NOW, apps), Decimal("0.65"), why)
        for stray in ({"app_id": "ap-1", "for": "2026-12-03T09:00:00+00:00"},
                      {"app_id": 7, "for": key}):
            with self.assertRaises(guard.GuardError, msg=stray):
                guard.ledger_pending([entry, stray], NOW, settled)

    def test_lag_is_priced_by_the_gpu_the_app_name_records(self):
        rates = {"L4": Decimal("1.00"), "L40S": Decimal("4.00")}
        dearest = Decimal("4.00")

        def stopped_app(name):  # six minutes, stopped four minutes ago
            return app("stopped", "2026-12-03 11:50:00+00:00", "2026-12-03 11:56:00+00:00",
                       desc=name)
        self.assertEqual(guard.app_name("L4"), "quat-gpu-tests-l4")
        self.assertEqual(guard.app_gpu(stopped_app("quat-gpu-tests-l40s")), "L40S")
        priced = guard.lag_allowance([stopped_app(guard.app_name("L4"))], NOW, dearest,
                                     floor=Decimal(0), per_hour_by_gpu=rates)
        self.assertEqual(priced, Decimal("0.1000"))
        # Fail closed to the dearest: an older plain name, an unknown GPU,
        # another tool's app, a GPU without a rate, no table at all.
        for name, table in (("quat-gpu-tests", rates), ("quat-gpu-tests-h100", rates),
                            ("something-else", rates), (guard.app_name("A10G"), rates),
                            (guard.app_name("L4"), None)):
            self.assertEqual(guard.lag_allowance([stopped_app(name)], NOW, dearest,
                                                 floor=Decimal(0), per_hour_by_gpu=table),
                             Decimal("0.4000"), name)
        # A name's rate never prices above the dearest.
        self.assertEqual(guard.lag_allowance([stopped_app(guard.app_name("L4"))], NOW, dearest,
                                             floor=Decimal(0),
                                             per_hour_by_gpu={"L4": Decimal("9")}),
                         Decimal("0.4000"))

    def test_unpacked_results_keep_every_row(self):
        # results.tsv has no header (ci-screenshots.sh): the first scene
        # must not be dropped (it was, until the #412 worker spotted it).
        import io
        import tarfile
        import tempfile
        sys.path.insert(0, str(SCRIPT.parent))
        try:
            import gpu_tests
            rows = "showcase-editor\tok\t14\tShowcase\t300\nnight\tbad capture: x\t9\tNight\t300\n"
            buf = io.BytesIO()
            with tarfile.open(fileobj=buf, mode="w:gz") as tf:
                data = rows.encode()
                info = tarfile.TarInfo("screenshots/results.tsv")
                info.size = len(data)
                tf.addfile(info, io.BytesIO(data))
            with tempfile.TemporaryDirectory() as tmp:
                got = gpu_tests.unpack_screenshots({"output_tar_gz": buf.getvalue()},
                                                   pathlib.Path(tmp))
            self.assertEqual([r[0] for r in got], ["showcase-editor", "night"])
            self.assertEqual(got[1][1], "bad capture: x")
        finally:
            sys.path.remove(str(SCRIPT.parent))

    def test_unreadable_ledger_refuses(self):
        for bad in ({"worst_case_usd": "1"}, {"started_at": "x", "worst_case_usd": "1"},
                    {"started_at": "2026-12-03T11:00:00+00:00", "worst_case_usd": "?"}):
            with self.assertRaises(guard.GuardError, msg=bad):
                guard.ledger_pending([bad], NOW)

    def test_recently_stopped_apps_are_charged_for_the_report_lag(self):
        apps = [
            app("stopped", "2026-12-03 11:50:00+00:00", "2026-12-03 11:56:00+00:00"),  # 6 min
            app("stopped", "2026-12-03 08:00:00+00:00", "2026-12-03 09:00:00+00:00"),  # old
        ]
        self.assertEqual(guard.lag_allowance(apps, NOW, Decimal("6.00")), Decimal("0.6000"))

    def test_lag_reserve_has_a_floor(self):
        # Another machine's run that no app listing or ledger here shows yet.
        self.assertEqual(guard.lag_allowance([], NOW, Decimal("3.00")),
                         guard.LAG_RESERVE_MIN_USD)
        self.assertGreaterEqual(guard.LAG_RESERVE_MIN_USD, Decimal("0.50"))

    def test_empty_report_with_past_apps_refuses(self):
        guard.check_report_plausible(0, [], NOW)
        guard.check_report_plausible(3, [app("stopped", "2026-12-02 08:00:00+00:00")], NOW)
        with self.assertRaises(guard.GuardError):
            guard.check_report_plausible(0, [app("stopped", "2026-12-02 08:00:00+00:00")], NOW)
        # A run younger than the report lag may legitimately be missing.
        guard.check_report_plausible(0, [app("stopped", "2026-12-03 11:30:00+00:00")], NOW)


REPO_ID = 1263140824


def artifact(aid, name, run_id, branch, created, expired=False, head_repo=REPO_ID,
             repo=REPO_ID):
    return {"id": aid, "name": name, "expired": expired, "created_at": created,
            "workflow_run": {"id": run_id, "head_branch": branch,
                             "head_repository_id": head_repo, "repository_id": repo}}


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

    def test_fork_runs_are_never_picked(self):
        # A fork PR from a branch named master, newer than everything else.
        fork = artifact(7, "linux-gpu-tests-1", 15, "master", "2026-12-09T00:00:00Z",
                        head_repo=999)
        self.assertEqual(guard.pick_artifact(self.LISTING + [fork], None, None)["id"], 3)
        with self.assertRaises(guard.GuardError):
            guard.pick_artifact([fork], 15, None)  # --run-id checks it too
        unknown = artifact(8, "linux-gpu-tests-1", 16, "master", "2026-12-09T00:00:00Z",
                           head_repo=None)
        with self.assertRaises(guard.GuardError):
            guard.pick_artifact([unknown], 16, None)  # fail closed

    def test_nothing_suitable(self):
        with self.assertRaises(guard.GuardError):
            guard.pick_artifact(self.LISTING, 13, None)  # expired
        with self.assertRaises(guard.GuardError):
            guard.pick_artifact(self.LISTING, 12, None)  # not a test bundle


def ci_run(run_id=11, head=REPO_ID, repo=REPO_ID, event="pull_request", branch="feat/x",
           path=".github/workflows/ci.yml"):
    return {"id": run_id, "event": event, "head_branch": branch, "path": path,
            "head_repository": {"id": head}, "repository": {"id": repo}}


PR_JOBS = [{"name": "Changes", "conclusion": "success"},
           {"name": "Linux build + tests", "conclusion": "success"},
           {"name": "Linux tests (CPU + GPU on lavapipe, validation layer)",
            "conclusion": "skipped"}]
FULL_JOBS = [{"name": "Linux build (game for the screenshots)", "conclusion": "success"},
             {"name": "Linux tests (CPU + GPU on lavapipe, validation layer)",
              "conclusion": "success"}]


class Provenance(unittest.TestCase):
    ART = artifact(3, "linux-gpu-tests-1", 11, "feat/x", "2026-12-02T01:00:00Z")

    def test_accepts_this_repositorys_ci_runs(self):
        guard.check_run_provenance(ci_run(), PR_JOBS, self.ART)
        guard.check_run_provenance(ci_run(event="merge_group"), FULL_JOBS, self.ART)
        guard.check_run_provenance(ci_run(event="push", branch="master"), FULL_JOBS, self.ART)

    def test_refuses_forks_and_foreign_repositories(self):
        for run in (ci_run(head=999), ci_run(repo=999), ci_run(head=None)):
            with self.assertRaises(guard.GuardError, msg=run):
                guard.check_run_provenance(run, PR_JOBS, self.ART)

    def test_refuses_failed_or_cancelled_builds(self):
        for conclusion in ("failure", "cancelled", None):
            jobs = [dict(PR_JOBS[1], conclusion=conclusion)]
            with self.assertRaises(guard.GuardError, msg=conclusion):
                guard.check_run_provenance(ci_run(), jobs, self.ART)
        # Full tier: linux-tests packs; its failure counts even if linux-build passed.
        failed_tests = [FULL_JOBS[0], dict(FULL_JOBS[1], conclusion="failure")]
        with self.assertRaises(guard.GuardError):
            guard.check_run_provenance(ci_run(event="merge_group"), failed_tests, self.ART)
        with self.assertRaises(guard.GuardError):
            guard.check_run_provenance(ci_run(), [], self.ART)

    def test_refuses_untrusted_events_workflows_and_artifacts(self):
        for run in (ci_run(event="pull_request_target"), ci_run(event="workflow_dispatch"),
                    ci_run(event="push", branch="feat/x"), ci_run(path=".github/workflows/x.yml")):
            with self.assertRaises(guard.GuardError, msg=run):
                guard.check_run_provenance(run, PR_JOBS, self.ART)
        with self.assertRaises(guard.GuardError):
            guard.check_run_provenance(ci_run(run_id=12), PR_JOBS, self.ART)  # other run's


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
