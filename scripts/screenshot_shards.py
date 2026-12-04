#!/usr/bin/env python3
"""Balance the CI screenshot shards by measured scene time (#606).

CI's full tier renders the rows of scripts/screenshots/ on N parallel shards
(SHARD=K/N; scripts/screenshot_rows.py). Which shard renders a row is the
row's "shard" field (none: the last shard). Balancing by row count left the
last shard at ~55 minutes against ~20 for the others, so the assignment is now
computed from each scene's measured capture time with the greedy
longest-processing-time rule (Graham 1969, "Bounds on Multiprocessing Timing
Anomalies"): take the scenes longest first and put each on the least loaded
shard. The measured times live in scripts/screenshot_timings.json.

  screenshot_shards.py plan                 the plan, its loads, and the
                                            committed assignment's loads
  screenshot_shards.py check                exit 1 unless the committed rows'
                                            "shard" fields are the plan
  screenshot_shards.py apply                rewrite the rows' "shard" fields
  screenshot_shards.py refresh RESULTS...   merge the per-scene median seconds
                                            over the shards' results.tsv files
                                            (the artifacts of several CI
                                            runs) into the timings file

What costs what:
  - A scene CI's Determinism check re-renders (DETERMINISM, read from ci.yml)
    is rendered twice by the shard that owns it, so it counts twice.
  - A scene without a timing counts as the median of the measured ones.
  - TOGETHER_LAST stay on the last shard: its own order check sees all of them
    (ci-screenshots-merge.sh re-checks over every shard's rows).

Refresh the timings from the results.tsv of several recent full-tier runs (the
shards' artifacts, linux-screenshots-shard-*; the median over runs) when scenes
are added or get slower, then run `apply`. Runner speeds vary by about 1.5x
between runs and even between the shards of one run, so the plan aims at
balance on average, not at equal wall time.
"""

import argparse
import json
import os
import re
import statistics
import sys

import screenshot_rows

HERE = os.path.dirname(os.path.abspath(__file__))
TIMINGS = os.path.join(HERE, "screenshot_timings.json")

CI_YML = os.path.join(HERE, "..", ".github", "workflows", "ci.yml")
DETERMINISM_LOOP = re.compile(r"for scene in ([a-z0-9][a-z0-9 -]*); do")


def determinism_scenes(ci_yml=CI_YML):
    """The scenes CI's Determinism check re-renders in the shard that owns
    them: the loop in ci.yml's linux-shots determinism step (one list, so
    adding a scene there changes the plan with no edit here)."""
    try:
        with open(ci_yml, encoding="utf-8") as fh:
            loops = DETERMINISM_LOOP.findall(fh.read())
    except OSError as err:
        raise ShardError(f"{ci_yml}: {err.strerror}") from err
    if not loops:
        raise ShardError(f"{ci_yml}: no determinism scene loop")
    return tuple(loops[0].split())


DETERMINISM = determinism_scenes()
# The time-of-day rows: one shard sees all of them (see above).
TOGETHER_LAST = ("sunrise", "noon", "sunset", "twilight", "night")


class ShardError(Exception):
    pass


def load_timings(path=TIMINGS):
    try:
        with open(path, encoding="utf-8") as fh:
            data = json.load(fh)
        scenes = data["scenes"]
        if not isinstance(scenes, dict) or not all(
                isinstance(v, (int, float)) and not isinstance(v, bool) and v > 0
                for v in scenes.values()):
            raise ValueError("'scenes' must map scene names to positive seconds")
    except (OSError, ValueError, KeyError) as err:
        raise ShardError(f"{path}: {err}") from err
    return {str(k): float(v) for k, v in scenes.items()}


def costs(names, timings):
    """Seconds each scene adds to its shard: measured (else the median), twice
    when the Determinism check renders it again."""
    fallback = statistics.median(timings.values()) if timings else 60.0
    return {n: timings.get(n, fallback) * (2 if n in DETERMINISM else 1) for n in names}


def plan(names, timings, n, last_together=TOGETHER_LAST):
    """{scene: shard 1..n} by longest-processing-time first, with the scenes of
    `last_together` fixed on shard n. Ties go to the lower shard, then the
    lexically first scene, so the plan is deterministic."""
    cost = costs(names, timings)
    load = [0.0] * (n + 1)
    out = {}
    for name in sorted(names, key=lambda s: s):
        if name in last_together:
            out[name] = n
            load[n] += cost[name]
    rest = sorted((s for s in names if s not in out), key=lambda s: (-cost[s], s))
    for name in rest:
        shard = min(range(1, n + 1), key=lambda k: (load[k], k))
        out[name] = shard
        load[shard] += cost[name]
    return out


def loads(assignment, names, timings, n):
    cost = costs(names, timings)
    total = [0.0] * (n + 1)
    for name in names:
        total[assignment[name]] += cost[name]
    return total[1:]


def committed(rows):
    n = screenshot_rows.shard_count(rows)
    return n, {r.name: screenshot_rows.shard_of(r, rows) for r in rows}


