#!/usr/bin/env python3
"""Sanity checks for an engine screenshot (binary PPM, QUAT_SCREENSHOT).

Every capture: no large exact-black, screen-aligned rectangle. A NaN or Inf
in the HDR chain renders as exact black (0,0,0) and spreads as a block
through bloom's mip chain or TAA history (issue #45); lit scenes never
produce exact black over an area that size.

With --min-ground-luma N, the bottom 40 % of the frame (the ground of an
outdoor row) has a mean display luma (Rec. 709 weights on the 8-bit values)
above N: a night row whose ground is exact black has lost its ambient light
(issue #166). With --max-ground-luma N, that mean is at most N: a dusk row
whose ground reads brighter than a sunlit noon ground (~134) is washed out
by uncalibrated lights (#166's twilight, ground 183). With --glow-box
X0,Y0,X1,Y1 (fractions of the frame) the brightest object in that box must
peak at --min-glow-peak luma and light a halo (--min-halo: its near ring
over a further ring); an emitter swamped by the exposure is flat (#211).
--max-glare F bounds the share of the box at luma >= 200: an emitter far
too bright for the scene floods it with bloom (#214's twilight).
--print-mean prints the frame's mean luma for scripts/check_capture_order.py;
--min-mean-luma N / --max-mean-luma N bound it (a daylight row must keep its
brightness whatever its reflectance).
With --max-clipped F,
at most a fraction F of the pixels are clipped to white (every channel
>= 250).

With --max-horizon-step N (outdoor rows with a distant horizon, issue #222):
the sky just above the land's far edge brightens smoothly. In each sampled
column the edge is the row with the largest drop in luma (sky to land) in
the middle half of the frame; above it, within 6 % of the height, no row
may outshine the row 2 % of the height higher by more than N luma levels,
taken as the median over the columns. The sky does brighten toward the
horizon (more air along the ray, ~10-20 % from 3 deg to the horizon seen
from a few km up), smoothly; a band of fog or ground term composited over
the horizon is a step of tens of levels (#222: +63 at f30f580c).

With --editor, additionally that the frame shows the editor UI, not a blank,
uniform or synthetic image. Theme-agnostic: editor panels and the main menu
bar are filled with flat UI colours, so in the top band some row is mostly a
single exact colour, and in the outer quarters some column is (a docked side
panel). A rendered 3D scene, a gradient or noise has no such runs; a uniform
image is caught by its colour count.

With --near-white X0,Y0,X1,Y1,SHARE (fractions of the frame), at least SHARE
of the region's pixels must be near-white and not sky-blue: lit or shaded snow
(a scene whose peaks must keep their snow caps, issue #156).

With --red-excess X0,Y0,X1,Y1,MIN (fractions of the frame, MIN in 8-bit
levels), the region's mean red must exceed its mean green by at least MIN:
a neutral surface tinted by a red one's bounced light (gi-room's floor next
to its red wall, PR #285).

With --standing-water X0,Y0,X1,Y1,SHARE (fractions of the frame), at least
SHARE of the region's pixels must look like still water reflecting the sky
(blue at least green, not dark) rather than grass or soil: a foreground
hollow that must hold a puddle after rain (issue #255). The same region may
hold almost no near-black holes in bright surroundings: the specular of the
water killed by occlusion meant for the dry ground (R14.1 review, B1).

With --results RESULTS.TSV (ci-screenshots.sh's table: scene, status,
seconds, description and, optionally, the row's timeout in seconds), the run
as a whole: every row's status is "ok" or a skip for assets that were not
fetched; a crashed, timed-out, imageless or bad capture fails, as does a
scene named with --expect that has no row (the script stopped before
reaching it, or no shard reported it) and an empty table. An "ok" row that
used at least SLOW_SHARE of its timeout passes with a warning on stdout
("check_capture: slow: ..."): it is about to time out and drop its image
(#355, ocean-coast at 292 s of 300 one run before it timed out). With
--images DIR, an "ok" row without its DIR/<scene>.png fails too (#440).

Usage: check_capture.py [--editor] [--min-ground-luma N] [--max-ground-luma N]
                        [--glow-box X0,Y0,X1,Y1 --min-glow-peak N --min-halo R
                         --max-glare F]
                        [--print-mean] [--min-mean-luma N] [--max-mean-luma N]
                        [--max-clipped F] [--near-white X0,Y0,X1,Y1,SHARE]
                        [--red-excess X0,Y0,X1,Y1,MIN]
                        [--max-horizon-step N] [--standing-water X0,Y0,X1,Y1,SHARE]
                        INPUT.ppm
       check_capture.py --results RESULTS.TSV [--images DIR] [--expect SCENE ...]
Exit 0 = passed, 1 = failed (reasons on stderr), 2 = unreadable input.
"""

