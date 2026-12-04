#!/usr/bin/env python3
"""Tests for scripts/check_capture.py's night and dusk guards (#166), the
mountain-forest snow-cap guard (#156), the horizon-band guard (#222), its
results-table check (a crashed or missing capture fails CI, an ok row near
its timeout warns) and ci-screenshots-merge.sh's row for a scene no shard
reported (#355).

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
import shutil
import subprocess
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..",
                                "scripts"))
import check_capture  # noqa: E402
import check_capture_order  # noqa: E402
import screenshot_rows  # noqa: E402

WIDTH, HEIGHT = 640, 360
NIGHT_MIN_GROUND = 2.0      # tests/looks/night.json (was --min-ground-luma)
TWILIGHT_MAX_GROUND = 120.0  # tests/looks/twilight.json (was --max-ground-luma)
HORIZON_MAX_STEP = 40.0      # tests/looks/vista-haze-*.json (was --max-horizon-step)
TWILIGHT_GLOW_BOX = (0.156, 0.361, 0.375, 0.694)  # tests/looks/twilight.json lamp (was --glow-box)
TWILIGHT_MIN_PEAK = 245.0  # ...--min-glow-peak
TWILIGHT_MIN_HALO = 1.10   # ...--min-halo
TWILIGHT_MAX_GLARE = 0.40  # ...--max-glare
CINEMATIC_MIN_MEAN = 100.0  # tests/looks/cinematic.json (was --min-mean-luma)
OVERCAST_MAX_BLUE = 0.10    # screenshots/clouds-overcast.json --max-blue-sky-share
NIGHT_MIN_SKY_LOW = 4.0     # screenshots/night.json --min-sky-low-luma
CUMULUS_MIN_FORM = 4.7      # screenshots/clouds-cumulus.json --min-cloud-form
CLEAR_MIN_FORM = 4.0        # screenshots/clouds-clear.json --min-cloud-form
SUNSET_MIN_FORM = 1.4       # screenshots/clouds-sunset.json --min-cloud-form

LOOKS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "looks")


def row(scene):
    """The CI screenshot row of `scene` (scripts/screenshots/<scene>.json)."""
    return {r.name: r for r in screenshot_rows.load()}[scene]


def row_checks(scene):
    """The check_capture.py words CI passes for `scene`."""
    return " ".join(row(scene).all_check_args())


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


def sky_frame(sky_rgb, cloud_rgb, cloud_share, seed=3):
    """RGB bytes: a sky of `sky_rgb` over the top 55 % of the rows with
    `cloud_share` of its pixels (at random) `cloud_rgb`, a grey ground below."""
    rng = random.Random(seed)
    data = bytearray()
    for y in range(HEIGHT):
        for _ in range(WIDTH):
            if y < HEIGHT * 0.55:
                data += bytes(cloud_rgb if rng.random() < cloud_share else sky_rgb)
            else:
                data += bytes((90, 90, 90))
    return bytes(data)


class SkyGuards(unittest.TestCase):
    # #343: clouds-overcast measured 32 % (master daa7bfbe) and 23 %
    # (33e63410) open blue sky in the top 40 % of the rows; night's clouds
    # rendered black at 33e63410 (2nd-percentile sky luma 1.0; master 9.9).
    def overcast(self, data):
        return check_capture.check(WIDTH, HEIGHT, data, False,
                                   max_blue_sky_share=OVERCAST_MAX_BLUE)

    def night_sky(self, data):
        return check_capture.check(WIDTH, HEIGHT, data, False,
                                   min_sky_low_luma=NIGHT_MIN_SKY_LOW)

    def test_rejects_an_overcast_with_a_third_blue_sky(self):
        self.assertIsNotNone(self.overcast(sky_frame((70, 110, 200), (180, 180, 185), 0.68)))

    def test_accepts_a_closed_grey_deck(self):
        self.assertIsNone(self.overcast(sky_frame((70, 110, 200), (160, 162, 170), 0.97)))

    def test_rejects_black_clouds_in_the_night_sky(self):
        self.assertIsNotNone(self.night_sky(sky_frame((60, 60, 64), (1, 1, 1), 0.2)))

    def test_accepts_dim_clouds_in_the_night_sky(self):
        self.assertIsNone(self.night_sky(sky_frame((60, 60, 64), (12, 12, 13), 0.2)))


def cumulus_frame(shade_depth, scale=1, seed=4):
    """RGB bytes (WIDTH*scale x HEIGHT*scale): a blue sky with round grey-white
    clouds whose luma falls from 240 at the top to 240 - shade_depth at the
    base (self-shadowed form), over a ground."""
    rng = random.Random(seed)
    w, h = WIDTH * scale, HEIGHT * scale
    clouds = [(rng.uniform(0.1, 0.9) * w, rng.uniform(0.15, 0.45) * h,
               rng.uniform(0.04, 0.06) * w) for _ in range(16)]
    data = bytearray()
    for y in range(h):
        for x in range(w):
            if y > 0.62 * h:
                data += bytes((90, 110, 60))
                continue
            v = None
            for cx, cy, r in clouds:
                dx, dy = x - cx, y - cy
                if dx * dx + dy * dy < r * r:
                    v = int(240 - shade_depth * (dy + r) / (2 * r))
                    break
            data += bytes((v, v, v + 3)) if v is not None else bytes((70, 110, 200))
    return w, h, bytes(data)


class CloudFormGuard(unittest.TestCase):
    # #316 review: master's clouds-cumulus 5.21, the flat bc316292 3.92.
    def form(self, frame):
        w, h, data = frame
        return check_capture.check(w, h, data, False, min_cloud_form=CUMULUS_MIN_FORM)

    def test_rejects_flat_clouds(self):
        self.assertIsNotNone(self.form(cumulus_frame(30)))

    def test_accepts_shaded_clouds(self):
        self.assertIsNone(self.form(cumulus_frame(125)))

    def test_is_measured_at_the_reference_width(self):
        # A 1280-wide capture of the same scene measures as the 640-wide one.
        w1, h1, d1 = cumulus_frame(125)
        w2, h2, d2 = cumulus_frame(125, scale=2)
        f1, _ = check_capture.cloud_form(w1, h1, d1)
        f2, _ = check_capture.cloud_form(w2, h2, d2)
        self.assertAlmostEqual(f1, f2, delta=0.15 * f1)

    def test_ci_script_guards_the_cloud_scenes(self):
        for scene, floor in (("clouds-cumulus", CUMULUS_MIN_FORM),
                             ("clouds-clear", CLEAR_MIN_FORM),
                             ("clouds-sunset", SUNSET_MIN_FORM)):
            self.assertIn(f"--min-cloud-form {floor}", row_checks(scene))

    def test_rejects_a_frame_without_clouds(self):
        self.assertIsNotNone(self.form(cumulus_frame(110, seed=4)[:2] + (bytes(
            (70, 110, 200)) * (WIDTH * HEIGHT),)))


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
    # Look targets (tests/looks): mean luma +-5 % of each daylight row's render
    # under the default PBR Neutral tonemapper (#367, blessed from
    # runs/pr-553/764327ed; before it, +-5 % of ACES master 1b5927d9); the last
    # column is a 23 % darkening, in the range of #214's first head 928f4a23.
    BANDS = {"mountain-forest": (101.5, 112.2, 106.88, 82.3),
             "season-spring": (119.8, 132.4, 126.09, 97.1),
             "season-summer": (97.7, 108.0, 102.83, 79.2),
             "season-autumn": (97.7, 108.0, 102.88, 79.2),
             "season-winter": (98.4, 108.8, 103.59, 79.8)}

    def test_look_targets_use_these_bands(self):
        for row, (lo, hi, _, _) in self.BANDS.items():
            band = look(row)["global"]["mean_luma"]
            self.assertEqual((band["min"], band["max"]), (lo, hi), msg=row)

    def test_bands_hold_the_render_and_reject_a_darkening(self):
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


# The mountain-forest snow-cap guard (#156): scripts/screenshots/mountain-forest.json's check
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

    def test_accepts_warm_sunlit_snow_under_pbr_neutral(self):
        # #367: Neutral keeps a low sun's warmth: cream and peach, not white.
        data = bytearray(peaks(0.0))
        rng = random.Random(5)
        x0, y0 = int(SNOW_REGION[0] * WIDTH), int(SNOW_REGION[1] * HEIGHT)
        x1, y1 = int(SNOW_REGION[2] * WIDTH), int(SNOW_REGION[3] * HEIGHT)
        for y in range(y0, y1):
            for x in range(x0, x1):
                if rng.random() < 0.05:
                    i = 3 * (y * WIDTH + x)
                    data[i:i + 3] = bytes((253, 214, 150))
        self.assertIsNone(self.snow(bytes(data)))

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


WATER_REGION = [0.0, 0.80, 0.36, 0.98, 0.25]  # screenshots/season-spring.json


# Sky-reflecting water and the sky above it, under a blue sky and under an
# overcast deck (#316: season-spring's puddle at fa0d3244 is warm grey).
BLUE_WATER = ((196, 206, 222), (120, 140, 168))
BLUE_SKY = (149, 179, 209)
GREY_WATER = ((166, 165, 150), (142, 141, 130))
GREY_SKY = (224, 224, 220)


def hollow(water_share, seed=7, holes=0.0, water=BLUE_WATER, sky=BLUE_SKY,
           ground=((52, 78, 30), (96, 110, 60))):
    """A frame whose WATER_REGION holds `water_share` sky-reflecting puddle
    pixels (`water`) among `ground` (grass by default), under `sky`; `holes`
    of the region's pixels are black specks in open water."""
    rng = random.Random(seed)
    x0, y0 = int(WATER_REGION[0] * WIDTH), int(WATER_REGION[1] * HEIGHT)
    x1, y1 = int(WATER_REGION[2] * WIDTH), int(WATER_REGION[3] * HEIGHT)
    data = bytearray()
    for y in range(HEIGHT):
        for x in range(WIDTH):
            if x0 <= x < x1 and y0 <= y < y1 and rng.random() < water_share:
                px = water[0] if rng.random() < 0.7 else water[1]  # sky in the water
                if rng.random() < holes / max(water_share, 1e-6):
                    px = (10, 8, 7)  # the specular punched out
            elif y < HEIGHT // 3:
                px = sky
            else:
                px = ground[0] if rng.random() < 0.6 else ground[1]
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

    def test_accepts_a_puddle_under_an_overcast_sky(self):
        # #316's B1: the overcast deck's reflection is grey, not blue.
        self.assertIsNone(self.water(hollow(0.6, water=GREY_WATER, sky=GREY_SKY)))

    def test_rejects_dry_ground_under_an_overcast_sky(self):
        # Grass and bare soil under the same grey sky: no puddle.
        soil = ((52, 78, 30), (118, 98, 72))
        reason = self.water(hollow(0.0, sky=GREY_SKY, ground=soil))
        self.assertIsNotNone(reason)
        self.assertIn("no puddle", reason)

    def test_dull_grey_is_not_water(self):
        # Neutral but dark (wet soil, shade): not a reflection.
        data = bytes((92, 90, 86)) * (WIDTH * HEIGHT)
        self.assertIsNotNone(self.water(data))

    def test_dark_blue_shade_is_not_water(self):
        # Blue-ish but dark (deep shade) does not count.
        data = bytes((20, 24, 40)) * (WIDTH * HEIGHT)
        self.assertIsNotNone(self.water(data))

    def test_ci_script_probes_season_spring(self):
        self.assertIn("--standing-water 0.0,0.80,0.36,0.98,0.25", row_checks("season-spring"))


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

    def test_reads_the_timeout_column(self):
        lines = ["showcase\tok\t41\tShowcase\t300\n",
                 "cinematic\tskipped (assets not fetched)\t0\tCinematic\t\n"]
        self.assertEqual(check_capture.check_results(lines, ["showcase", "cinematic"]), [])
        self.assertEqual(check_capture.slow_results(lines), [])

    def test_warns_about_an_ok_row_near_its_timeout(self):
        # #355: master 17056b44 rendered ocean-coast in 292 s of its 300 s;
        # the next master run timed out and dropped the image.
        lines = ["ocean-coast\tok\t292\tFFT ocean\t300\n",
                 "horizon\tok\t239\tHorizon\t600\n",
                 "physics\tok\t41\tPhysics\n"]
        warnings = check_capture.slow_results(lines)
        self.assertEqual(len(warnings), 1)
        self.assertTrue(warnings[0].startswith("ocean-coast: 292 s of its 300 s timeout (97%)"))
        # A warning, not a failure.
        self.assertEqual(check_capture.check_results(lines), [])

    def test_slow_check_ignores_failed_and_malformed_rows(self):
        lines = ["ocean-coast\ttimed out\t307\tFFT ocean\t300\n",
                 "night\tok\tsoon\tNight\t300\n",
                 "noon\tok\t250\tNoon\t0\n"]
        self.assertEqual(check_capture.slow_results(lines), [])
        self.assertEqual(check_capture.check_results(lines[:1]),
                         ["ocean-coast: timed out"])


