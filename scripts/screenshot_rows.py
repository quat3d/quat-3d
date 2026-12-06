#!/usr/bin/env python3
"""The CI screenshot rows: one JSON file per scene in scripts/screenshots/
(issue #369; one file per registration, so feature PRs that add or change a
row never conflict with each other). scripts/ci-screenshots.sh reads them
through this helper:

  screenshot_rows.py list  [--shard K/N] [--scenes "a b"]   scene names
  screenshot_rows.py rows  [--shard K/N] [--scenes "a b"]   one line per row
  screenshot_rows.py hdris                                  HDRI fetch args
  screenshot_rows.py table                                  the rows in the old
                                                            one-string layout

`rows` prints `name|frames|timeout|editor|checks|env|assets|caption` for the
script's loop: timeout is empty for the default, editor 0 or 1, checks the
scripts/check_capture.py option words, env the space-separated VAR=value
words the game runs with (SCENE_TIMEOUT=<timeout> first when the row sets
one, as the old table wrote it). No field may contain '|', and every field
but the caption is free of whitespace inside a word, so bash's `read` and
word splitting see exactly what the file says.

A row file, scripts/screenshots/<scene>.json (the file name is the scene
name, which the published renders and look targets key on):

  order    int, required: the position in the table (rows sort by order,
           then name). Rows are numbered in hundreds; a new row takes a free
           number between its neighbours.
  frames   int > 0, required: QUAT_MAX_FRAMES.
  caption  string, required: the row's description in results.tsv and the
           published index.
  env      object of string values: the scene's environment, in order.
           @OUT@ in a value stands for the run's OUT_DIR (for a scene file
           ci-screenshots.sh writes there, e.g. gi-room-off's).
  timeout  int > 0: seconds before the scene counts as hung (default
           SCENE_TIMEOUT, 300).
  assets   string: a scripts/fetch-polyhaven.py manifest; the row is skipped,
           not failed, when its assets were not fetched.
  editor   bool: an editor-UI capture (checked with --editor, never
           downscaled).
  checks   list of {"args": "<check_capture.py options>", "why": "..."}:
           the legacy per-scene flags. New per-scene checks go in the
           scene's look target, tests/looks/<scene>.json (ROADMAP S10).
  shard    int >= 1: CI shard K < N that renders the row (SHARD=K/N; N is the
           largest shard named plus one, and must equal ci.yml's shard
           matrix, which screenshot_rows_test.py checks). Rows without one go
           to the last. Set by scripts/screenshot_shards.py apply (#606), which
           balances the shards by measured scene time; do not edit by hand.
  hdris    list of "<id> <resolution>" for scripts/fetch-hdri.sh.
  notes    list of strings: why the row exists and how it was tuned.

Unknown keys, duplicate keys and malformed values are errors (exit 2).
"""

import argparse
import json
import os
import re
import sys

ROWS_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "screenshots")

NAME_RE = re.compile(r"^[a-z0-9][a-z0-9-]*$")
ENV_KEY_RE = re.compile(r"^[A-Z_][A-Z0-9_]*$")
SHARD_RE = re.compile(r"^([1-9][0-9]*)/([1-9][0-9]*)$")
KEYS = {"order", "frames", "caption", "env", "timeout", "assets", "editor", "checks",
        "shard", "hdris", "notes"}
REQUIRED = ("order", "frames", "caption")


class RowError(Exception):
    """A row file, or the selection asked for, is invalid."""


def _no_duplicates(pairs):
    obj = {}
    for key, value in pairs:
        if key in obj:
            raise RowError(f"duplicate key '{key}'")
        obj[key] = value
    return obj


def _is_int(value):
    return isinstance(value, int) and not isinstance(value, bool)


# What ci-screenshots.sh word-splits unquoted must stay one literal word:
# no whitespace, no '|' (the field separator) and no glob characters, which
# bash would expand against the working directory.
UNSAFE_RE = re.compile(r"[\s|*?\[]")


