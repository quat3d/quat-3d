#!/usr/bin/env python3
"""End-to-end tests of tools/modal/ci_screenshots.py, CI's screenshot job on
a Modal GPU (ROADMAP S11.5 phase B): which `path` it writes to
$GITHUB_OUTPUT for each outcome.

The real cost guard runs (gpu_tests.preflight with its ledger, the monthly
budget and the daily pacing cap); only Modal itself is faked: the billing
report and rates (a fake `modal.Workspace`), `modal app list` and the launch.
`path=modal` (the lavapipe shards do not run under MODAL_SCREENSHOTS=replace)
needs a finished run with every scene ok; a budget cap, a Modal error, a
launch that never started, a timeout or a failed scene each write
`path=lavapipe`, launch nothing past a refusal, and exit 0. No network.
"""

import contextlib
import datetime as dt
import io
import os
import pathlib
import sys
import tarfile
import tempfile
import types
import unittest
from decimal import Decimal
from unittest import mock

MODAL_DIR = pathlib.Path(__file__).resolve().parents[2] / "tools" / "modal"
sys.path.insert(0, str(MODAL_DIR))
import ci_screenshots  # noqa: E402
import gpu_tests  # noqa: E402

UTC = dt.timezone.utc


class FakeBilling:
    def __init__(self, rows):
        self.rows = rows

    def report(self, start, end, resolution):
        assert resolution == "d"
        return [r for r in self.rows if start <= r["interval_start"] < end]

    def rates(self):
        return {"gpu_hour_cost_l4": "0.80", "cpu_hour_cost": "0.0473",
                "mem_gib_hour_cost": "0.008"}


def fake_modal(rows):
    ws = types.SimpleNamespace(billing=FakeBilling(rows))
    return types.SimpleNamespace(Workspace=types.SimpleNamespace(from_context=lambda: ws))


def shots_result(rows, timed_out=False):
    buf = io.BytesIO()
    with tarfile.open(fileobj=buf, mode="w:gz") as tf:
        data = "".join("\t".join(r) + "\n" for r in rows).encode()
        info = tarfile.TarInfo("screenshots/results.tsv")
        info.size = len(data)
        tf.addfile(info, io.BytesIO(data))
    return {"output_tar_gz": buf.getvalue(), "log_tail": "", "unpack_seconds": 1.0,
            "render_seconds": 169.0, "container_seconds": 171.0, "timed_out": timed_out}


OK_ROWS = [["noon", "ok", "12"], ["night", "ok", "14"]]


class CiScreenshots(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.dir = pathlib.Path(self.tmp.name)
        self.bundle = self.dir / "shots-bundle.tar"
        self.bundle.write_bytes(b"x")
        self.out = self.dir / "github_output"
        self.summary = self.dir / "summary.md"
        self.launches = 0
        self.today = dt.datetime.now(UTC).replace(hour=0, minute=0, second=0, microsecond=0)
        self.env = {"MODAL_TOKEN_ID": "ak-x", "MODAL_TOKEN_SECRET": "as-y",
                    "GITHUB_OUTPUT": str(self.out), "GITHUB_STEP_SUMMARY": str(self.summary)}

    def tearDown(self):
        self.tmp.cleanup()

    def run_job(self, *, spent_before=Decimal("1"), spent_today=Decimal("0.05"),
                launch=None, env=None, bundle=True):
        rows = [{"interval_start": self.today, "cost": str(spent_today)}]
        if self.today.day > 1:
            rows.append({"interval_start": self.today - dt.timedelta(days=1),
                         "cost": str(spent_before)})

        def counted_launch(*a, **k):
            self.launches += 1
            if isinstance(launch, BaseException):
                raise launch
            return launch

        argv = ["--bundle", str(self.bundle if bundle else self.dir / "missing.tar"),
                "--screenshots", str(self.dir / "shots")]
        with contextlib.ExitStack() as stack:
            stack.enter_context(mock.patch.dict(os.environ, {"XDG_CACHE_HOME": str(self.dir)}))
            stack.enter_context(mock.patch.dict(os.environ, env or self.env, clear=False))
            if env is not None:
                for k in ("MODAL_TOKEN_ID", "MODAL_TOKEN_SECRET"):
                    if k not in env:
                        stack.enter_context(mock.patch.dict(os.environ, {k: ""}))
            stack.enter_context(mock.patch.dict(sys.modules, {"modal": fake_modal(rows)}))
            stack.enter_context(mock.patch.object(gpu_tests, "CACHE_DIR", self.dir / "cache"))
            stack.enter_context(mock.patch.object(gpu_tests, "list_apps", lambda: []))
            stack.enter_context(mock.patch.object(gpu_tests, "apps_still_running", lambda: []))
            stack.enter_context(mock.patch.object(gpu_tests, "launch_screenshots",
                                                  counted_launch))
            stack.enter_context(contextlib.redirect_stdout(io.StringIO()))
            self.assertEqual(ci_screenshots.main(argv), 0)
        return self.out.read_text().strip(), self.summary.read_text()

    def test_l4_ok_replaces_the_shards(self):
        path, summary = self.run_job(launch=shots_result(OK_ROWS))
        self.assertEqual(path, "path=modal")
        self.assertEqual(self.launches, 1)
        self.assertIn("The lavapipe shards do not run", summary)
        self.assertTrue((self.dir / "shots" / "screenshots" / "results.tsv").is_file())

    def test_monthly_budget_exhausted_falls_back_without_a_launch(self):
        path, summary = self.run_job(spent_before=Decimal("26"), launch=shots_result(OK_ROWS))
        self.assertEqual(path, "path=lavapipe")
        self.assertEqual(self.launches, 0)
        self.assertIn("exceeds --budget-usd", summary)

    def test_daily_pacing_cap_exhausted_falls_back_without_a_launch(self):
        path, summary = self.run_job(spent_today=Decimal("3"), launch=shots_result(OK_ROWS))
        self.assertEqual(path, "path=lavapipe")
        self.assertEqual(self.launches, 0)
        self.assertIn("pacing cap", summary)

    def test_modal_error_falls_back(self):
        path, summary = self.run_job(launch=RuntimeError("image build failed"))
        self.assertEqual(path, "path=lavapipe")
        self.assertIn("Modal run failed: RuntimeError: image build failed", summary)

    def test_launch_that_never_started_falls_back(self):
        path, _ = self.run_job(launch=gpu_tests.NotLaunched("bad bundle"))
        self.assertEqual(path, "path=lavapipe")

    def test_timeout_failed_scene_or_no_rows_fall_back(self):
        for result in (shots_result(OK_ROWS, timed_out=True),
                       shots_result(OK_ROWS[:1] + [["night", "timeout", "300"]]),
                       shots_result([]),
                       {"error": "bundle has no manifest"}):
            self.launches = 0
            path, _ = self.run_job(launch=result)
            self.assertEqual(path, "path=lavapipe")
            self.out.unlink()

    def test_missing_credentials_or_bundle_fall_back_without_a_launch(self):
        path, _ = self.run_job(env={"GITHUB_OUTPUT": str(self.out),
                                    "GITHUB_STEP_SUMMARY": str(self.summary)},
                               launch=shots_result(OK_ROWS))
        self.assertEqual(path, "path=lavapipe")
        self.out.unlink()
        path, _ = self.run_job(bundle=False, launch=shots_result(OK_ROWS))
        self.assertEqual(path, "path=lavapipe")
        self.assertEqual(self.launches, 0)


if __name__ == "__main__":
    unittest.main()
