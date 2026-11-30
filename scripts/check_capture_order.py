#!/usr/bin/env python3
"""Time-of-day ordering of the CI captures (#211).

Reads `name<TAB>mean luma` lines (written by ci-screenshots.sh from
check_capture.py --print-mean) and checks that the day reads as a day:
noon is brighter than sunrise and sunset by at least MIN_NOON_OVER_SUNSET,
both are at least as bright as civil twilight, and twilight is brighter
than the moonless night. Rows that were not rendered are skipped (nothing
to compare). A frame normalised back to noon brightness (#211: sunset 145.6
and sunrise 145.0 over noon 141.5) fails.

Usage: check_capture_order.py LUMA.tsv
Exit 0 = passed or nothing to check, 1 = failed (reason on stderr),
2 = unreadable input.
"""

import sys

MIN_NOON_OVER_SUNSET = 10.0  # luma; ~0.25 EV at mid-grey, above run-to-run noise


def read_means(path):
    means = {}
    with open(path, encoding="utf-8") as f:
        for line in f:
            parts = line.rstrip("\n").split("\t")
            if len(parts) == 2:
                means[parts[0]] = float(parts[1])
    return means


def check_order(means):
    """None if the rows order noon > sunrise, sunset >= twilight > night,
    else the reason."""
    noon, twilight, night = (means.get(k) for k in ("noon", "twilight", "night"))
    for low_sun in ("sunrise", "sunset"):
        value = means.get(low_sun)
        if value is None:
            continue
        if noon is not None and noon < value + MIN_NOON_OVER_SUNSET:
            return (f"{low_sun} (mean luma {value:.1f}) is not darker than noon ({noon:.1f}) "
                    f"by {MIN_NOON_OVER_SUNSET:g}: the low sun reads as midday")
        if twilight is not None and value < twilight:
            return (f"{low_sun} (mean luma {value:.1f}) is darker than civil twilight "
                    f"({twilight:.1f})")
    if twilight is not None and night is not None and night >= twilight:
        return (f"the moonless night (mean luma {night:.1f}) is not darker than civil "
                f"twilight ({twilight:.1f})")
    return None


def main():
    if len(sys.argv) != 2:
        print("usage: check_capture_order.py LUMA.tsv", file=sys.stderr)
        return 2
    try:
        means = read_means(sys.argv[1])
    except (OSError, ValueError) as e:
        print(f"check_capture_order: {e}", file=sys.stderr)
        return 2
    reason = check_order(means)
    if reason is not None:
        print(f"check_capture_order: {reason}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
