#!/usr/bin/env python3
"""CI entry for the screenshot suite on a Modal GPU (.github/workflows/ci.yml,
jobs modal-admission and modal-screenshots; ROADMAP S11.5 phase B).

    python3 tools/modal/ci_screenshots.py --admission-only
    python3 tools/modal/ci_screenshots.py --bundle <screenshots.tar> --screenshots <dir> \
        [--determinism "mountain-forest showcase"]

`--admission-only` (job modal-admission, right after `changes`): the cost
guard's precheck (admission.py) without a bundle, launching nothing. It
writes `granted=true|false` to $GITHUB_OUTPUT, so a run the budget refuses
starts the lavapipe shards straight after linux-build instead of waiting
for the Modal job (review of #407, C2).

Otherwise it renders scripts/ci-screenshots.sh's scenes headless
(HEADLESS=1) on a Modal GPU, if admitted again once its app exists, into
<dir>/screenshots (the layout a lavapipe shard uploads), and writes
`path=modal|lavapipe`: the lavapipe shards render whenever it is not
`modal`. `modal` needs a run that finished (exit 0, no timeout) with a row
for every scene `ci-screenshots.sh --list` names, each `ok`, and, with
`--determinism`, the second render of those scenes byte-identical to the
first. A budget cap, a refused admission, missing credentials, a Modal
error, a hang, a partial run, a failed scene or a non-deterministic frame
all choose the shards, with the reason in the job summary and an annotation.
Always exits 0: the shards cover every fallback.
"""

from __future__ import annotations

import dataclasses
import os
import pathlib
import subprocess
import sys
import time

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import ci_policy as policy  # noqa: E402  (sibling modules, no package)
import gpu_guard as guard  # noqa: E402

ROOT = pathlib.Path(__file__).resolve().parents[2]
# About twice the measured run (2026-12-02, L4: 44 scenes rendered in 169 s,
# container 171 s); the client adds STARTUP_ALLOWANCE_S for the image and
# start-up. Worst case $0.162 at L4 rates (admission.Pricing.reservation).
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


def expected_scenes(scenes: str) -> list[str]:
    """The scenes ci-screenshots.sh renders for SCENES=`scenes` (all
    shards), from this checkout: a run must return a row for each."""
    env = {k: v for k, v in os.environ.items() if k != "SHARD"}
    env["SCENES"] = scenes
    r = subprocess.run(["bash", str(ROOT / "scripts" / "ci-screenshots.sh"), "--list"],
                       env=env, capture_output=True, text=True, check=False, timeout=60)
    if r.returncode != 0:
        raise guard.GuardError(f"ci-screenshots.sh --list failed: {r.stderr.strip()}")
    return [line for line in r.stdout.split() if line]


def judge_run(result: dict, rows: list[list[str]], expected: list[str]) -> str | None:
    """Why a finished GPU run can't replace the shards, or None when it can."""
    if result["timed_out"]:
        return "the GPU run timed out"
    if result.get("returncode") != 0:
        return f"ci-screenshots.sh exited {result.get('returncode')} on the GPU"
    if not rows:
        return "the GPU run wrote no results.tsv"
    got = [r[0] for r in rows]
    missing = [s for s in expected if s not in got]
    extra = [s for s in got if s not in expected]
    if missing or extra or len(got) != len(set(got)):
        return (f"the GPU run's rows don't match the scene list (missing: "
                f"{' '.join(missing[:10]) or '-'}; unexpected or repeated: "
                f"{' '.join(extra[:10]) or ('-' if len(got) == len(set(got)) else 'repeats')})")
    bad = [r for r in rows if len(r) < 2 or r[1] != "ok"]
    if bad:
        names = ", ".join(f"{r[0]} ({r[1] if len(r) > 1 else '?'})" for r in bad[:10])
        return f"{len(bad)} scene(s) failed on the GPU: {names}"
    differing = {s: v for s, v in result.get("determinism", {}).items()
                 if not v.startswith("compare_ppm: identical")}
    if differing:
        return "the GPU's second render differs (#128): " + "; ".join(
            f"{s}: {v}" for s, v in differing.items())
    return None


