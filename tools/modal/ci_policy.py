"""Pure CI policy for tools/modal/ci_gpu.py: which path a CI run takes (the
GPU suite on a Modal GPU, or the lavapipe results the Linux jobs already
produce) and how the job reports it. Imports nothing from Modal, so
tests/scripts/modal_ci_policy_test.py runs it without network.

The rule (the owner's): budget or infrastructure never fails or blocks a pull
request or a merge. Missing credentials, any refusal by the cost guard (the
monthly cap, today's pacing cap, another Modal app running), a billing or
Modal error, or a missing bundle all choose the lavapipe fallback, and the
job says which path ran and why.
"""

from __future__ import annotations

import dataclasses
from collections.abc import Callable, Mapping
from typing import TypeVar

import gpu_guard as guard

MODAL = "modal"
LAVAPIPE = "lavapipe"

T = TypeVar("T")


@dataclasses.dataclass(frozen=True)
class Decision:
    path: str        # MODAL or LAVAPIPE
    reason: str      # one line, for the summary and the annotation
    checked: object = None  # the preflight's result when MODAL

    @property
    def fallback(self) -> bool:
        return self.path == LAVAPIPE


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
        return Decision(LAVAPIPE, f"cost guard: {e}")
    except Exception as e:  # noqa: BLE001  fail closed: never spend on an unknown state
        return Decision(LAVAPIPE, f"guard or billing error: {type(e).__name__}: {e}")
    return Decision(MODAL, "cost guard passed", checked)


def after_launch_error(error: BaseException) -> Decision:
    """A Modal failure after the guard passed (image build, scheduling,
    timeout): the lavapipe results stand."""
    return Decision(LAVAPIPE, f"Modal run failed: {type(error).__name__}: {error}")


def _md_escape(text: str) -> str:
    return text.replace("|", "\\|").replace("\n", " ")


def summary_markdown(decision: Decision, *, gpu: str, summary: guard.Summary | None = None,
                     returncode: int | None = None, timed_out: bool = False,
                     seconds: float | None = None, estimate: object = None,
                     pacing_cap: object = None) -> str:
    """The job summary: which path ran and why; on MODAL, the results."""
    lines = ["## Real-GPU tests", ""]
    if decision.fallback:
        lines += [f"**Path: lavapipe fallback.** {_md_escape(decision.reason)}.", "",
                  "The GPU tests' lavapipe results in the Linux jobs stand; this job does "
                  "not fail the run."]
        return "\n".join(lines) + "\n"
    lines.append(f"**Path: Modal {gpu}.** {_md_escape(decision.reason)}.")
    lines.append("")
    rows = [("worst-case estimate", f"${estimate}" if estimate is not None else "?"),
            ("today's pacing cap", f"${pacing_cap}" if pacing_cap is not None else "?")]
    if seconds is not None:
        rows.append(("container time", f"{seconds:.1f} s"))
    if summary is not None:
        rows.append(("results", summary.line()))
    status = "timed out" if timed_out else f"exit {returncode}"
    rows.append(("engine_tests", status))
    lines += ["| | |", "|---|---|"] + [f"| {k} | {_md_escape(str(v))} |" for k, v in rows]
    if summary is not None and summary.failed:
        lines += ["", f"**{len(summary.failed)} test(s) failed on the real GPU** "
                      "(informational: see the known L4 issues #388-#393):", ""]
        lines += [f"- `{name}`" for name in summary.failed]
    return "\n".join(lines) + "\n"


def annotation(decision: Decision, *, gpu: str, summary: guard.Summary | None = None) -> str:
    """One GitHub workflow command: a notice for the path taken, a warning
    when tests failed on the real GPU."""
    if decision.fallback:
        return f"::notice title=Real-GPU tests::lavapipe fallback: {_one_line(decision.reason)}"
    if summary is not None and summary.failed:
        return (f"::warning title=Real-GPU tests::Modal {gpu}: {summary.line()}; failed: "
                f"{_one_line(', '.join(summary.failed[:10]))}"
                f"{' …' if len(summary.failed) > 10 else ''}")
    line = summary.line() if summary is not None else "no results"
    return f"::notice title=Real-GPU tests::Modal {gpu}: {line}"


def _one_line(text: str) -> str:
    # Workflow commands end at a newline; % and line breaks must be encoded.
    return text.replace("%", "%25").replace("\r", "%0D").replace("\n", "%0A")
