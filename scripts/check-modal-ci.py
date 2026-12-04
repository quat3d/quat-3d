#!/usr/bin/env python3
"""Guards that no one outside the repository's writers can make CI spend the
owner's Modal credit (S11.5; docs/DEVELOPMENT.md, "Real GPU on Modal").

    scripts/check-modal-ci.py [--root <repo>]   check .github/workflows/*.yml
    scripts/check-modal-ci.py --self-test

Fails when any workflow:
- has a trigger that runs with secrets on behalf of other people's events
  (pull_request_target, workflow_run, issue_comment, repository_dispatch);
- references a MODAL_* secret anywhere but the `env:` of the one step with
  `id: modal` in each of ci.yml's MODAL_JOBS (`modal-gpu`, `modal-screenshots`), passes all secrets on
  (`secrets: inherit`, `toJSON(secrets)`, `secrets[...]`), or names a secret
  in that env under another variable name;
- lets that job or step run on anything but the merge queue, master pushes
  and workflow_dispatch (never a pull request), or gives the job more than
  read access to the repository contents.

Text-based, by indentation (no YAML library needed in the changes job): it
reads the workflow layout ci.yml uses (two-space jobs, `- ` steps at six).
"""

from __future__ import annotations

import argparse
import pathlib
import re
import sys

FORBIDDEN_TRIGGERS = ("pull_request_target", "workflow_run", "issue_comment",
                      "repository_dispatch")
# The events a Modal job may run on (the owner's allocation, 2026-12-02): the
# merge queue, pushes to master and manual runs. Never a pull request, so no
# PR, fork or not, reaches the secrets. Both the job's and its `id: modal`
# step's `if:` must contain this, and neither may mention pull_request.
TRUSTED_EVENTS = ("github.event_name == 'merge_group' || github.event_name == 'workflow_dispatch' "
                  "|| (github.event_name == 'push' && github.ref == 'refs/heads/master')")


def _events_only(cond: str) -> bool:
    flat = " ".join(cond.split())
    return TRUSTED_EVENTS in flat and "pull_request" not in flat
JOB = "modal-gpu"
STEP_ID = "modal"
# Every job that may hold the secrets, each in its one `id: modal` step:
# the GPU tests and (S11.5 phase B) the screenshots and their admission.
MODAL_JOBS = ("modal-gpu", "modal-admission", "modal-screenshots")
ALLOWED_ENV = {
    "MODAL_TOKEN_ID": "${{ secrets.MODAL_TOKEN_ID }}",
    "MODAL_TOKEN_SECRET": "${{ secrets.MODAL_TOKEN_SECRET }}",
}

_MODAL_SECRET = re.compile(r"secrets\s*(?:\.\s*|\[\s*['\"])MODAL_", re.I)
_ALL_SECRETS = re.compile(r"secrets\s*:\s*inherit|toJSON\(\s*secrets\s*\)|secrets\s*\[", re.I)


def _strip_comment(line: str) -> str:
    return "" if line.lstrip().startswith("#") else re.split(r"\s#", line, maxsplit=1)[0]


def _block(lines: list[str], start: int, indent: int) -> int:
    """Index just past the block that starts at `start`: the next non-blank,
    non-comment line indented `indent` or less."""
    i = start + 1
    while i < len(lines):
        text = _strip_comment(lines[i])
        if text.strip() and len(text) - len(text.lstrip()) <= indent:
            return i
        i += 1
    return i


def check_workflow(name: str, text: str) -> list[str]:
    errors: list[str] = []
    lines = text.splitlines()

    # Triggers: the top-level `on:` block (or `on: [..]` / `on: x`).
    for i, line in enumerate(lines):
        if re.match(r"^(on|\"on\"|'on'|true):", line):
            end = _block(lines, i, 0)
            body = " ".join(_strip_comment(x) for x in lines[i:end])
            for trigger in FORBIDDEN_TRIGGERS:
                if re.search(rf"\b{trigger}\b", body):
                    errors.append(f"{name}: forbidden trigger `{trigger}`")

    # Secrets: where MODAL_* (or every secret) may appear.
    allowed_lines: set[int] = set()
    if name == "ci.yml":
        for job in MODAL_JOBS:
            allowed_lines |= _modal_job_checks(lines, errors, name, job)
    for i, line in enumerate(lines):
        code = _strip_comment(line)
        if _ALL_SECRETS.search(code):
            errors.append(f"{name}:{i + 1}: passes secrets on wholesale: {code.strip()}")
        if _MODAL_SECRET.search(code) and i not in allowed_lines:
            errors.append(f"{name}:{i + 1}: MODAL_* secret outside the `{STEP_ID}` step's env "
                          f"in jobs {', '.join(MODAL_JOBS)}")
    return errors


