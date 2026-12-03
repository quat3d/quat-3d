#!/usr/bin/env python3
"""Tests for scripts/fetch-polyhaven.py's cook stamps (#376): a cooked model
or terrain set is cooked again when the quat-cook binary that made it is not
the one given now, and is left alone when it is.

A stamp used to record only the cook arguments and the input's MD5. A GLB
cooked by an older cooker (a change to image decoding, alpha-coverage mips
or a libktx bump) was therefore never cooked again. CI restored it from a
cache keyed on part of the cooker's sources and rendered screenshots from
stale GLBs. Every stamp now records the SHA-256 of the cooker binary.

The cooker here is a stand-in script that writes its outputs and logs each
call; two copies that differ by one comment are two cooker builds.
"""

import importlib.util
import json
import os
import pathlib
import sys
import tempfile
import unittest

SCRIPT = pathlib.Path(__file__).resolve().parents[2] / "scripts" / "fetch-polyhaven.py"
SPEC = importlib.util.spec_from_file_location("fetch_polyhaven", SCRIPT)
fetch = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(fetch)

# A stand-in quat-cook: `--terrain-layer-version` prints 3; `--terrain-layer
# OUT ...` writes the set's three KTX2 files; `IN OUT ARGS...` writes OUT.
# Each call is appended to $FAKE_COOK_LOG.
FAKE_COOKER = """#!{python}
# build {build}
import os, pathlib, sys
a = sys.argv[1:]
with open(os.environ["FAKE_COOK_LOG"], "a") as log:
    log.write(" ".join(a) + "\\n")
if a == ["--terrain-layer-version"]:
    print(3)
elif a[0] == "--terrain-layer":
    out = pathlib.Path(a[1])
    out.mkdir(parents=True, exist_ok=True)
    for f in ("albedo.ktx2", "normal.ktx2", "packed.ktx2"):
        (out / f).write_bytes(b"ktx2")
else:
    pathlib.Path(a[1]).write_bytes(b"glb")
"""

MODEL = {"id": "tree", "type": "model", "resolution": "1k",
         "cook": [{"args": []}, {"output": "tree_lod1.glb", "args": ["--simplify", "0.25"]}]}
TEXTURE = {"id": "grass", "type": "texture", "resolution": "1k",
           "maps": list(fetch.TERRAIN_LAYER_MAPS), "terrain_layer": {"set": "grass", "size": 256}}


