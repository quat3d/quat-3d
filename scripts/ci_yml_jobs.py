#!/usr/bin/env python3
"""Whether a pull request's edit to .github/workflows/ci.yml can change what
the screenshot jobs render or publish.

    scripts/ci_yml_jobs.py --workflow <ci.yml at the PR head> --patch <its PR patch>
    scripts/ci_yml_jobs.py --self-test

Prints `true` when any changed line falls outside the jobs below that cannot
affect a capture, `false` otherwise. The changes job sets
CI_YML_SCREENSHOT_JOBS_UNCHANGED=1 for scripts/ci-changes.sh on `false`, so a
PR that only edits, say, the Windows job does not render the screenshots.

Changed lines are mapped to the top-level job, and the step within it, that
they sit in at the PR head (a removed line to those of the lines on either
side; a comment or blank line, added or removed, to those of the next
line, since comments precede what they describe). Fails open: anything outside `jobs:`
(triggers, concurrency, permissions, env), a job not in NO_CAPTURE_JOBS
(including a new one), a step of linux-build not in NO_CAPTURE_STEPS
(including a renamed one), an empty or unparseable patch, and a missing
workflow all answer `true`.
"""

from __future__ import annotations

import argparse
import re
import sys

# Jobs that neither build what the screenshot shards run nor render, merge,
# check or publish captures. Everything else, the `linux` aggregator and the
# `changes` classifier included, counts.
NO_CAPTURE_JOBS = frozenset({"linux-tests", "linux-noeditor", "windows", "macos", "rust"})
# Steps of linux-build (which builds the game the shards render, and the
# showcase caches they restore) that only test or report: name prefixes.
NO_CAPTURE_STEPS = {
    "linux-build": (
        "Tests (",
        "Build game without the editor",
        "sccache stats",
        "Terrain set calibration",
        "Upload logs on failure",
        "Pack engine_tests for a real-GPU run",
        "Upload engine_tests for a real-GPU run",
    ),
}

TOP_LEVEL = "<top level>"
_JOB = re.compile(r"^  ([A-Za-z0-9_-]+):\s*(#.*)?$")
_STEP = re.compile(r"^      - (?:name:\s*(.*?)|uses:\s*(\S+).*)\s*$")
_FILLER = re.compile(r"^\s*(#.*)?$")
_HUNK = re.compile(r"^@@ -\d+(?:,\d+)? \+(\d+)(?:,(\d+))? @@")


Owner = tuple[str, str]  # (job or TOP_LEVEL, step name or "")


def owners_of_lines(workflow: str) -> list[Owner]:
    """The (job, step) each line (1-based; index 0 unused) belongs to. A
    comment or blank line belongs to the next line that is neither."""
    lines = workflow.splitlines()
    owners: list[Owner] = []
    in_jobs = False
    job, step = TOP_LEVEL, ""
    for line in lines:
        if re.match(r"^[A-Za-z_][A-Za-z0-9_-]*:", line):
            in_jobs = line.startswith("jobs:")
            job, step = TOP_LEVEL, ""
        elif in_jobs:
            m = _JOB.match(line)
            if m:
                job, step = m.group(1), ""
            else:
                m = _STEP.match(line)
                if m:
                    step = m.group(1) or m.group(2) or ""
        owners.append((job, step))
    # Comments and blank lines take the owner of what follows them.
    following: Owner | None = None
    for i in range(len(lines) - 1, -1, -1):
        if _FILLER.match(lines[i]):
            if following is not None:
                owners[i] = following
        else:
            following = owners[i]
    return [(TOP_LEVEL, "")] + owners


def job_of_lines(workflow: str) -> list[str]:
    """The top-level job each line (1-based; index 0 unused) belongs to."""
    return [job for job, _ in owners_of_lines(workflow)]


def captures_unaffected(owner: Owner) -> bool:
    job, step = owner
    if job in NO_CAPTURE_JOBS:
        return True
    return bool(step) and step.startswith(NO_CAPTURE_STEPS.get(job, ()))


def touched(workflow: str, patch: str) -> set[Owner]:
    """The (job, step) pairs the patch's changed lines touch."""
    owners = owners_of_lines(workflow)

    def owner(line_no: int) -> Owner:
        return owners[line_no] if 1 <= line_no < len(owners) else (TOP_LEVEL, "")

    hit: set[Owner] = set()
    new_line = None
    for raw in patch.splitlines():
        m = _HUNK.match(raw)
        if m:
            new_line = int(m.group(1))
            continue
        if new_line is None:
            continue
        if raw.startswith("+"):
            hit.add(owner(new_line))
            new_line += 1
        elif raw.startswith("-"):
            if _FILLER.match(raw[1:]):
                hit.add(owner(new_line))  # a comment belongs to what follows it
            else:
                hit.update({owner(new_line - 1), owner(new_line)})
        elif raw.startswith("\\"):
            continue  # "\ No newline at end of file"
        else:
            new_line += 1
    return hit


def affects_captures(workflow: str | None, patch: str | None) -> bool:
    if not workflow or not patch or not _HUNK.search(patch):
        return True
    hit = touched(workflow, patch)
    return not hit or not all(captures_unaffected(o) for o in hit)