def _modal_job_checks(lines: list[str], errors: list[str], name: str,
                      JOB: str = JOB) -> set[int]:  # noqa: N803  (the module constant's name)
    """Checks the modal-gpu job and returns the lines allowed to name the
    secrets (its `id: modal` step's env entries)."""
    start = next((i for i, x in enumerate(lines) if re.match(rf"^  {re.escape(JOB)}:\s*$", x)),
                 None)
    if start is None:
        return set()
    end = _block(lines, start, 2)
    job = lines[start:end]

    # Job-level keys (4 spaces) and their blocks.
    def job_key(key: str) -> str:
        for k, line in enumerate(job):
            if re.match(rf"^    {key}:", line):
                stop = _block(job, k, 4)
                return " ".join(_strip_comment(x).strip() for x in job[k:stop])
        return ""

    if not _events_only(job_key("if")):
        errors.append(f"{name}: job `{JOB}` must run only on the trusted events (merge queue, "
                      "master pushes, workflow_dispatch; never pull_request) in its `if:`")
    permissions = job_key("permissions")
    if not re.fullmatch(r"permissions:\s*(\{\s*\}|contents:\s*read)", permissions.strip()):
        errors.append(f"{name}: job `{JOB}` must have `permissions: {{}}` or only "
                      f"`contents: read` (got `{permissions}`)")
    if job_key("env") or job_key("secrets"):
        errors.append(f"{name}: job `{JOB}` must not have job-level env or secrets")

    # The steps.
    step_starts = [k for k, line in enumerate(job) if re.match(r"^      - ", line)]
    allowed: set[int] = set()
    found = False
    for n, s in enumerate(step_starts):
        stop = step_starts[n + 1] if n + 1 < len(step_starts) else _block(job, s, 4)
        step = job[s:stop]
        if not any(re.match(rf"^\s*(- )?id:\s*{STEP_ID}\s*$", _strip_comment(x)) for x in step):
            continue
        found = True
        cond = ""
        for k, line in enumerate(step):
            if re.match(r"^\s*(- )?if:", line):
                stop_if = _block(step, k, len(line) - len(line.lstrip()) + (2 if "- " in line[:8] else 0))
                cond = " ".join(_strip_comment(x).strip() for x in step[k:stop_if])
        if not _events_only(cond):
            errors.append(f"{name}: step `{STEP_ID}` of `{JOB}` must repeat the trusted "
                          "events (never pull_request) in its `if:`")
        for k, line in enumerate(step):
            if re.match(r"^        env:\s*$", line):
                stop_env = _block(step, k, 8)
                for m in range(k + 1, stop_env):
                    entry = _strip_comment(step[m]).strip()
                    if not entry:
                        continue
                    key, _, value = entry.partition(":")
                    if _MODAL_SECRET.search(value):
                        if ALLOWED_ENV.get(key.strip()) != value.strip():
                            errors.append(f"{name}: step `{STEP_ID}` env entry `{entry}` is not "
                                          f"one of {sorted(ALLOWED_ENV)} = its own secret")
                        else:
                            allowed.add(start + s + m)
    if not found:
        errors.append(f"{name}: job `{JOB}` has no step with `id: {STEP_ID}`")
    return allowed


def check_root(root: pathlib.Path) -> list[str]:
    errors: list[str] = []
    workflows = sorted((root / ".github" / "workflows").glob("*.y*ml"))
    if not workflows:
        return [f"no workflows under {root / '.github' / 'workflows'}"]
    for path in workflows:
        errors += check_workflow(path.name, path.read_text(encoding="utf-8"))
    return errors


GOOD = f"""\
name: CI
on:
  pull_request:
  push:
    branches: [master]
  merge_group:
  workflow_dispatch:
jobs:
  build:
    runs-on: ubuntu-24.04
    steps:
      - run: make
  {JOB}:
    needs: [build]
    if: >-
      ${{{{ !cancelled() &&
      ({TRUSTED_EVENTS}) }}}}
    runs-on: ubuntu-24.04
    permissions:
      contents: read
    steps:
      - uses: actions/checkout@x
      - name: GPU tests
        id: {STEP_ID}
        if: ${{{{ {TRUSTED_EVENTS} }}}}
        env:
          MODAL_TOKEN_ID: ${{{{ secrets.MODAL_TOKEN_ID }}}}
          MODAL_TOKEN_SECRET: ${{{{ secrets.MODAL_TOKEN_SECRET }}}}
        run: python3 tools/modal/ci_gpu.py
"""


