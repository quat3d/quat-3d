#!/usr/bin/env python3
"""Whether a pull request's edit to .github/workflows/ci.yml can change what
the screenshot jobs render or publish.

    scripts/ci_yml_jobs.py --workflow <ci.yml at the PR head> \\
                           --base-workflow <ci.yml at the PR base> --patch <the PR's patch>
    scripts/ci_yml_jobs.py --self-test

Prints `true` when any changed line falls outside the jobs and steps below
that cannot affect a capture, `false` otherwise. The changes job sets
CI_YML_SCREENSHOT_JOBS_UNCHANGED=1 for scripts/ci-changes.sh on `false`, so a
PR that only edits, say, the Windows job does not render the screenshots.

An added line is mapped to the top-level job, and the step within it, that
it sits in at the PR head; a removed line to where it sat at the base (both
by the patch's hunk line numbers). A comment or blank line belongs to what
follows it, since comments precede what they describe. Every `      - ` line
starts a step (named by its `name:`, unnamed otherwise) and a job-level key
ends the steps. Fails open: anything outside `jobs:` (triggers, concurrency,
permissions, env), a job not in NO_CAPTURE_JOBS (including a new one), a
step of linux-build not in NO_CAPTURE_STEPS (including an unnamed or renamed
one), a YAML anchor or alias in either version (an edit to one place can
change another job), an empty or unparseable patch, and a missing workflow
all answer `true`.
"""

from __future__ import annotations

import argparse
import difflib
import re
import sys

# Jobs that neither build what the screenshot shards run nor render, merge,
# check or publish captures. Everything else, the `linux` aggregator and the
# `changes` classifier included, counts.
NO_CAPTURE_JOBS = frozenset({"linux-tests", "linux-noeditor", "windows", "macos", "rust"})
# Steps of linux-build (which builds the game the shards render, and the
# showcase caches they restore) that only test or report: name prefixes.
# Not the terrain calibration: it runs before the cache saves the shards
# restore.
NO_CAPTURE_STEPS = {
    "linux-build": (
        "Tests (",
        "Build game without the editor",
        "sccache stats",
        "Upload logs on failure",
        "Pack engine_tests for a real-GPU run",
        "Upload engine_tests for a real-GPU run",
    ),
}

TOP_LEVEL = "<top level>"
Owner = tuple[str, str]  # (job or TOP_LEVEL, step name or "")

_TOP_KEY = re.compile(r"^[A-Za-z_][A-Za-z0-9_-]*:")
_JOB = re.compile(r"^  ([A-Za-z0-9_-]+):\s*(#.*)?$")
_JOB_KEY = re.compile(r"^    \S")
_STEP_START = re.compile(r"^      - ")
_STEP_NAME_FIRST = re.compile(r"^      - name:\s*(.*?)\s*$")
_STEP_NAME_LATER = re.compile(r"^        name:\s*(.*?)\s*$")
_FILLER = re.compile(r"^\s*(#.*)?$")
_HUNK = re.compile(r"^@@ -(\d+)(?:,(\d+))? \+(\d+)(?:,(\d+))? @@", re.M)
_BLOCK_SCALAR = re.compile(r"[:-]\s*[|>][-+0-9]*\s*(#.*)?$")
_ANCHOR = re.compile(r"(?:^|[:\-\[,{]\s*)[&*][A-Za-z0-9_.-]+|(?:^|\s)<<\s*:")


def owners_of_lines(workflow: str) -> list[Owner]:
    """The (job, step) each line (1-based; index 0 unused) belongs to. A
    comment or blank line belongs to the next line that is neither."""
    lines = workflow.splitlines()
    owners: list[Owner] = []
    job, step = TOP_LEVEL, ""
    in_jobs = False
    step_start = -1
    for i, line in enumerate(lines):
        if _TOP_KEY.match(line):
            in_jobs = line.startswith("jobs:")
            job, step = TOP_LEVEL, ""
        elif in_jobs:
            m = _JOB.match(line)
            if m:
                job, step = m.group(1), ""
            elif _JOB_KEY.match(line):
                step = ""  # a job-level key: no longer inside a step
            elif _STEP_START.match(line):
                named = _STEP_NAME_FIRST.match(line)
                step = named.group(1) if named else ""
                step_start = i
            else:
                later = _STEP_NAME_LATER.match(line)
                if later and step == "" and step_start >= 0:
                    # `- uses: x` / `- run: y` then `name:`: name the whole step.
                    step = later.group(1)
                    for k in range(step_start, i):
                        if owners[k][0] == job:
                            owners[k] = (job, step)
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


