#!/usr/bin/env python3
"""Look targets (ROADMAP S10, #321): the schema of tests/looks/<scene>.json.

Standard library only: CI's publish job and every test runner can validate a
target without the image packages scripts/look_metrics.py needs. Target files
are untrusted input, so every field is checked and a refusal names the scene,
the field and the reason. The format is documented in tests/looks/README.md.
"""

from __future__ import annotations

import json
import math
import re
from dataclasses import dataclass, field

MAX_FILE_BYTES = 256 * 1024
MAX_REGIONS = 32
MAX_RELATIONS = 32
MAX_NOTE = 400
NAME_RE = re.compile(r"^[a-z][a-z0-9_-]{0,47}$")
SHA256_RE = re.compile(r"^[0-9a-f]{64}$")
# A published capture: runs/<pr-N or branch>/<short sha>/<scene>.png on the
# ci-screenshots branch (scripts/ci-publish-screenshots.sh).
RUN_RE = re.compile(r"^runs/[A-Za-z0-9._-]{1,80}/[0-9a-f]{8}$")

LUMA = (0.0, 255.0)
SHARE = (0.0, 1.0)
UNBOUNDED = (-math.inf, math.inf)

# Scalar metrics a band can bound, with the range their values live in. Luma
# is Rec. 709 on the 8-bit sRGB values (as scripts/check_capture.py), so the
# legacy capture thresholds carry over.
STAT_METRICS = {
    "mean_luma": LUMA,
    "median_luma": LUMA,
    "p5_luma": LUMA,
    "p95_luma": LUMA,
    "clipped": SHARE,         # every channel >= 250
    "crushed": SHARE,         # every channel <= 4
    "contrast": (0.0, 0.5),   # RMS contrast: std of luma / 255
    "chroma": (0.0, 200.0),   # mean CIELAB C*ab (saturation)
    "noise": LUMA,            # std of luma minus its 3x3 box mean
    "speckle": SHARE,         # share > 10 levels below the 5x5 median
}
REGION_ONLY_METRICS = {
    "red_minus_green": (-255.0, 255.0),  # mean R - mean G (colour bleed)
    "near_white": SHARE,                 # snow-white share (check_capture)
    "glow_peak": LUMA,                   # brightest object in the box
    "glow_halo": (0.0, 100.0),           # near ring over far ring
    "glare": SHARE,                      # share at luma >= 200
}
GLOBAL_ONLY_METRICS = {
    "horizon_step": LUMA,                # check_capture --max-horizon-step
}
FLIP_METRICS = {
    "flip_mean": SHARE,                  # mean FLIP error vs the reference
    "flip_p99": SHARE,                   # 99th percentile of the FLIP map
}
GLOBAL_METRICS = {**STAT_METRICS, **GLOBAL_ONLY_METRICS}
REGION_METRICS = {**STAT_METRICS, **REGION_ONLY_METRICS}
# Relations compare one scalar between two regions.
RELATION_METRICS = {**STAT_METRICS, "red_minus_green": REGION_ONLY_METRICS["red_minus_green"],
                    "lab_l": (0.0, 100.0), "lab_a": (-128.0, 128.0), "lab_b": (-128.0, 128.0)}


class TargetError(ValueError):
    """A target file that cannot be used: '<scene>: <field>: <reason>'."""


@dataclass
class Band:
    """Accepted range of one metric: [value - tol, value + tol] intersected
    with [min, max]. `value` is what bless rewrites; min / max are invariants
    it never touches."""
    lo: float = -math.inf
    hi: float = math.inf
    value: float | None = None
    tol: float | None = None

    def bounds(self):
        lo, hi = self.lo, self.hi
        if self.value is not None:
            lo, hi = max(lo, self.value - self.tol), min(hi, self.value + self.tol)
        return lo, hi

    def accepts(self, x):
        lo, hi = self.bounds()
        return lo <= x <= hi


@dataclass
class Colour:
    lab: tuple
    max_delta_e: float