def _self_test() -> int:
    failures = []

    def expect(name: str, text: str, wanted: str | None, file: str = "ci.yml") -> None:
        errors = check_workflow(file, text)
        if wanted is None and errors:
            failures.append(f"{name}: unexpected {errors}")
        elif wanted is not None and not any(wanted in e for e in errors):
            failures.append(f"{name}: wanted an error containing {wanted!r}, got {errors}")

    expect("the reference workflow", GOOD, None)
    for trigger in FORBIDDEN_TRIGGERS:
        expect(f"trigger {trigger}", GOOD.replace("  merge_group:\n",
                                                  f"  merge_group:\n  {trigger}:\n"), trigger)
    expect("inline trigger list", GOOD.replace("on:\n  pull_request:\n",
                                               "on: [pull_request, pull_request_target]\n"
                                               "x:\n  pull_request:\n"), "pull_request_target")
    expect("trigger in another workflow", "on:\n  workflow_run:\n    workflows: [CI]\n",
           "workflow_run", file="other.yml")
    expect("a comment naming a trigger is fine",
           GOOD.replace("  merge_group:\n", "  merge_group:   # not pull_request_target\n"), None)
    expect("secret in another step", GOOD.replace(
        "      - run: make\n", "      - run: make\n        env:\n"
                                "          T: ${{ secrets.MODAL_TOKEN_ID }}\n"), "outside")
    expect("secret as job-level env", GOOD.replace(
        "    permissions:\n", "    env:\n      MODAL_TOKEN_ID: ${{ secrets.MODAL_TOKEN_ID }}\n"
                             "    permissions:\n"), "job-level env")
    expect("secret in another workflow",
           "on: push\njobs:\n  a:\n    steps:\n      - run: echo ${{ secrets.MODAL_TOKEN_SECRET }}\n",
           "outside", file="release.yml")
    expect("secret under another name", GOOD.replace(
        "MODAL_TOKEN_ID: ${{ secrets.MODAL_TOKEN_ID }}",
        "LEAK: ${{ secrets.MODAL_TOKEN_ID }}"), "is not one of")
    expect("secret in run text", GOOD.replace("run: python3 tools/modal/ci_gpu.py",
                                              "run: echo ${{ secrets.MODAL_TOKEN_ID }}"), "outside")
    expect("bracket access", GOOD.replace("run: python3", "run: echo ${{ secrets['MODAL_X'] }}; python3"),
           "wholesale")
    expect("all secrets inherited", GOOD + "  call:\n    uses: ./.github/workflows/x.yml\n"
                                           "    secrets: inherit\n", "wholesale")
    expect("toJSON(secrets)", GOOD.replace("run: make", "run: echo '${{ toJSON(secrets) }}'"),
           "wholesale")
    job_if = f"      ({TRUSTED_EVENTS}) }}}}"
    expect("job without the event allowlist", GOOD.replace(job_if, "      true) }}"),
           "job `modal-gpu` must run only")
    expect("job that also runs on pull requests",
           GOOD.replace(job_if, f"      ({TRUSTED_EVENTS} || github.event_name == 'pull_request') }}}}"),
           "job `modal-gpu` must run only")
    expect("step without the event allowlist",
           GOOD.replace(f"        if: ${{{{ {TRUSTED_EVENTS} }}}}\n", ""), "step `modal`")
    expect("step that also runs on pull requests",
           GOOD.replace(f"        if: ${{{{ {TRUSTED_EVENTS} }}}}\n",
                        f"        if: ${{{{ {TRUSTED_EVENTS} || github.event_name == 'pull_request' }}}}\n"),
           "step `modal`")
    expect("write permissions", GOOD.replace("      contents: read\n", "      contents: write\n"),
           "permissions")
    expect("no modal step", GOOD.replace(f"        id: {STEP_ID}\n", "        id: other\n"),
           "no step with")
    def modal_job(job: str, cond: str) -> str:
        return (f"  {job}:\n    if: ${{{{ !cancelled() && ({cond}) }}}}\n"
                "    runs-on: ubuntu-24.04\n    permissions:\n      contents: read\n"
                "    steps:\n      - name: Render\n        id: modal\n"
                f"        if: ${{{{ {cond} }}}}\n"
                "        env:\n          MODAL_TOKEN_ID: ${{ secrets.MODAL_TOKEN_ID }}\n"
                "          MODAL_TOKEN_SECRET: ${{ secrets.MODAL_TOKEN_SECRET }}\n"
                "        run: python3 tools/modal/ci_screenshots.py\n")
    expect("a second Modal job, held to the same rules",
           GOOD + modal_job("modal-screenshots", TRUSTED_EVENTS), None)
    expect("the second job also on pull requests",
           GOOD + modal_job("modal-screenshots",
                            TRUSTED_EVENTS + " || github.event_name == 'pull_request'"),
           "job `modal-screenshots` must run only")
    expect("the admission job, held to the same rules",
           GOOD + modal_job("modal-admission", "true"), "job `modal-admission` must run only")
    expect("a third, unlisted job may not hold the secrets",
           GOOD + modal_job("modal-other", TRUSTED_EVENTS), "outside")

    if failures:
        for f in failures:
            print(f"check-modal-ci self-test: {f}", file=sys.stderr)
        return 1
    print("check-modal-ci self-test: ok", file=sys.stderr)
    return 0


def main(argv: list[str]) -> int:
    p = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    p.add_argument("--root", default=str(pathlib.Path(__file__).resolve().parents[1]))
    p.add_argument("--self-test", action="store_true")
    args = p.parse_args(argv)
    if args.self_test:
        return _self_test()
    errors = check_root(pathlib.Path(args.root))
    for e in errors:
        print(f"check-modal-ci: {e}", file=sys.stderr)
    if not errors:
        print("check-modal-ci: ok", file=sys.stderr)
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
