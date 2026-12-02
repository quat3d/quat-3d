#!/usr/bin/env python3
"""Look targets (ROADMAP S10, #321): measuring a capture against its target.

Needs the packages pinned in scripts/requirements-looks.txt: numpy, Pillow,
scikit-image (CIELAB and CIEDE2000: Sharma, Wu & Dalal, "The CIEDE2000
color-difference formula: implementation notes, supplementary test data, and
mathematical observations", Color Research & Application 30(1), 2005) and
NVIDIA's reference FLIP (flip-evaluator: Andersson, Nilsson, Akenine-Moller,
Oskarsson, Astrom & Fairchild, "FLIP: A Difference Evaluator for Alternating
Images", Proc. ACM Comput. Graph. Interact. Tech. 3(2), HPG 2020).

All measurements are on the 8-bit sRGB PNG CI publishes (the frame
ci-screenshots.sh wrote, halved when 1280 px or wider), the same image a
reference is blessed from.
"""

from __future__ import annotations

import math
import os
import sys
from dataclasses import dataclass

import flip_evaluator
import numpy as np
from PIL import Image
from scipy import ndimage
from skimage import color

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import check_capture  # noqa: E402
from look_target_schema import FLIP_METRICS  # noqa: E402

LUMA_WEIGHTS = np.array([0.2126, 0.7152, 0.0722])  # Rec. 709, as check_capture
CLIP_LEVEL = check_capture.CLIP_LEVEL               # every channel >= this: clipped
CRUSH_LEVEL = 4                                     # every channel <= this: crushed
# #310: a speck is this many levels below its 5x5 median. Calibrated on the
# halved PNG, where the 2x box filter halves a speck's depth: terrain-materials'
# near cloud reads 0.015 at master daa7bfbe (speckled) and 0.0000 at 1be5dab8
# (before clouds v2); at 10 levels both read ~0.0003 (tests/scripts/look_targets_test.py).
SPECKLE_DROP = 3.0
MAX_PIXELS = 4096 * 4096


def load_png(path):
    """An RGB uint8 array (H, W, 3) from a PNG (or any file Pillow reads)."""
    with Image.open(path) as img:
        if img.width * img.height > MAX_PIXELS:
            raise ValueError(f"{path}: {img.width}x{img.height} is too large")
        return np.asarray(img.convert("RGB"), dtype=np.uint8)


@dataclass
class Check:
    """One measured check: `name` (e.g. 'regions.sky.mean_luma'), the value,
    the accepted bounds and whether it passed."""
    name: str
    value: float
    lo: float
    hi: float
    ok: bool
    unit: str = ""

    def describe(self):
        return f"{self.name} {_fmt(self.value)} outside {_fmt_band(self.lo, self.hi)}"


def _fmt(x):
    if x is None or not math.isfinite(x):
        return "-" if x is None else ("inf" if x > 0 else "-inf")
    return f"{x:.4f}" if abs(x) < 1 else f"{x:.2f}"


def _fmt_band(lo, hi):
    if math.isinf(lo) and math.isinf(hi):
        return "(any)"
    if math.isinf(lo):
        return f"<= {_fmt(hi)}"
    if math.isinf(hi):
        return f">= {_fmt(lo)}"
    return f"[{_fmt(lo)}, {_fmt(hi)}]"


class Frame:
    """A capture and the per-pixel maps its metrics read, computed once."""

    def __init__(self, rgb, reference=None):
        self.rgb = rgb
        self.height, self.width = rgb.shape[:2]
        self.luma = rgb.astype(np.float64) @ LUMA_WEIGHTS
        self.reference = reference
        self._lab = self._noise = self._speckle = self._flip = self._bytes = None

    def lab(self):
        if self._lab is None:
            self._lab = color.rgb2lab(self.rgb)
        return self._lab

    def noise_map(self):
        if self._noise is None:
            self._noise = self.luma - ndimage.uniform_filter(self.luma, size=3, mode="nearest")
        return self._noise

    def speckle_map(self):
        if self._speckle is None:
            median = ndimage.median_filter(self.luma, size=5, mode="nearest")
            self._speckle = (median - self.luma) > SPECKLE_DROP
        return self._speckle

    def flip_map(self):
        if self._flip is None:
            ref = self.reference.astype(np.float32) / 255.0
            test = self.rgb.astype(np.float32) / 255.0
            error, _, _ = flip_evaluator.evaluate(ref, test, "LDR", applyMagma=False)
            self._flip = np.asarray(error, dtype=np.float64).reshape(self.height, self.width)
        return self._flip

    def raw(self):
        """Packed RGB bytes for scripts/check_capture.py's measures."""
        if self._bytes is None:
            self._bytes = self.rgb.tobytes()
        return self._bytes

    def window(self, rect):
        """Pixel bounds of a rect given in fractions (at least one pixel)."""
        x0 = min(int(round(rect[0] * self.width)), self.width - 1)
        y0 = min(int(round(rect[1] * self.height)), self.height - 1)
        x1 = max(int(round(rect[2] * self.width)), x0 + 1)
        y1 = max(int(round(rect[3] * self.height)), y0 + 1)
        return slice(y0, y1), slice(x0, x1)


