#!/usr/bin/env python3
"""CI entry for the real-GPU tests (.github/workflows/ci.yml, job modal-gpu).

    python3 tools/modal/ci_gpu.py --bundle <gpu-tests.tar> [gpu_tests.py options]

Runs engine_tests' GPU suite on a Modal GPU through gpu_tests.py when the
credentials, the bundle and every cost-guard check allow it; otherwise the
lavapipe results of the Linux jobs stand (tools/modal/ci_policy.py). Writes
the path taken and why, plus the results, to $GITHUB_STEP_SUMMARY,
`path=modal|lavapipe` to $GITHUB_OUTPUT, and one annotation. Budget and
infrastructure never fail a run (every fallback exits 0). On the GPU the job
fails (exit 1) on a failure not listed in tests/gpu_known_failures.txt, and on
a run that did not finish (a crash, abort or hang, or fewer tests run than the
filter selects: ci_policy.judge), known failures or not; a listed test that
passes is reported so its line can be removed.
"""

from __future__ import annotations

import dataclasses
import os
import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import ci_policy as policy  # noqa: E402  (sibling modules, no package)
import gpu_guard as guard  # noqa: E402

KNOWN_FAILURES = pathlib.Path(__file__).resolve().parents[2] / "tests" / "gpu_known_failures.txt"

# A CI run's timeout: the whole suite takes ~65 s on an L4; 300 s leaves
# room for a slow image pull while keeping the worst case at $0.144.
CI_TIMEOUT_S = "300"


def _append(env_name: str, text: str) -> None:
    path = os.environ.get(env_name)
    if not path:
        return
    with open(path, "a", encoding="utf-8") as f:
        f.write(text)


def main(argv: list[str]) -> int:
    policy.normalise_secrets(os.environ)
    # Read first: a malformed list is this repository's bug, not the GPU's.
    known = policy.parse_known_failures(KNOWN_FAILURES.read_text(encoding="utf-8"))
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

            return gpu_tests.preflight(args, modal.Workspace.from_context())

        decision = policy.choose_path(os.environ, bundle_present, run_preflight)

    gpu = args.gpu if args is not None else guard.DEFAULT_GPU
    result = None
    if not decision.fallback:
        import gpu_tests

        print("\n".join(decision.checked.lines))
        try:
            result = gpu_tests.launch(args, pathlib.Path(args.bundle), decision.checked)
        except gpu_tests.NotAdmitted as e:
            decision = policy.Decision(policy.LAVAPIPE, f"cost guard: {e}")
        except Exception as e:  # noqa: BLE001  any Modal failure: the lavapipe results stand
            decision = policy.after_launch_error(e, os.environ)
        else:
            gpu_tests.report(result)
        if decision.checked is not None and decision.checked.app_id:
            leftover = gpu_tests.app_still_running(decision.checked.app_id)
            if leftover:
                print(f"::warning title=Real-GPU tests::this run's Modal app is not stopped: "
                      f"{leftover}")
    # Every reason is redacted again before it leaves the process; the
    # exception text goes only to the detail file, never to the log or summary.
    decision = dataclasses.replace(decision, reason=policy.redact(decision.reason, os.environ))
    detail_file = policy.write_detail(decision, os.environ)
    if detail_file:
        print(f"the failure's full text is in {detail_file} (not shown in the log)")
    print(f"path: {decision.path} ({decision.reason})")

    summary = None
    verdict = None
    kwargs = {}
    if result is not None and not decision.fallback:
        if "error" in result:
            decision = policy.Decision(policy.LAVAPIPE, f"the Modal run reported: "
                                                        f"{result['error']}")
        else:
            summary = guard.summarize_gtest(result["stdout"] + "\n" + result["stderr"])
            verdict = policy.judge(summary, known, result["returncode"], result["timed_out"],
                                   guard.count_listed_tests(result.get("test_listing", ""),
                                                            args.also_run_disabled))
            kwargs = {"returncode": result["returncode"], "timed_out": result["timed_out"],
                      "seconds": result["container_seconds"],
                      "estimate": decision.checked.estimate,
                      "pacing_cap": decision.checked.pacing_cap,
                      "bucket_after": decision.checked.bucket_after}
    _append("GITHUB_STEP_SUMMARY",
            policy.summary_markdown(decision, gpu=gpu, summary=summary, verdict=verdict,
                                    known=known, **kwargs))
    _append("GITHUB_OUTPUT", f"path={decision.path}\n")
    print(policy.annotation(decision, gpu=gpu, summary=summary, verdict=verdict))
    return 1 if verdict is not None and not verdict.ok else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
