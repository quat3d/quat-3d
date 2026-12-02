#!/usr/bin/env python3
"""Picks the screenshot shard results the merge job should read: for each
shard, the newest run attempt that uploaded one (.github/workflows/ci.yml,
linux-screenshots).

    scripts/ci_shard_attempts.py DIR...     # the downloaded artifact directories
    scripts/ci_shard_attempts.py --self-test

Shards upload `linux-screenshots-shard-<index>-<attempt>`. GitHub's "re-run
failed jobs" re-runs only the shards that failed (and the merge), so attempt
2 holds a new artifact for those shards while the others keep attempt 1's.
The merge used to read only the current attempt's artifacts and reported
every shard that had passed as "no result". Prints one directory per shard
index, the highest attempt, in index order. A directory whose name doesn't
follow the pattern is printed as it is (a single downloaded artifact lands
straight in the download directory).
"""

from __future__ import annotations

import pathlib
import re
import sys
import tempfile

_NAME = re.compile(r"^linux-screenshots-shard-(\d+)-(\d+)$")


def newest(dirs: list[str]) -> list[str]:
    best: dict[int, tuple[int, str]] = {}
    other: list[str] = []
    for d in dirs:
        m = _NAME.match(pathlib.PurePath(d).name)
        if not m:
            other.append(d)
            continue
        index, attempt = int(m.group(1)), int(m.group(2))
        if index not in best or attempt > best[index][0]:
            best[index] = (attempt, d)
    return [best[i][1] for i in sorted(best)] + other


def _self_test() -> int:
    fails = []

    def expect(got, want, what):
        if got != want:
            fails.append(f"{what}: got {got}, want {want}")
    p = "shards/linux-screenshots-shard-"
    # A partial re-run: shard 1 failed and was re-run in attempt 2.
    expect(newest([p + "0-1", p + "1-1", p + "2-1", p + "1-2"]),
           [p + "0-1", p + "1-2", p + "2-1"], "partial re-run")
    expect(newest([p + "0-3", p + "0-1", p + "0-2"]), [p + "0-3"], "several re-runs")
    expect(newest([p + "10-1", p + "2-1"]), [p + "2-1", p + "10-1"], "numeric order")
    expect(newest(["shards"]), ["shards"], "a single artifact unpacked in place")
    expect(newest([]), [], "nothing")
    with tempfile.TemporaryDirectory() as tmp:
        for name in ("linux-screenshots-shard-0-1", "linux-screenshots-shard-0-2"):
            (pathlib.Path(tmp) / name).mkdir()
        got = newest(sorted(str(x) for x in pathlib.Path(tmp).iterdir()))
        expect([pathlib.Path(g).name for g in got], ["linux-screenshots-shard-0-2"], "on disk")
    for f in fails:
        print(f"ci_shard_attempts self-test: {f}", file=sys.stderr)
    if not fails:
        print("ci_shard_attempts self-test: ok", file=sys.stderr)
    return 1 if fails else 0


def main(argv: list[str]) -> int:
    if argv == ["--self-test"]:
        return _self_test()
    for d in newest(argv):
        print(d)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