def metric(frame, name, rect=None):
    """The value of one scalar metric over the frame or a rect (fractions)."""
    win = frame.window(rect) if rect is not None else (slice(None), slice(None))
    luma = frame.luma[win]
    rgb = frame.rgb[win]
    if name == "mean_luma":
        return float(luma.mean())
    if name == "median_luma":
        return float(np.median(luma))
    if name == "p5_luma":
        return float(np.percentile(luma, 5))
    if name == "p95_luma":
        return float(np.percentile(luma, 95))
    if name == "clipped":
        return float((rgb >= CLIP_LEVEL).all(axis=-1).mean())
    if name == "crushed":
        return float((rgb <= CRUSH_LEVEL).all(axis=-1).mean())
    if name == "contrast":
        return float(luma.std() / 255.0)
    if name == "chroma":
        lab = frame.lab()[win]
        return float(np.hypot(lab[..., 1], lab[..., 2]).mean())
    if name == "noise":
        return float(frame.noise_map()[win].std())
    if name == "speckle":
        return float(frame.speckle_map()[win].mean())
    if name == "red_minus_green":
        return float(rgb[..., 0].mean() - rgb[..., 1].mean())
    if name in ("lab_l", "lab_a", "lab_b"):
        return float(mean_lab(frame, rect)["lab_l lab_a lab_b".split().index(name)])
    if name == "near_white":
        hi = rgb.max(axis=-1).astype(np.int32)
        lo = rgb.min(axis=-1).astype(np.int32)
        blue_over_red = rgb[..., 2].astype(np.int32) - rgb[..., 0].astype(np.int32)
        hits = ((hi >= check_capture.NEAR_WHITE_MIN) & (lo >= check_capture.NEAR_WHITE_FLAT * hi)
                & (blue_over_red <= check_capture.NEAR_WHITE_MAX_BLUE))
        return float(hits.mean())
    if name in ("glow_peak", "glow_halo"):
        peak, halo = check_capture.glow(frame.width, frame.height, frame.raw(), rect)
        return float(peak if name == "glow_peak" else halo)
    if name == "glare":
        return float(check_capture.glare_share(frame.width, frame.height, frame.raw(), rect))
    if name == "horizon_step":
        return float(check_capture.horizon_step(frame.width, frame.height, frame.raw()))
    if name == "flip_mean":
        return float(frame.flip_map()[win].mean())
    if name == "flip_p99":
        return float(np.percentile(frame.flip_map()[win], 99))
    raise KeyError(name)


def mean_lab(frame, rect=None):
    """Mean CIELAB (D65) colour of the frame or a rect."""
    win = frame.window(rect) if rect is not None else (slice(None), slice(None))
    return frame.lab()[win].reshape(-1, 3).mean(axis=0)


def delta_e(lab1, lab2):
    """CIEDE2000 colour difference (Sharma et al. 2005, via scikit-image)."""
    return float(color.deltaE_ciede2000(np.asarray(lab1, dtype=np.float64),
                                        np.asarray(lab2, dtype=np.float64)))


def hue_deg(lab):
    """CIELAB hue angle h_ab in degrees, [0, 360)."""
    return math.degrees(math.atan2(lab[2], lab[1])) % 360.0


def evaluate(target, frame):
    """Every check of `target` on `frame` (a reference, if the target has
    one, is already attached to the frame). Returns a list of Check."""
    checks = []

    def band_checks(prefix, bands, rect):
        for name, band in bands.items():
            if name in FLIP_METRICS and frame.reference is None:
                continue
            lo, hi = band.bounds()
            value = metric(frame, name, rect)
            checks.append(Check(f"{prefix}{name}", value, lo, hi, lo <= value <= hi))

    if target.reference is not None:
        band_checks("reference.", target.reference.bands, None)
    band_checks("global.", target.bands, None)
    for rname, region in target.regions.items():
        prefix = f"regions.{rname}."
        band_checks(prefix, region.bands, region.rect)
        if region.colour is not None or region.hue is not None:
            lab = mean_lab(frame, region.rect)
            if region.colour is not None:
                de = delta_e(lab, region.colour.lab)
                checks.append(Check(prefix + "colour_delta_e", de, 0.0, region.colour.max_delta_e,
                                    de <= region.colour.max_delta_e))
            if region.hue is not None:
                h = hue_deg(lab)
                checks.append(Check(prefix + "hue", h, region.hue.lo, region.hue.hi,
                                    region.hue.accepts(h)))
    for i, rel in enumerate(target.relations):
        a = metric(frame, rel.metric, target.regions[rel.a].rect)
        b = metric(frame, rel.metric, target.regions[rel.b].rect)
        if rel.ratio:
            value = a / b if b != 0 else math.copysign(math.inf, a) if a else 1.0
        else:
            value = a - b
        lo, hi = (rel.by, math.inf) if rel.op == ">=" else (-math.inf, rel.by)
        what = f"{rel.a} {'/' if rel.ratio else '-'} {rel.b} {rel.metric}"
        checks.append(Check(f"relations[{i}] ({what})", value, lo, hi, lo <= value <= hi))
    return checks
