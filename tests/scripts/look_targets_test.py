#!/usr/bin/env python3
"""Tests for the look targets (ROADMAP S10, #321): scripts/look_target_schema.py
(malformed targets are refused with the scene, field and reason),
scripts/look_metrics.py (each metric on synthetic images, CIEDE2000 on
Sharma et al.'s published test pairs, FLIP) and scripts/look_targets.py (the
check / bless round trip, the results-table rewrite and the reference store),
plus every committed target under tests/looks/.

The schema tests need only the standard library and run everywhere. The
metric and round-trip tests need scripts/requirements-looks.txt; they skip
without it unless QUAT_LOOKS_REQUIRE_DEPS=1 (CI's look-target step), where a
missing package fails instead.
"""

import copy
import hashlib
import json
import math
import os
import shutil
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "scripts"))
import look_target_schema as schema  # noqa: E402
import screenshot_rows  # noqa: E402

try:
    import numpy as np
    from PIL import Image
    import look_metrics as lm
    import look_targets as lt
    HAVE_DEPS = True
except ImportError as e:  # pragma: no cover - depends on the environment
    HAVE_DEPS = False
    MISSING = str(e)
    if os.environ.get("QUAT_LOOKS_REQUIRE_DEPS") == "1":
        raise

needs_deps = unittest.skipUnless(HAVE_DEPS, "scripts/requirements-looks.txt not installed")

SHA = "0" * 64
MINIMAL = {
    "scene": "demo",
    "reference": {"run": "runs/master/daa7bfbe", "sha256": SHA, "flip_mean": {"max": 0.03}},
    "global": {"mean_luma": {"value": 100, "tol": 5, "min": 98}},
    "regions": {
        "sky": {"rect": [0, 0, 1, 0.3], "mean_luma": {"min": 120},
                "colour": {"lab": [70, 0, -20], "max_delta_e": 3}, "hue": {"min": 250, "max": 290}},
        "ground": {"rect": [0, 0.7, 1, 1], "red_minus_green": {"max": 0}},
    },
    "relations": [{"a": "sky", "b": "ground", "metric": "mean_luma", "op": ">=", "by": 20}],
}


def with_change(path, value):
    """MINIMAL with the field at dotted `path` set to `value` (or removed
    when value is DELETE)."""
    doc = copy.deepcopy(MINIMAL)
    keys = path.split(".")
    node = doc
    for k in keys[:-1]:
        node = node[int(k)] if isinstance(node, list) else node[k]
    last = keys[-1]
    if value is DELETE:
        del node[last]
    elif isinstance(node, list):
        node[int(last)] = value
    else:
        node[last] = value
    return doc


DELETE = object()


