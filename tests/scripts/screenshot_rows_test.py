#!/usr/bin/env python3
"""Tests for scripts/screenshot_rows.py, the reader of the one-file-per-row
CI screenshot table (scripts/screenshots/<scene>.json, #369): every row in
the repository is valid, malformed files are refused with the file named,
rows sort by order then name, SHARD=K/N and SCENES select as
scripts/ci-screenshots.sh documents, and the script's own --list agrees
with the helper.
"""

import json
import os
import re
import shutil
import stat
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "scripts"))
import screenshot_rows  # noqa: E402
from screenshot_rows import RowError  # noqa: E402

MINIMAL = {"order": 100, "frames": 30, "caption": "A scene"}


class RowDir:
    """A temporary row directory: {name: dict or raw JSON text}."""

    def __init__(self, files):
        self.files = files

    def __enter__(self):
        self.path = tempfile.mkdtemp()
        for name, data in self.files.items():
            text = data if isinstance(data, str) else json.dumps(data)
            with open(os.path.join(self.path, name + ".json"), "w", encoding="utf-8") as fh:
                fh.write(text)
        return self.path

    def __exit__(self, *exc):
        shutil.rmtree(self.path)


def load(files):
    with RowDir(files) as path:
        return screenshot_rows.load(path)


class RepositoryRowsTest(unittest.TestCase):
    def test_every_row_file_is_valid(self):
        rows = screenshot_rows.load()
        self.assertTrue(rows)
        # The determinism check (ci.yml) re-renders these two.
        names = [r.name for r in rows]
        for scene in ("mountain-forest", "showcase"):
            self.assertIn(scene, names)

    def test_shard_count_matches_the_ci_matrix(self):
        # A row naming a new shard raises N for every SHARD=K/N run; CI's
        # linux-shots matrix must render exactly those shards, or every PR's
        # screenshot jobs fail.
        # The matrix is a plain list (every tier renders the same shards,
        # #404) or an expression choosing between quoted lists.
        with open(os.path.join(ROOT, ".github", "workflows", "ci.yml"), encoding="utf-8") as fh:
            matrix = next(line for line in fh if re.match(r"\s*shard: (\[|\$\{\{)", line))
        plain = re.match(r"\s*shard: (\[.*\])\s*$", matrix)
        lists = [plain.group(1)] if plain else re.findall(r"'(\[[^']*\])'", matrix)
        full = max((json.loads(text) for text in lists), key=len)
        n = screenshot_rows.shard_count(screenshot_rows.load())
        self.assertEqual(full, [f"{k}/{n}" for k in range(1, n + 1)],
                         "ci.yml's linux-shots matrix and the rows' 'shard' fields disagree")

    def test_script_lines_split_into_eight_fields(self):
        for row in screenshot_rows.load():
            fields = row.script_line().split("|")
            self.assertEqual(len(fields), 8, row.name)
            self.assertEqual(fields[0], row.name)
            self.assertEqual(fields[7], row.caption)

    @unittest.skipIf(os.name == "nt" or not shutil.which("bash"), "needs bash")
    def test_script_list_matches_the_helper(self):
        rows = screenshot_rows.load()
        n = screenshot_rows.shard_count(rows)
        for shard in [""] + [f"{k}/{n}" for k in range(1, n + 1)]:
            env = dict(os.environ, SHARD=shard, SCENES="")
            out = subprocess.run(["bash", os.path.join(ROOT, "scripts", "ci-screenshots.sh"),
                                  "--list"], env=env, capture_output=True, text=True,
                                 check=True).stdout
            want = [r.name for r in screenshot_rows.select(rows, shard)]
            self.assertEqual(out.splitlines(), want, shard)


FAKE_XVFB = """#!/usr/bin/env bash
shift 3  # -a -s "<screen>"
exec "$@"
"""

# Records the scene it was asked for and writes a small mid-grey frame.
FAKE_GAME = """#!/usr/bin/env bash
printf '%s\\n' "$QUAT_SCENE" >> "$FAKE_GAME_LOG"
{ printf 'P6\\n64 36\\n255\\n'
  head -c $((64 * 36 * 3)) /dev/zero | tr '\\0' '\\200'; } > "$QUAT_SCREENSHOT"
"""


@unittest.skipIf(os.name == "nt" or not shutil.which("bash") or not shutil.which("timeout"),
                 "needs bash and coreutils (CI runs it on Linux)")
