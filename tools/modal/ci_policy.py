"""Pure CI policy for tools/modal/ci_gpu.py: which path a CI run takes (the
GPU suite on a Modal GPU, or the lavapipe results the Linux jobs already
produce) and how the job reports it. Imports nothing from Modal, so
tests/scripts/modal_ci_policy_test.py runs it without network.

The rule (the owner's): budget or infrastructure never fails or blocks a pull
request or a merge. Missing credentials, any refusal by the cost guard (the
monthly cap, the pacing bucket, too many live runs or one it can't price,
either admission check), a billing or Modal error or deadline, or a missing
bundle all choose the lavapipe fallback, and the
job says which path ran and why.
"""

from __future__ import annotations

import dataclasses
import os
import re
from collections.abc import Callable, Mapping
from typing import TypeVar

import gpu_guard as guard

MODAL = "modal"
LAVAPIPE = "lavapipe"

T = TypeVar("T")


@dataclasses.dataclass(frozen=True)
class Decision:
    path: str        # MODAL or LAVAPIPE
    reason: str      # one line, for the summary and the annotation; never quotes
                     # an exception message (see describe_failure)
    checked: object = None  # the preflight's result when MODAL
    detail: str = ""  # the redacted exception text, for write_detail only

    @property
    def fallback(self) -> bool:
        return self.path == LAVAPIPE


SECRET_NAMES = ("MODAL_TOKEN_ID", "MODAL_TOKEN_SECRET")


def normalise_secrets(env: dict[str, str]) -> None:
    """Strips whitespace around the Modal credentials in place: a secret
    pasted with a trailing newline is an invalid gRPC metadata value
    (2026-12-02, the first CI run)."""
    for name in SECRET_NAMES:
        if name in env:
            env[name] = env[name].strip()


def redact(text: str, env: Mapping[str, str]) -> str:
    """`text` with every Modal credential value (raw and stripped) replaced
    by `<NAME>`. The result is rebuilt from the slices of `text` between
    matches, so no part of a credential is copied into it; longer values
    match first, so one credential inside another is still removed whole.
    Reasons no longer quote exception messages (describe_failure); this
    stays as the barrier for anything that does."""
    values: dict[str, str] = {}
    for name in SECRET_NAMES:
        value = env.get(name, "")
        for v in (value, value.strip()):
            if len(v) >= 4:
                values.setdefault(v, name)
    if not values:
        return text
    pattern = re.compile("|".join(re.escape(v) for v in sorted(values, key=len, reverse=True)))
    parts: list[str] = []
    end = 0
    for m in pattern.finditer(text):
        parts.append(text[end:m.start()])
        parts.append(f"<{values[m.group(0)]}>")
        end = m.end()
    parts.append(text[end:])
    return "".join(parts)


# A fixed description per failure site: reasons name the exception type and
# say what failed, but never quote the message, which can echo credentials.
GUARD_FAILURE = "the cost guard could not read the billing report or the app list"
LAUNCH_FAILURE = "Modal failed after admission: the image build, scheduling or the run itself"
DEADLINE_FAILURE = "the run passed its client deadline, the timeout plus the start-up allowance"


def describe_failure(error: BaseException, what: str) -> str:
    """`<type> (<what>)`: the exception's type and a fixed description."""
    return f"{type(error).__name__} ({what})"


def failure_detail(error: BaseException, env: Mapping[str, str]) -> str:
    """The exception text, redacted, for write_detail only."""
    return redact(f"{type(error).__name__}: {error}", env)


def write_detail(decision: Decision, env: Mapping[str, str]) -> str | None:
    """Writes the decision's detail to $MODAL_CI_DETAIL_FILE, or to
    $RUNNER_TEMP/modal-ci-detail.txt, readable only by the runner's user.
    The file never goes into the job summary, the annotations or an
    artifact. Returns its path, or None when there is nothing to write."""
    if not decision.detail:
        return None
    path = env.get("MODAL_CI_DETAIL_FILE") or (
        os.path.join(env["RUNNER_TEMP"], "modal-ci-detail.txt") if env.get("RUNNER_TEMP")
        else "")
    if not path:
        return None
    fd = os.open(path, os.O_WRONLY | os.O_CREAT | os.O_APPEND, 0o600)
    with os.fdopen(fd, "a", encoding="utf-8") as f:
        f.write(redact(decision.detail, env) + "\n")
    return path