class Schema(unittest.TestCase):
    def refused(self, doc, *needles, scene="demo"):
        with self.assertRaises(schema.TargetError) as ctx:
            schema.parse_target(scene, doc)
        message = str(ctx.exception)
        self.assertTrue(message.startswith(f"{scene}: "), message)
        for needle in needles:
            self.assertIn(needle, message)
        return message

    def test_accepts_a_full_target(self):
        t = schema.parse_target("demo", copy.deepcopy(MINIMAL))
        self.assertEqual(t.reference.run, "runs/master/daa7bfbe")
        self.assertEqual(t.bands["mean_luma"].bounds(), (98.0, 105.0))
        self.assertEqual(set(t.regions), {"sky", "ground"})
        self.assertEqual(t.relations[0].op, ">=")

    def test_scene_must_match_the_file(self):
        self.refused(with_change("scene", "other"), "scene", "demo.json")

    def test_unknown_fields_are_named(self):
        self.refused(with_change("colour", 1), "colour: unknown field")
        self.refused(with_change("global.brightness", {"max": 1}), "global.brightness", "unknown")
        self.refused(with_change("regions.sky.size", 2), "regions.sky.size", "unknown field")

    def test_bands(self):
        self.refused(with_change("global.mean_luma", {"value": 1}), "global.mean_luma",
                     "'value' and 'tol' come together")
        self.refused(with_change("global.mean_luma", {"note": "x"}), "needs 'min', 'max'")
        self.refused(with_change("global.mean_luma", {"min": 9, "max": 3}), "min 9 exceeds max 3")
        self.refused(with_change("global.mean_luma", {"value": 50, "tol": 1, "min": 60}),
                     "global.mean_luma", "outside [min, max]")
        self.refused(with_change("global.mean_luma", {"max": True}), "global.mean_luma.max",
                     "expected a number, got a boolean")
        self.refused(with_change("global.mean_luma", {"max": 300}), "300 is outside [0, 255]")
        self.refused(with_change("global.clipped", {"max": 1.5}), "global.clipped.max")
        self.refused(with_change("global.mean_luma", {"value": 9, "tol": -1}), "tol", "outside")

    def test_regions(self):
        self.refused(with_change("regions.sky.rect", [0.5, 0, 0.2, 1]), "regions.sky.rect",
                     "x0 < x1")
        self.refused(with_change("regions.sky.rect", [0, 0, 1.2, 1]), "regions.sky.rect[2]")
        self.refused(with_change("regions.sky.rect", [0, 0, 1]), "[x0, y0, x1, y1]")
        self.refused(with_change("regions.sky.rect", DELETE), "regions.sky", "missing 'rect'")
        self.refused(with_change("regions.Sky", {"rect": [0, 0, 1, 1]}), "regions.Sky",
                     "is not a name")
        self.refused(with_change("regions.sky.colour", {"lab": [70, 0]}), "regions.sky.colour.lab")
        self.refused(with_change("regions.sky.colour", {"lab": [70, 0, 0]}), "missing 'max_delta_e'")
        self.refused(with_change("regions.sky.hue", {"min": 10}), "regions.sky.hue", "needs 'min'")
        self.refused(with_change("regions.sky.horizon_step", {"max": 4}), "regions.sky.horizon_step",
                     "unknown field")

    def test_flip_needs_a_reference(self):
        doc = with_change("reference", DELETE)
        doc["regions"]["sky"]["flip_mean"] = {"max": 0.1}
        self.refused(doc, "regions.sky.flip_mean", "needs a 'reference'")

    def test_reference(self):
        self.refused(with_change("reference.run", "../etc"), "reference.run", "not a published run")
        self.refused(with_change("reference.run", "runs/master/DAA7BFBE"), "reference.run")
        self.refused(with_change("reference.sha256", "abc"), "reference.sha256", "64 lower-case hex")
        self.refused(with_change("reference.sha256", DELETE), "reference", "missing 'sha256'")

    def test_relations(self):
        self.refused(with_change("relations.0.b", "water"), "relations[0].b", "no region named")
        self.refused(with_change("relations.0.b", "sky"), "relations[0]", "same region")
        self.refused(with_change("relations.0.op", ">"), "relations[0].op", "'>=' or '<='")
        self.refused(with_change("relations.0.metric", "glow_peak"), "relations[0].metric")
        self.refused(with_change("relations.0.by", DELETE), "relations[0]", "missing 'by'")
        self.refused(with_change("relations.0.ratio", "yes"), "relations[0].ratio")
        self.refused(with_change("relations", {}), "relations", "expected an array")

    def test_an_empty_target_is_refused(self):
        self.refused({"scene": "demo"}, "needs a 'reference'")

    def test_decode_is_strict(self):
        text = json.dumps(MINIMAL)
        self.assertEqual(schema.decode("demo", text)[0].scene, "demo")
        for bad, needle in [('{"scene": "demo", "scene": "demo"}', "duplicate key 'scene'"),
                            (text.replace('"max": 0.03', '"max": NaN'), "NaN is not a number"),
                            (text.replace('"max": 0.03', '"max": Infinity'), "Infinity"),
                            ('{"scene": ', "not JSON"),
                            (" " * (schema.MAX_FILE_BYTES + 1), "larger than"),
                            ("[" * 50000 + "]" * 50000, "nested too deeply")]:
            with self.assertRaises(schema.TargetError) as ctx:
                schema.decode("demo", bad)
            self.assertIn(needle, str(ctx.exception))
            self.assertTrue(str(ctx.exception).startswith("demo: "))

    def test_band_and_hue_semantics(self):
        band = schema.Band(lo=0.0, hi=10.0, value=9.0, tol=3.0)
        self.assertEqual(band.bounds(), (6.0, 10.0))
        self.assertTrue(band.accepts(10.0))
        self.assertFalse(band.accepts(5.9))
        wrap = schema.Hue(340.0, 20.0)
        self.assertTrue(wrap.accepts(355.0) and wrap.accepts(5.0))
        self.assertFalse(wrap.accepts(180.0))


