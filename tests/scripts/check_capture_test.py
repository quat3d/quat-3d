#!/usr/bin/env python3
"""Tests for scripts/check_capture.py's night and dusk guards (#166), the
mountain-forest snow-cap guard (#156), the horizon-band guard (#222) and its
results-table check (a crashed or missing capture fails CI).

The frames are synthetic, built to match the statistics of the CI renders
the owner reported broken, so the guards are calibrated against the frames
they exist to reject:
  - night 6dfeb146: ground exact black (mean 0.00): the ambient was lost;
  - twilight 67d9876c: ground mean 183 (p90 225), washed out by lights of
    ~2.8 Mlm;
  - sunset dca5a19b (#211): the frame brighter than noon (145.6 vs 141.5);
  - twilight 928f4a23 (#214's first head): a 10 800 cd/m² sign flooding the
    frame with glare (63 % of the glow box at luma >= 200; master's lightbox
    glows with halo 1.18 over 26 %);
  - cinematic 928f4a23 (#214's first head): crushed to mean 90.3 (master
    114.7) by a dusk curve that read the shaded forest as a sunset;
and against plausible good frames (a starlit ground a few luma above black;
a dusk ground darker than noon's ~134). The horizon frames follow the
column profiles of vista-haze-sunset: f30f580c's flat near-white fog band
(the sky ~176 rising to ~239 over the 8 rows above the land, step 55.5 on
the CI frame) against the smooth physical brightening of the sky toward the
horizon from 2.8 km (cc3cc7ed 16.6, the fixed render 26.4, the same sky
without fog 25.5). The look targets (tests/looks/<scene>.json, ROADMAP S10)
carry the same thresholds; MigratedThresholds keeps them in sync.
"""

import json
import os
import random
import sys
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..",
                                "scripts"))
import check_capture  # noqa: E402
import check_capture_order  # noqa: E402

WIDTH, HEIGHT = 640, 360
NIGHT_MIN_GROUND = 2.0      # tests/looks/night.json (was --min-ground-luma)
TWILIGHT_MAX_GROUND = 120.0  # tests/looks/twilight.json (was --max-ground-luma)
HORIZON_MAX_STEP = 40.0      # tests/looks/vista-haze-*.json (was --max-horizon-step)
TWILIGHT_GLOW_BOX = (0.156, 0.361, 0.375, 0.694)  # tests/looks/twilight.json lamp (was --glow-box)
TWILIGHT_MIN_PEAK = 245.0  # ...--min-glow-peak
TWILIGHT_MIN_HALO = 1.10   # ...--min-halo
TWILIGHT_MAX_GLARE = 0.40  # ...--max-glare
CINEMATIC_MIN_MEAN = 100.0  # tests/looks/cinematic.json (was --min-mean-luma)

LOOKS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "looks")


def look(scene):
    with open(os.path.join(LOOKS, f"{scene}.json"), encoding="utf-8") as f:
        return json.load(f)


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


def cube_frame(peak, halo_gain, floor=140, flood=0, seed=2):
    """A showcase-like frame: a floor of luma `floor` with an emitter blob of
    luma `peak` at the showcase cube's place and the floor within 10 px of
    it lifted by `halo_gain` (bloom): the measured halo ratio is `halo_gain`.
    `flood` > 0 adds glare (luma 235) out to that many px from the emitter."""
    rng = random.Random(seed)
    cx, cy, r = 0.27 * WIDTH, 0.53 * HEIGHT, 0.035 * WIDTH
    data = bytearray()
    for y in range(HEIGHT):
        for x in range(WIDTH):
            # Chebyshev distance: a square emitter, so the ring check (around
            # the emitter's bounds) measures exactly `halo_gain`.
            d = max(abs(x - cx), abs(y - cy))
            if d <= r:
                v = peak - rng.uniform(0, 8)
            elif d - r < flood:
                v = 235 + rng.uniform(-3, 3)
            else:
                v = floor * (halo_gain if d - r < 10 else 1.0)
                v += rng.uniform(-3, 3)
            v = int(round(min(max(v, 0), 255)))
            data += bytes((v, v, v))
    return bytes(data)