def secrets_present(env: Mapping[str, str]) -> bool:
    return bool(env.get("MODAL_TOKEN_ID", "").strip()) and \
        bool(env.get("MODAL_TOKEN_SECRET", "").strip())


def choose_path(env: Mapping[str, str], bundle_present: bool,
                preflight: Callable[[], T]) -> Decision:
    """MODAL only when the credentials and the bundle are there and the
    preflight (every cost-guard check) passes; any refusal or error falls
    back to LAVAPIPE with the reason. Never raises."""
    if not secrets_present(env):
        return Decision(LAVAPIPE, "Modal credentials (MODAL_TOKEN_ID / MODAL_TOKEN_SECRET) "
                                  "are not available to this run")
    if not bundle_present:
        return Decision(LAVAPIPE, "no engine_tests bundle in this run (the build failed or "
                                  "did not pack one)")
    try:
        checked = preflight()
    except guard.GuardError as e:
        return Decision(LAVAPIPE, redact(f"cost guard: {e}", env))
    except Exception as e:  # noqa: BLE001  fail closed: never spend on an unknown state
        return Decision(LAVAPIPE, f"guard or billing error: {describe_failure(e, GUARD_FAILURE)}",
                        detail=failure_detail(e, env))
    return Decision(MODAL, "cost guard passed", checked)


def after_launch_error(error: BaseException, env: Mapping[str, str]) -> Decision:
    """A Modal failure after the guard passed (image build, scheduling,
    timeout): the lavapipe results stand."""
    what = DEADLINE_FAILURE if isinstance(error, TimeoutError) else LAUNCH_FAILURE
    return Decision(LAVAPIPE, f"Modal run failed: {describe_failure(error, what)}",
                    detail=failure_detail(error, env))


def parse_known_failures(text: str) -> dict[str, str]:
    """tests/gpu_known_failures.txt: `<Suite.Name> #<issue>` per line, `#`
    comments and blank lines ignored. Raises ValueError on a malformed line
    (a known failure must name the issue that tracks it)."""
    known: dict[str, str] = {}
    for n, raw in enumerate(text.splitlines(), 1):
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        m = re.fullmatch(r"([A-Za-z0-9_]+\.[A-Za-z0-9_/]+)\s+(#\d+)", line)
        if not m:
            raise ValueError(f"known failures line {n}: expected '<Suite.Name> #<issue>', "
                             f"got {raw!r}")
        if m.group(1) in known:
            raise ValueError(f"known failures line {n}: {m.group(1)} listed twice")
        known[m.group(1)] = m.group(2)
    return known


@dataclasses.dataclass(frozen=True)
class Verdict:
    unknown: list[str]        # failed and not listed: fail the job
    known: list[str]          # failed and listed: expected
    fixed: list[str]          # listed but passed: remove the line
    problem: str | None       # a crash, abort, hang or an incomplete run

    @property
    def ok(self) -> bool:
        return not self.unknown and self.problem is None


def judge(summary: guard.Summary, known: Mapping[str, str], returncode: int | None,
          timed_out: bool, expected_tests: int | None = None) -> Verdict:
    """The run passes only when it ran to the end: gtest exits 0 or 1 (1:
    some test failed), prints its closing "N tests ... ran." line, and N is
    the number of tests the filter selects (`expected_tests`, from
    --gtest_list_tests in the same container). Anything else (a signal, an
    abort, a missing footer, fewer tests than selected) is a problem
    whatever the known failures, so a crash after a listed failure can't
    pass as green."""
    unknown = [t for t in summary.failed if t not in known]
    expected = [t for t in summary.failed if t in known]
    fixed = [t for t in summary.passed if t in known]
    problem = None
    if timed_out:
        problem = "engine_tests did not finish before the run's timeout (a hang?)"
    elif returncode not in (0, 1):
        problem = f"engine_tests exited {returncode} (a crash or abort?)"
    elif returncode == 1 and not summary.failed:
        problem = "engine_tests exited 1 without a failed test (a crash?)"
    elif summary.ran is None:
        problem = "engine_tests printed no closing gtest summary (it stopped early)"
    elif expected_tests is None:
        problem = "the selected tests could not be listed, so the run's completeness is unknown"
    elif summary.ran != expected_tests:
        problem = f"engine_tests ran {summary.ran} of the {expected_tests} selected tests"
    return Verdict(unknown, expected, fixed, problem)