def _word(value, what):
    """A value bash splits into words: non-empty, no whitespace, '|' or glob."""
    if not isinstance(value, str) or not value or UNSAFE_RE.search(value):
        raise RowError(f"{what} must be a non-empty string without spaces, '|' or "
                       f"glob characters (* ? [), got {value!r}")
    return value


class Row:
    """One screenshot row, validated."""

    def __init__(self, name, data):
        if not NAME_RE.match(name):
            raise RowError("the file name must be lower-case letters, digits and '-'")
        if not isinstance(data, dict):
            raise RowError("the file must hold a JSON object")
        unknown = sorted(set(data) - KEYS)
        if unknown:
            raise RowError(f"unknown key(s) {', '.join(unknown)} "
                           f"(allowed: {', '.join(sorted(KEYS))})")
        for key in REQUIRED:
            if key not in data:
                raise RowError(f"missing '{key}'")
        self.name = name
        self.order = data["order"]
        if not _is_int(self.order):
            raise RowError("'order' must be an integer")
        self.frames = data["frames"]
        if not _is_int(self.frames) or self.frames < 1:
            raise RowError("'frames' must be a positive integer")
        self.caption = data["caption"]
        if (not isinstance(self.caption, str) or not self.caption.strip()
                or re.search(r"[|\t\r\n]", self.caption)):
            raise RowError("'caption' must be a non-empty one-line string without '|' or tabs")
        env = data.get("env", {})
        if not isinstance(env, dict):
            raise RowError("'env' must be an object of strings")
        for key, value in env.items():
            if not ENV_KEY_RE.match(key):
                raise RowError(f"env name '{key}' is not an upper-case variable name")
            if key == "SCENE_TIMEOUT":
                raise RowError("set the scene's timeout with 'timeout', not env SCENE_TIMEOUT")
            _word(value, f"env {key}")
        self.env = dict(env)
        self.timeout = data.get("timeout")
        if self.timeout is not None and (not _is_int(self.timeout) or self.timeout < 1):
            raise RowError("'timeout' must be a positive integer (seconds)")
        self.assets = data.get("assets", "")
        if "assets" in data:
            _word(self.assets, "'assets'")
        self.editor = data.get("editor", False)
        if not isinstance(self.editor, bool):
            raise RowError("'editor' must be true or false")
        self.check_args = []
        checks = data.get("checks", [])
        if not isinstance(checks, list):
            raise RowError("'checks' must be a list")
        for check in checks:
            if not isinstance(check, dict) or set(check) != {"args", "why"}:
                raise RowError("each check must be an object with 'args' and 'why'")
            if not isinstance(check["why"], str) or not check["why"].strip():
                raise RowError("each check needs a 'why'")
            if not isinstance(check["args"], str) or not check["args"].split():
                raise RowError("a check's 'args' must be a non-empty string of options")
            for arg in check["args"].split():
                _word(arg, "a check argument")
            self.check_args += check["args"].split()
        self.shard = data.get("shard")
        if self.shard is not None and (not _is_int(self.shard) or self.shard < 1):
            raise RowError("'shard' must be a positive integer")
        self.hdris = data.get("hdris", [])
        if not isinstance(self.hdris, list):
            raise RowError("'hdris' must be a list")
        for hdri in self.hdris:
            if (not isinstance(hdri, str) or len(hdri.split()) != 2
                    or any(UNSAFE_RE.search(w) for w in hdri.split())):
                raise RowError(f"an HDRI must be \"<id> <resolution>\" without '|' or glob "
                               f"characters, got {hdri!r}")
        notes = data.get("notes", [])
        if not isinstance(notes, list) or not all(isinstance(n, str) for n in notes):
            raise RowError("'notes' must be a list of strings")

    def env_words(self):
        """The environment as the game gets it, SCENE_TIMEOUT first."""
        words = [f"SCENE_TIMEOUT={self.timeout}"] if self.timeout is not None else []
        return words + [f"{key}={value}" for key, value in self.env.items()]

    def all_check_args(self):
        return (["--editor"] if self.editor else []) + self.check_args

    def table_row(self):
        """The row as the old SCENE_TABLE string held it."""
        row = f"{self.name}|{self.frames}|{' '.join(self.env_words())}|{self.caption}"
        return f"{row}|{self.assets}" if self.assets else row

    def script_line(self):
        return "|".join([self.name, str(self.frames),
                         "" if self.timeout is None else str(self.timeout),
                         "1" if self.editor else "0", " ".join(self.all_check_args()),
                         " ".join(self.env_words()), self.assets, self.caption])