class GeneratedSceneTest(unittest.TestCase):
    """gi-room-off renders a scene ci-screenshots.sh writes into OUT_DIR:
    gi_room.json with GI off, named by @OUT@ in the row's env (#285)."""

    def test_gi_room_off_renders_the_generated_scene(self):
        with tempfile.TemporaryDirectory() as tmp:
            bin_dir = os.path.join(tmp, "bin")
            os.makedirs(bin_dir)
            for name, text in (("xvfb-run", FAKE_XVFB), ("game", FAKE_GAME)):
                path = os.path.join(bin_dir, name)
                with open(path, "w", encoding="utf-8") as fh:
                    fh.write(text)
                os.chmod(path, os.stat(path).st_mode | stat.S_IEXEC)
            out = os.path.join(tmp, "out")
            log = os.path.join(tmp, "scenes.log")
            env = dict(os.environ, PATH=bin_dir + os.pathsep + os.environ["PATH"],
                       SCENES="gi-room-off", SHARD="", VK_ICD_FILENAMES=os.devnull,
                       FAKE_GAME_LOG=log, GITHUB_STEP_SUMMARY="")
            subprocess.run(["bash", os.path.join(ROOT, "scripts", "ci-screenshots.sh"),
                            os.path.join(bin_dir, "game"), out],
                           env=env, capture_output=True, text=True, check=False)
            with open(log, encoding="utf-8") as fh:
                scenes = fh.read().splitlines()
            generated = os.path.join(os.path.realpath(out), "gi_room_off.json")
            self.assertEqual(scenes, [generated])
            with open(generated, encoding="utf-8") as fh:
                self.assertIs(json.load(fh)["render_settings"]["gi"]["enabled"], False)
            with open(os.path.join(out, "results.tsv"), encoding="utf-8") as fh:
                fields = fh.readline().rstrip("\n").split("\t")
            self.assertEqual(fields[0], "gi-room-off")
            self.assertEqual(fields[4], "300")  # the row's timeout column (#355)

    def test_parallax_variants_are_generated(self):
        """The R28 off / close-up rows render variants of parallax_courtyard.json
        written into OUT_DIR: relief off, and the close-up camera."""
        with tempfile.TemporaryDirectory() as tmp:
            bin_dir = os.path.join(tmp, "bin")
            os.makedirs(bin_dir)
            for name, text in (("xvfb-run", FAKE_XVFB), ("game", FAKE_GAME)):
                path = os.path.join(bin_dir, name)
                with open(path, "w", encoding="utf-8") as fh:
                    fh.write(text)
                os.chmod(path, os.stat(path).st_mode | stat.S_IEXEC)
            out = os.path.join(tmp, "out")
            env = dict(os.environ, PATH=bin_dir + os.pathsep + os.environ["PATH"],
                       SCENES="parallax-courtyard-off parallax-closeup-off", SHARD="",
                       VK_ICD_FILENAMES=os.devnull, FAKE_GAME_LOG=os.path.join(tmp, "log"),
                       GITHUB_STEP_SUMMARY="")
            subprocess.run(["bash", os.path.join(ROOT, "scripts", "ci-screenshots.sh"),
                            os.path.join(bin_dir, "game"), out],
                           env=env, capture_output=True, text=True, check=False)
            with open(os.path.join(ROOT, "assets", "scenes", "parallax_courtyard.json"),
                      encoding="utf-8") as fh:
                base = json.load(fh)

            def load(name):
                with open(os.path.join(out, name), encoding="utf-8") as fh:
                    return json.load(fh)

            def camera(scene):
                return next(e for e in scene["entities"] if e["name"] == "Camera")["transform"]

            off, closeup, closeup_off = (load("parallax_courtyard_off.json"),
                                         load("parallax_closeup.json"),
                                         load("parallax_closeup_off.json"))
            self.assertEqual(off["render_settings"]["parallax"], {"enabled": False})
            self.assertEqual(closeup["render_settings"]["parallax"], {"enabled": True})
            self.assertEqual(closeup_off["render_settings"]["parallax"], {"enabled": False})
            self.assertEqual(camera(off), camera(base))
            self.assertNotEqual(camera(closeup), camera(base))
            self.assertEqual(camera(closeup), camera(closeup_off))
            # Only the relief switch and the camera differ from the scene.
            for scene in (off, closeup, closeup_off):
                del scene["render_settings"]["parallax"]
                camera(scene).update(camera(base))
                self.assertEqual(scene, base)