import argparse
import collections
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ppm_to_png import read_ppm  # noqa: E402

MIN_COLOURS = 64          # fewer: blank / uniform / placeholder
MENU_BAND_ROWS = 40       # the menu bar lives in the top rows
FLAT_SHARE = 0.5          # one exact colour over half a row / column
MAX_BLACK_SHARE = 0.01    # largest exact-black rectangle, share of the frame
MIN_BLACK_SIDE = 16       # ...counted when both sides are at least this long
GROUND_SHARE = 0.4        # --min/max-ground-luma: the bottom share of the rows
CLIP_LEVEL = 250          # --max-clipped: a pixel with every channel >= this
HORIZON_BAND = 0.06       # --max-horizon-step: the sky rows checked above the edge
HORIZON_LAG = 0.02        # ...each against the row this share of the height higher
HORIZON_COLUMNS = 48      # ...in this many columns across the frame
GLOW_CORE_DROP = 25       # --glow-box: the emitter is the pixels this close to the peak
REFERENCE_WIDTH = 640.0   # --glow-box ring radii are in pixels at this width
GLARE_LEVEL = 200         # --max-glare: a glow-box pixel at least this bright is glare
SKY_SHARE = 0.4           # --max-blue-sky-share / --min-sky-low-luma: the top share of the rows
BLUE_SKY_MIN = 60         # ...a pixel whose blue exceeds its red by this is open blue sky
SKY_LOW_PERCENTILE = 2.0  # --min-sky-low-luma: this percentile of the sky rows' luma
CLOUD_ROWS = 0.6          # --min-cloud-form: the top share of the rows searched for clouds
CLOUD_MIN_LUMA = 110      # ...a cloud pixel is at least this bright
CLOUD_MAX_CHROMA = 40     # ...and this grey (max - min channel)
CLOUD_WINDOW = 9          # ...interior: a cloud pixel whose whole window is cloud
SLOW_SHARE = 0.8          # --results: an ok row using this share of its timeout warns


def largest_black_rectangle(width, height, data):
    """Area and bounds of the largest axis-aligned rectangle of (0,0,0)."""
    heights = [0] * width
    best = (0, None)
    for y in range(height):
        row = y * width * 3
        for x in range(width):
            i = row + 3 * x
            black = data[i] == 0 and data[i + 1] == 0 and data[i + 2] == 0
            heights[x] = heights[x] + 1 if black else 0
        # Largest rectangle under the histogram (monotonic stack).
        stack = []
        for x in range(width + 1):
            h = heights[x] if x < width else 0
            start = x
            while stack and stack[-1][1] >= h:
                start, sh = stack.pop()
                w = x - start
                if sh >= MIN_BLACK_SIDE and w >= MIN_BLACK_SIDE and sh * w > best[0]:
                    best = (sh * w, (start, y - sh + 1, x - 1, y))
            stack.append((start, h))
    return best


def dominant_share(pixels):
    if not pixels:
        return 0.0
    return collections.Counter(pixels).most_common(1)[0][1] / len(pixels)


