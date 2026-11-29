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
by uncalibrated lights (#166's twilight, ground 183). With --max-clipped F,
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

With --results RESULTS.TSV (ci-screenshots.sh's table: scene, status,
seconds, description), the run as a whole: every row's status is "ok" or a
skip for assets that were not fetched; a crashed, timed-out, imageless or
bad capture fails, as does a scene named with --expect that has no row (the
script stopped before reaching it) and an empty table.

Usage: check_capture.py [--editor] [--min-ground-luma N] [--max-ground-luma N]
                        [--max-clipped F] [--max-horizon-step N] INPUT.ppm
       check_capture.py --results RESULTS.TSV [--expect SCENE ...]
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


def ground_luma(width, height, data):
    """Mean Rec. 709 luma of the bottom GROUND_SHARE of the rows (8-bit)."""
    first = height - max(1, int(height * GROUND_SHARE))
    total = 0.0
    for i in range(first * width * 3, height * width * 3, 3):
        total += 0.2126 * data[i] + 0.7152 * data[i + 1] + 0.0722 * data[i + 2]
    return total / ((height - first) * width)


def luma_at(width, data, x, y):
    i = 3 * (y * width + x)
    return 0.2126 * data[i] + 0.7152 * data[i + 1] + 0.0722 * data[i + 2]


def horizon_step(width, height, data):
    """Median over columns of the largest brightening just above the land's
    far edge (see --max-horizon-step), in 8-bit luma levels."""
    lag = max(1, round(HORIZON_LAG * height))
    band = max(lag + 1, round(HORIZON_BAND * height))
    lo, hi = height // 4, (3 * height) // 4
    steps = []
    for k in range(HORIZON_COLUMNS):
        x = (2 * k + 1) * width // (2 * HORIZON_COLUMNS)
        col = [luma_at(width, data, x, y) for y in range(height)]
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


def check(width, height, data, editor, min_ground_luma=None, max_clipped=None,
          max_ground_luma=None, max_horizon_step=None):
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
    return check_editor(width, height, data) if editor else None


def check_results(lines, expected=()):
    """Failures of a ci-screenshots.sh results table, one string per problem
    (empty when every expected scene rendered or was skipped for missing
    assets)."""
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
    for scene in expected:
        if scene not in seen:
            failures.append(f"{scene}: no result (the capture run stopped before it)")
    if not seen and not expected:
        failures.append("no capture results")
    return failures


def main_results(path, expected):
    try:
        with open(path, encoding="utf-8") as f:
            lines = f.readlines()
    except OSError as e:
        print(f"check_capture: {e}", file=sys.stderr)
        return 2
    failures = check_results(lines, expected)
    for failure in failures:
        print(f"check_capture: {failure}", file=sys.stderr)
    return 1 if failures else 0


def main():
    if len(sys.argv) > 1 and sys.argv[1] == "--results":
        parser = argparse.ArgumentParser(description="check a capture run's results table")
        parser.add_argument("--results", required=True, metavar="RESULTS.TSV")
        parser.add_argument("--expect", nargs="*", default=[], metavar="SCENE",
                            help="scenes that must have a row")
        args = parser.parse_args()
        return main_results(args.results, args.expect)
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--editor", action="store_true", help="the frame must show the editor UI")
    parser.add_argument("--min-ground-luma", type=float, default=None,
                        help="mean luma of the bottom 40%% of the rows must exceed this")
    parser.add_argument("--max-ground-luma", type=float, default=None,
                        help="mean luma of the bottom 40%% of the rows must not exceed this")
    parser.add_argument("--max-clipped", type=float, default=None,
                        help="at most this fraction of the pixels may be clipped to white")
    parser.add_argument("--max-horizon-step", type=float, default=None,
                        help="the sky above the land's far edge may brighten by at most this")
    parser.add_argument("input")
    args = parser.parse_args()
    try:
        width, height, data = read_ppm(args.input)
    except (OSError, ValueError) as e:
        print(f"check_capture: {e}", file=sys.stderr)
        return 2
    reason = check(width, height, data, args.editor, args.min_ground_luma, args.max_clipped,
                   args.max_ground_luma, args.max_horizon_step)
    if reason is not None:
        print(f"check_capture: {args.input}: {reason}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