# --- rewriting the rows' "shard" fields -----------------------------------

SHARD_LINE = re.compile(r'^  "shard": [0-9]+,?\n', re.M)
CAPTION_LINE = re.compile(r'^  "caption": .*?(,?)\n', re.M)


def with_shard(text, shard, last):
    """`text` (a row file) with its "shard" field set to `shard`, or removed
    for the last shard. Edits the lines only; the rest of the file is kept."""
    m = SHARD_LINE.search(text)
    if m:
        if m.group(0).endswith(",\n"):
            text = text[:m.start()] + text[m.end():]
        else:  # the last key: the previous line loses its comma
            before = text[:m.start()].rstrip("\n")
            if not before.endswith(","):
                raise ShardError("a last 'shard' key after a line without a comma")
            text = before[:-1] + "\n" + text[m.end():]
    if last:
        return text
    m = CAPTION_LINE.search(text)
    if not m:
        raise ShardError("no single-line \"caption\" to place the shard after")
    if m.group(1):
        return text[:m.end()] + f'  "shard": {shard},\n' + text[m.end():]
    # The caption is the last key: it gains a comma, the shard ends the object.
    return text[:m.end() - 1] + f',\n  "shard": {shard}\n' + text[m.end():]


def apply(rows_dir, assignment, n):
    for row_name, shard in sorted(assignment.items()):
        path = os.path.join(rows_dir, row_name + ".json")
        with open(path, encoding="utf-8") as fh:
            old = fh.read()
        new = with_shard(old, shard, shard == n)
        if new != old:
            with open(path, "w", encoding="utf-8") as fh:
                fh.write(new)


# --- refreshing the timings -------------------------------------------------

def read_results(paths):
    """{scene: [seconds, ...]}: the `ok` rows of results.tsv files (name,
    status, seconds, ...), one sample per file the scene is in."""
    out = {}
    for path in paths:
        try:
            with open(path, encoding="utf-8") as fh:
                for line in fh:
                    cols = line.rstrip("\n").split("\t")
                    if len(cols) >= 3 and cols[1] == "ok" and cols[2].isdigit() and int(cols[2]) > 0:
                        out.setdefault(cols[0], []).append(int(cols[2]))
        except OSError as err:
            raise ShardError(f"{path}: {err.strerror}") from err
    return out


def medians(samples):
    """The median of each scene's samples: one slow runner in a run moves a
    scene's time by 1.2-1.3x, so a single run is a poor measure."""
    return {k: round(statistics.median(v)) for k, v in samples.items()}


def write_timings(scenes, path=TIMINGS, note=""):
    data = {
        "note": note or "Seconds each scene took to capture on a CI lavapipe shard "
                        "(results.tsv of a full-tier run); see scripts/screenshot_shards.py.",
        "scenes": {k: scenes[k] for k in sorted(scenes)},
    }
    with open(path, "w", encoding="utf-8") as fh:
        json.dump(data, fh, indent=2)
        fh.write("\n")


def report(rows, timings):
    names = [r.name for r in rows]
    n, have = committed(rows)
    want = plan(names, timings, n)
    lines = []
    for label, assignment in (("plan", want), ("committed", have)):
        total = loads(assignment, names, timings, n)
        lines.append(f"{label:9} " + "  ".join(f"{k + 1}/{n}: {t / 60:5.1f} min" for k, t in enumerate(total))
                     + f"   slowest/fastest {max(total) / min(total):.2f}")
    return n, want, have, lines


def main(argv):
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n", 1)[0])
    parser.add_argument("command", choices=("plan", "check", "apply", "refresh"))
    parser.add_argument("files", nargs="*", help="refresh: results.tsv files")
    parser.add_argument("--dir", default=screenshot_rows.ROWS_DIR, help="row directory")
    parser.add_argument("--timings", default=TIMINGS, help="timings file")
    args = parser.parse_args(argv)
    try:
        if args.command == "refresh":
            if not args.files:
                raise ShardError("refresh: name the results.tsv files")
            scenes = load_timings(args.timings) if os.path.exists(args.timings) else {}
            scenes.update(medians(read_results(args.files)))
            write_timings(scenes, args.timings)
            print(f"{len(scenes)} scenes in {args.timings}")
            return 0
        rows = screenshot_rows.load(args.dir)
        timings = load_timings(args.timings)
        n, want, have, lines = report(rows, timings)
    except (ShardError, screenshot_rows.RowError) as err:
        print(f"screenshot_shards: {err}", file=sys.stderr)
        return 2
    print("\n".join(lines))
    if args.command == "plan":
        return 0
    if args.command == "check":
        moved = sorted(k for k in want if want[k] != have[k])
        if moved:
            print(f"the rows' shards are not the plan ({len(moved)} differ: "
                  f"{', '.join(moved[:8])}{' ...' if len(moved) > 8 else ''}); run "
                  f"scripts/screenshot_shards.py apply", file=sys.stderr)
            return 1
        return 0
    apply(args.dir, want, n)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
