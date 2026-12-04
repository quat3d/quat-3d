#!/usr/bin/env python3
"""Tests of tools/modal/frame_sequence.py and suite_remote's sequence mode
(#455's wind video): one scene rendered headless as a frame range, encoded
in the container, returned as an MP4 and a strip.

The container side runs locally where it can: the scene environment
(sequence_env) and the encode on fake frames (encode_sequence, with this
machine's ffmpeg; skipped without it). The client runs end to end with the
real cost guard (gpu_tests.preflight); only Modal itself is faked (billing,
`modal app list`, the launch). No network.
"""

import contextlib
import datetime as dt
import io
import os
import pathlib
import shutil
import sys
import tempfile
import types
import unittest
from decimal import Decimal
from unittest import mock

MODAL_DIR = pathlib.Path(__file__).resolve().parents[2] / "tools" / "modal"
sys.path.insert(0, str(MODAL_DIR))
import frame_sequence  # noqa: E402
import gpu_guard as guard  # noqa: E402
import gpu_tests  # noqa: E402
import suite_remote  # noqa: E402

UTC = dt.timezone.utc
ROW = ("mountain-forest|30||0|--near-white 0.35|QUAT_NO_UI=1 QUAT_DEMO=mountain "
       "QUAT_MAX_FRAMES=30||Mountain + forest")


def ppm(width: int, height: int, shade: int) -> bytes:
    return f"P6\n{width} {height}\n255\n".encode() + bytes([shade, 255 - shade, 64]) * (
        width * height)


class SequenceEnv(unittest.TestCase):
    def test_the_row_then_headless_fixed_step_and_range(self):
        env = suite_remote.sequence_env(ROW, "/r/sequence", 30, 209, 30)
        self.assertEqual(env["QUAT_DEMO"], "mountain")
        self.assertEqual(env["QUAT_NO_UI"], "1")
        self.assertEqual(env["QUAT_HEADLESS"], "1")
        self.assertEqual(env["QUAT_SCREENSHOT_SEQUENCE"], "30:209")
        self.assertEqual(env["QUAT_SCREENSHOT"], "/r/sequence/frame_%05d.ppm")
        self.assertAlmostEqual(float(env["QUAT_FIXED_DT"]), 1 / 30, places=6)
        # The range bounds the run; a row's own frame count would contradict it.
        self.assertNotIn("QUAT_MAX_FRAMES", env)
        self.assertNotIn("QUAT_WINDOW_SIZE", env)
        self.assertEqual(suite_remote.sequence_env(ROW, "/r/s", 0, 9, 60, "640x360")
                         ["QUAT_WINDOW_SIZE"], "640x360")

    def test_out_placeholder_is_the_frames_directory(self):
        row = "gi-room-off|30||0||QUAT_SCENE=@OUT@/gi_room_off.json||GI off"
        env = suite_remote.sequence_env(row, "/r/sequence", 0, 1, 30)
        self.assertEqual(env["QUAT_SCENE"], "/r/sequence/gi_room_off.json")

    def test_rows_it_cannot_run_are_refused(self):
        bad = {
            "editor": "editor-inspector|30||1||QUAT_NO_UI=0||Editor",
            "not QUAT_": "x|30||0||LD_PRELOAD=/evil.so||x",
            "no value": "x|30||0||QUAT_NO_UI||x",
            "short": "x|30",
        }
        for why, row in bad.items():
            with self.assertRaises(ValueError, msg=why):
                suite_remote.sequence_env(row, "/r", 0, 1, 30)
        for first, last, fps in [(5, 4, 30), (-1, 3, 30), (0, 3600, 30), (0, 9, 0),
                                 (0, 9, 121)]:
            with self.assertRaises(ValueError, msg=(first, last, fps)):
                suite_remote.sequence_env(ROW, "/r", first, last, fps)