def load(rows_dir=ROWS_DIR):
    """Every row of rows_dir, in table order (order, then name)."""
    try:
        files = sorted(f for f in os.listdir(rows_dir) if f.endswith(".json"))
    except OSError as err:
        raise RowError(f"cannot read {rows_dir}: {err.strerror}") from err
    if not files:
        raise RowError(f"no row files in {rows_dir}")
    rows = []
    for file in files:
        path = os.path.join(rows_dir, file)
        try:
            with open(path, encoding="utf-8") as fh:
                data = json.load(fh, object_pairs_hook=_no_duplicates)
            rows.append(Row(file[:-len(".json")], data))
        except (OSError, ValueError, RowError) as err:
            raise RowError(f"{path}: {err}") from err
    return sorted(rows, key=lambda r: (r.order, r.name))


def shard_count(rows):
    """N for SHARD=K/N: the largest shard a row names, plus the last shard."""
    return max((r.shard for r in rows if r.shard is not None), default=0) + 1


def shard_of(row, rows):
    return row.shard if row.shard is not None else shard_count(rows)


def select(rows, shard="", scenes=""):
    """The rows SHARD=K/N and SCENES (space-separated names) pick."""
    k = n = 1
    if shard:
        m = SHARD_RE.match(shard)
        if not m:
            raise RowError(f"SHARD must be K/N, got '{shard}'")
        k, n = int(m.group(1)), int(m.group(2))
        count = shard_count(rows)
        if n not in (1, count):
            top = sorted(f"{r.name}.json" for r in rows if r.shard == count - 1)
            named = (f"; set by \"shard\": {count - 1} in scripts/screenshots/"
                     f"{', '.join(top)}") if top else ""
            raise RowError(f"SHARD={shard}: N must be 1 or {count} "
                           f"(the largest 'shard' a row names, plus the last shard{named})")
        if k > n:
            raise RowError(f"SHARD={shard}: K exceeds N")
    wanted = set(scenes.split())
    return [r for r in rows
            if (n == 1 or shard_of(r, rows) == k) and (not wanted or r.name in wanted)]


def hdris(rows):
    out = []
    for row in rows:
        out += [h for h in row.hdris if h not in out]
    return out


def main(argv):
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n", 1)[0])
    parser.add_argument("command", choices=("list", "rows", "hdris", "table"))
    parser.add_argument("--dir", default=ROWS_DIR, help="row directory")
    parser.add_argument("--shard", default="", help="K/N: one CI shard's rows")
    parser.add_argument("--scenes", default="", help="space-separated subset")
    args = parser.parse_args(argv)
    try:
        rows = load(args.dir)
        picked = select(rows, args.shard, args.scenes)
    except RowError as err:
        print(f"ci-screenshots: {err}", file=sys.stderr)
        return 2
    if args.command == "list":
        lines = [r.name for r in picked]
    elif args.command == "rows":
        lines = [r.script_line() for r in picked]
    elif args.command == "hdris":
        lines = hdris(rows)
    else:
        lines = [r.table_row() for r in picked]
    sys.stdout.buffer.write("".join(line + "\n" for line in lines).encode("utf-8"))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