def twilight_glow(data):
    return check_capture.check(WIDTH, HEIGHT, data, False, glow_box=TWILIGHT_GLOW_BOX,
                               min_glow_peak=TWILIGHT_MIN_PEAK, min_halo=TWILIGHT_MIN_HALO,
                               max_glare=TWILIGHT_MAX_GLARE)


class TwilightGlowGuard(unittest.TestCase):
    def test_accepts_the_glowing_lightbox_of_master(self):
        # dfcdaf61 twilight: peak 255, halo 1.18, 26 % of the box glare.
        data = cube_frame(peak=255, halo_gain=1.18, floor=170)
        share = check_capture.glare_share(WIDTH, HEIGHT, data, TWILIGHT_GLOW_BOX)
        self.assertLess(share, TWILIGHT_MAX_GLARE)
        self.assertIsNone(twilight_glow(data))

    def test_rejects_an_emitter_that_does_not_glow(self):
        self.assertIsNotNone(twilight_glow(cube_frame(peak=215, halo_gain=1.0, floor=120)))
        self.assertIn("no bloom", twilight_glow(cube_frame(peak=250, halo_gain=1.0, floor=120)))

    def test_rejects_the_glare_flood_of_928f4a23(self):
        # 928f4a23 twilight: 63 % of the box glare around a 10 800 cd/m² sign.
        data = cube_frame(peak=255, halo_gain=1.18, floor=170, flood=45)
        share = check_capture.glare_share(WIDTH, HEIGHT, data, TWILIGHT_GLOW_BOX)
        self.assertGreater(share, 0.55)
        self.assertIn("floods the frame", twilight_glow(data))


class CinematicExposureGuard(unittest.TestCase):
    def cinematic(self, data):
        return check_capture.check(WIDTH, HEIGHT, data, False, min_mean_luma=CINEMATIC_MIN_MEAN)

    def test_rejects_the_crushed_cinematic_of_928f4a23(self):
        # #214's first head: sky ~150 over a dark forest, mean 90.3.
        reason = self.cinematic(frame(sky=150, ground=21, spread=10))
        self.assertIsNotNone(reason)
        self.assertIn("underexposed", reason)

    def test_accepts_the_cinematic_of_master(self):
        # Master (16f1d593): mean 114.7.
        self.assertIsNone(self.cinematic(frame(sky=170, ground=50, spread=20)))


class DaylightBrightnessGuard(unittest.TestCase):
    # Look targets (tests/looks): master 1b5927d9 mean luma +-5 % per daylight row
    # (measured on #150's ea28cb15 renders, the same render code); the last
    # column is #214's first head 928f4a23, which darkened them 15-25 %.
    BANDS = {"mountain-forest": (125.9, 139.1, 132.5, 99.1),
             "season-spring": (131.8, 145.7, 138.7, 110.8),
             "season-summer": (125.6, 138.8, 132.2, 116.9),
             "season-autumn": (121.3, 134.1, 127.7, 108.5),
             "season-winter": (130.3, 144.0, 137.2, 117.1)}

    def test_look_targets_use_these_bands(self):
        for row, (lo, hi, _, _) in self.BANDS.items():
            band = look(row)["global"]["mean_luma"]
            self.assertEqual((band["min"], band["max"]), (lo, hi), msg=row)

    def test_bands_hold_master_and_reject_928f4a23(self):
        for row, (lo, hi, master, bad) in self.BANDS.items():
            self.assertAlmostEqual(lo, master * 0.95, delta=0.1, msg=row)
            self.assertAlmostEqual(hi, master * 1.05, delta=0.1, msg=row)
            self.assertLess(bad, lo, msg=row)  # #214's first head fails

    def test_mean_band_checks_both_sides(self):
        data = frame(sky=150, ground=120, spread=10)  # mean ~134
        mean = check_capture.mean_luma(WIDTH, HEIGHT, data)
        self.assertIsNone(check_capture.check(WIDTH, HEIGHT, data, False,
                                              min_mean_luma=mean - 5, max_mean_luma=mean + 5))
        self.assertIn("overexposed", check_capture.check(WIDTH, HEIGHT, data, False,
                                                         max_mean_luma=mean - 5))
        self.assertIn("underexposed", check_capture.check(WIDTH, HEIGHT, data, False,
                                                          min_mean_luma=mean + 5))


