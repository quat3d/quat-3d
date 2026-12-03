#!/usr/bin/env python3
"""Which of CI's screenshot scenes a (merged) scripts/ci-screenshots.sh output
directory actually rendered, against the full scene table, for
scripts/ci-publish-screenshots.sh (#440: cancelled builds published runs with
no images and no "Not rendered" line).

    scripts/screenshot_run_status.py OUT_DIR SCENE...   # SCENE...: ci-screenshots.sh --list

Prints tab-separated lines:
    rendered <n>                 scenes with an `ok` row and a PNG
    expected <n>                 scenes in the table
    missing <scene> <why>        each scene without an image: its row's status,
                                 or "no result (no row in this run)"
Checks that aren't scenes (time-of-day-order) are not counted. Exits 0.
"""

from __future__ import annotations

import pathlib
import sys

NOT_SCENES = ("time-of-day-order",)


def status(out: pathlib.Path, expected: list[str]) -> tuple[int, list[tuple[str, str]]]:
    rows: dict[str, str] = {}
    table = out / "results.tsv"
    if table.is_file():
        for line in table.read_text(encoding="utf-8", errors="replace").splitlines():
            cols = line.split("\t")
            if len(cols) >= 2 and cols[0] and cols[0] not in rows:
                rows[cols[0]] = cols[1]
    rendered, missing = 0, []
    for scene in expected:
        if scene in NOT_SCENES:
            continue
        st = rows.get(scene)
        if st == "ok" and (out / f"{scene}.png").is_file():
            rendered += 1
        elif st is None:
            missing.append((scene, "no result (no row in this run)"))
        elif st.startswith("skipped"):
            continue  # deliberately not rendered (assets not fetched): not missing
        else:
            missing.append((scene, st if st != "ok" else "no image"))
    return rendered, missing


def main(argv: list[str]) -> int:
    if not argv:
        print(__doc__.split("\n\n")[1], file=sys.stderr)
        return 2
    out, expected = pathlib.Path(argv[0]), [s for s in argv[1:] if s]
    rendered, missing = status(out, expected)
    print(f"rendered\t{rendered}")
    print(f"expected\t{len([s for s in expected if s not in NOT_SCENES])}")
    for scene, why in missing:
        print(f"missing\t{scene}\t{why}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