@unittest.skipIf(os.name == "nt" or not shutil.which("bash") or not shutil.which("awk"),
                 "ci-screenshots-merge.sh needs bash and awk (CI runs it on Linux)")
class MergeShards(unittest.TestCase):
    """scripts/ci-screenshots-merge.sh gives a scene no shard reported a row of
    its own, so it fails the capture checks and shows in the published entry
    instead of silently going missing (#355)."""

    SCRIPTS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "scripts")

    def test_unreported_scene_gets_a_failing_row(self):
        merge = os.path.join(self.SCRIPTS, "ci-screenshots-merge.sh")
        listed = subprocess.run(["bash", os.path.join(self.SCRIPTS, "ci-screenshots.sh"), "--list"],
                                capture_output=True, text=True, check=True,
                                env={k: v for k, v in os.environ.items()
                                     if k not in ("SHARD", "SCENES")})
        scenes = listed.stdout.split()
        self.assertIn("ocean-coast", scenes)
        with tempfile.TemporaryDirectory() as tmp:
            shard = os.path.join(tmp, "shard")
            out = os.path.join(tmp, "out")
            os.makedirs(shard)
            with open(os.path.join(shard, "results.tsv"), "w", encoding="utf-8") as f:
                for name in scenes:
                    if name != "ocean-coast":
                        f.write(f"{name}\tok\t10\t{name}\t300\n")
            subprocess.run(["bash", merge, out, shard], capture_output=True, check=True)
            with open(os.path.join(out, "results.tsv"), encoding="utf-8") as f:
                lines = f.readlines()
            with open(os.path.join(out, "summary.md"), encoding="utf-8") as f:
                summary = f.read()
        names = [line.split("\t")[0] for line in lines]
        # Every scene in table order, the unreported one included.
        self.assertEqual(names[:len(scenes)], scenes)
        failures = check_capture.check_results(lines, scenes)
        self.assertEqual(failures, ["ocean-coast: no result (no shard reported it)"])
        self.assertIn("`ocean-coast`: no result", summary)

    def test_no_shard_results_leave_the_table_empty(self):
        # Review of #357: placeholder rows for every scene would hide the
        # Capture checks' "no results from any screenshot shard" error.
        merge = os.path.join(self.SCRIPTS, "ci-screenshots-merge.sh")
        with tempfile.TemporaryDirectory() as tmp:
            shard = os.path.join(tmp, "shard")
            out = os.path.join(tmp, "out")
            os.makedirs(shard)
            open(os.path.join(shard, "results.tsv"), "w", encoding="utf-8").close()
            subprocess.run(["bash", merge, out, shard], capture_output=True, check=True)
            self.assertEqual(os.path.getsize(os.path.join(out, "results.tsv")), 0)
            missing = subprocess.run(["bash", merge, os.path.join(tmp, "out2"), os.path.join(tmp, "none")],
                                     capture_output=True)
            self.assertEqual(missing.returncode, 2)
            self.assertEqual(os.path.getsize(os.path.join(tmp, "out2", "results.tsv")), 0)

    def test_merged_renderer_is_the_shards_or_mixed(self):
        # Review of #407, C4: look targets are per renderer, so the merged
        # set records the shards' renderer, or `mixed` (which they refuse).
        merge = os.path.join(self.SCRIPTS, "ci-screenshots-merge.sh")
        for renderers, want in ((["lavapipe", "lavapipe"], "lavapipe"),
                                (["nvidia-l4", None], "nvidia-l4"),
                                (["lavapipe", "nvidia-l4"], "mixed"),
                                ([None, None], "unknown")):
            with tempfile.TemporaryDirectory() as tmp:
                shards = []
                for i, r in enumerate(renderers):
                    shard = os.path.join(tmp, f"shard{i}")
                    os.makedirs(shard)
                    open(os.path.join(shard, "results.tsv"), "w", encoding="utf-8").close()
                    if r:
                        with open(os.path.join(shard, "renderer.txt"), "w", encoding="utf-8") as f:
                            f.write(r + "\n")
                    shards.append(shard)
                out = os.path.join(tmp, "out")
                subprocess.run(["bash", merge, out, *shards], capture_output=True, check=True)
                with open(os.path.join(out, "renderer.txt"), encoding="utf-8") as f:
                    self.assertEqual(f.read().strip(), want, renderers)

    def test_ci_script_gives_ocean_coast_600_s(self):
        self.assertEqual(row("ocean-coast").timeout, 600)