def check_editor(width, height, data):
    px = [data[i:i + 3] for i in range(0, len(data), 3)]
    colours = len(set(px[:: max(1, len(px) // 200_000)]))
    if colours < MIN_COLOURS:
        return f"only {colours} distinct colours (blank or uniform image)"
    rows = range(min(MENU_BAND_ROWS, height))
    if not any(dominant_share(px[y * width:(y + 1) * width]) >= FLAT_SHARE for y in rows):
        return (f"no flat UI row in the top {len(rows)} rows "
                "(menu bar missing: not the editor, or ImGui not drawn)")
    quarter = max(1, width // 4)
    columns = list(range(quarter)) + list(range(width - quarter, width))
    step = max(1, len(columns) // 64)
    if not any(dominant_share(px[x::width]) >= FLAT_SHARE for x in columns[::step]):
        return "no flat UI column in the outer quarters (no docked panel)"
    return None


def pixel_luma(data, i):
    """Rec. 709 luma of the RGB pixel starting at byte `i`."""
    return 0.2126 * data[i] + 0.7152 * data[i + 1] + 0.0722 * data[i + 2]


def ground_luma(width, height, data):
    """Mean Rec. 709 luma of the bottom GROUND_SHARE of the rows (8-bit)."""
    first = height - max(1, int(height * GROUND_SHARE))
    total = 0.0
    for i in range(first * width * 3, height * width * 3, 3):
        total += pixel_luma(data, i)
    return total / ((height - first) * width)


def horizon_step(width, height, data):
    """Median over columns of the largest brightening just above the land's
    far edge (see --max-horizon-step), in 8-bit luma levels."""
    lag = max(1, round(HORIZON_LAG * height))
    band = max(lag + 1, round(HORIZON_BAND * height))
    lo, hi = height // 4, (3 * height) // 4
    steps = []
    for k in range(HORIZON_COLUMNS):
        x = (2 * k + 1) * width // (2 * HORIZON_COLUMNS)
        col = [pixel_luma(data, 3 * (y * width + x)) for y in range(height)]
        edge = max(range(lo, hi - 2), key=lambda y: col[y] - col[y + 2])
        top = max(lag, edge - band)
        steps.append(max((col[y] - col[y - lag] for y in range(top, edge)), default=0.0))
    steps.sort()
    return steps[len(steps) // 2]


def clipped_share(width, height, data):
    clipped = sum(1 for i in range(0, width * height * 3, 3)
                  if data[i] >= CLIP_LEVEL and data[i + 1] >= CLIP_LEVEL
                  and data[i + 2] >= CLIP_LEVEL)
    return clipped / (width * height)


def mean_luma(width, height, data):
    """Mean Rec. 709 luma of the whole frame (8-bit)."""
    total = 0.0
    for i in range(0, width * height * 3, 3):
        total += pixel_luma(data, i)
    return total / (width * height)


def glow(width, height, data, box):
    """Peak luma of the brightest object inside `box` (x0, y0, x1, y1 as
    fractions of the frame) and its halo: the mean luma of a ring 4-10 px
    around the object's bounds over that of a ring 10-22 px out (radii at
    640 px wide). A bloomed emitter lights the near ring; an unlit one
    leaves it at the floor's level (ratio ~1)."""
    x0, x1 = (int(round(f * width)) for f in (box[0], box[2]))
    y0, y1 = (int(round(f * height)) for f in (box[1], box[3]))

    def luma(x, y):
        i = (y * width + x) * 3
        return pixel_luma(data, i)

    region = [(luma(x, y), x, y) for y in range(y0, y1) for x in range(x0, x1)]
    peak = max(v for v, _, _ in region)
    core = [(x, y) for v, x, y in region if v >= peak - GLOW_CORE_DROP]
    bx0, bx1 = min(x for x, _ in core), max(x for x, _ in core)
    by0, by1 = min(y for _, y in core), max(y for _, y in core)
    scale = width / REFERENCE_WIDTH

    def ring(inner, outer):
        ri, ro = int(round(inner * scale)), int(round(outer * scale))
        total, count = 0.0, 0
        for y in range(max(0, by0 - ro), min(height, by1 + ro + 1)):
            for x in range(max(0, bx0 - ro), min(width, bx1 + ro + 1)):
                if bx0 - ri <= x <= bx1 + ri and by0 - ri <= y <= by1 + ri:
                    continue
                total += luma(x, y)
                count += 1
        return total / max(count, 1)

    return peak, ring(4, 10) / max(ring(10, 22), 1e-6)


def glare_share(width, height, data, box):
    """Share of the pixels in `box` (fractions of the frame) at least
    GLARE_LEVEL bright: an emitter flooding its surroundings with bloom."""
    x0, x1 = (int(round(f * width)) for f in (box[0], box[2]))
    y0, y1 = (int(round(f * height)) for f in (box[1], box[3]))
    bright = 0
    for y in range(y0, y1):
        for x in range(x0, x1):
            i = (y * width + x) * 3
            if pixel_luma(data, i) >= GLARE_LEVEL:
                bright += 1
    return bright / max((x1 - x0) * (y1 - y0), 1)


# Sunlit snow under the default PBR Neutral tonemapper (#367) keeps the warm
# colour of a low sun (cream to peach, darkest/brightest channel ~0.5-0.6; ACES
# desaturated it to white), so "near-white" is bright and not too saturated, not
# neutral: a sunlit rock face (hi ~170) stays below NEAR_WHITE_MIN, sky blue
# fails NEAR_WHITE_MAX_BLUE.
NEAR_WHITE_MIN = 200      # brightest channel (8-bit, display-referred)
NEAR_WHITE_FLAT = 0.45    # darkest channel at least this share of the brightest
NEAR_WHITE_MAX_BLUE = 25  # blue above red by at most this much (sky is bluer)
# Still water reflecting the sky (--standing-water): a blue sky's reflection
# (blue >= green, brightest channel >= WATER_MIN) or an overcast one (chroma
# <= WATER_GREY_CHROMA, brightest channel >= WATER_GREY_MIN), never greener
# than max(red, blue) + WATER_MAX_GREEN (grass). Measured on season-spring's
# hollow: 66% with the puddle (R14.1), 0% under the grass on master 8b4a1510
# (issue #255); under #316's overcast deck the blue rule alone saw 1.7%, the
# grey one 76% (fa0d3244; master 820f743a's blue-sky puddle 79.5%);
# season-summer's dry hollow 0%. Colour cannot tell grey water from snow
# under an overcast sky (season-winter scores 64%), so the check only proves
# the puddle against grass and soil.
WATER_MIN = 90
WATER_GREY_MIN = 110
WATER_GREY_CHROMA = 20
WATER_MAX_GREEN = 4
# A hole in the water (--standing-water): a pixel whose brightest channel is
# below WATER_HOLE_MAX while the four pixels WATER_HOLE_RING away average at
# least WATER_HOLE_RING_MIN (bright water around a black speckle; grass
# shadows sit among darker grass). At most WATER_HOLE_MAX_SHARE of the
# region. Measured on season-spring (R14.1 review): 0.27% at 3cbb18c8, where
# GTAO's cone test punched the water's specular out (the black wedge and the
# speckles); 0% on master daa7bfbe and on season-autumn.
WATER_HOLE_MAX = 45
WATER_HOLE_RING = 6
WATER_HOLE_RING_MIN = 130
WATER_HOLE_MAX_SHARE = 0.0005


def parse_region(text):
    """x0, y0, x1, y1, share: five fractions in 0..1, x0 < x1, y0 < y1."""
    try:
        v = [float(t) for t in text.split(",")]
    except ValueError:
        v = []
    if len(v) != 5 or not all(0.0 <= t <= 1.0 for t in v) or v[0] >= v[2] or v[1] >= v[3]:
        raise argparse.ArgumentTypeError(f"expected X0,Y0,X1,Y1,SHARE fractions, got {text!r}")
    return v


def parse_tint(text):
    """x0, y0, x1, y1 fractions in 0..1 (x0 < x1, y0 < y1), then MIN in 0..255."""
    try:
        v = [float(t) for t in text.split(",")]
    except ValueError:
        v = []
    if len(v) != 5 or not all(0.0 <= t <= 1.0 for t in v[:4]) or not 0.0 <= v[4] <= 255.0 \
            or v[0] >= v[2] or v[1] >= v[3]:
        raise argparse.ArgumentTypeError(f"expected X0,Y0,X1,Y1 fractions and MIN, got {text!r}")
    return v


def red_excess(width, height, data, region):
    """Mean red minus mean green over the region (8-bit levels)."""
    x0, y0, x1, y1 = (int(region[0] * width), int(region[1] * height),
                      int(region[2] * width), int(region[3] * height))
    red = green = total = 0
    for y in range(y0, y1):
        row = y * width * 3
        for x in range(x0, x1):
            red += data[row + 3 * x]
            green += data[row + 3 * x + 1]
            total += 1
    return (red - green) / total if total else 0.0


def near_white_share(width, height, data, region):
    """Share of the region's pixels that are near-white (snow), not sky."""
    x0, y0, x1, y1 = (int(region[0] * width), int(region[1] * height),
                      int(region[2] * width), int(region[3] * height))
    hits = total = 0
    for y in range(y0, y1):
        row = y * width * 3
        for x in range(x0, x1):
            r, g, b = data[row + 3 * x], data[row + 3 * x + 1], data[row + 3 * x + 2]
            hi = max(r, g, b)
            total += 1
            if hi >= NEAR_WHITE_MIN and min(r, g, b) >= NEAR_WHITE_FLAT * hi \
                    and b - r <= NEAR_WHITE_MAX_BLUE:
                hits += 1
    return hits / total if total else 0.0


def sky_rows(width, height):
    """Byte offsets of the pixels of the top SKY_SHARE of the rows."""
    return range(0, max(1, int(height * SKY_SHARE)) * width * 3, 3)


def blue_sky_share(width, height, data):
    """Share of the sky rows' pixels that are open blue sky (see
    --max-blue-sky-share)."""
    rows = sky_rows(width, height)
    blue = sum(1 for i in rows if data[i + 2] - data[i] > BLUE_SKY_MIN)
    return blue / len(rows)


def sky_low_luma(width, height, data):
    """The SKY_LOW_PERCENTILE-th percentile of the sky rows' luma (see
    --min-sky-low-luma)."""
    lumas = sorted(pixel_luma(data, i) for i in sky_rows(width, height))
    return lumas[min(len(lumas) - 1, int(len(lumas) * SKY_LOW_PERCENTILE / 100.0))]


def box_downsample(width, height, data, factor):
    """The RGB frame averaged over factor x factor blocks."""
    w, h = width // factor, height // factor
    out = bytearray(w * h * 3)
    n = factor * factor
    for y in range(h):
        for x in range(w):
            for c in range(3):
                total = 0
                for dy in range(factor):
                    row = ((y * factor + dy) * width + x * factor) * 3 + c
                    for dx in range(factor):
                        total += data[row + 3 * dx]
                out[(y * w + x) * 3 + c] = (total + n // 2) // n
    return w, h, bytes(out)


def cloud_form(width, height, data):
    """Mean luma standard deviation over the CLOUD_WINDOW^2 windows lying
    wholly inside clouds in the top CLOUD_ROWS of the frame: the clouds'
    self-shadowed form (see --min-cloud-form). Measured on the frame box-
    downsampled to about REFERENCE_WIDTH (as ci-screenshots.sh publishes
    1280-wide captures), so the window covers the same share of the view
    whatever the capture size. Returns (form, windows)."""
    factor = max(1, int(round(width / REFERENCE_WIDTH)))
    if factor > 1:
        width, height, data = box_downsample(width, height, data, factor)
    rows = max(1, int(height * CLOUD_ROWS))
    w1 = width + 1
    # Integral images of the cloud mask, luma and luma^2.
    mask = [0] * (w1 * (rows + 1))
    sum1 = [0.0] * (w1 * (rows + 1))
    sum2 = [0.0] * (w1 * (rows + 1))
    for y in range(rows):
        m_row = s_row = q_row = 0.0
        for x in range(width):
            i = 3 * (y * width + x)
            r, g, b = data[i], data[i + 1], data[i + 2]
            luma = 0.2126 * r + 0.7152 * g + 0.0722 * b
            cloud = luma >= CLOUD_MIN_LUMA and max(r, g, b) - min(r, g, b) <= CLOUD_MAX_CHROMA
            m_row += 1 if cloud else 0
            s_row += luma
            q_row += luma * luma
            k = (y + 1) * w1 + x + 1
            mask[k] = mask[k - w1] + m_row
            sum1[k] = sum1[k - w1] + s_row
            sum2[k] = sum2[k - w1] + q_row

    def box(table, x0, y0, x1, y1):
        return (table[y1 * w1 + x1] - table[y0 * w1 + x1] - table[y1 * w1 + x0]
                + table[y0 * w1 + x0])

    n = CLOUD_WINDOW * CLOUD_WINDOW
    total = 0.0
    windows = 0
    for y0 in range(0, rows - CLOUD_WINDOW + 1, 2):
        for x0 in range(0, width - CLOUD_WINDOW + 1, 2):
            x1, y1 = x0 + CLOUD_WINDOW, y0 + CLOUD_WINDOW
            if box(mask, x0, y0, x1, y1) < n:
                continue
            mean = box(sum1, x0, y0, x1, y1) / n
            var = max(box(sum2, x0, y0, x1, y1) / n - mean * mean, 0.0)
            total += var ** 0.5
            windows += 1
    return (total / windows if windows else 0.0), windows


def standing_water_share(width, height, data, region):
    """Share of the region's pixels that look like still water reflecting the
    sky, blue or overcast (see WATER_MIN): grass is greener, wet soil darker
    or browner."""
    x0, y0, x1, y1 = (int(region[0] * width), int(region[1] * height),
                      int(region[2] * width), int(region[3] * height))
    hits = total = 0
    for y in range(y0, y1):
        row = y * width * 3
        for x in range(x0, x1):
            r, g, b = data[row + 3 * x], data[row + 3 * x + 1], data[row + 3 * x + 2]
            total += 1
            hi = max(r, g, b)
            blue = b >= g and hi >= WATER_MIN
            grey = hi - min(r, g, b) <= WATER_GREY_CHROMA and hi >= WATER_GREY_MIN
            if (blue or grey) and g <= max(r, b) + WATER_MAX_GREEN:
                hits += 1
    return hits / total if total else 0.0


def water_hole_share(width, height, data, region):
    """Share of the region's pixels that are near-black holes in bright
    surroundings (see WATER_HOLE_MAX)."""
    x0, y0, x1, y1 = (int(region[0] * width), int(region[1] * height),
                      int(region[2] * width), int(region[3] * height))

    def brightest(x, y):
        x = min(max(x, 0), width - 1)
        y = min(max(y, 0), height - 1)
        i = (y * width + x) * 3
        return max(data[i], data[i + 1], data[i + 2])

    holes = total = 0
    d = WATER_HOLE_RING
    for y in range(y0, y1):
        for x in range(x0, x1):
            total += 1
            if brightest(x, y) >= WATER_HOLE_MAX:
                continue
            ring = (brightest(x + d, y) + brightest(x - d, y) + brightest(x, y + d) +
                    brightest(x, y - d))
            if ring >= 4 * WATER_HOLE_RING_MIN:
                holes += 1
    return holes / total if total else 0.0


def check(width, height, data, editor, min_ground_luma=None, max_clipped=None,
          max_ground_luma=None, glow_box=None, min_glow_peak=None, min_halo=None,
          min_mean_luma=None, max_mean_luma=None, max_glare=None, near_white=None,
          max_horizon_step=None, max_blue_sky_share=None, min_sky_low_luma=None,
          min_cloud_form=None, red_excess_region=None, standing_water=None):
    area, box = largest_black_rectangle(width, height, data)
    if area > MAX_BLACK_SHARE * width * height:
        x0, y0, x1, y1 = box
        return (f"exact-black rectangle x {x0}-{x1}, y {y0}-{y1} "
                f"({100.0 * area / (width * height):.1f}% of the frame): "
                "a NaN/Inf in the HDR chain?")
    if min_ground_luma is not None:
        luma = ground_luma(width, height, data)
        if luma <= min_ground_luma:
            return (f"ground (bottom {int(GROUND_SHARE * 100)}% of the rows) mean luma "
                    f"{luma:.2f} <= {min_ground_luma:g}: the ground is unlit")
    if max_ground_luma is not None:
        luma = ground_luma(width, height, data)
        if luma > max_ground_luma:
            return (f"ground (bottom {int(GROUND_SHARE * 100)}% of the rows) mean luma "
                    f"{luma:.2f} > {max_ground_luma:g}: washed out")
    if min_mean_luma is not None:
        luma = mean_luma(width, height, data)
        if luma < min_mean_luma:
            return f"mean luma {luma:.1f} < {min_mean_luma:g}: underexposed"
    if max_mean_luma is not None:
        luma = mean_luma(width, height, data)
        if luma > max_mean_luma:
            return f"mean luma {luma:.1f} > {max_mean_luma:g}: overexposed"
    if glow_box is not None:
        peak, halo = glow(width, height, data, glow_box)
        if min_glow_peak is not None and peak < min_glow_peak:
            return (f"emitter in the glow box peaks at luma {peak:.0f} < {min_glow_peak:g}: "
                    "it does not glow")
        if min_halo is not None and halo < min_halo:
            return (f"emitter halo ratio {halo:.3f} < {min_halo:g}: no bloom around it")
        if max_glare is not None:
            share = glare_share(width, height, data, glow_box)
            if share > max_glare:
                return (f"{100.0 * share:.0f}% of the glow box is glare (> "
                        f"{100.0 * max_glare:g}%): the emitter floods the frame")
    if max_clipped is not None:
        share = clipped_share(width, height, data)
        if share > max_clipped:
            return (f"{100.0 * share:.1f}% of the pixels clipped to white "
                    f"(> {100.0 * max_clipped:g}%): overexposed")
    if max_horizon_step is not None:
        step = horizon_step(width, height, data)
        if step > max_horizon_step:
            return (f"the sky just above the horizon brightens by {step:.1f} luma levels "
                    f"(> {max_horizon_step:g}): a band over the horizon")
    if max_blue_sky_share is not None:
        share = blue_sky_share(width, height, data)
        if share > max_blue_sky_share:
            return (f"{100.0 * share:.1f}% of the top {int(SKY_SHARE * 100)}% of the rows is "
                    f"open blue sky (> {100.0 * max_blue_sky_share:g}%): the deck is not closed")
    if min_sky_low_luma is not None:
        luma = sky_low_luma(width, height, data)
        if luma < min_sky_low_luma:
            return (f"the darkest {SKY_LOW_PERCENTILE:g}% of the top {int(SKY_SHARE * 100)}% "
                    f"of the rows reach luma {luma:.1f} (< {min_sky_low_luma:g}): "
                    "black holes in the sky (unlit clouds?)")
    if min_cloud_form is not None:
        form, windows = cloud_form(width, height, data)
        if windows == 0 or form < min_cloud_form:
            return (f"the clouds' interior luma varies by {form:.2f} on average over "
                    f"{CLOUD_WINDOW}x{CLOUD_WINDOW} windows ({windows} windows; < "
                    f"{min_cloud_form:g}): flat clouds without self-shadowed form")
    if near_white is not None:
        share = near_white_share(width, height, data, near_white)
        if share < near_white[4]:
            return (f"only {100.0 * share:.1f}% near-white pixels in region "
                    f"{near_white[:4]} (want >= {100.0 * near_white[4]:.1f}%): snow missing?")
    if red_excess_region is not None:
        excess = red_excess(width, height, data, red_excess_region)
        if excess < red_excess_region[4]:
            return (f"region {red_excess_region[:4]} red exceeds green by {excess:.1f} levels "
                    f"(want >= {red_excess_region[4]:g}): no colour bleed?")
    if standing_water is not None:
        share = standing_water_share(width, height, data, standing_water)
        if share < standing_water[4]:
            return (f"only {100.0 * share:.1f}% standing-water pixels in region "
                    f"{standing_water[:4]} (want >= {100.0 * standing_water[4]:.1f}%): "
                    "no puddle?")
        holes = water_hole_share(width, height, data, standing_water)
        if holes > WATER_HOLE_MAX_SHARE:
            return (f"{100.0 * holes:.2f}% near-black holes in the water in region "
                    f"{standing_water[:4]} (want <= {100.0 * WATER_HOLE_MAX_SHARE:.2f}%): "
                    "the water's specular is occluded?")
    return check_editor(width, height, data) if editor else None


def check_results(lines, expected=(), images=None):
    """Failures of a ci-screenshots.sh results table, one string per problem
    (empty when every expected scene rendered or was skipped for missing
    assets). With `images` (the run's directory), an "ok" row must also have
    its <scene>.png there (#440: rows without images were published as a
    run)."""
    failures = []
    seen = set()
    for number, line in enumerate(lines, 1):
        line = line.rstrip("\n")
        if not line:
            continue
        fields = line.split("\t")
        if len(fields) < 2:
            failures.append(f"line {number}: malformed row {line!r}")
            continue
        scene, status = fields[0], fields[1]
        seen.add(scene)
        if status != "ok" and not status.startswith("skipped"):
            failures.append(f"{scene}: {status}")
        elif status == "ok" and images is not None and scene != "time-of-day-order" and \
                not os.path.isfile(os.path.join(images, f"{scene}.png")):
            failures.append(f"{scene}: ok, but no {scene}.png in the run")
    for scene in expected:
        if scene not in seen:
            failures.append(f"{scene}: no result (the capture run stopped before it)")
    if not seen and not expected:
        failures.append("no capture results")
    return failures


def slow_results(lines, share=SLOW_SHARE):
    """Warnings for "ok" rows that used at least `share` of their timeout (the
    optional fifth column; rows without it are not checked)."""
    warnings = []
    for line in lines:
        fields = line.rstrip("\n").split("\t")
        if len(fields) < 5 or fields[1] != "ok":
            continue
        try:
            seconds, timeout = float(fields[2]), float(fields[4])
        except ValueError:
            continue
        if timeout > 0 and seconds >= share * timeout:
            warnings.append(f"{fields[0]}: {fields[2]} s of its {fields[4]} s timeout "
                            f"({seconds / timeout:.0%}); raise its SCENE_TIMEOUT "
                            f"before it times out and drops its image")
    return warnings


def main_results(path, expected, images=None):
    try:
        with open(path, encoding="utf-8") as f:
            lines = f.readlines()
    except OSError as e:
        print(f"check_capture: {e}", file=sys.stderr)
        return 2
    for warning in slow_results(lines):
        print(f"check_capture: slow: {warning}")
    failures = check_results(lines, expected, images)
    for failure in failures:
        print(f"check_capture: {failure}", file=sys.stderr)
    return 1 if failures else 0


def main():
    if len(sys.argv) > 1 and sys.argv[1] == "--results":
        parser = argparse.ArgumentParser(description="check a capture run's results table")
        parser.add_argument("--results", required=True, metavar="RESULTS.TSV")
        parser.add_argument("--expect", nargs="*", default=[], metavar="SCENE",
                            help="scenes that must have a row")
        parser.add_argument("--images", metavar="DIR",
                            help="the run's directory: every ok row needs its <scene>.png")
        args = parser.parse_args()
        return main_results(args.results, args.expect, args.images)
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--editor", action="store_true", help="the frame must show the editor UI")
    parser.add_argument("--min-ground-luma", type=float, default=None,
                        help="mean luma of the bottom 40%% of the rows must exceed this")
    parser.add_argument("--max-ground-luma", type=float, default=None,
                        help="mean luma of the bottom 40%% of the rows must not exceed this")
    parser.add_argument("--min-mean-luma", type=float, default=None,
                        help="the frame's mean luma must reach this")
    parser.add_argument("--max-mean-luma", type=float, default=None,
                        help="the frame's mean luma must not exceed this")
    parser.add_argument("--glow-box", default=None,
                        help="x0,y0,x1,y1 (fractions of the frame) around an emitter to check")
    parser.add_argument("--min-glow-peak", type=float, default=None,
                        help="the emitter's brightest pixel must reach this luma")
    parser.add_argument("--min-halo", type=float, default=None,
                        help="the emitter's near ring must be this much brighter than further out")
    parser.add_argument("--max-glare", type=float, default=None,
                        help="at most this share of the glow box may be glare (luma >= 200)")
    parser.add_argument("--print-mean", action="store_true",
                        help="print the frame's mean luma as 'mean_luma N' on stdout")
    parser.add_argument("--max-clipped", type=float, default=None,
                        help="at most this fraction of the pixels may be clipped to white")
    parser.add_argument("--max-horizon-step", type=float, default=None,
                        help="the sky above the land's far edge may brighten by at most this")
    parser.add_argument("--max-blue-sky-share", type=float, default=None,
                        help="fail if more than this share of the top rows is open blue sky "
                             "(blue - red > 60): an overcast row")
    parser.add_argument("--min-sky-low-luma", type=float, default=None,
                        help="fail if the 2nd-percentile luma of the top rows is below this: "
                             "black (unlit) clouds in a night sky")
    parser.add_argument("--min-cloud-form", type=float, default=None,
                        help="fail if the clouds' mean interior 9x9 luma std (their "
                             "self-shadowed form) is below this: flat clouds")
    parser.add_argument("--near-white", type=parse_region, metavar="X0,Y0,X1,Y1,SHARE",
                        help="region (fractions) that must hold at least SHARE near-white pixels")
    parser.add_argument("--red-excess", type=parse_tint, metavar="X0,Y0,X1,Y1,MIN",
                        help="region (fractions) whose mean red exceeds its mean green by MIN")
    parser.add_argument("--standing-water", type=parse_region, metavar="X0,Y0,X1,Y1,SHARE",
                        help="region (fractions) that must hold at least SHARE still-water pixels")
    parser.add_argument("input")
    args = parser.parse_args()
    try:
        width, height, data = read_ppm(args.input)
    except (OSError, ValueError) as e:
        print(f"check_capture: {e}", file=sys.stderr)
        return 2
    glow_box = None
    if args.glow_box is not None:
        try:
            glow_box = tuple(float(v) for v in args.glow_box.split(","))
        except ValueError:
            glow_box = ()
        if len(glow_box) != 4 or not (0 <= glow_box[0] < glow_box[2] <= 1
                                      and 0 <= glow_box[1] < glow_box[3] <= 1):
            print(f"check_capture: --glow-box wants x0,y0,x1,y1 in [0, 1], got {args.glow_box}",
                  file=sys.stderr)
            return 2
    if args.print_mean:
        print(f"mean_luma {mean_luma(width, height, data):.2f}")
    reason = check(width, height, data, args.editor, args.min_ground_luma, args.max_clipped,
                   args.max_ground_luma, glow_box, args.min_glow_peak, args.min_halo,
                   args.min_mean_luma, args.max_mean_luma, args.max_glare, args.near_white,
                   args.max_horizon_step, max_blue_sky_share=args.max_blue_sky_share,
                   min_sky_low_luma=args.min_sky_low_luma, min_cloud_form=args.min_cloud_form,
                   red_excess_region=args.red_excess, standing_water=args.standing_water)
    if reason is not None:
        print(f"check_capture: {args.input}: {reason}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