class TimeOfDayOrder(unittest.TestCase):
    def test_rejects_the_noon_bright_sunset_of_dca5a19b(self):
        reason = check_capture_order.check_order(
            {"noon": 141.5, "sunset": 145.6, "twilight": 96.4})
        self.assertIsNotNone(reason)
        self.assertIn("reads as midday", reason)

    def test_rejects_a_sunset_darker_than_twilight(self):
        self.assertIsNotNone(check_capture_order.check_order(
            {"noon": 141.0, "sunset": 80.0, "twilight": 96.0}))

    def test_rejects_the_noon_bright_sunrise_of_dca5a19b(self):
        reason = check_capture_order.check_order(
            {"noon": 141.5, "sunrise": 145.0, "sunset": 104.0, "twilight": 68.0})
        self.assertIsNotNone(reason)
        self.assertIn("sunrise", reason)

    def test_rejects_a_night_as_bright_as_twilight(self):
        reason = check_capture_order.check_order(
            {"noon": 141.5, "sunset": 104.0, "twilight": 68.0, "night": 70.0})
        self.assertIsNotNone(reason)
        self.assertIn("night", reason)

    def test_accepts_master_night_under_twilight(self):
        # fcdc005f: twilight 96.5, night 17.8.
        self.assertIsNone(check_capture_order.check_order(
            {"noon": 141.5, "sunrise": 120.0, "sunset": 120.0, "twilight": 96.5,
             "night": 17.8}))

    def test_accepts_a_darkening_day_and_missing_rows(self):
        self.assertIsNone(check_capture_order.check_order(
            {"noon": 141.5, "sunset": 104.0, "twilight": 68.0}))
        self.assertIsNone(check_capture_order.check_order({"noon": 141.5}))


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