class CommittedTargets(unittest.TestCase):
    """Every tests/looks/*.json is valid and names a scene of the CI table."""

    def scenes(self):
        # The CI rows, one file each (scripts/screenshots/<scene>.json, #369).
        return {row.name for row in screenshot_rows.load()}

    def test_every_target_is_valid_and_current(self):
        scenes = self.scenes()
        # lavapipe's targets, then any other renderer's (tests/looks/<renderer>/).
        targets = sorted((ROOT / "tests" / "looks").glob("*.json"))
        self.assertGreater(len(targets), 30)
        for sub in sorted(p for p in (ROOT / "tests" / "looks").iterdir() if p.is_dir()):
            self.assertRegex(sub.name, r"^[a-z0-9]+(?:-[a-z0-9]+)*$", f"{sub}: not a renderer id")
            self.assertNotIn(sub.name, ("lavapipe", "unknown", "mixed"), sub)
            targets += sorted(sub.glob("*.json"))
        for path in targets:
            target, _ = schema.load(path)
            self.assertIn(target.scene, scenes, f"{path.name}: no such scene in scripts/screenshots/")
            self.assertIsNotNone(target.reference, path.name)

    def test_every_scene_had_a_target_when_seeded(self):
        # Scenes added later (#285's gi-room) get theirs when blessed; the
        # check only warns for a scene without one.
        seeded = {p.stem for p in (ROOT / "tests" / "looks").glob("*.json")}
        self.assertLessEqual({"cinematic", "snowfall", "night", "twilight", "vista"}, seeded)


def png(path, rgb):
    Image.fromarray(np.asarray(rgb, dtype=np.uint8), "RGB").save(path)
    return Path(path).read_bytes()


def scene_image(sky=(110, 150, 210), ground=(90, 120, 50), w=128, h=72, seed=3):
    """Sky over textured ground, the boundary at 40 % height."""
    rng = np.random.default_rng(seed)
    img = np.zeros((h, w, 3), dtype=np.float64)
    img[: int(h * 0.4)] = sky
    img[int(h * 0.4):] = ground
    img[int(h * 0.4):] += rng.normal(0, 6, (h - int(h * 0.4), w, 1))
    return np.clip(np.round(img), 0, 255).astype(np.uint8)