@unittest.skipUnless(shutil.which("ffmpeg"), "ffmpeg is not installed")
class EncodeSequence(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.dir = pathlib.Path(self.tmp.name)
        self.frames = self.dir / "sequence"
        self.frames.mkdir()

    def tearDown(self):
        self.tmp.cleanup()

    def write_frames(self, first, last, skip=()):
        for k in range(first, last + 1):
            if k not in skip:
                (self.frames / (suite_remote.SEQUENCE_PATTERN % k)).write_bytes(
                    ppm(64, 36, (k * 7) % 256))

    def test_frames_become_an_mp4_and_a_four_frame_strip(self):
        self.write_frames(30, 59)
        out = suite_remote.encode_sequence(str(self.frames), 30, 59, 30, str(self.dir), 60)
        self.assertNotIn("error", out)
        self.assertEqual((out["frames_expected"], out["frames_written"]), (30, 30))
        self.assertEqual(out["mp4"][4:8], b"ftyp")
        self.assertEqual(out["strip_png"][:8], b"\x89PNG\r\n\x1a\n")
        width = int.from_bytes(out["strip_png"][16:20], "big")
        self.assertEqual(width, 1920)
        self.assertEqual(out["strip_frames"], [30, 40, 49, 59])

    def test_a_missing_frame_returns_no_video(self):
        self.write_frames(0, 9, skip={4})
        out = suite_remote.encode_sequence(str(self.frames), 0, 9, 30, str(self.dir), 60)
        self.assertIn("1 of 10 frames missing", out["error"])
        self.assertNotIn("mp4", out)
        self.assertFalse((self.dir / "sequence.mp4").exists())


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


class Cli(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.dir = pathlib.Path(self.tmp.name)
        self.bundle = self.dir / "shots-bundle.tar"
        self.bundle.write_bytes(b"x")
        self.out = self.dir / "video"
        self.launches = []
        self.today = dt.datetime.now(UTC).replace(hour=0, minute=0, second=0, microsecond=0)

    def tearDown(self):
        self.tmp.cleanup()

    def argv(self, *extra):
        return ["--bundle", str(self.bundle), "--scene", "mountain-forest", "--range",
                "30:209", "--fps", "30", "--out", str(self.out), *extra]

    def run_cli(self, argv, launch=None, spent_today=Decimal("0.05")):
        rows = [{"object_id": "ap-t", "interval_start": self.today, "cost": spent_today}]

        def fake_launch(args, bundle, checked, *call):
            self.launches.append((args.timeout, call))
            checked.app_id = "ap-mine"
            if isinstance(launch, BaseException):
                raise launch
            return launch

        err = io.StringIO()
        with contextlib.ExitStack() as stack:
            stack.enter_context(mock.patch.dict(os.environ, {"MODAL_TOKEN_ID": "ak-x",
                                                             "MODAL_TOKEN_SECRET": "as-y"}))
            stack.enter_context(mock.patch.dict(sys.modules, {"modal": fake_modal(rows)}))
            stack.enter_context(mock.patch.object(gpu_tests, "list_apps", lambda: []))
            stack.enter_context(mock.patch.object(gpu_tests, "app_still_running",
                                                  lambda app_id: None))
            stack.enter_context(mock.patch.object(gpu_tests, "launch_sequence", fake_launch))
            stack.enter_context(contextlib.redirect_stdout(io.StringIO()))
            stack.enter_context(contextlib.redirect_stderr(err))
            code = frame_sequence.main(argv)
        return code, err.getvalue()

    def ok_result(self, **over):
        r = {"scene": "mountain-forest", "range": "30:209", "fps": 30, "returncode": 0,
             "timed_out": False, "log_tail": "[screenshot] wrote 180 frames (0 failed)",
             "render_seconds": 41.0, "container_seconds": 63.0, "frames_expected": 180,
             "frames_written": 180, "mp4": b"\0\0\0\x18ftypisom", "strip_png": b"\x89PNG..",
             "strip_frames": [30, 90, 149, 209]}
        r.update(over)
        return r

    def test_a_complete_run_writes_the_video_and_strip(self):
        code, _ = self.run_cli(self.argv(), launch=self.ok_result())
        self.assertEqual(code, 0)
        self.assertEqual(self.launches, [(360, ("mountain-forest", 30, 209, 30, ""))])
        self.assertEqual((self.out / "sequence.mp4").read_bytes()[4:8], b"ftyp")
        self.assertTrue((self.out / "strip.png").is_file())
        record = (self.out / "sequence.json").read_text()
        self.assertIn('"frames_written": 180', record)
        self.assertNotIn("ftyp", record)

    def test_an_incomplete_run_fails_and_says_why(self):
        cases = {"timed out": self.ok_result(timed_out=True, returncode=None),
                 "exited 1": self.ok_result(returncode=1),
                 "frames missing": self.ok_result(error="3 of 180 frames missing", mp4=b"")}
        for why, result in cases.items():
            self.launches.clear()
            code, err = self.run_cli(self.argv(), launch=result)
            self.assertEqual(code, 1, why)
            self.assertIn(why, err)

    def test_refusals_and_modal_failures_write_nothing(self):
        for launch, why in [(gpu_tests.NotAdmitted("refused: 3 runs ahead"), "3 runs ahead"),
                            (RuntimeError("image build failed"), "RuntimeError")]:
            code, err = self.run_cli(self.argv(), launch=launch)
            self.assertEqual(code, 2)
            self.assertIn(why, err)
            self.assertFalse(self.out.exists())

    def test_a_modal_error_message_never_reaches_the_log(self):
        # SDK messages can quote the credentials; only the exception type is printed.
        code, err = self.run_cli(self.argv(),
                                 launch=ConnectionError("auth as-y for ak-x rejected"))
        self.assertEqual(code, 2)
        self.assertIn("ConnectionError", err)
        for leaked in ("as-y", "ak-x", "rejected"):
            self.assertNotIn(leaked, err)

    def test_the_cost_guard_refuses_before_any_launch(self):
        code, err = self.run_cli(self.argv(), launch=self.ok_result(),
                                 spent_today=Decimal("3"))
        self.assertEqual(code, 2)
        self.assertIn("pacing bucket", err)
        self.assertEqual(self.launches, [])

    def test_dry_run_prices_without_launching(self):
        code, _ = self.run_cli(self.argv("--dry-run"), launch=self.ok_result())
        self.assertEqual(code, 0)
        self.assertEqual(self.launches, [])

    def test_bad_arguments_are_refused(self):
        base = ["--bundle", str(self.bundle), "--out", str(self.out)]
        for bad in (["--scene", "Bad Name", "--range", "0:9"],
                    ["--scene", "x", "--range", "9:1"],
                    ["--scene", "x", "--range", "0:3600"],
                    ["--scene", "x", "--range", "0-9"],
                    ["--scene", "x", "--range", "0:9", "--fps", "0"],
                    ["--scene", "x", "--range", "0:9", "--window-size", "big"],
                    ["--scene", "x", "--range", "0:9", "--timeout", "5"]):
            with self.assertRaises(guard.GuardError, msg=bad):
                frame_sequence.parse_sequence_args(base + bad)
        with self.assertRaises(guard.GuardError):
            frame_sequence.parse_sequence_args(["--scene", "x", "--range", "0:9", "--out",
                                                str(self.out), "--bundle",
                                                str(self.dir / "missing.tar")])


class LaunchPath(unittest.TestCase):
    def test_sequences_use_the_one_admitted_launch_path(self):
        calls = []
        args = types.SimpleNamespace(timeout=360, assets_from="/checkout")
        with mock.patch.object(gpu_tests, "_run_remote",
                               lambda *a, **kw: calls.append((a, kw)) or {}):
            gpu_tests.launch_sequence(args, pathlib.Path("b.tar"), "checked", "s", 1, 2, 30,
                                      "640x360")
        (a, kw), = calls
        self.assertIs(a[3], suite_remote.run_sequence)
        self.assertEqual(a[4:], (360, "s", 1, 2, 30, "640x360"))
        self.assertEqual(kw, {"assets_from": pathlib.Path("/checkout"), "video": True})

    def test_only_sequence_images_get_ffmpeg(self):
        class Image:
            def __init__(self):
                self.commands = []

            def __getattr__(self, name):
                def step(*a, **_kw):
                    if name == "run_commands":
                        self.commands.extend(a)
                    return self
                return step

        for video in (False, True):
            image = Image()
            fake = types.SimpleNamespace(Image=types.SimpleNamespace(
                from_registry=lambda *_a, **_kw: image))
            with mock.patch.dict(sys.modules, {"modal": fake}):
                gpu_tests._image(pathlib.Path("b.tar"), None, video)
            self.assertEqual(any("ffmpeg" in c for c in image.commands), video)

    def test_the_container_dispatches_run_sequence(self):
        with mock.patch.object(suite_remote, "run_sequence", lambda *a: {"ok": list(a)}):
            items = list(suite_remote.stream("run_sequence", 360, "s", 0, 1, 30, ""))
        self.assertEqual(suite_remote.decode_result(items)["ok"], [360, "s", 0, 1, 30, ""])


if __name__ == "__main__":
    unittest.main()