def has_anchor_or_alias(workflow: str) -> bool:
    """A YAML anchor (`&x`), alias (`*x`) or merge key (`<<:`) outside block
    scalars (`run: |` and the like)."""
    block_indent: int | None = None
    for line in workflow.splitlines():
        indent = len(line) - len(line.lstrip(" "))
        if block_indent is not None:
            if not line.strip() or indent > block_indent:
                continue
            block_indent = None
        code = line.split(" #", 1)[0] if not line.lstrip().startswith("#") else ""
        if _ANCHOR.search(code.strip()):
            return True
        if _BLOCK_SCALAR.search(line):
            block_indent = indent
    return False


def captures_unaffected(owner: Owner) -> bool:
    job, step = owner
    if job in NO_CAPTURE_JOBS:
        return True
    return bool(step) and step.startswith(NO_CAPTURE_STEPS.get(job, ()))


def touched(head: str, base: str, patch: str) -> set[Owner]:
    """The (job, step) pairs the patch's changed lines touch: added lines in
    the head, removed lines in the base."""
    new_owners, old_owners = owners_of_lines(head), owners_of_lines(base)

    def at(owners: list[Owner], line_no: int) -> Owner:
        return owners[line_no] if 1 <= line_no < len(owners) else (TOP_LEVEL, "")

    hit: set[Owner] = set()
    old_line = new_line = None
    for raw in patch.splitlines():
        m = _HUNK.match(raw)
        if m:
            old_line, new_line = int(m.group(1)), int(m.group(3))
            continue
        if new_line is None:
            continue
        if raw.startswith("+"):
            hit.add(at(new_owners, new_line))
            new_line += 1
        elif raw.startswith("-"):
            hit.add(at(old_owners, old_line))
            old_line += 1
        elif raw.startswith("\\"):
            continue  # "\ No newline at end of file"
        else:
            old_line += 1
            new_line += 1
    return hit


def affects_captures(head: str | None, base: str | None, patch: str | None) -> bool:
    if not head or not base or not patch or not _HUNK.search(patch):
        return True
    if has_anchor_or_alias(head) or has_anchor_or_alias(base):
        return True
    hit = touched(head, base, patch)
    return not hit or not all(captures_unaffected(o) for o in hit)


BASE = """\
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
      - name: sccache stats
        run: sccache --show-stats
      - name: Save showcase cooked models
        uses: cache
      - name: Upload logs on failure
        uses: upload
"""


def _diff(base: str, head: str) -> str:
    return "".join(difflib.unified_diff(base.splitlines(True), head.splitlines(True), n=0))