@dataclass
class Hue:
    lo: float
    hi: float   # lo > hi wraps through 0 degrees

    def accepts(self, deg):
        return self.lo <= deg <= self.hi if self.lo <= self.hi else (deg >= self.lo or deg <= self.hi)


@dataclass
class Region:
    rect: tuple
    bands: dict = field(default_factory=dict)
    colour: Colour | None = None
    hue: Hue | None = None


@dataclass
class Relation:
    a: str
    b: str
    metric: str
    op: str
    by: float
    ratio: bool = False


@dataclass
class Reference:
    run: str
    sha256: str
    bands: dict = field(default_factory=dict)


@dataclass
class Target:
    scene: str
    reference: Reference | None
    bands: dict
    regions: dict
    relations: list


class _Reader:
    def __init__(self, scene):
        self.scene = scene

    def fail(self, where, reason):
        raise TargetError(f"{self.scene}: {where}: {reason}" if where else f"{self.scene}: {reason}")

    def obj(self, value, where, allowed):
        if not isinstance(value, dict):
            self.fail(where, f"expected an object, got {_kind(value)}")
        for key in value:
            if key not in allowed:
                self.fail(_join(where, key), "unknown field (expected one of: "
                          + ", ".join(sorted(allowed)) + ")")
        return value

    def number(self, value, where, domain=UNBOUNDED):
        if isinstance(value, bool) or not isinstance(value, (int, float)):
            self.fail(where, f"expected a number, got {_kind(value)}")
        value = float(value)
        if not math.isfinite(value):
            self.fail(where, "must be finite")
        if not domain[0] <= value <= domain[1]:
            self.fail(where, f"{value:g} is outside [{domain[0]:g}, {domain[1]:g}]")
        return value

    def string(self, value, where, limit=MAX_NOTE):
        if not isinstance(value, str):
            self.fail(where, f"expected a string, got {_kind(value)}")
        if len(value) > limit:
            self.fail(where, f"longer than {limit} characters")
        return value

    def name(self, value, where):
        self.string(value, where, 48)
        if not NAME_RE.match(value):
            self.fail(where, f"{value!r} is not a name (lower case letters, digits, '_' or '-')")
        return value

    def band(self, value, where, domain):
        self.obj(value, where, {"min", "max", "value", "tol", "note"})
        band = Band()
        if "note" in value:
            self.string(value["note"], _join(where, "note"))
        if "min" in value:
            band.lo = self.number(value["min"], _join(where, "min"), domain)
        if "max" in value:
            band.hi = self.number(value["max"], _join(where, "max"), domain)
        if ("value" in value) != ("tol" in value):
            self.fail(where, "'value' and 'tol' come together")
        if "value" in value:
            band.value = self.number(value["value"], _join(where, "value"), domain)
            band.tol = self.number(value["tol"], _join(where, "tol"), (0.0, math.inf))
        if band.value is None and "min" not in value and "max" not in value:
            self.fail(where, "a band needs 'min', 'max' or 'value' + 'tol'")
        if band.lo > band.hi:
            self.fail(where, f"min {band.lo:g} exceeds max {band.hi:g}")
        lo, hi = band.bounds()
        if lo > hi:
            self.fail(where, f"value {band.value:g} +- {band.tol:g} lies outside [min, max]")
        return band

    def bands(self, value, where, metrics, extra=()):
        out = {}
        for key, spec in value.items():
            if key in extra:
                continue
            if key not in metrics:
                self.fail(_join(where, key), "unknown metric (expected one of: "
                          + ", ".join(sorted(metrics)) + ")")
            out[key] = self.band(spec, _join(where, key), metrics[key])
        return out

    def rect(self, value, where):
        if not isinstance(value, list) or len(value) != 4:
            self.fail(where, "expected [x0, y0, x1, y1] (fractions of the frame)")
        r = tuple(self.number(v, f"{where}[{i}]", SHARE) for i, v in enumerate(value))
        if r[0] >= r[2] or r[1] >= r[3]:
            self.fail(where, "needs x0 < x1 and y0 < y1")
        return r

    def region(self, value, where, has_reference):
        allowed = set(REGION_METRICS) | {"rect", "note", "colour", "hue"}
        if has_reference:
            allowed |= set(FLIP_METRICS)
        elif isinstance(value, dict):
            for key in FLIP_METRICS:
                if key in value:
                    self.fail(_join(where, key), "needs a 'reference'")
        self.obj(value, where, allowed)
        if "rect" not in value:
            self.fail(where, "missing 'rect'")
        region = Region(self.rect(value["rect"], _join(where, "rect")))
        if "note" in value:
            self.string(value["note"], _join(where, "note"))
        region.bands = self.bands(value, where, {**REGION_METRICS, **FLIP_METRICS},
                                  extra=("rect", "note", "colour", "hue"))
        if "colour" in value:
            c = self.obj(value["colour"], _join(where, "colour"), {"lab", "max_delta_e"})
            lab = c.get("lab")
            if not isinstance(lab, list) or len(lab) != 3:
                self.fail(_join(where, "colour.lab"), "expected [L, a, b] (CIELAB, D65)")
            lab = (self.number(lab[0], _join(where, "colour.lab[0]"), (0.0, 100.0)),
                   self.number(lab[1], _join(where, "colour.lab[1]"), (-128.0, 128.0)),
                   self.number(lab[2], _join(where, "colour.lab[2]"), (-128.0, 128.0)))
            if "max_delta_e" not in c:
                self.fail(_join(where, "colour"), "missing 'max_delta_e'")
            region.colour = Colour(lab, self.number(c["max_delta_e"], _join(where, "colour.max_delta_e"),
                                                    (0.0, 100.0)))
        if "hue" in value:
            h = self.obj(value["hue"], _join(where, "hue"), {"min", "max"})
            if "min" not in h or "max" not in h:
                self.fail(_join(where, "hue"), "needs 'min' and 'max' (degrees; min > max wraps)")
            region.hue = Hue(self.number(h["min"], _join(where, "hue.min"), (0.0, 360.0)),
                             self.number(h["max"], _join(where, "hue.max"), (0.0, 360.0)))
        return region

    def relation(self, value, where, regions):
        self.obj(value, where, {"a", "b", "metric", "op", "by", "ratio", "note"})
        for key in ("a", "b", "metric", "op", "by"):
            if key not in value:
                self.fail(where, f"missing '{key}'")
        a = self.name(value["a"], _join(where, "a"))
        b = self.name(value["b"], _join(where, "b"))
        for side, name in (("a", a), ("b", b)):
            if name not in regions:
                self.fail(_join(where, side), f"no region named {name!r}")
        if a == b:
            self.fail(where, "'a' and 'b' name the same region")
        metric = self.string(value["metric"], _join(where, "metric"), 48)
        if metric not in RELATION_METRICS:
            self.fail(_join(where, "metric"), f"{metric!r} is not one of: "
                      + ", ".join(sorted(RELATION_METRICS)))
        op = value["op"]
        if op not in (">=", "<="):
            self.fail(_join(where, "op"), f"expected '>=' or '<=', got {op!r}")
        ratio = value.get("ratio", False)
        if not isinstance(ratio, bool):
            self.fail(_join(where, "ratio"), f"expected true or false, got {_kind(ratio)}")
        if "note" in value:
            self.string(value["note"], _join(where, "note"))
        return Relation(a, b, metric, op, self.number(value["by"], _join(where, "by")), ratio)

    def reference(self, value, where):
        self.obj(value, where, {"run", "sha256", "note"} | set(FLIP_METRICS))
        for key in ("run", "sha256"):
            if key not in value:
                self.fail(where, f"missing '{key}'")
        run = self.string(value["run"], _join(where, "run"), 120)
        if not RUN_RE.match(run):
            self.fail(_join(where, "run"), f"{run!r} is not a published run "
                      "(runs/<pr-N or branch>/<8-hex sha>)")
        sha = self.string(value["sha256"], _join(where, "sha256"), 64)
        if not SHA256_RE.match(sha):
            self.fail(_join(where, "sha256"), "expected 64 lower-case hex digits")
        if "note" in value:
            self.string(value["note"], _join(where, "note"))
        return Reference(run, sha, self.bands(value, where, FLIP_METRICS, extra=("run", "sha256", "note")))


