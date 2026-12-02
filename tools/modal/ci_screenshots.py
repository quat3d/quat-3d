#!/usr/bin/env python3
"""CI entry for the screenshot suite on a Modal GPU (.github/workflows/ci.yml,
job modal-screenshots; ROADMAP S11.5 phase B).

    python3 tools/modal/ci_screenshots.py --bundle <screenshots.tar> --screenshots <dir>

Renders scripts/ci-screenshots.sh's scenes headless (HEADLESS=1) on a Modal
GPU when the credentials, the bundle and every cost-guard check allow it,
into <dir>/screenshots (the layout a lavapipe shard uploads). Writes
`path=modal|lavapipe` to $GITHUB_OUTPUT: the lavapipe shards render whenever
it is not `modal`. `modal` needs a finished run with every scene `ok`; a
budget cap, missing credentials, a Modal error, a hang or a scene that
failed on the GPU all choose the shards, with the reason in the job summary
and an annotation (a warning for failed scenes, which a GPU-only problem
would show). Always exits 0: the shards cover every fallback.
"""

from __future__ import annotations

import os
import pathlib
import sys
import time

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import ci_policy as policy  # noqa: E402  (sibling modules, no package)
import gpu_guard as guard  # noqa: E402

# About twice the measured run (2026-12-02, L4: 44 scenes rendered in 169 s,
# container 171 s); the client adds STARTUP_ALLOWANCE_S for the image and
# start-up. Worst case $0.32 at L4 rates with the x2 preemption factor.
CI_TIMEOUT_S = "360"


def _append(env_name: str, text: str) -> None:
    path = os.environ.get(env_name)
    if path:
        with open(path, "a", encoding="utf-8") as f:
            f.write(text)


def summary(decision: policy.Decision, gpu: str, rows: list[list[str]] | None = None,
            timings: dict | None = None) -> str:
    lines = ["## Screenshots on a real GPU", ""]
    if decision.fallback:
        lines += [f"**Path: lavapipe shards.** {decision.reason}.", "",
                  "The lavapipe screenshot shards render this run's scenes."]
        return "\n".join(lines) + "\n"
    lines += [f"**Path: Modal {gpu}.** {decision.reason}. The lavapipe shards do not run.", ""]
    if timings:
        lines += ["| | |", "|---|---|"]
        lines += [f"| {k} | {v} |" for k, v in timings.items()]
    if rows is not None:
        lines += ["", f"{len(rows)} scenes rendered headless on the GPU."]
    return "\n".join(lines) + "\n"


def main(argv: list[str]) -> int:
    policy.normalise_secrets(os.environ)
    args_in = list(argv)
    if "--timeout" not in args_in:
        args_in += ["--timeout", CI_TIMEOUT_S]
    try:
        args = guard.parse_args(args_in)
        if not args.screenshots:
            raise guard.GuardError("--screenshots DIR is required")
    except (guard.GuardError, SystemExit) as e:
        args = None
        decision = policy.Decision(policy.LAVAPIPE, f"bad runner arguments: {e}")
    else:
        bundle_present = bool(args.bundle) and pathlib.Path(args.bundle).is_file()

        def run_preflight():
            import gpu_tests
            import modal

            return gpu_tests.preflight(args, modal.Workspace.from_context(), record=True)

        decision = policy.choose_path(os.environ, bundle_present, run_preflight)

    gpu = args.gpu if args is not None else guard.DEFAULT_GPU
    rows = None
    timings = None
    if not decision.fallback:
        import gpu_tests

        print("\n".join(decision.checked.lines))
        started = time.monotonic()
        try:
            result = gpu_tests.launch_screenshots(args, pathlib.Path(args.bundle),
                                                  decision.checked.ledger_key)
        except gpu_tests.NotLaunched as e:
            gpu_tests.mark_not_launched(decision.checked.ledger_key, str(e))
            decision = policy.after_launch_error(e, os.environ)
        except Exception as e:  # noqa: BLE001  any Modal failure: the shards render
            decision = policy.after_launch_error(e, os.environ)
        else:
            if "error" in result:
                decision = policy.Decision(policy.LAVAPIPE, f"the Modal run reported: "
                                                            f"{result['error']}")
            else:
                print(result["log_tail"])
                rows = gpu_tests.unpack_screenshots(result, pathlib.Path(args.screenshots))
                bad = [r for r in rows if len(r) < 2 or r[1] != "ok"]
                timings = {"bundle unpack": f"{result['unpack_seconds']} s",
                           "render": f"{result['render_seconds']} s",
                           "container": f"{result['container_seconds']} s",
                           "client wall time": f"{time.monotonic() - started:.0f} s",
                           "worst-case estimate": f"${decision.checked.estimate}",
                           "today's pacing cap": f"${decision.checked.pacing_cap}"}
                if result["timed_out"]:
                    decision = policy.Decision(policy.LAVAPIPE, "the GPU run timed out")
                elif not rows:
                    decision = policy.Decision(policy.LAVAPIPE, "the GPU run wrote no results.tsv")
                elif bad:
                    names = ", ".join(f"{r[0]} ({r[1] if len(r) > 1 else '?'})" for r in bad[:10])
                    decision = policy.Decision(
                        policy.LAVAPIPE, f"{len(bad)} scene(s) failed on the GPU: {names}")
                    print(f"::warning title=Screenshots on GPU::{decision.reason}")
            leftovers = gpu_tests.apps_still_running()
            if leftovers:
                print(f"::warning title=Screenshots on GPU::Modal apps still running: {leftovers}")
    # Every reason is redacted again before it leaves the process.
    decision = policy.Decision(decision.path, policy.redact(decision.reason, os.environ),
                               decision.checked)
    print(f"path: {decision.path} ({decision.reason})")
    _append("GITHUB_STEP_SUMMARY", summary(decision, gpu, rows, timings))
    _append("GITHUB_OUTPUT", f"path={decision.path}\n")
    if decision.fallback:
        print(f"::notice title=Screenshots on GPU::lavapipe shards: {decision.reason}")
    else:
        print(f"::notice title=Screenshots on GPU::Modal {gpu}: {len(rows or [])} scenes")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