class FieldsTest(unittest.TestCase):
    def test_minimal_row(self):
        (row,) = load({"plain": MINIMAL})
        self.assertEqual(row.table_row(), "plain|30||A scene")
        self.assertEqual(row.script_line(), "plain|30||0||||A scene")
        self.assertEqual(row.all_check_args(), [])

    def test_full_row(self):
        (row,) = load({"full": dict(MINIMAL, timeout=900, editor=True,
                                    env={"QUAT_NO_UI": "1", "QUAT_SCENE": "a.json"},
                                    assets="assets/x/assets.json",
                                    checks=[{"args": "--min-mean-luma 100", "why": "w"},
                                            {"args": "--max-mean-luma 140", "why": "w"}],
                                    hdris=["sky 2k"], notes=["n"])})
        self.assertEqual(row.table_row(),
                         "full|30|SCENE_TIMEOUT=900 QUAT_NO_UI=1 QUAT_SCENE=a.json|A scene"
                         "|assets/x/assets.json")
        self.assertEqual(row.all_check_args(),
                         ["--editor", "--min-mean-luma", "100", "--max-mean-luma", "140"])
        self.assertEqual(row.script_line(),
                         "full|30|900|1|--editor --min-mean-luma 100 --max-mean-luma 140|"
                         "SCENE_TIMEOUT=900 QUAT_NO_UI=1 QUAT_SCENE=a.json|assets/x/assets.json|"
                         "A scene")

    def test_out_dir_placeholder_passes_through(self):
        (row,) = load({"r": dict(MINIMAL, env={"QUAT_SCENE": "@OUT@/scene.json"})})
        self.assertEqual(row.env_words(), ["QUAT_SCENE=@OUT@/scene.json"])

    def test_env_keeps_file_order(self):
        (row,) = load({"r": '{"order": 1, "frames": 1, "caption": "c",'
                            ' "env": {"QUAT_Z": "1", "QUAT_A": "2", "QUAT_M": "3"}}'})
        self.assertEqual(row.env_words(), ["QUAT_Z=1", "QUAT_A=2", "QUAT_M=3"])

    def assert_refused(self, files, fragment):
        with self.assertRaises(RowError) as ctx:
            load(files)
        self.assertIn(fragment, str(ctx.exception))
        self.assertIn(".json", str(ctx.exception))  # names the file

    def test_malformed_rows_are_refused(self):
        cases = [
            ({"r": dict(MINIMAL, colour="red")}, "unknown key"),
            ({"r": {"order": 1, "caption": "c"}}, "missing 'frames'"),
            ({"r": dict(MINIMAL, frames=0)}, "'frames'"),
            ({"r": dict(MINIMAL, frames=True)}, "'frames'"),
            ({"r": dict(MINIMAL, order="1")}, "'order'"),
            ({"r": dict(MINIMAL, caption="a|b")}, "'caption'"),
            ({"r": dict(MINIMAL, caption="a\tb")}, "'caption'"),
            ({"r": dict(MINIMAL, env={"quat": "1"})}, "env name"),
            ({"r": dict(MINIMAL, env={"QUAT_X": "a b"})}, "env QUAT_X"),
            ({"r": dict(MINIMAL, env={"QUAT_X": ""})}, "env QUAT_X"),
            ({"r": dict(MINIMAL, env={"QUAT_X": 1})}, "env QUAT_X"),
            ({"r": dict(MINIMAL, env={"QUAT_X": "a*"})}, "glob"),
            ({"r": dict(MINIMAL, env={"QUAT_X": "a?b"})}, "glob"),
            ({"r": dict(MINIMAL, env={"QUAT_X": "[ab]"})}, "glob"),
            ({"r": dict(MINIMAL, checks=[{"args": "--x *", "why": "w"}])}, "glob"),
            ({"r": dict(MINIMAL, assets="assets/*/assets.json")}, "glob"),
            ({"r": dict(MINIMAL, hdris=["sky* 2k"])}, "glob"),
            ({"r": dict(MINIMAL, env={"SCENE_TIMEOUT": "9"})}, "'timeout'"),
            ({"r": dict(MINIMAL, timeout=0)}, "'timeout'"),
            ({"r": dict(MINIMAL, assets="a b.json")}, "'assets'"),
            ({"r": dict(MINIMAL, editor=1)}, "'editor'"),
            ({"r": dict(MINIMAL, checks=["--x 1"])}, "'args' and 'why'"),
            ({"r": dict(MINIMAL, checks=[{"args": "--x 1", "why": ""}])}, "'why'"),
            ({"r": dict(MINIMAL, checks=[{"args": "--x|1", "why": "w"}])}, "check argument"),
            ({"r": dict(MINIMAL, shard=0)}, "'shard'"),
            ({"r": dict(MINIMAL, hdris=["sky"])}, "HDRI"),
            ({"r": dict(MINIMAL, notes="n")}, "'notes'"),
            ({"Bad_Name": MINIMAL}, "file name"),
            ({"r": '{"order": 1, "order": 2, "frames": 1, "caption": "c"}'}, "duplicate key"),
            ({"r": '{"order": 1,'}, ""),
            ({"r": "[]"}, "JSON object"),
        ]
        for files, fragment in cases:
            with self.subTest(files=files):
                self.assert_refused(files, fragment)

    def test_empty_directory_is_refused(self):
        with self.assertRaises(RowError):
            load({})