def admission_only() -> int:
    """Job modal-admission: the precheck only, nothing launched."""
    args = guard.parse_args(["--timeout", CI_TIMEOUT_S])

    def run_preflight():
        import gpu_tests
        import modal

        return gpu_tests.preflight(args, modal.Workspace.from_context())

    decision = policy.choose_path(os.environ, True, run_preflight)
    decision = dataclasses.replace(decision, reason=policy.redact(decision.reason, os.environ))
    detail_file = policy.write_detail(decision, os.environ)
    if detail_file:
        print(f"the failure's full text is in {detail_file} (not shown in the log)")
    granted = not decision.fallback
    print(f"granted: {str(granted).lower()} ({decision.reason})")
    _append("GITHUB_OUTPUT", f"granted={str(granted).lower()}\n")
    _append("GITHUB_STEP_SUMMARY", "## Modal admission\n\n" + (
        f"**Granted** ({decision.reason}): the GPU renders the screenshots.\n" if granted else
        f"**Refused**: {decision.reason}. The lavapipe shards start right after the build.\n"))
    if granted:
        print("\n".join(decision.checked.lines) if decision.checked else "")
    return 0


def main(argv: list[str]) -> int:
    policy.normalise_secrets(os.environ)
    if argv == ["--admission-only"]:
        return admission_only()
    args_in = list(argv)
    if "--timeout" not in args_in:
        args_in += ["--timeout", CI_TIMEOUT_S]
    try:
        args = guard.parse_args(args_in)
        if not args.screenshots:
            raise guard.GuardError("--screenshots DIR is required")
        expected = expected_scenes(args.scenes)
    except (guard.GuardError, SystemExit, OSError, subprocess.SubprocessError) as e:
        args = None
        decision = policy.Decision(policy.LAVAPIPE, f"bad runner arguments: {e}")
    else:
        bundle_present = bool(args.bundle) and pathlib.Path(args.bundle).is_file()

        def run_preflight():
            import gpu_tests
            import modal

            return gpu_tests.preflight(args, modal.Workspace.from_context())

        decision = policy.choose_path(os.environ, bundle_present, run_preflight)

    gpu = args.gpu if args is not None else guard.DEFAULT_GPU
    rows = None
    timings = None
    if not decision.fallback:
        import gpu_tests

        checked = decision.checked
        print("\n".join(checked.lines))
        started = time.monotonic()
        try:
            result = gpu_tests.launch_screenshots(args, pathlib.Path(args.bundle), checked)
        except gpu_tests.NotAdmitted as e:
            decision = policy.Decision(policy.LAVAPIPE, f"cost guard: {e}")
        except Exception as e:  # noqa: BLE001  any Modal failure: the shards render
            decision = policy.after_launch_error(e, os.environ)
        else:
            if "error" in result:
                decision = policy.Decision(policy.LAVAPIPE, f"the Modal run reported: "
                                                            f"{result['error']}")
            else:
                print(result["log_tail"])
                rows = gpu_tests.unpack_screenshots(result, pathlib.Path(args.screenshots))
                timings = {"bundle unpack": f"{result['unpack_seconds']} s",
                           "render": f"{result['render_seconds']} s",
                           "container": f"{result['container_seconds']} s",
                           "client wall time": f"{time.monotonic() - started:.0f} s",
                           "worst-case reservation": f"${checked.estimate}",
                           "pacing bucket after it": f"${checked.bucket_after} "
                                                     f"(refilling ${checked.pacing_cap}/day)"}
                for scene, verdict in result.get("determinism", {}).items():
                    timings[f"determinism: {scene}"] = verdict
                why = judge_run(result, rows, expected)
                if why:
                    decision = policy.Decision(policy.LAVAPIPE, why)
                    print(f"::warning title=Screenshots on GPU::{why}")
        if checked.app_id:
            leftover = gpu_tests.app_still_running(checked.app_id)
            if leftover:
                print(f"::warning title=Screenshots on GPU::this run's Modal app is not "
                      f"stopped: {leftover}")
    # Every reason is redacted again before it leaves the process; the
    # exception text goes only to the detail file, never to the log or summary.
    decision = dataclasses.replace(decision, reason=policy.redact(decision.reason, os.environ))
    detail_file = policy.write_detail(decision, os.environ)
    if detail_file:
        print(f"the failure's full text is in {detail_file} (not shown in the log)")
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
