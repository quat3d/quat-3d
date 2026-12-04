#!/usr/bin/env python3
"""End-to-end tests of tools/modal/ci_gpu.py (job modal-gpu) for its failure
paths (#565): an exception that quotes the Modal credentials, from the
preflight or from the launch, takes the lavapipe fallback, and its text
reaches neither stdout, the step summary nor the annotation. The reason
names only the exception type and the failure site; the redacted text goes
to the detail file. The real cost guard runs; only Modal is faked. No
network.
"""

from __future__ import annotations

import contextlib
import datetime as dt
import io
import os
import pathlib
import sys
import tempfile
import types
import unittest
from decimal import Decimal
from unittest import mock

MODAL_DIR = pathlib.Path(__file__).resolve().parents[2] / "tools" / "modal"
sys.path.insert(0, str(MODAL_DIR))
import ci_gpu  # noqa: E402
import gpu_tests  # noqa: E402

UTC = dt.timezone.utc
FAKE_ID = "ak-FAKEID123"
FAKE_SECRET = "as-FAKESECRET456"


class FakeBilling:
    def __init__(self, rows):
        self.rows = rows

    def report(self, start, end, resolution):
        return [r for r in self.rows if start <= r["interval_start"] < end]

    def rates(self):
        return {"gpu_hour_cost_l4": "0.80", "cpu_hour_cost": "0.0473",
                "mem_gib_hour_cost": "0.008"}


def fake_modal(rows):
    ws = types.SimpleNamespace(billing=FakeBilling(rows))
    return types.SimpleNamespace(Workspace=types.SimpleNamespace(from_context=lambda: ws))


class CiGpuFailures(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.dir = pathlib.Path(self.tmp.name)
        self.bundle = self.dir / "gpu-tests.tar"
        self.bundle.write_bytes(b"x")
        self.summary = self.dir / "summary.md"
        self.output = self.dir / "github_output"
        self.detail = self.dir / "detail.txt"
        self.env = {"MODAL_TOKEN_ID": FAKE_ID, "MODAL_TOKEN_SECRET": FAKE_SECRET,
                    "GITHUB_STEP_SUMMARY": str(self.summary),
                    "GITHUB_OUTPUT": str(self.output),
                    "MODAL_CI_DETAIL_FILE": str(self.detail)}
        self.launches = 0

    def tearDown(self):
        self.tmp.cleanup()

    def run_job(self, *, launch=None, list_apps=None):
        today = dt.datetime.now(UTC).replace(hour=0, minute=0, second=0, microsecond=0)
        rows = [{"object_id": "ap-t", "interval_start": today, "cost": Decimal("0.05")}]

        def fake_launch(_args, _bundle, checked):
            self.launches += 1
            checked.app_id = "ap-mine"
            raise launch

        out = io.StringIO()
        with contextlib.ExitStack() as stack:
            stack.enter_context(mock.patch.dict(os.environ, self.env))
            stack.enter_context(mock.patch.dict(sys.modules, {"modal": fake_modal(rows)}))
            stack.enter_context(mock.patch.object(gpu_tests, "list_apps",
                                                  list_apps or (lambda: [])))
            stack.enter_context(mock.patch.object(gpu_tests, "app_still_running",
                                                  lambda app_id: None))
            stack.enter_context(mock.patch.object(gpu_tests, "launch", fake_launch))
            stack.enter_context(contextlib.redirect_stdout(out))
            self.assertEqual(ci_gpu.main(["--bundle", str(self.bundle)]), 0)
        return out.getvalue(), self.summary.read_text()

    def assert_nothing_leaked(self, stdout, summary, message_words):
        annotation = [line for line in stdout.splitlines() if line.startswith("::")]
        self.assertTrue(annotation)
        for text in (stdout, summary, "\n".join(annotation)):
            for word in (FAKE_ID, FAKE_SECRET, *message_words):
                self.assertNotIn(word, text)
        self.assertIn("path=lavapipe", self.output.read_text())

    def test_a_launch_error_quoting_the_credentials(self):
        stdout, summary = self.run_job(
            launch=ConnectionError(f"token {FAKE_ID}:{FAKE_SECRET} was refused"))
        self.assertEqual(self.launches, 1)
        self.assert_nothing_leaked(stdout, summary, ["was refused"])
        self.assertIn("Modal run failed: ConnectionError (Modal failed after admission", summary)
        self.assertIn(f"the failure's full text is in {self.detail}", stdout)
        self.assertEqual(self.detail.read_text(), "ConnectionError: token "
                         "<MODAL_TOKEN_ID>:<MODAL_TOKEN_SECRET> was refused\n")

    def test_a_preflight_error_quoting_the_credentials(self):
        def leaky_list():
            raise ValueError(f"unexpected header {FAKE_SECRET}")
        stdout, summary = self.run_job(list_apps=leaky_list)
        self.assertEqual(self.launches, 0)
        self.assert_nothing_leaked(stdout, summary, ["unexpected header"])
        self.assertIn("guard or billing error: ValueError (the cost guard could not read", summary)
        self.assertIn("unexpected header <MODAL_TOKEN_SECRET>", self.detail.read_text())


if __name__ == "__main__":
    unittest.main()