@needs_deps
class Metrics(unittest.TestCase):
    def frame(self, rgb, ref=None):
        return lm.Frame(np.asarray(rgb, dtype=np.uint8), ref)

    def test_luma_statistics(self):
        ramp = np.repeat(np.arange(256, dtype=np.uint8)[None, :, None], 4, axis=0).repeat(3, axis=2)
        f = self.frame(ramp)
        self.assertAlmostEqual(lm.metric(f, "mean_luma"), 127.5, places=6)
        self.assertAlmostEqual(lm.metric(f, "median_luma"), 127.5, places=6)
        # 1024 samples, linear interpolation: ranks 51.15 and 971.85.
        self.assertAlmostEqual(lm.metric(f, "p5_luma"), 12.15, places=6)
        self.assertAlmostEqual(lm.metric(f, "p95_luma"), 242.85, places=6)
        self.assertAlmostEqual(lm.metric(f, "clipped"), 6 / 256)    # 250..255
        self.assertAlmostEqual(lm.metric(f, "crushed"), 5 / 256)    # 0..4
        self.assertAlmostEqual(lm.metric(f, "contrast"), np.arange(256).std() / 255, places=6)
        self.assertAlmostEqual(lm.metric(f, "mean_luma", (0.5, 0, 1, 1)), 191.5, places=6)

    def test_chroma_noise_speckle_and_tint(self):
        grey = np.full((32, 32, 3), 128, np.uint8)
        f = self.frame(grey)
        self.assertLess(lm.metric(f, "chroma"), 0.01)
        self.assertEqual(lm.metric(f, "noise"), 0.0)
        self.assertEqual(lm.metric(f, "speckle"), 0.0)
        self.assertEqual(lm.metric(f, "red_minus_green"), 0.0)
        red = grey.copy()
        red[..., 0] = 200
        self.assertGreater(lm.metric(self.frame(red), "chroma"), 30)
        self.assertEqual(lm.metric(self.frame(red), "red_minus_green"), 72.0)
        specks = grey.copy()
        specks[4:28:6, 4:28:6] = 60                                 # isolated dark pixels (#310)
        f = self.frame(specks)
        self.assertAlmostEqual(lm.metric(f, "speckle"), 16 / 1024)
        self.assertGreater(lm.metric(f, "noise"), 5)

    def test_near_white_matches_check_capture(self):
        img = scene_image(sky=(230, 232, 236), ground=(150, 170, 220))
        f = self.frame(img)
        self.assertAlmostEqual(lm.metric(f, "near_white", (0, 0, 1, 0.38)), 1.0)
        rect = (0, 0, 1, 1)
        self.assertAlmostEqual(lm.metric(f, "near_white", rect),
                               __import__("check_capture").near_white_share(
                                   img.shape[1], img.shape[0], img.tobytes(), list(rect)))

    def test_ciede2000_on_sharmas_test_data(self):
        # Sharma, Wu & Dalal 2005, Table 1, pairs 1, 7 and 17.
        for lab1, lab2, de in [((50.0, 2.6772, -79.7751), (50.0, 0.0, -82.7485), 2.0425),
                               ((50.0, 0.0, 0.0), (50.0, -1.0, 2.0), 2.3669),
                               ((50.0, 2.5, 0.0), (73.0, 25.0, -18.0), 27.1492)]:
            self.assertAlmostEqual(lm.delta_e(lab1, lab2), de, places=4)

    def test_hue_angle(self):
        self.assertAlmostEqual(lm.hue_deg((50, 0, -30)), 270.0)
        self.assertAlmostEqual(lm.hue_deg((50, 10, 10)), 45.0)

    def test_flip_is_zero_for_identical_images_and_grows_with_change(self):
        img = scene_image()
        self.assertEqual(lm.metric(self.frame(img, img), "flip_mean"), 0.0)
        darker = (img * 0.8).astype(np.uint8)
        small = lm.metric(self.frame(darker, img), "flip_mean")
        large = lm.metric(self.frame((img * 0.4).astype(np.uint8), img), "flip_mean")
        self.assertGreater(small, 0.0)
        self.assertGreater(large, small)
        self.assertGreater(lm.metric(self.frame(darker, img), "flip_p99"), small)

    def test_evaluate_reports_regions_and_relations(self):
        target = schema.parse_target("demo", copy.deepcopy(MINIMAL))
        img = scene_image()
        frame = self.frame(img, img)
        checks = {c.name: c for c in lm.evaluate(target, frame)}
        self.assertIn("regions.sky.colour_delta_e", checks)
        self.assertIn("relations[0] (sky - ground mean_luma)", checks)
        self.assertTrue(checks["relations[0] (sky - ground mean_luma)"].ok)
        self.assertFalse(checks["global.mean_luma"].ok)              # sky + ground ~ 120
        self.assertTrue(checks["reference.flip_mean"].ok)
        self.assertIn("global.mean_luma", checks["global.mean_luma"].describe())