WORKFLOW = """\
name: CI
on:
  pull_request:
jobs:
  changes:
    runs-on: ubuntu-24.04
  windows:
    runs-on: windows-2025
    steps:
      - run: build
  linux-shots:
    steps:
      - run: render
  rust:   # quat-mcp
    steps:
      - run: cargo test
  linux-build:
    steps:
      - name: Build
        run: cmake --build
      # Uploads what the shards render.
      - name: Upload the game for the screenshots
        uses: upload
      # Tests the build.
      - name: Tests (CPU, GPU smoke subset on lavapipe)
        run: ctest
      - name: Pack engine_tests for a real-GPU run
        run: pack
"""


def _self_test() -> int:
    failures = []

    def check(name: str, got: object, want: object) -> None:
        if got != want:
            failures.append(f"{name}: got {got!r}, want {want!r}")

    owners = job_of_lines(WORKFLOW)
    check("line 2 is top level", owners[2], TOP_LEVEL)
    check("line 5 is changes", owners[5], "changes")
    check("line 9 is windows", owners[9], "windows")
    check("line 14 is rust (job key with a comment)", owners[14], "rust")

    windows_only = "@@ -9,1 +9,1 @@\n-      - run: old\n+      - run: build\n"
    check("windows edit", affects_captures(WORKFLOW, windows_only), False)
    rust_add = "@@ -15,0 +16,1 @@\n+      - run: cargo clippy\n"
    check("rust addition", affects_captures(WORKFLOW + "      - run: cargo clippy\n", rust_add),
          False)
    shots = "@@ -12,1 +12,1 @@\n-      - run: old\n+      - run: render\n"
    check("screenshot job edit", affects_captures(WORKFLOW, shots), True)
    trigger = "@@ -3,1 +3,1 @@\n-  push:\n+  pull_request:\n"
    check("trigger edit", affects_captures(WORKFLOW, trigger), True)
    both = windows_only + shots
    check("windows + screenshots", affects_captures(WORKFLOW, both), True)
    # A deletion at a job boundary counts for the jobs on both sides.
    boundary = "@@ -10,2 +10,1 @@\n       - run: build\n-      - run: gone\n"
    check("deletion before linux-shots", affects_captures(WORKFLOW, boundary), True)
    context_only = "@@ -8,3 +8,3 @@\n     runs-on: windows-2025\n     steps:\n"
    check("no changed lines", affects_captures(WORKFLOW, context_only), True)
    new_job = WORKFLOW + "  lint:\n    runs-on: ubuntu-24.04\n"
    check("a new job", affects_captures(new_job, "@@ -16,0 +17,2 @@\n+  lint:\n+    x: y\n"), True)
    check("no patch (file too large for the API)", affects_captures(WORKFLOW, ""), True)
    check("no workflow", affects_captures(None, windows_only), True)
    check("garbage patch", affects_captures(WORKFLOW, "not a diff"), True)

    # linux-build: only the steps that test or report are exempt.
    tests_step = "@@ -26,1 +26,1 @@\n-        run: old\n+        run: ctest\n"
    check("linux-build tests step", affects_captures(WORKFLOW, tests_step), False)
    build_step = "@@ -20,1 +20,1 @@\n-        run: old\n+        run: cmake --build\n"
    check("linux-build build step", affects_captures(WORKFLOW, build_step), True)
    upload_step = "@@ -23,1 +23,1 @@\n-        uses: old\n+        uses: upload\n"
    check("linux-build game upload", affects_captures(WORKFLOW, upload_step), True)
    # A comment belongs to the step it precedes, not the one above it.
    comment = "@@ -24,1 +24,1 @@\n-      # Old.\n+      # Tests the build.\n"
    check("comment above the tests step", affects_captures(WORKFLOW, comment), False)
    check("comment owner", owners_of_lines(WORKFLOW)[24],
          ("linux-build", "Tests (CPU, GPU smoke subset on lavapipe)"))
    # A new step appended after the game upload, comment first (#387).
    added = WORKFLOW + "      # A bundle for Modal.\n      - name: Upload engine_tests for a real-GPU run\n        uses: upload\n"
    new_step = ("@@ -28,0 +29,3 @@\n+      # A bundle for Modal.\n"
                "+      - name: Upload engine_tests for a real-GPU run\n+        uses: upload\n")
    check("new exempt step", affects_captures(added, new_step), False)
    renamed = WORKFLOW.replace("Tests (CPU", "Smoke (CPU")
    check("renamed step counts", affects_captures(renamed, tests_step), True)

    if failures:
        for f in failures:
            print(f"ci_yml_jobs self-test: {f}", file=sys.stderr)
        return 1
    print("ci_yml_jobs self-test: ok", file=sys.stderr)
    return 0


def main(argv: list[str]) -> int:
    p = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    p.add_argument("--workflow", help="ci.yml at the pull request's head")
    p.add_argument("--patch", help="the pull request's patch of ci.yml (GitHub files API)")
    p.add_argument("--self-test", action="store_true")
    args = p.parse_args(argv)
    if args.self_test:
        return _self_test()

    def read(path: str | None) -> str | None:
        if not path:
            return None
        try:
            with open(path, encoding="utf-8") as f:
                return f.read()
        except (OSError, UnicodeDecodeError):
            return None

    print("true" if affects_captures(read(args.workflow), read(args.patch)) else "false")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
