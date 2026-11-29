#!/usr/bin/env python3
"""Tests for scripts/check_capture.py's night and dusk guards (#166).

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


if __name__ == "__main__":
    unittest.main()