@unittest.skipIf(os.name == "nt", "the stand-in cooker is a script with a shebang")
class CookStamps(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.dir = pathlib.Path(self.tmp.name)
        self.log = self.dir / "cook.log"
        os.environ["FAKE_COOK_LOG"] = str(self.log)
        self.folder = self.dir / "tree"
        self.folder.mkdir()
        (self.folder / "tree.gltf").write_text("{}")
        self.root = fetch.ROOT
        fetch.ROOT = self.dir
        fetch.cooker_fingerprint.cache_clear()

    def tearDown(self):
        fetch.ROOT = self.root
        fetch.cooker_fingerprint.cache_clear()
        self.tmp.cleanup()

    def cooker(self, build):
        path = self.dir / f"quat-cook-{build}"
        path.write_text(FAKE_COOKER.format(python=sys.executable, build=build))
        path.chmod(0o755)
        return path

    def calls(self):
        return self.log.read_text().splitlines() if self.log.exists() else []

    def cook_model(self, cooker):
        return fetch.cook(MODEL, self.folder, cooker, pathlib.Path("tree.gltf"), False)

    def test_same_cooker_does_not_cook_again(self):
        a = self.cooker("a")
        self.assertEqual(self.cook_model(a), 2)
        self.assertEqual(self.cook_model(a), 0)
        self.assertEqual(len(self.calls()), 2)

    def test_another_cooker_build_cooks_again(self):
        self.assertEqual(self.cook_model(self.cooker("a")), 2)
        self.assertEqual(self.cook_model(self.cooker("b")), 2)
        self.assertEqual(len(self.calls()), 4)

    def test_stamp_from_before_the_fingerprint_cooks_again(self):
        # What a GLB restored from an old cache carries: args and input only.
        md5 = fetch.md5_of(self.folder / "tree.gltf")
        for name, args in fetch.cook_outputs(MODEL):
            (self.folder / name).write_bytes(b"stale glb")
            (self.folder / f"{name}.cook-stamp").write_text(
                json.dumps({"args": args, "input_md5": md5}))
        self.assertEqual(self.cook_model(self.cooker("a")), 2)
        self.assertEqual((self.folder / "tree.glb").read_bytes(), b"glb")

    def test_stamp_records_the_binary_hash(self):
        a = self.cooker("a")
        self.cook_model(a)
        stamp = json.loads((self.folder / "tree.glb.cook-stamp").read_text())
        self.assertEqual(stamp["cooker"], fetch.cooker_fingerprint(a))
        self.assertEqual(len(stamp["cooker"]), 64)
        self.assertNotEqual(fetch.cooker_fingerprint(a), fetch.cooker_fingerprint(self.cooker("b")))

    def test_terrain_set_cooks_again_for_another_cooker(self):
        maps = self.dir / "maps"
        maps.mkdir()
        plan = []
        for m in fetch.TERRAIN_LAYER_MAPS:
            (maps / f"{m}.png").write_bytes(m.encode())
            plan.append((pathlib.Path(f"{m}.png"), None))
        a, b = self.cooker("a"), self.cooker("b")
        self.assertTrue(fetch.cook_terrain_layer(TEXTURE, plan, maps, a, False))
        self.assertFalse(fetch.cook_terrain_layer(TEXTURE, plan, maps, a, False))
        self.assertTrue(fetch.cook_terrain_layer(TEXTURE, plan, maps, b, False))
        stamp = json.loads((self.dir / fetch.TERRAIN_SETS_DIR / "grass" / "cook-stamp").read_text())
        self.assertEqual(stamp["cooker"], fetch.cooker_fingerprint(b))


class CiKey(unittest.TestCase):
    def test_cooked_cache_is_keyed_on_the_cooker_binary(self):
        ci = (SCRIPT.parents[1] / ".github" / "workflows" / "ci.yml").read_text(encoding="utf-8")
        key = ("key: showcase-cooked-${{ hashFiles('assets/showcase/**/assets.json', "
               "'assets/terrain/layers.json', 'scripts/fetch-polyhaven.py') }}-"
               "${{ steps.cooker.outputs.sha256 }}")
        # linux-build saves it; linux-shots, linux-headless and
        # modal-screenshots restore it.
        self.assertEqual(ci.count(key), 5)
        self.assertEqual(ci.count("sha256sum build/release/quat-cook"), 5)
        self.assertNotIn("'src/cook/**'", ci)

    def test_fingerprint_steps_fail_on_an_empty_hash(self):
        # An empty hash must never become a cache key (review of #377).
        ci = (SCRIPT.parents[1] / ".github" / "workflows" / "ci.yml").read_text(encoding="utf-8")
        self.assertEqual(ci.count('if ! [[ "$h" =~ ^[0-9a-f]{64}$ ]]; then'), 5)
        self.assertEqual(ci.count("set -o pipefail\n          h=\"$(sha256sum build/release/quat-cook"), 5)


class GroundParallax(unittest.TestCase):
    """A ground's `parallax` block (R28) puts the Displacement map in the
    material's quat_parallax extras, in texture units."""

    ASSET = {"id": "bricks", "type": "texture", "resolution": "1k",
             "maps": ["Diffuse", "nor_gl", "arm", "Displacement"]}

    def plan(self):
        return [(pathlib.Path(f"bricks_{m}.jpg"), {}) for m in self.ASSET["maps"]]

    def test_relief_is_in_the_extras(self):
        spec = {"file": "g.gltf", "size": 8, "tile": 2,
                "parallax": {"depth_m": 0.03, "reference": 0.25}}
        g = fetch.ground_gltf(self.ASSET, self.plan(), spec)
        self.assertEqual(len(g["images"]), 4)
        self.assertEqual(g["images"][3]["uri"], "bricks_Displacement.jpg")
        self.assertEqual(len(g["textures"]), 4)
        extras = g["materials"][0]["extras"]["quat_parallax"]
        self.assertEqual(extras["height_texture"], {"index": 3})
        self.assertAlmostEqual(extras["scale"], 0.015)
        self.assertEqual(extras["reference"], 0.25)

    def test_without_the_block_nothing_changes(self):
        g = fetch.ground_gltf(self.ASSET, self.plan(), {"file": "g.gltf", "size": 8, "tile": 2})
        self.assertEqual(len(g["images"]), 3)
        self.assertNotIn("extras", g["materials"][0])

    def test_bad_blocks_are_refused(self):
        for par in ({"depth_m": -1}, {"depth_m": 0.03, "reference": 2}, {"depth": 0.03},
                    {"depth_m": True}, {"depth_m": 0.5, "reference": 0}, "deep"):
            spec = {"file": "g.gltf", "size": 8, "tile": 1, "parallax": par}
            with self.assertRaises(fetch.FetchError, msg=str(par)):
                fetch.ground_gltf(self.ASSET, self.plan(), spec)
        no_map = dict(self.ASSET, maps=["Diffuse", "nor_gl", "arm"])
        with self.assertRaises(fetch.FetchError):
            fetch.ground_gltf(no_map, self.plan()[:3], {"file": "g.gltf", "size": 8, "tile": 2,
                                                        "parallax": {"depth_m": 0.02}})


class CookerPath(unittest.TestCase):
    """--cook-with build/<preset>/quat-cook names quat-cook.exe on Windows.
    release.yml passes that spelling on every OS; before the suffix was
    resolved here, the Windows release failed with "not an executable"
    (Git Bash's `test -x quat-cook` is true for quat-cook.exe, so the
    workflow's own fallback never fired)."""

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.dir = pathlib.Path(self.tmp.name)

    def tearDown(self):
        self.tmp.cleanup()

    def make(self, name):
        path = self.dir / name
        path.write_bytes(b"")
        path.chmod(0o755)
        return path

    def test_windows_suffix_is_added(self):
        exe = self.make("quat-cook.exe")
        self.assertEqual(fetch.resolve_executable(self.dir / "quat-cook", ".exe"), exe)

    def test_windows_suffix_is_not_doubled(self):
        exe = self.make("quat-cook.exe")
        self.assertEqual(fetch.resolve_executable(exe, ".exe"), exe)

    def test_exact_name_wins(self):
        exe = self.make("quat-cook")
        self.make("quat-cook.exe")
        self.assertEqual(fetch.resolve_executable(self.dir / "quat-cook", ".exe"), exe)

    def test_no_suffix_off_windows(self):
        self.make("quat-cook.exe")
        self.assertIsNone(fetch.resolve_executable(self.dir / "quat-cook", ""))

    def test_missing_cooker(self):
        self.assertIsNone(fetch.resolve_executable(self.dir / "quat-cook", ".exe"))

    @unittest.skipIf(os.name == "nt", "every file is executable to os.access on Windows")
    def test_not_executable(self):
        (self.dir / "quat-cook").write_bytes(b"")
        self.assertIsNone(fetch.resolve_executable(self.dir / "quat-cook", ""))

    def test_platform_suffix(self):
        self.assertEqual(fetch.EXE_SUFFIX, ".exe" if os.name == "nt" else "")

    def test_release_passes_the_portable_path(self):
        # The workflow leaves the suffix to the script: no shell test of it.
        rel = (SCRIPT.parents[1] / ".github" / "workflows" / "release.yml").read_text(encoding="utf-8")
        self.assertIn('--cook-with "$BUILD_DIR/quat-cook"', rel)
        self.assertNotIn('cooker="$BUILD_DIR/quat-cook.exe"', rel)


if __name__ == "__main__":
    unittest.main()
