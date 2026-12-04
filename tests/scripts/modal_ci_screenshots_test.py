#!/usr/bin/env python3
"""End-to-end tests of tools/modal/ci_screenshots.py, CI's screenshot jobs on
a Modal GPU (ROADMAP S11.5 phase B): which `path` (modal-screenshots) or
`granted` (modal-admission) it writes to $GITHUB_OUTPUT for each outcome.

The real cost guard runs (gpu_tests.preflight and admission.decide: the
monthly budget, the pacing bucket, the live runs); only Modal itself is
faked: the billing report and rates (a fake `modal.Workspace`),
`modal app list` and the launch. `path=modal` (the lavapipe shards do not run
under MODAL_SCREENSHOTS=replace) needs a run that finished with a row for
every expected scene, each ok, and identical determinism renders; a budget
cap, a refused admission, a Modal error, a timeout, a partial run, a failed
scene or a differing second render each write `path=lavapipe`, launch
nothing past a refusal, and exit 0. No network.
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
SCENES = "noon night"  # ci-screenshots.sh --list with SCENES: these two, in order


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


def shots_result(rows, timed_out=False, returncode=0, determinism=None):
    buf = io.BytesIO()
    with tarfile.open(fileobj=buf, mode="w:gz") as tf:
        data = "".join("\t".join(r) + "\n" for r in rows).encode()
        info = tarfile.TarInfo("screenshots/results.tsv")
        info.size = len(data)
        tf.addfile(info, io.BytesIO(data))
    return {"output_tar_gz": buf.getvalue(), "log_tail": "", "unpack_seconds": 1.0,
            "render_seconds": 169.0, "container_seconds": 171.0, "timed_out": timed_out,
            "returncode": None if timed_out else returncode,
            "determinism": determinism or {}}


OK_ROWS = [["noon", "ok", "12"], ["night", "ok", "14"]]
IDENTICAL = "compare_ppm: identical (1280x720)"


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
                launch=None, env=None, bundle=True, apps=(), extra=(), argv=None):
        rows = [{"object_id": "ap-t", "interval_start": self.today, "cost": spent_today}]
        if self.today.day > 1:
            rows.append({"object_id": "ap-y", "interval_start": self.today - dt.timedelta(days=1),
                         "cost": spent_before})

        def counted_launch(_args, _bundle, checked):
            self.launches += 1
            checked.app_id = "ap-mine"
            if isinstance(launch, BaseException):
                raise launch
            return launch

        if argv is None:
            argv = ["--bundle", str(self.bundle if bundle else self.dir / "missing.tar"),
                    "--screenshots", str(self.dir / "shots"), "--scenes", SCENES, *extra]
        with contextlib.ExitStack() as stack:
            stack.enter_context(mock.patch.dict(os.environ, env or self.env, clear=False))
            if env is not None:
                for k in ("MODAL_TOKEN_ID", "MODAL_TOKEN_SECRET"):
                    if k not in env:
                        stack.enter_context(mock.patch.dict(os.environ, {k: ""}))
            stack.enter_context(mock.patch.dict(sys.modules, {"modal": fake_modal(rows)}))
            stack.enter_context(mock.patch.object(gpu_tests, "list_apps", lambda: list(apps)))
            stack.enter_context(mock.patch.object(gpu_tests, "app_still_running",
                                                  lambda app_id: None))
            stack.enter_context(mock.patch.object(gpu_tests, "launch_screenshots",
                                                  counted_launch))
            self.stdout = io.StringIO()
            stack.enter_context(contextlib.redirect_stdout(self.stdout))
            self.assertEqual(ci_screenshots.main(argv), 0)
        return self.out.read_text().strip(), self.summary.read_text()

    def again(self):
        self.launches = 0
        if self.out.exists():
            self.out.unlink()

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

    def test_pacing_bucket_empty_falls_back_without_a_launch(self):
        path, summary = self.run_job(spent_today=Decimal("3"), launch=shots_result(OK_ROWS))
        self.assertEqual(path, "path=lavapipe")
        self.assertEqual(self.launches, 0)
        self.assertIn("pacing bucket", summary)

    def test_too_many_live_runs_fall_back_without_a_launch(self):
        live = [{"app_id": f"ap-{i}", "description": "quat-gpu-tests-l4-t300",
                 "state": "ephemeral", "created_at": dt.datetime.now(UTC).isoformat(),
                 "stopped_at": None} for i in range(3)]
        path, summary = self.run_job(launch=shots_result(OK_ROWS), apps=live)
        self.assertEqual(path, "path=lavapipe")
        self.assertEqual(self.launches, 0)

    def test_refused_once_its_app_existed_falls_back(self):
        path, summary = self.run_job(launch=gpu_tests.NotAdmitted("refused: 3 runs ahead"))
        self.assertEqual(path, "path=lavapipe")
        self.assertIn("refused: 3 runs ahead", summary)

    def test_modal_error_falls_back(self):
        path, summary = self.run_job(launch=RuntimeError("image build failed"))
        self.assertEqual(path, "path=lavapipe")
        self.assertIn("Modal run failed: RuntimeError (Modal failed after admission", summary)
        self.assertNotIn("image build failed", summary)

    def test_credentials_in_an_error_reach_neither_log_summary_nor_annotation(self):
        # Fake credentials quoted by a failing launch and by a failing preflight.
        detail = self.dir / "detail.txt"
        env = dict(self.env, MODAL_TOKEN_ID="ak-FAKEID123", MODAL_TOKEN_SECRET="as-FAKESECRET456",
                   MODAL_CI_DETAIL_FILE=str(detail))
        leak = RuntimeError("auth ak-FAKEID123/as-FAKESECRET456 rejected")
        path, summary = self.run_job(launch=leak, env=env)
        self.assertEqual(path, "path=lavapipe")
        stdout = self.stdout.getvalue()
        self.assertIn("::notice title=Screenshots on GPU::lavapipe shards: Modal run failed: "
                      "RuntimeError", stdout)
        for text in (stdout, summary):
            for secret in ("ak-FAKEID123", "as-FAKESECRET456", "rejected"):
                self.assertNotIn(secret, text)
        self.assertIn("<MODAL_TOKEN_ID>/<MODAL_TOKEN_SECRET> rejected", detail.read_text())

        self.again()
        detail.unlink()
        with mock.patch.object(gpu_tests, "list_apps",
                               side_effect=ValueError("bad row for as-FAKESECRET456")):
            with mock.patch.dict(os.environ, env):
                self.stdout = io.StringIO()
                with contextlib.redirect_stdout(self.stdout), \
                        mock.patch.dict(sys.modules, {"modal": fake_modal([])}):
                    self.assertEqual(ci_screenshots.main(["--admission-only"]), 0)
        stdout = self.stdout.getvalue()
        self.assertIn("granted: false (guard or billing error: ValueError", stdout)
        for text in (stdout, self.summary.read_text()):
            self.assertNotIn("as-FAKESECRET456", text)
            self.assertNotIn("bad row", text)
        self.assertIn("bad row for <MODAL_TOKEN_SECRET>", detail.read_text())

    def test_timeout_failed_scene_or_no_rows_fall_back(self):
        for result in (shots_result(OK_ROWS, timed_out=True),
                       shots_result(OK_ROWS[:1] + [["night", "timeout", "300"]]),
                       shots_result([]),
                       {"error": "bundle has no manifest"}):
            self.again()
            path, _ = self.run_job(launch=result)
            self.assertEqual(path, "path=lavapipe")

    def test_a_partial_run_falls_back(self):
        # Review of #407: rows that stop early (an OOM kill) or a non-zero
        # exit must not pass as the GPU's screenshots.
        cases = {"exited 137": shots_result(OK_ROWS, returncode=137),
                 "missing: night": shots_result(OK_ROWS[:1]),
                 "unexpected or repeated: vista": shots_result(OK_ROWS + [["vista", "ok", "9"]]),
                 "repeats": shots_result(OK_ROWS + [OK_ROWS[0]])}
        for why, result in cases.items():
            self.again()
            path, summary = self.run_job(launch=result)
            self.assertEqual(path, "path=lavapipe", why)
            self.assertIn(why, summary)

    def test_a_differing_second_render_falls_back(self):
        # Review C3: the determinism check (#128) on the GPU.
        path, _ = self.run_job(launch=shots_result(OK_ROWS, determinism={"noon": IDENTICAL}),
                               extra=["--determinism", "noon"])
        self.assertEqual(path, "path=modal")
        for verdict in ("differs: compare_ppm: 12 pixels differ",
                        "missing: no capture in one of the two renders"):
            self.again()
            path, summary = self.run_job(
                launch=shots_result(OK_ROWS, determinism={"noon": verdict}),
                extra=["--determinism", "noon"])
            self.assertEqual(path, "path=lavapipe", verdict)
            self.assertIn("second render differs", summary)

    def test_missing_credentials_or_bundle_fall_back_without_a_launch(self):
        path, _ = self.run_job(env={"GITHUB_OUTPUT": str(self.out),
                                    "GITHUB_STEP_SUMMARY": str(self.summary)},
                               launch=shots_result(OK_ROWS))
        self.assertEqual(path, "path=lavapipe")
        self.again()
        path, _ = self.run_job(bundle=False, launch=shots_result(OK_ROWS))
        self.assertEqual(path, "path=lavapipe")
        self.assertEqual(self.launches, 0)

    def test_admission_only_grants_or_refuses_without_launching(self):
        # Review C2: the precheck job, right after `changes`.
        granted, summary = self.run_job(argv=["--admission-only"])
        self.assertEqual(granted, "granted=true")
        self.assertIn("Granted", summary)
        self.again()
        refused, summary = self.run_job(argv=["--admission-only"], spent_today=Decimal("3"))
        self.assertEqual(refused, "granted=false")
        self.assertIn("pacing bucket", summary)
        self.again()
        refused, _ = self.run_job(argv=["--admission-only"],
                                  env={"GITHUB_OUTPUT": str(self.out),
                                       "GITHUB_STEP_SUMMARY": str(self.summary)})
        self.assertEqual(refused, "granted=false")
        self.assertEqual(self.launches, 0)


if __name__ == "__main__":
    unittest.main()