@needs_deps
class SpeckleCalibration(unittest.TestCase):
    """#310: the speckle metric separates the near cloud of terrain-materials
    at master daa7bfbe (speckled) from 1be5dab8 (before clouds v2), cropped
    from the published PNGs to the target's cloud_specks rect, and the
    committed band (#310 fixed by #316) passes the clean render and fails
    master's specks with room to spare."""

    DATA = ROOT / "tests" / "scripts" / "data"

    def speckle(self, run):
        rgb = lm.load_png(self.DATA / f"speckle-terrain-materials-{run}.png")
        return lm.metric(lm.Frame(rgb), "speckle")

    def test_speckled_and_clean_clouds_separate(self):
        speckled, clean = self.speckle("daa7bfbe"), self.speckle("1be5dab8")
        self.assertGreater(speckled, 0.01)
        self.assertLess(clean, 0.0005)
        self.assertGreater(speckled, 20 * max(clean, 1e-4))

    def test_committed_band_passes_clean_clouds_and_catches_specks(self):
        doc = json.loads((ROOT / "tests/looks/terrain-materials.json").read_text(encoding="utf-8"))
        band = doc["regions"]["cloud_specks"]["speckle"]["max"]
        speckled, clean = self.speckle("daa7bfbe"), self.speckle("1be5dab8")
        self.assertLessEqual(clean, band)
        self.assertLess(band, speckled / 5)         # a fifth of #310's specks fails
        self.assertEqual(doc["regions"]["cloud_specks"]["rect"], [0.52, 0, 1, 0.45])