def _join(where, key):
    return f"{where}.{key}" if where else key


def _kind(value):
    return {dict: "an object", list: "an array", str: "a string", bool: "a boolean",
            type(None): "null"}.get(type(value), "a number")


def parse_target(scene, doc):
    """Validates a decoded target for `scene` (its file name). Raises
    TargetError naming the scene, field and reason."""
    r = _Reader(scene)
    r.obj(doc, "", {"scene", "note", "reference", "global", "regions", "relations"})
    if doc.get("scene") != scene:
        r.fail("scene", f"is {doc.get('scene')!r}, but the file is {scene}.json")
    if "note" in doc:
        r.string(doc["note"], "note")
    reference = r.reference(doc["reference"], "reference") if "reference" in doc else None
    bands = r.bands(r.obj(doc.get("global", {}), "global", set(GLOBAL_METRICS)), "global", GLOBAL_METRICS)
    regions_doc = doc.get("regions", {})
    if not isinstance(regions_doc, dict):
        r.fail("regions", f"expected an object, got {_kind(regions_doc)}")
    if len(regions_doc) > MAX_REGIONS:
        r.fail("regions", f"more than {MAX_REGIONS} regions")
    regions = {}
    for name, spec in regions_doc.items():
        r.name(name, f"regions.{name}")
        regions[name] = r.region(spec, f"regions.{name}", reference is not None)
    relations_doc = doc.get("relations", [])
    if not isinstance(relations_doc, list):
        r.fail("relations", f"expected an array, got {_kind(relations_doc)}")
    if len(relations_doc) > MAX_RELATIONS:
        r.fail("relations", f"more than {MAX_RELATIONS} relations")
    relations = [r.relation(v, f"relations[{i}]", regions) for i, v in enumerate(relations_doc)]
    if reference is None and not bands and not regions:
        r.fail("", "a target needs a 'reference', 'global' bands or 'regions'")
    return Target(scene, reference, bands, regions, relations)


