#!/usr/bin/env python3
"""Tests for scripts/check_capture.py's night and dusk guards (#166), the
mountain-forest snow-cap guard (#156) and its results-table check (a crashed
or missing capture fails CI).

The frames are synthetic, built to match the statistics of the CI renders
the owner reported broken, so the guards are calibrated against the frames
they exist to reject:
  - night 6dfeb146: ground exact black (mean 0.00): the ambient was lost;
  - twilight 67d9876c: ground mean 183 (p90 225), washed out by lights of
    ~2.8 Mlm;
and against plausible good frames (a starlit ground a few luma above black;
a dusk ground darker than noon's ~134). ci-screenshots.sh passes the same
thresholds; keep them in sync.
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


# The mountain-forest snow-cap guard (#156): ci-screenshots.sh's CAPTURE_CHECKS
# entry. Measured on the CI renders: master ~3.5% (2.9% after #127's
# exposure) snow-white pixels in the region, the #156 regression 0.7%.
SNOW_REGION = [0.35, 0.33, 0.66, 0.52, 0.015]


def peaks(snow_share, seed=2):
    """Sky-blue top, warm rock in the peak band with `snow_share` of its
    pixels lit or shaded snow, and dark ground below."""
    rng = random.Random(seed)
    x0, y0 = int(SNOW_REGION[0] * WIDTH), int(SNOW_REGION[1] * HEIGHT)
    x1, y1 = int(SNOW_REGION[2] * WIDTH), int(SNOW_REGION[3] * HEIGHT)
    data = bytearray()
    for y in range(HEIGHT):
        for x in range(WIDTH):
            if x0 <= x < x1 and y0 <= y < y1:
                if rng.random() < snow_share:
                    px = (241, 227, 207) if rng.random() < 0.5 else (196, 196, 205)
                else:
                    px = (173, 137, 119)  # sunlit rock
            elif y < y0:
                px = (149, 179, 209)  # sky: bright but blue
            else:
                px = (60, 70, 40)
            data += bytes(px)
    return bytes(data)


class SnowCapGuard(unittest.TestCase):
    def snow(self, data):
        return check_capture.check(WIDTH, HEIGHT, data, False, near_white=SNOW_REGION)

    def test_accepts_master_like_snow_caps(self):
        self.assertIsNone(self.snow(peaks(0.03)))

    def test_rejects_the_bare_peaks_of_156(self):
        reason = self.snow(peaks(0.007))
        self.assertIsNotNone(reason)
        self.assertIn("snow missing", reason)

    def test_sky_is_not_snow(self):
        # A region full of bright sky-blue pixels holds no snow.
        sky = bytes((149, 179, 209)) * (WIDTH * HEIGHT)
        self.assertIsNotNone(self.snow(sky))

    def test_rejects_a_malformed_region(self):
        with self.assertRaises(Exception):
            check_capture.parse_region("0.5,0.2,0.1,0.9,0.1")  # x0 > x1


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