def _self_test() -> int:
    failures = []

    def check(name: str, got: object, want: object) -> None:
        if got != want:
            failures.append(f"{name}: got {got!r}, want {want!r}")

    def edit(name: str, head: str, want: bool, base: str = BASE) -> None:
        check(name, affects_captures(head, base, _diff(base, head)), want)

    owners = owners_of_lines(BASE)
    check("line 2 is top level", owners[2][0], TOP_LEVEL)
    check("line 5 is changes", owners[5][0], "changes")
    check("line 10 is windows", owners[10][0], "windows")
    check("line 14 is rust (job key with a comment)", owners[14][0], "rust")
    check("a comment belongs to the step it precedes", owners[24],
          ("linux-build", "Tests (CPU, GPU smoke subset on lavapipe)"))

    edit("windows edit", BASE.replace("- run: build", "- run: build --all"), False)
    edit("rust addition", BASE.replace("      - run: cargo test\n",
                                       "      - run: cargo test\n      - run: cargo clippy\n"),
         False)
    edit("screenshot job edit", BASE.replace("- run: render", "- run: render --fast"), True)
    edit("trigger edit", BASE.replace("  pull_request:", "  push:"), True)
    edit("windows + screenshots",
         BASE.replace("- run: build", "- run: b2").replace("- run: render", "- run: r2"), True)
    edit("a new job", BASE + "  lint:\n    runs-on: ubuntu-24.04\n", True)
    # linux-build: only the steps that test or report are exempt.
    edit("linux-build tests step", BASE.replace("run: ctest", "run: ctest -j4"), False)
    edit("linux-build build step", BASE.replace("run: cmake --build", "run: cmake --build ."),
         True)
    edit("linux-build game upload",
         BASE.replace("        uses: upload\n      # Tests", "        uses: upload2\n      # Tests"),
         True)
    edit("comment above the tests step", BASE.replace("# Tests the build.", "# Tests it."), False)
    edit("renamed exempt step", BASE.replace("Tests (CPU", "Smoke (CPU"), True)
    # An unnamed step after an exempt one is a step of its own (review #404).
    edit("unnamed run step after sccache stats",
         BASE.replace("        run: sccache --show-stats\n",
                      "        run: sccache --show-stats\n      - run: make assets\n"), True)
    edit("id-first step after sccache stats",
         BASE.replace("        run: sccache --show-stats\n",
                      "        run: sccache --show-stats\n      - id: x\n        run: y\n"), True)
    edit("uses-first step named later, exempt",
         BASE.replace("        run: sccache --show-stats\n",
                      "        run: sccache --show-stats\n      - uses: x\n"
                      "        name: Upload logs on failure (2)\n"), False)
    # A job-level key after the last step is not that step.
    edit("job-level key after the last step",
         BASE + "    outputs:\n      game: x\n", True)
    # A new exempt step appended, comment first (#387).
    edit("new exempt step",
         BASE + "      # A bundle for Modal.\n      - name: Upload engine_tests for a real-GPU run\n"
                "        uses: upload\n", False)
    # Removed lines map to where they were in the base (review #404): a
    # capture step deleted from between exempt neighbours still counts.
    edit("deleted capture step between exempt steps",
         BASE.replace("      - name: Save showcase cooked models\n        uses: cache\n", ""), True)
    edit("deleted exempt step", BASE.replace("      - name: sccache stats\n"
                                             "        run: sccache --show-stats\n", ""), False)
    # YAML anchors and aliases: an edit in one job can change another.
    anchored = BASE.replace("    runs-on: windows-2025", "    runs-on: &os windows-2025")
    edit("anchor anywhere", anchored.replace("- run: build", "- run: b2"), True, base=anchored)
    edit("alias added", BASE.replace("- run: render", "- run: *render_cmd"), True)
    check("star in a run block is not an alias",
          has_anchor_or_alias("jobs:\n  a:\n    steps:\n      - run: |\n          case x in *) ;; esac\n"
                              "          echo - *x\n"), False)
    check("merge key", has_anchor_or_alias("jobs:\n  a:\n    <<: *defaults\n"), True)
    check("no patch (file too large for the API)", affects_captures(BASE, BASE, ""), True)
    check("no head", affects_captures(None, BASE, _diff(BASE, BASE + "x\n")), True)
    check("no base", affects_captures(BASE, None, _diff(BASE, BASE + "x\n")), True)
    check("garbage patch", affects_captures(BASE, BASE, "not a diff"), True)
    check("no changed lines", affects_captures(BASE, BASE, "@@ -8,1 +8,1 @@\n context\n"), True)

    if failures:
        for f in failures:
            print(f"ci_yml_jobs self-test: {f}", file=sys.stderr)
        return 1
    print("ci_yml_jobs self-test: ok", file=sys.stderr)
    return 0


def main(argv: list[str]) -> int:
    p = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    p.add_argument("--workflow", help="ci.yml at the pull request's head")
    p.add_argument("--base-workflow", help="ci.yml at the pull request's base")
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

    head, base, patch = read(args.workflow), read(args.base_workflow), read(args.patch)
    print("true" if affects_captures(head, base, patch) else "false")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
