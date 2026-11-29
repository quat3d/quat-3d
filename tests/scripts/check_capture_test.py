#!/usr/bin/env python3
"""Tests for scripts/check_capture.py's night and dusk guards (#166) and its
horizon-band guard (#222) and its results-table check (a crashed or missing
capture fails CI).

The frames are synthetic, built to match the statistics of the CI renders
the owner reported broken, so the guards are calibrated against the frames
they exist to reject:
  - night 6dfeb146: ground exact black (mean 0.00): the ambient was lost;
  - twilight 67d9876c: ground mean 183 (p90 225), washed out by lights of
    ~2.8 Mlm;
and against plausible good frames (a starlit ground a few luma above black;
a dusk ground darker than noon's ~134). The horizon frames follow the
column profiles of vista-haze-sunset: f30f580c's flat near-white fog band
(the sky ~176 rising to ~239 over the 8 rows above the land, step 55.5 on
the CI frame) against the smooth physical brightening of the sky toward the
horizon from 2.8 km (cc3cc7ed 16.6, the fixed render 26.4, the same sky
without fog 25.5). ci-screenshots.sh passes the same thresholds; keep them
in sync.
"""

import os
import random
import sys
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..",
                                "scripts"))
import check_capture  # noqa: E402

WIDTH, HEIGHT = 640, 360
NIGHT_MIN_GROUND = 2.0      # ci-screenshots.sh night) --min-ground-luma
TWILIGHT_MAX_GROUND = 120.0  # ci-screenshots.sh twilight) --max-ground-luma
HORIZON_MAX_STEP = 40.0      # ci-screenshots.sh vista-haze-*) --max-horizon-step


def frame(sky, ground, spread, seed=1):
    """RGB bytes: grey sky over the top 55 % of the rows, a noisy grey ground
    of mean `ground` (+- spread) below, like an outdoor row."""
    rng = random.Random(seed)
    data = bytearray()
    for y in range(HEIGHT):
        for _ in range(WIDTH):
            if y < HEIGHT * 0.55:
                v = sky + rng.randint(-2, 2)
            else:
                v = ground + rng.uniform(-spread, spread)
            v = int(round(min(max(v, 0), 255)))
            data += bytes((v, v, v))
    return bytes(data)


def horizon_frame(profile, edge=0.49, seed=2):
    """RGB bytes: a sky whose luma at row y is profile(y / edge_row) above
    the land's far edge (row `edge` x height), a darker noisy land below."""
    rng = random.Random(seed)
    edge_row = int(HEIGHT * edge)
    data = bytearray()
    for y in range(HEIGHT):
        for _ in range(WIDTH):
            if y < edge_row:
                v = profile(y / edge_row) + rng.uniform(-1.5, 1.5)
            else:
                v = 150 + rng.uniform(-8, 8)
            v = int(round(min(max(v, 0), 255)))
            data += bytes((v, v, v))
    return bytes(data)


def physical_sky(f):
    # ~175 high up, brightening by ~25 toward the horizon over the last third.
    return 175 + 25 * max(0.0, (f - 0.66) / 0.34) ** 1.5


def fog_band_sky(f):
    # The same sky with f30f580c's band: +60 over the last ~7 % of the rows.
    return physical_sky(f) + (60 if f > 0.93 else 0)


def horizon(data):
    return check_capture.check(WIDTH, HEIGHT, data, False, max_horizon_step=HORIZON_MAX_STEP)


def night(data):
    return check_capture.check(WIDTH, HEIGHT, data, False, min_ground_luma=NIGHT_MIN_GROUND)


def twilight(data):
    return check_capture.check(WIDTH, HEIGHT, data, False, max_ground_luma=TWILIGHT_MAX_GROUND,
                               max_clipped=0.02)


class NightGuard(unittest.TestCase):
    def test_rejects_the_black_ground_of_6dfeb146(self):
        self.assertIsNotNone(night(frame(sky=12, ground=0, spread=0)))

    def test_rejects_a_ground_barely_above_black(self):
        self.assertIsNotNone(night(frame(sky=30, ground=1.2, spread=1)))

    def test_accepts_a_starlit_ground(self):
        # 67d9876c's night: sky ~36, ground mean 2.5 (p90 4.9).
        self.assertIsNone(night(frame(sky=36, ground=2.6, spread=2.4)))


class TwilightGuard(unittest.TestCase):
    def test_rejects_the_washed_out_ground_of_67d9876c(self):
        reason = twilight(frame(sky=40, ground=183, spread=40))
        self.assertIsNotNone(reason)
        self.assertIn("washed out", reason)

    def test_accepts_a_dusk_ground_darker_than_noon(self):
        self.assertIsNone(twilight(frame(sky=60, ground=70, spread=30)))


class HorizonGuard(unittest.TestCase):
    def test_rejects_the_fog_band_of_f30f580c(self):
        reason = horizon(horizon_frame(fog_band_sky))
        self.assertIsNotNone(reason)
        self.assertIn("horizon", reason)

    def test_accepts_a_sky_brightening_toward_the_horizon(self):
        self.assertIsNone(horizon(horizon_frame(physical_sky)))

    def test_accepts_a_uniform_sky(self):
        self.assertIsNone(horizon(horizon_frame(lambda f: 190)))


class ResultsTable(unittest.TestCase):
    OK = "showcase\tok\t41\tShowcase scene, no UI\n"

    def test_accepts_ok_and_unfetched_asset_skips(self):
        lines = [self.OK, "cinematic\tskipped (assets not fetched)\t0\tCinematic\n"]
        self.assertEqual(check_capture.check_results(lines, ["showcase", "cinematic"]), [])

    def test_rejects_a_crashed_scene(self):
        # PR #169 run 46231221277: a rejected scene-JSON key, exit 1 at load.
        lines = [self.OK, "season-spring\tcrashed (exit 1)\t3\tSeasons\n"]
        self.assertEqual(check_capture.check_results(lines),
                         ["season-spring: crashed (exit 1)"])

    def test_rejects_timeouts_missing_images_and_bad_captures(self):
        for status in ("timed out", "no image", "no image (PPM conversion failed)",
                       "bad capture: exact-black rectangle"):
            failures = check_capture.check_results([self.OK, f"night\t{status}\t9\tNight\n"])
            self.assertEqual(failures, [f"night: {status}"])

    def test_rejects_an_expected_scene_without_a_row(self):
        failures = check_capture.check_results([self.OK], ["showcase", "physics"])
        self.assertEqual(len(failures), 1)
        self.assertIn("physics", failures[0])

    def test_rejects_an_empty_table_and_malformed_rows(self):
        self.assertEqual(check_capture.check_results([]), ["no capture results"])
        self.assertEqual(len(check_capture.check_results(["garbage\n"])), 2)


if __name__ == "__main__":
    unittest.main()