class RedExcess(unittest.TestCase):
    REGION = [0.25, 0.5, 0.75, 1.0, 10.0]

    def frame(self, floor):
        # Neutral upper half, the tested floor region in the lower half.
        data = bytearray()
        for y in range(HEIGHT):
            for _ in range(WIDTH):
                data += bytes(floor if y >= HEIGHT // 2 else (120, 120, 120))
        return bytes(data)

    def test_accepts_a_red_tinted_floor(self):
        self.assertIsNone(check_capture.check(WIDTH, HEIGHT, self.frame((150, 128, 120)), False,
                                              red_excess_region=self.REGION))

    def test_rejects_the_neutral_floor_of_285(self):
        # PR #285's visual QA: the floor next to the red wall, rgb(122,119,128).
        reason = check_capture.check(WIDTH, HEIGHT, self.frame((122, 119, 128)), False,
                                     red_excess_region=self.REGION)
        self.assertIsNotNone(reason)
        self.assertIn("no colour bleed", reason)

    def test_rejects_a_malformed_tint(self):
        with self.assertRaises(Exception):
            check_capture.parse_tint("0.1,0.2,0.3,0.4,300")


WATER_REGION = [0.0, 0.80, 0.36, 0.98, 0.25]  # ci-screenshots.sh's season-spring


def hollow(water_share, seed=7, holes=0.0):
    """A frame whose WATER_REGION holds `water_share` sky-reflecting puddle
    pixels among grass, under a sky; `holes` of the region's pixels are black
    specks in open water."""
    rng = random.Random(seed)
    x0, y0 = int(WATER_REGION[0] * WIDTH), int(WATER_REGION[1] * HEIGHT)
    x1, y1 = int(WATER_REGION[2] * WIDTH), int(WATER_REGION[3] * HEIGHT)
    data = bytearray()
    for y in range(HEIGHT):
        for x in range(WIDTH):
            if x0 <= x < x1 and y0 <= y < y1 and rng.random() < water_share:
                px = (196, 206, 222) if rng.random() < 0.7 else (120, 140, 168)  # sky in the water
                if rng.random() < holes / max(water_share, 1e-6):
                    px = (10, 8, 7)  # the specular punched out
            elif y < HEIGHT // 3:
                px = (149, 179, 209)  # sky
            else:
                px = (52, 78, 30) if rng.random() < 0.6 else (96, 110, 60)  # grass
            data += bytes(px)
    return bytes(data)


class StandingWaterGuard(unittest.TestCase):
    def water(self, data):
        return check_capture.check(WIDTH, HEIGHT, data, False, standing_water=WATER_REGION)

    def test_accepts_the_puddle_of_r14_1(self):
        self.assertIsNone(self.water(hollow(0.6)))

    def test_rejects_black_holes_in_the_water(self):
        # Open water with dark specks among bright reflections (the R14.1
        # review's B1); the share of water pixels alone would pass.
        reason = self.water(hollow(1.0, holes=0.003))
        self.assertIsNotNone(reason)
        self.assertIn("holes", reason)

    def test_grass_shadows_are_not_holes(self):
        # A dark streak among grass (master's hollow): not a hole.
        frame = bytearray(hollow(0.0))
        x0, y0 = int(WATER_REGION[0] * WIDTH), int(WATER_REGION[1] * HEIGHT)
        for x in range(x0, x0 + 40):
            i = ((y0 + 10) * WIDTH + x) * 3
            frame[i:i + 3] = bytes((12, 20, 8))
        self.assertEqual(check_capture.water_hole_share(WIDTH, HEIGHT, bytes(frame), WATER_REGION),
                         0.0)

    def test_rejects_grass_over_the_hollow_of_255(self):
        reason = self.water(hollow(0.0))
        self.assertIsNotNone(reason)
        self.assertIn("no puddle", reason)

    def test_dark_blue_shade_is_not_water(self):
        # Blue-ish but dark (deep shade) does not count.
        data = bytes((20, 24, 40)) * (WIDTH * HEIGHT)
        self.assertIsNotNone(self.water(data))

    def test_ci_script_probes_season_spring(self):
        script = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..",
                              "scripts", "ci-screenshots.sh")
        with open(script, encoding="utf-8") as f:
            text = f.read()
        self.assertIn('[season-spring]="--standing-water 0.0,0.80,0.36,0.98,0.25"', text)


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


class MigratedThresholds(unittest.TestCase):
    """The per-scene flags ci-screenshots.sh used to pass, calibrated above,
    live in the scenes' look targets now (S10): the same numbers."""

    def test_night_and_twilight(self):
        self.assertEqual(look("night")["regions"]["ground"]["rect"], [0, 1 - check_capture.GROUND_SHARE, 1, 1])
        self.assertEqual(look("night")["regions"]["ground"]["mean_luma"]["min"], NIGHT_MIN_GROUND)
        twilight = look("twilight")["regions"]
        self.assertEqual(twilight["ground"]["mean_luma"]["max"], TWILIGHT_MAX_GROUND)
        self.assertEqual(tuple(twilight["lamp"]["rect"]), TWILIGHT_GLOW_BOX)
        self.assertEqual(twilight["lamp"]["glow_peak"]["min"], TWILIGHT_MIN_PEAK)
        self.assertEqual(twilight["lamp"]["glow_halo"]["min"], TWILIGHT_MIN_HALO)
        self.assertEqual(twilight["lamp"]["glare"]["max"], TWILIGHT_MAX_GLARE)

    def test_exposure_and_horizon(self):
        self.assertEqual(look("cinematic")["global"]["mean_luma"]["min"], CINEMATIC_MIN_MEAN)
        for scene in ("vista-haze-noon", "vista-haze-sunset"):
            self.assertEqual(look(scene)["global"]["horizon_step"]["max"], HORIZON_MAX_STEP)


if __name__ == "__main__":
    unittest.main()