def _md_escape(text: str) -> str:
    return text.replace("|", "\\|").replace("\n", " ")


def summary_markdown(decision: Decision, *, gpu: str, summary: guard.Summary | None = None,
                     returncode: int | None = None, timed_out: bool = False,
                     seconds: float | None = None, estimate: object = None,
                     pacing_cap: object = None, bucket_after: object = None,
                     verdict: Verdict | None = None,
                     known: Mapping[str, str] | None = None) -> str:
    """The job summary: which path ran and why; on MODAL, the results."""
    lines = ["## Real-GPU tests", ""]
    if decision.fallback:
        lines += [f"**Path: lavapipe fallback.** {_md_escape(decision.reason)}.", "",
                  "The GPU tests' lavapipe results in the Linux jobs stand; this job does "
                  "not fail the run."]
        return "\n".join(lines) + "\n"
    lines.append(f"**Path: Modal {gpu}.** {_md_escape(decision.reason)}.")
    lines.append("")
    rows = [("worst-case reservation", f"${estimate}" if estimate is not None else "?"),
            ("pacing", f"bucket ${bucket_after} left after the reservation, refilling "
                       f"${pacing_cap}/day" if pacing_cap is not None else "?")]
    if seconds is not None:
        rows.append(("container time", f"{seconds:.1f} s"))
    if summary is not None:
        rows.append(("results", summary.line()))
    status = "timed out" if timed_out else f"exit {returncode}"
    rows.append(("engine_tests", status))
    lines += ["| | |", "|---|---|"] + [f"| {k} | {_md_escape(str(v))} |" for k, v in rows]
    if verdict is not None:
        known = known or {}
        if verdict.problem:
            lines += ["", f"**Failed: {_md_escape(verdict.problem)}.**"]
        if verdict.unknown:
            lines += ["", f"**{len(verdict.unknown)} new failure(s) on the real GPU** "
                          "(not in `tests/gpu_known_failures.txt`; this fails the job):", ""]
            lines += [f"- `{name}`" for name in verdict.unknown]
        if verdict.fixed:
            lines += ["", f"**{len(verdict.fixed)} known failure(s) now pass**: remove their "
                          "lines from `tests/gpu_known_failures.txt`:", ""]
            lines += [f"- `{name}` ({known.get(name, '?')})" for name in verdict.fixed]
        if verdict.known:
            lines += ["", f"{len(verdict.known)} known failure(s), as expected:", ""]
            lines += [f"- `{name}` ({known.get(name, '?')})" for name in verdict.known]
    return "\n".join(lines) + "\n"


def annotation(decision: Decision, *, gpu: str, summary: guard.Summary | None = None,
               verdict: Verdict | None = None) -> str:
    """One GitHub workflow command: an error for new failures, a crash or a
    hang; a warning when known failures now pass; a notice otherwise."""
    if decision.fallback:
        return f"::notice title=Real-GPU tests::lavapipe fallback: {_one_line(decision.reason)}"
    line = summary.line() if summary is not None else "no results"
    if verdict is not None and not verdict.ok:
        what = verdict.problem or ("new failures: " + ", ".join(verdict.unknown[:10]) +
                                   (" …" if len(verdict.unknown) > 10 else ""))
        return f"::error title=Real-GPU tests::Modal {gpu}: {line}; {_one_line(what)}"
    if verdict is not None and verdict.fixed:
        return (f"::warning title=Real-GPU tests::Modal {gpu}: {line}; known failures now "
                f"pass (remove from tests/gpu_known_failures.txt): "
                f"{_one_line(', '.join(verdict.fixed))}")
    return f"::notice title=Real-GPU tests::Modal {gpu}: {line}"


def _one_line(text: str) -> str:
    # Workflow commands end at a newline; % and line breaks must be encoded.
    return text.replace("%", "%25").replace("\r", "%0D").replace("\n", "%0A")
