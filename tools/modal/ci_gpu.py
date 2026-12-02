#!/usr/bin/env python3
"""CI entry for the real-GPU tests (.github/workflows/ci.yml, job modal-gpu).

    python3 tools/modal/ci_gpu.py --bundle <gpu-tests.tar> [gpu_tests.py options]

Runs engine_tests' GPU suite on a Modal GPU through gpu_tests.py when the
credentials, the bundle and every cost-guard check allow it; otherwise the
lavapipe results of the Linux jobs stand (tools/modal/ci_policy.py). Writes
the path taken and why, plus the results, to $GITHUB_STEP_SUMMARY,
`path=modal|lavapipe` to $GITHUB_OUTPUT, and one annotation. Always exits 0:
budget and infrastructure never fail a run, and tests that fail on the real
GPU are reported as a warning while the known L4 issues are open.
"""

from __future__ import annotations

import os
import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import ci_policy as policy  # noqa: E402  (sibling modules, no package)
import gpu_guard as guard  # noqa: E402

# A CI run's timeout: the whole suite takes ~65 s on an L4; 300 s leaves
# room for a slow image pull while keeping the worst case near $0.29.
CI_TIMEOUT_S = "300"


def _append(env_name: str, text: str) -> None:
    path = os.environ.get(env_name)
    if not path:
        return
    with open(path, "a", encoding="utf-8") as f:
        f.write(text)


def main(argv: list[str]) -> int:
    args_in = list(argv)
    if "--timeout" not in args_in:
        args_in += ["--timeout", CI_TIMEOUT_S]
    try:
        args = guard.parse_args(args_in)
    except (guard.GuardError, SystemExit) as e:
        decision = policy.Decision(policy.LAVAPIPE, f"bad runner arguments: {e}")
        args = None
    else:
        bundle_present = bool(args.bundle) and pathlib.Path(args.bundle).is_file()

        def run_preflight():
            import gpu_tests
            import modal

            return gpu_tests.preflight(args, modal.Workspace.from_context(), record=True)

        decision = policy.choose_path(os.environ, bundle_present, run_preflight)

    gpu = args.gpu if args is not None else guard.DEFAULT_GPU
    result = None
    if not decision.fallback:
        import gpu_tests

        print("\n".join(decision.checked.lines))
        try:
            result = gpu_tests.launch(args, pathlib.Path(args.bundle))
        except Exception as e:  # noqa: BLE001  any Modal failure: the lavapipe results stand
            decision = policy.after_launch_error(e)
        else:
            gpu_tests.report(result)
            leftovers = gpu_tests.apps_still_running()
            if leftovers:
                print(f"::warning title=Real-GPU tests::Modal apps still running: {leftovers}")
    print(f"path: {decision.path} ({decision.reason})")

    summary = None
    kwargs = {}
    if result is not None and not decision.fallback:
        if "error" in result:
            decision = policy.Decision(policy.LAVAPIPE, f"the Modal run reported: "
                                                        f"{result['error']}")
        else:
            summary = guard.summarize_gtest(result["stdout"] + "\n" + result["stderr"])
            kwargs = {"returncode": result["returncode"], "timed_out": result["timed_out"],
                      "seconds": result["container_seconds"],
                      "estimate": decision.checked.estimate,
                      "pacing_cap": decision.checked.pacing_cap}
    _append("GITHUB_STEP_SUMMARY",
            policy.summary_markdown(decision, gpu=gpu, summary=summary, **kwargs))
    _append("GITHUB_OUTPUT", f"path={decision.path}\n")
    print(policy.annotation(decision, gpu=gpu, summary=summary))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