def _no_duplicates(pairs):
    seen = {}
    for key, value in pairs:
        if key in seen:
            raise TargetError(f"duplicate key {key!r}")
        seen[key] = value
    return seen


def _no_constant(name):
    raise TargetError(f"{name} is not a number JSON allows")


def decode(scene, text):
    """Decodes a target file's text (strict JSON: no duplicate keys, NaN or
    Infinity) and validates it."""
    if len(text.encode("utf-8")) > MAX_FILE_BYTES:
        raise TargetError(f"{scene}: larger than {MAX_FILE_BYTES // 1024} KiB")
    try:
        doc = json.loads(text, object_pairs_hook=_no_duplicates, parse_constant=_no_constant)
    except TargetError as e:
        raise TargetError(f"{scene}: {e}") from None
    except json.JSONDecodeError as e:
        raise TargetError(f"{scene}: not JSON: {e.msg} at line {e.lineno} column {e.colno}") from None
    except RecursionError:
        raise TargetError(f"{scene}: nested too deeply") from None
    return parse_target(scene, doc), doc


def load(path):
    """Reads and validates tests/looks/<scene>.json. Returns (Target, doc)."""
    scene = path.stem
    if not NAME_RE.match(scene):
        raise TargetError(f"{path.name}: the file name is not a scene name")
    try:
        with open(path, "rb") as f:
            raw = f.read(MAX_FILE_BYTES + 1)
    except OSError as e:
        raise TargetError(f"{scene}: {e.strerror}") from None
    try:
        text = raw.decode("utf-8")
    except UnicodeDecodeError:
        raise TargetError(f"{scene}: not UTF-8") from None
    return decode(scene, text)


def store_path(scene, sha256):
    """Where the publish job keeps a blessed reference on ci-screenshots:
    outside runs/, so run retention never deletes it."""
    return f"looks/{scene}-{sha256[:16]}.png"