@needs_deps
class BlessRoundTrip(unittest.TestCase):
    RUN = "runs/pr-1/abcdef12"

    def setUp(self):
        self.dir = Path(tempfile.mkdtemp())
        self.targets = self.dir / "looks"
        self.refs = self.dir / "branch"
        self.run = self.refs / self.RUN
        self.run.mkdir(parents=True)
        self.images = self.dir / "shots"
        self.images.mkdir()
        self.good = scene_image()
        png(self.run / "demo.png", self.good)
        png(self.images / "demo.png", self.good)
        (self.images / "results.tsv").write_text(
            "demo\tok\t3\tA demo\nother\tskipped (assets not fetched)\t0\tSkipped\n", encoding="utf-8")

    def tearDown(self):
        shutil.rmtree(self.dir)

    def cli(self, *args):
        return lt.main(["--targets", str(self.targets), *map(str, args)])

    def check(self):
        return self.cli("check", "--images", self.images, "--refs", self.refs,
                        "--results", self.images / "results.tsv", "--report", self.dir / "r.md")

    def row(self):
        return (self.images / "results.tsv").read_text(encoding="utf-8").splitlines()

    def test_bless_check_change_and_rebless(self):
        self.assertEqual(self.cli("bless", "--run", self.RUN, "--images", self.run), 2)  # no target
        self.assertEqual(self.cli("bless", "--run", self.RUN, "--images", self.run, "--new"), 0)
        doc = json.loads((self.targets / "demo.json").read_text(encoding="utf-8"))
        self.assertEqual(doc["reference"]["run"], self.RUN)
        self.assertEqual(doc["reference"]["sha256"],
                         hashlib.sha256((self.run / "demo.png").read_bytes()).hexdigest())
        self.assertAlmostEqual(doc["global"]["mean_luma"]["value"],
                               lm.metric(lm.Frame(self.good), "mean_luma"), places=2)
        self.assertEqual(self.check(), 0)
        self.assertEqual(self.row()[0].split("\t")[1], "ok")
        self.assertIn("| `demo` | pass |", (self.dir / "r.md").read_text(encoding="utf-8"))

        # A region and a relation, then a darker capture: the row names the
        # failing check and its value; the skipped row is left alone.
        doc["regions"] = {"sky": {"rect": [0, 0, 1, 0.3], "mean_luma": {"value": 0, "tol": 5}},
                          "ground": {"rect": [0, 0.6, 1, 1], "mean_luma": {"min": 20}}}
        doc["relations"] = [{"a": "sky", "b": "ground", "metric": "mean_luma", "op": ">=", "by": 5}]
        (self.targets / "demo.json").write_text(json.dumps(doc), encoding="utf-8")
        self.assertEqual(self.cli("bless", "--run", self.RUN, "--images", self.run), 0)
        self.assertEqual(self.check(), 0)
        dark = (self.good * 0.6).astype(np.uint8)
        png(self.images / "demo.png", dark)
        self.assertEqual(self.check(), 0)
        status = self.row()[0].split("\t")[1]
        self.assertTrue(status.startswith("bad look: reference.flip_mean"), status)
        self.assertIn("more)", status)
        self.assertEqual(self.row()[1].split("\t")[1], "skipped (assets not fetched)")
        report = (self.dir / "r.md").read_text(encoding="utf-8")
        self.assertIn("`regions.sky.mean_luma`", report)
        self.assertIn("**FAIL**", report)

        # Blessing the darker run (a new published capture) passes again;
        # the hand-set invariant (ground >= 20) still holds.
        run2 = self.refs / "runs/pr-1/abcdef13"
        run2.mkdir(parents=True)
        png(run2 / "demo.png", dark)
        self.assertEqual(self.cli("bless", "--run", "runs/pr-1/abcdef13", "--images", run2), 0)
        (self.images / "results.tsv").write_text("demo\tok\t3\tA demo\n", encoding="utf-8")
        self.assertEqual(self.check(), 0)
        self.assertEqual(self.row()[0].split("\t")[1], "ok")

        # A run that breaks an invariant is refused and the target kept.
        before = (self.targets / "demo.json").read_text(encoding="utf-8")
        run3 = self.refs / "runs/pr-1/abcdef14"
        run3.mkdir(parents=True)
        png(run3 / "demo.png", np.zeros_like(self.good))
        self.assertEqual(self.cli("bless", "--run", "runs/pr-1/abcdef14", "--images", run3), 2)
        self.assertEqual((self.targets / "demo.json").read_text(encoding="utf-8"), before)

    def test_missing_or_tampered_reference_fails_the_scene(self):
        self.assertEqual(self.cli("bless", "--run", self.RUN, "--images", self.run, "--new"), 0)
        png(self.run / "demo.png", scene_image(seed=9))             # not the blessed bytes
        self.assertEqual(self.check(), 0)
        self.assertIn("does not match the target's sha256", self.row()[0])
        shutil.rmtree(self.refs / "runs")
        (self.images / "results.tsv").write_text("demo\tok\t3\tA demo\n", encoding="utf-8")
        self.assertEqual(self.check(), 0)
        self.assertIn("reference not found", self.row()[0])

    def test_store_keeps_the_reference_outside_runs(self):
        self.assertEqual(self.cli("bless", "--run", self.RUN, "--images", self.run, "--new"), 0)
        sha = json.loads((self.targets / "demo.json").read_text(encoding="utf-8"))["reference"]["sha256"]
        self.assertEqual(self.cli("store", "--tree", self.refs, "--run-dir", "runs/x/00000000"), 0)
        stored = self.refs / schema.store_path("demo", sha)
        self.assertEqual(stored.read_bytes(), (self.run / "demo.png").read_bytes())
        shutil.rmtree(self.refs / "runs")                            # retention pruned the run
        self.assertEqual(self.check(), 0)
        self.assertEqual(self.row()[0].split("\t")[1], "ok")

    def test_scene_names_are_checked(self):
        self.assertEqual(self.cli("bless", "--run", self.RUN, "--images", self.run, "--new",
                                  "--scenes", "../../x"), 2)
        self.assertFalse((self.dir / "x.json").exists())
        self.assertEqual(self.cli("check", "--images", self.images, "--scenes", "Bad/Name"), 2)

    def test_plain_check_exits_1_on_a_failed_look(self):
        self.assertEqual(self.cli("bless", "--run", self.RUN, "--images", self.run, "--new"), 0)
        png(self.images / "demo.png", (self.good * 0.5).astype(np.uint8))
        self.assertEqual(self.cli("check", "--images", self.images, "--refs", self.refs), 1)

    def test_targets_are_per_renderer(self):
        # Review of #407, C4: a lavapipe target never judges a GPU frame, nor
        # the other way round.
        self.assertEqual(self.cli("bless", "--run", self.RUN, "--images", self.run, "--new"), 0)
        lavapipe_doc = (self.targets / "demo.json").read_text(encoding="utf-8")
        # An L4 run: brighter, and it says so (ci-screenshots.sh's renderer.txt).
        gpu = np.clip(self.good.astype(int) + 40, 0, 255).astype(np.uint8)
        l4_run = self.refs / "runs/pr-1/abcdef15"
        l4_run.mkdir(parents=True)
        png(l4_run / "demo.png", gpu)
        png(self.images / "demo.png", gpu)
        (self.images / "renderer.txt").write_text("nvidia-l4\n", encoding="utf-8")
        # No L4 target yet: not checked against lavapipe's (no failure).
        self.assertEqual(self.check(), 0)
        self.assertEqual(self.row()[0].split("\t")[1], "ok")
        self.assertIn("no target", (self.dir / "r.md").read_text(encoding="utf-8"))
        # A run that doesn't record its renderer can't bless the L4's.
        self.assertEqual(self.cli("bless", "--run", "runs/pr-1/abcdef15", "--images", l4_run,
                                  "--renderer", "nvidia-l4"), 2)
        (l4_run / "renderer.txt").write_text("nvidia-l4\n", encoding="utf-8")
        # ... nor can an L4 run bless lavapipe's.
        self.assertEqual(self.cli("bless", "--run", "runs/pr-1/abcdef15", "--images", l4_run), 2)
        self.assertEqual(self.cli("bless", "--run", "runs/pr-1/abcdef15", "--images", l4_run,
                                  "--renderer", "nvidia-l4"), 0)
        l4_doc = json.loads((self.targets / "nvidia-l4" / "demo.json").read_text(encoding="utf-8"))
        self.assertEqual(l4_doc["reference"]["run"], "runs/pr-1/abcdef15")
        # Seeded from lavapipe's target, which is left as it was.
        self.assertEqual((self.targets / "demo.json").read_text(encoding="utf-8"), lavapipe_doc)
        self.assertEqual(set(l4_doc["global"]), set(json.loads(lavapipe_doc)["global"]))
        self.assertGreater(l4_doc["global"]["mean_luma"]["value"],
                           json.loads(lavapipe_doc)["global"]["mean_luma"]["value"] + 20)
        # Each renderer's frame passes its own target ...
        self.assertEqual(self.check(), 0)
        self.assertEqual(self.row()[0].split("\t")[1], "ok")
        (self.images / "renderer.txt").write_text("lavapipe\n", encoding="utf-8")
        png(self.images / "demo.png", self.good)
        self.assertEqual(self.check(), 0)
        self.assertEqual(self.row()[0].split("\t")[1], "ok")
        # ... and fails the other's.
        png(self.images / "demo.png", gpu)
        self.assertEqual(self.check(), 0)
        self.assertTrue(self.row()[0].split("\t")[1].startswith("bad look"))
        # The CI fetch lists one renderer's references, the store both.
        self.assertEqual(self.cli("refs", "--renderer", "nvidia-l4"), 0)
        self.assertEqual(self.cli("store", "--tree", self.refs, "--run-dir", "runs/x/00000000"), 0)
        for doc in (json.loads(lavapipe_doc), l4_doc):
            self.assertTrue((self.refs / schema.store_path("demo", doc["reference"]["sha256"]))
                            .is_file())

    def test_an_undetermined_renderer_fails_every_look(self):
        self.assertEqual(self.cli("bless", "--run", self.RUN, "--images", self.run, "--new"), 0)
        for renderer in ("mixed", "unknown"):
            (self.images / "results.tsv").write_text("demo\tok\t3\tA demo\n", encoding="utf-8")
            (self.images / "renderer.txt").write_text(renderer + "\n", encoding="utf-8")
            self.assertEqual(self.check(), 0)
            status = self.row()[0].split("\t")[1]
            self.assertTrue(status.startswith("bad look: no look targets for renderer"), status)

    def test_dumps_keeps_bands_on_one_line(self):
        text = lt.dumps({"global": {"mean_luma": {"value": 1.5, "tol": 0.2}}, "rect": [0, 0, 1, 1]})
        self.assertIn('"mean_luma": {"value": 1.5, "tol": 0.2}', text)
        self.assertEqual(json.loads(text)["rect"], [0, 0, 1, 1])
        self.assertTrue(math.isclose(json.loads(text)["global"]["mean_luma"]["tol"], 0.2))


if __name__ == "__main__":
    unittest.main(verbosity=1)