@unittest.skipIf(os.name == "nt" or not shutil.which("bash") or not shutil.which("awk"),
                 "ci-publish-screenshots.sh needs bash and awk (CI runs it on Linux)")
class EmptyAndPartialRuns(unittest.TestCase):
    """#440: a cancelled build or set of shards published a run with no image
    and no "Not rendered" line, which became the newest run diffs compare
    against."""

    SCRIPTS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "scripts")

    def status(self, out, expected):
        r = subprocess.run([sys.executable, os.path.join(self.SCRIPTS, "screenshot_run_status.py"),
                            out, *expected], capture_output=True, text=True, check=True)
        return [line.split("\t") for line in r.stdout.splitlines()]

    def test_status_counts_against_the_whole_table(self):
        with tempfile.TemporaryDirectory() as out:
            with open(os.path.join(out, "results.tsv"), "w", encoding="utf-8") as f:
                f.write("a\tok\t1\tA\nb\tcrashed (exit 139)\t1\tB\n"
                        "c\tok\t1\tC\nd\tskipped (assets not fetched)\t0\tD\n"
                        "time-of-day-order\tok\t0\tOrder\n")
            open(os.path.join(out, "a.png"), "wb").close()      # c's image is missing
            got = self.status(out, ["a", "b", "c", "d", "e", "time-of-day-order"])
        self.assertEqual(got, [["rendered", "1"], ["expected", "5"],
                               ["missing", "b", "crashed (exit 139)"],
                               ["missing", "c", "no image"],
                               ["missing", "e", "no result (no row in this run)"]])

    def test_an_empty_run_is_not_published(self):
        with tempfile.TemporaryDirectory() as tmp:
            r, dry = self.publish(tmp, [], dry=False)
            self.assertEqual(r.returncode, 0, r.stderr)
            self.assertIn("::warning title=Screenshots not published::no scene reported", r.stdout)
            with open(os.path.join(tmp, "summary.md"), encoding="utf-8") as f:
                self.assertIn("**Not published:**", f.read())

    def publish(self, tmp, rows, images=(), dry=True):
        """Runs ci-publish-screenshots.sh on a copy of scripts/ outside any
        git repository (a regression can't push); with `dry`, PUBLISH_DRY_RUN
        stops it before git. Returns (process, dry-run directory)."""
        out = os.path.join(tmp, "screenshots")
        os.makedirs(out, exist_ok=True)
        with open(os.path.join(out, "results.tsv"), "w", encoding="utf-8") as f:
            f.writelines(rows)
        for name in images:
            open(os.path.join(out, f"{name}.png"), "wb").close()
        scripts = os.path.join(tmp, "scripts")
        if not os.path.isdir(scripts):
            shutil.copytree(self.SCRIPTS, scripts)
        dry_dir = os.path.join(tmp, "dry")
        env = dict(os.environ, GITHUB_REPOSITORY="o/r", GITHUB_SHA="0" * 40,
                   GITHUB_RUN_ID="1", GITHUB_EVENT_NAME="push", GITHUB_REF_NAME="master",
                   GITHUB_STEP_SUMMARY=os.path.join(tmp, "summary.md"),
                   GIT_CEILING_DIRECTORIES=tmp)
        if dry:
            env["PUBLISH_DRY_RUN"] = dry_dir
        r = subprocess.run(["bash", os.path.join(scripts, "ci-publish-screenshots.sh"), out],
                           capture_output=True, text=True, env=env)
        return r, dry_dir

    def table(self):
        listed = subprocess.run(["bash", os.path.join(self.SCRIPTS, "ci-screenshots.sh"), "--list"],
                                capture_output=True, text=True, check=True,
                                env={k: v for k, v in os.environ.items()
                                     if k not in ("SHARD", "SCENES")})
        return listed.stdout.split()

    def test_a_run_whose_scenes_all_crashed_is_published(self):
        # Review of #446: a PR that breaks start-up is a result, not a
        # cancelled build: published with every scene on Not rendered (#357).
        scenes = self.table()
        with tempfile.TemporaryDirectory() as tmp:
            r, dry = self.publish(tmp, [f"{s}\tcrashed (exit 134)\t2\t{s}\t300\n" for s in scenes])
            self.assertEqual(r.returncode, 0, r.stderr)
            self.assertNotIn("not published", r.stdout)
            with open(os.path.join(dry, "entry.md"), encoding="utf-8") as f:
                entry = f.read()
            self.assertIn(f"`{scenes[0]}` (crashed (exit 134))", entry)
            self.assertNotIn("Incomplete run", entry)
            self.assertFalse(os.path.exists(os.path.join(dry, "incomplete.txt")))

    def test_a_partial_run_is_marked_incomplete(self):
        scenes = self.table()
        with tempfile.TemporaryDirectory() as tmp:
            done = scenes[:3]
            r, dry = self.publish(tmp, [f"{s}\tok\t2\t{s}\t300\n" for s in done], images=done)
            self.assertEqual(r.returncode, 0, r.stderr)
            with open(os.path.join(dry, "entry.md"), encoding="utf-8") as f:
                entry = f.read()
            self.assertIn(f"**Incomplete run:** 3 of {len(scenes)} scenes rendered", entry)
            self.assertIn(f"`{scenes[3]}` (no result (no row in this run))", entry)
            with open(os.path.join(dry, "incomplete.txt"), encoding="utf-8") as f:
                self.assertTrue(f.read().startswith(f"3 of {len(scenes)} scenes rendered"))

    def test_a_complete_run_is_not_marked(self):
        scenes = self.table()
        with tempfile.TemporaryDirectory() as tmp:
            r, dry = self.publish(tmp, [f"{s}\tok\t2\t{s}\t300\n" for s in scenes], images=scenes)
            self.assertEqual(r.returncode, 0, r.stderr)
            with open(os.path.join(dry, "entry.md"), encoding="utf-8") as f:
                entry = f.read()
            self.assertNotIn("Incomplete run", entry)
            self.assertNotIn("Not rendered", entry)
            self.assertFalse(os.path.exists(os.path.join(dry, "incomplete.txt")))

    def test_capture_checks_need_each_ok_rows_image(self):
        with tempfile.TemporaryDirectory() as out:
            open(os.path.join(out, "a.png"), "wb").close()
            lines = ["a\tok\t1\tA\n", "b\tok\t1\tB\n", "time-of-day-order\tok\t0\tO\n"]
            self.assertEqual(check_capture.check_results(lines, ["a", "b"], out),
                             ["b: ok, but no b.png in the run"])
            self.assertEqual(check_capture.check_results(lines, ["a", "b"]), [])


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