class OrderAndSelectionTest(unittest.TestCase):
    ROWS = {
        "b": dict(MINIMAL, order=200),
        "a": dict(MINIMAL, order=200),
        "c": dict(MINIMAL, order=100, shard=2),
        "d": dict(MINIMAL, order=50, shard=1),
        "e": dict(MINIMAL, order=300),
    }

    def names(self, rows):
        return [r.name for r in rows]

    def test_rows_sort_by_order_then_name(self):
        self.assertEqual(self.names(load(self.ROWS)), ["d", "c", "a", "b", "e"])

    def test_shards(self):
        rows = load(self.ROWS)
        self.assertEqual(screenshot_rows.shard_count(rows), 3)
        self.assertEqual(self.names(screenshot_rows.select(rows, "1/3")), ["d"])
        self.assertEqual(self.names(screenshot_rows.select(rows, "2/3")), ["c"])
        # The last shard takes every row that names none.
        self.assertEqual(self.names(screenshot_rows.select(rows, "3/3")), ["a", "b", "e"])
        self.assertEqual(self.names(screenshot_rows.select(rows, "1/1")), ["d", "c", "a", "b", "e"])
        self.assertEqual(self.names(screenshot_rows.select(rows, "")), ["d", "c", "a", "b", "e"])

    def test_bad_shards_are_refused(self):
        rows = load(self.ROWS)
        for shard, fragment in (("2", "K/N"), ("0/3", "K/N"), ("1/2", "N must be 1 or 3"),
                                ("4/3", "K exceeds N")):
            with self.subTest(shard=shard):
                with self.assertRaises(RowError) as ctx:
                    screenshot_rows.select(rows, shard)
                self.assertIn(fragment, str(ctx.exception))

    def test_a_wrong_n_names_the_rows_that_set_it(self):
        rows = load(dict(self.ROWS, f=dict(MINIMAL, order=400, shard=3)))
        with self.assertRaises(RowError) as ctx:
            screenshot_rows.select(rows, "1/3")
        self.assertIn("N must be 1 or 4", str(ctx.exception))
        self.assertIn("f.json", str(ctx.exception))

    def test_scenes_filter_keeps_table_order(self):
        rows = load(self.ROWS)
        self.assertEqual(self.names(screenshot_rows.select(rows, "", "e d nope")), ["d", "e"])
        self.assertEqual(self.names(screenshot_rows.select(rows, "3/3", "e d")), ["e"])

    def test_hdris_are_deduplicated_in_table_order(self):
        rows = load({"x": dict(MINIMAL, order=2, hdris=["one 2k", "two 4k"]),
                     "y": dict(MINIMAL, order=1, hdris=["two 4k"])})
        self.assertEqual(screenshot_rows.hdris(rows), ["two 4k", "one 2k"])

    def test_cli_reports_errors_with_exit_2(self):
        with RowDir({"r": dict(MINIMAL, frames=-1)}) as path:
            helper = os.path.join(ROOT, "scripts", "screenshot_rows.py")
            proc = subprocess.run([sys.executable, helper, "list", "--dir", path],
                                  capture_output=True, text=True)
        self.assertEqual(proc.returncode, 2)
        self.assertIn("ci-screenshots:", proc.stderr)
        self.assertIn("'frames'", proc.stderr)


if __name__ == "__main__":
    unittest.main()
