#!/usr/bin/env python3
"""Run engine_tests' GPU suite on a real GPU on Modal (default: one NVIDIA L4).

The bundle (engine_tests + cooked/ + the tracked tree, scripts/pack-gpu-tests.sh)
comes from CI's linux-gpu-tests-<attempt> artifact of one of this repository's
own branches, never a fork's, or from a local tarball. Before anything is
launched, the cost guard in gpu_guard.py must pass: this billing month's
spend plus this run's worst case stays under --budget-usd, and no other Modal
app is running. The app is ephemeral: nothing is deployed, kept warm or
scheduled, and no volume is created.

Usage (docs/DEVELOPMENT.md, "Real GPU on Modal"):
    python3 tools/modal/gpu_tests.py --branch feat/x          # newest CI bundle
    python3 tools/modal/gpu_tests.py --run-id 123 --dry-run   # budget check only
    python3 tools/modal/gpu_tests.py --spend                  # this billing month's spend
    python3 tools/modal/gpu_tests.py --branch feat/x --filter 'GpuOffscreen*' \
        --capture-frames 30 --capture-env QUAT_SCENE=assets/scenes/gi_room.json
                       # then one headless scene capture (S11.3), saved as PPM
"""

from __future__ import annotations

import contextlib
import dataclasses
import datetime as dt
import fcntl
import json
import os
import pathlib
import subprocess
import sys
import time
import zipfile
from decimal import Decimal

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import gpu_guard as guard  # noqa: E402  (sibling module, no package)
import suite_remote  # noqa: E402

REPO = "quat3d/quat-3d"
REMOTE_BUNDLE = suite_remote.BUNDLE
CACHE_DIR = pathlib.Path(os.environ.get("XDG_CACHE_HOME", pathlib.Path.home() / ".cache")) \
    / "quat-gpu-tests"
# Runtime only: the libc++ the CI build links (Ubuntu 24.04's 18), the Vulkan
# loader, the validation layer, and the GL/EGL/X libraries without which the
# NVIDIA ICD Modal mounts (/etc/vulkan/icd.d/nvidia_icd.json) fails to load.
# --no-install-recommends keeps Mesa's Vulkan drivers (lavapipe) out.
RUNTIME_PACKAGES = (
    "libc++1-18 libc++abi1-18 libvulkan1 vulkan-validationlayers vulkan-tools "
    "libglvnd0 libgl1 libglx0 libegl1 libgles2 libx11-6 libxext6 ca-certificates curl"
)


def gh_json(path: str) -> dict:
    r = subprocess.run(["gh", "api", path], capture_output=True, text=True, check=False)
    if r.returncode != 0:
        raise guard.GuardError(f"gh api {path} failed: {r.stderr.strip()}")
    return json.loads(r.stdout)


def fetch_bundle(args) -> pathlib.Path:
    """The local tarball: --bundle, or the CI artifact (cached by id)."""
    if args.bundle:
        path = pathlib.Path(args.bundle)
        if not path.is_file():
            raise guard.GuardError(f"--bundle {path}: no such file")
        return path
    if args.run_id is not None:
        artifacts = gh_json(f"repos/{REPO}/actions/runs/{args.run_id}/artifacts?per_page=100")
        chosen = guard.pick_artifact(artifacts.get("artifacts", []), args.run_id, None)
    else:
        branch = args.branch or "master"
        runs = gh_json(f"repos/{REPO}/actions/workflows/ci.yml/runs?branch={branch}&per_page=10")
        chosen = None
        for run in runs.get("workflow_runs", []):
            listing = gh_json(f"repos/{REPO}/actions/runs/{run['id']}/artifacts?per_page=100")
            try:
                candidate = guard.pick_artifact(listing.get("artifacts", []), None, branch)
                jobs = gh_json(f"repos/{REPO}/actions/runs/{run['id']}/jobs?per_page=100")
                guard.check_run_provenance(run, jobs.get("jobs", []), candidate)
            except guard.GuardError as e:
                print(f"skipping run {run['id']}: {e}")
                continue
            chosen = candidate
            break
        if chosen is None:
            raise guard.GuardError(f"no {guard.ARTIFACT_PREFIX}* artifact in the last 10 CI "
                                   f"runs of {branch}")
    run_id = (chosen.get("workflow_run") or {}).get("id")
    jobs = gh_json(f"repos/{REPO}/actions/runs/{run_id}/jobs?per_page=100")
    guard.check_run_provenance(gh_json(f"repos/{REPO}/actions/runs/{run_id}"),
                               jobs.get("jobs", []), chosen)
    CACHE_DIR.mkdir(parents=True, exist_ok=True)
    tar = CACHE_DIR / f"{chosen['id']}.tar"
    run = chosen.get("workflow_run") or {}
    print(f"bundle: artifact {chosen['name']} ({chosen['id']}) of run {run.get('id')} "
          f"on {run.get('head_branch')} @ {str(run.get('head_sha'))[:10]}")
    if not tar.is_file():
        zpath = CACHE_DIR / f"{chosen['id']}.zip"
        with zpath.open("wb") as f:
            r = subprocess.run(["gh", "api", f"repos/{REPO}/actions/artifacts/{chosen['id']}/zip"],
                               stdout=f, stderr=subprocess.PIPE, text=False, check=False)
        if r.returncode != 0:
            raise guard.GuardError(f"artifact download failed: {r.stderr.decode().strip()}")
        with zipfile.ZipFile(zpath) as z:
            if "gpu-tests.tar" not in z.namelist():
                raise guard.GuardError(f"artifact {chosen['id']} holds no gpu-tests.tar")
            with z.open("gpu-tests.tar") as src, tar.open("wb") as dst:
                while chunk := src.read(1 << 20):
                    dst.write(chunk)
        zpath.unlink()
    return tar


def month_rows(workspace) -> list[dict]:
    """Daily billing-report rows over the spend window
    (gpu_guard.report_windows)."""
    rows: list[dict] = []
    for start, end in guard.report_windows(dt.datetime.now(dt.timezone.utc)):
        rows.extend(dict(row.items()) for row in
                    workspace.billing.report(start=start, end=end, resolution="d"))
    return rows


# The Modal CLI of the interpreter running this script (see list_apps).
MODAL_CLI = [sys.executable, "-m", "modal"]


def list_apps() -> list[dict]:
    """`modal app list`; any failure refuses the run. The CLI is run through
    this interpreter (`python -m modal`): CI installs the client in a venv
    whose bin/ is not on PATH, and a bare `modal` there was not found."""
    r = subprocess.run(MODAL_CLI + ["app", "list", "--json", "--limit", "0"],
                       capture_output=True, text=True, check=False)
    if r.returncode != 0:
        raise guard.GuardError(f"modal app list failed: {r.stderr.strip()}")
    try:
        apps = json.loads(r.stdout)
    except json.JSONDecodeError as e:
        raise guard.GuardError(f"modal app list: unparseable output ({e})") from e
    if not isinstance(apps, list) or not all(isinstance(a, dict) for a in apps):
        raise guard.GuardError("modal app list: unexpected output")
    return apps


def apps_still_running(attempts: int = 6) -> list[dict]:
    """Apps not yet stopped after a run, giving a just-finished one ~30 s."""
    busy: list[dict] = []
    for i in range(attempts):
        try:
            busy = [a for a in list_apps() if a.get("state") != "stopped"]
        except guard.GuardError as e:
            return [{"description": str(e)}]
        if not busy:
            return []
        if i + 1 < attempts:
            time.sleep(5)
    return busy


@contextlib.contextmanager
def ledger():
    """This machine's launch ledger (JSON lines under CACHE_DIR), locked for
    the whole check-and-launch so two runs here can't both pass on the same
    spend. Yields (entries, append)."""
    CACHE_DIR.mkdir(parents=True, exist_ok=True)
    path = CACHE_DIR / "ledger.jsonl"
    with (CACHE_DIR / "ledger.lock").open("a") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        try:
            entries = []
            if path.is_file():
                for line in path.read_text().splitlines():
                    if line.strip():
                        try:
                            entries.append(json.loads(line))
                        except json.JSONDecodeError as e:
                            raise guard.GuardError(f"{path}: unreadable line ({e})") from e

            def append(entry: dict) -> None:
                with path.open("a") as f:
                    f.write(json.dumps(entry) + "\n")
                    f.flush()
                    os.fsync(f.fileno())

            yield entries, append
        finally:
            fcntl.flock(lock, fcntl.LOCK_UN)


# Showcase assets CI restores from its caches (and HDRIs scripts/fetch-hdri.sh
# downloads): too big to upload per run, so --assets-from bakes them into an
# image layer that Modal caches by content and rebuilds only when they change.
SHOWCASE_ASSET_DIRS = ("assets/meshes/polyhaven", "assets/textures/polyhaven",
                       "assets/hdri/polyhaven", "assets/terrain/sets", "hdri-cache")


def bundle_root(bundle: pathlib.Path) -> str:
    """The checkout path the bundle unpacks at (its manifest's `root`)."""
    import tarfile

    with tarfile.open(bundle, "r:") as tf:
        member = tf.extractfile("gpu-tests-bundle.json")
        if member is None:
            raise guard.GuardError(f"{bundle}: no gpu-tests-bundle.json")
        root = json.load(member).get("root", "")
    if not root.startswith("/") or ".." in root.split("/"):
        raise guard.GuardError(f"{bundle}: unexpected root {root!r}")
    return root


def _image(bundle: pathlib.Path, assets_from: pathlib.Path | None = None):
    import modal

    py = f"{sys.version_info.major}.{sys.version_info.minor}"
    action = pathlib.Path(__file__).resolve().parents[2] / ".github/actions/setup-build/action.yml"
    slang_version, slang_sha = guard.slang_pin(action.read_text())
    slang_url = (f"https://github.com/shader-slang/slang/releases/download/v{slang_version}/"
                 f"slang-{slang_version}-linux-x86_64.tar.gz")
    image = (
        modal.Image.from_registry("ubuntu:24.04", add_python=py)
        .run_commands("apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y "
                      f"--no-install-recommends {RUNTIME_PACKAGES} && rm -rf /var/lib/apt/lists/*")
        # slangc for the shader hot-reload tests, the release CI pins.
        .run_commands(f"curl -fsSLo /tmp/slang.tgz {slang_url}",
                      f"echo '{slang_sha}  /tmp/slang.tgz' | sha256sum -c -",
                      "mkdir -p /opt/slang && tar xzf /tmp/slang.tgz -C /opt/slang "
                      "&& rm /tmp/slang.tgz")
        .env({"PATH": "/opt/slang/bin:/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin"})
    )
    if assets_from is not None:
        root = bundle_root(bundle)
        for rel in SHOWCASE_ASSET_DIRS:
            local = assets_from / rel
            if local.is_dir():
                image = image.add_local_dir(local, f"{root}/{rel}", copy=True)
    # Per run, mounted (not baked): the bundle and the remote module.
    return (image.add_local_file(bundle, REMOTE_BUNDLE)
            .add_local_python_source("suite_remote"))


def function_options(args) -> dict:
    """app.function's options for the single GPU run. Generator functions
    (suite_remote.stream) never retry, and Modal refuses a `retries`
    argument for them, so there is none."""
    cores = guard.DEFAULT_CPU_CORES
    mib = guard.DEFAULT_MEMORY_GIB * 1024
    # (request, limit) tuples: the container can't use (or be billed for)
    # more than the estimate assumes.
    return {"gpu": args.gpu, "timeout": args.timeout, "cpu": (cores, cores),
            "memory": (mib, mib), "max_containers": 1, "single_use_containers": True,
            "restrict_modal_access": True, "block_network": True, "serialized": True}


def _run_remote(args, bundle: pathlib.Path, func, *call_args,
                assets_from: pathlib.Path | None = None, ledger_key: str = "") -> dict:
    """Runs `func` (from suite_remote) once on a single-use GPU container
    and returns its result, streamed back in chunks (suite_remote.stream)."""
    import asyncio

    import modal

    # Nothing before app.run() creates a Modal app, so a failure here
    # (a bad bundle, a missing asset, the client) cost nothing.
    try:
        app = modal.App(guard.app_name(args.gpu))
        fn = app.function(image=_image(bundle, assets_from), name=func.__name__,
                          **function_options(args))(suite_remote.stream)
    except Exception as e:  # noqa: BLE001  re-raised as NotLaunched
        raise NotLaunched(f"{type(e).__name__}: {e}") from e

    async def run() -> dict:
        async with app.run.aio():
            if app.app_id:
                mark_app(ledger_key, app.app_id)
            items = [item async for item in fn.remote_gen.aio(func.__name__, *call_args)]
        return suite_remote.decode_result(items)

    # The function timeout does not bound a container that fails to start
    # (Modal keeps restarting it), so the client enforces the deadline the
    # cost estimate assumes: on expiry wait_for cancels the call, and
    # leaving app.run() stops the app and its container.
    deadline = args.timeout + guard.STARTUP_ALLOWANCE_S
    with modal.enable_output():
        try:
            return asyncio.run(asyncio.wait_for(run(), deadline))
        except TimeoutError as e:
            raise guard.GuardError(f"no result within the {deadline} s client deadline") from e


def launch(args, bundle: pathlib.Path, ledger_key: str = "") -> dict:
    """The GPU test suite (and #405's optional headless capture)."""
    return _run_remote(args, bundle, suite_remote.run_suite, args.filter,
                       not args.no_validation, args.timeout, args.capture_frames,
                       args.capture_env, ledger_key=ledger_key)


def launch_screenshots(args, bundle: pathlib.Path, ledger_key: str = "") -> dict:
    """CI's screenshot suite, headless, on the GPU (S11.5 phase B)."""
    assets = pathlib.Path(args.assets_from) if args.assets_from else None
    return _run_remote(args, bundle, suite_remote.run_screenshots, args.timeout, args.scenes,
                       assets_from=assets, ledger_key=ledger_key)


def unpack_screenshots(result: dict, out: pathlib.Path) -> list[list[str]]:
    """Writes the returned screenshots/ directory under `out` and returns
    results.tsv's rows."""
    import io
    import tarfile

    out.mkdir(parents=True, exist_ok=True)
    with tarfile.open(fileobj=io.BytesIO(result["output_tar_gz"]), mode="r:gz") as tf:
        tf.extractall(out, filter="data")
    table = out / "screenshots" / "results.tsv"
    if not table.is_file():
        return []
    # No header: ci-screenshots.sh truncates the file and appends one row
    # per scene.
    return [line.split("\t") for line in table.read_text().splitlines() if line.strip()]


def report_capture(capture: dict, out: str) -> int:
    """Prints the headless capture's outcome and writes its PPM to `out`."""
    if not capture:
        return 0
    print("=== headless capture (QUAT_HEADLESS=1) ===")
    if "error" in capture:
        print(f"capture error: {capture['error']}")
        return 1
    print(capture["log_tail"])
    status = "timed out" if capture["timed_out"] else f"exit {capture['returncode']}"
    print(f"capture: {capture['frames']} frames, {capture['command'] or '(defaults)'}: "
          f"{status} in {capture['seconds']} s")
    if not capture["ppm"]:
        print("capture: no frame written")
        return 1
    pathlib.Path(out).write_bytes(capture["ppm"])
    print(f"capture: {len(capture['ppm'])} bytes -> {out}")
    return 0 if capture["returncode"] == 0 and not capture["timed_out"] else 1


def report(result: dict) -> int:
    if "error" in result:
        print(f"error: {result['error']}")
        return 1
    print(result["diagnostics"])
    print(result["stdout"])
    if result["stderr"].strip():
        print("--- stderr ---")
        print(result["stderr"])
    summary = guard.summarize_gtest(result["stdout"] + "\n" + result["stderr"])
    print("=== summary ===")
    print(f"bundle sha: {result['sha']} (mount {'WRITABLE' if result['bundle_writable'] else 'read-only'})")
    print(f"command: {result['command']}")
    print(f"exit: {result['returncode']}{' (timed out)' if result['timed_out'] else ''}; "
          f"tests {result['test_seconds']} s, container {result['container_seconds']} s")
    print(summary.line())
    for name in summary.failed:
        print(f"FAILED {name}")
    return 0 if result["returncode"] == 0 and not result["timed_out"] else 1


@dataclasses.dataclass
class Preflight:
    """What the guard saw before a launch it allowed."""
    estimate: Decimal
    month_spend: Decimal
    today_spend: Decimal
    pacing_cap: Decimal
    lines: list[str]
    ledger_key: str = ""   # this launch's ledger entry (`started_at`), when recorded


def preflight(args, workspace, *, record: bool) -> Preflight:
    """Every check before a launch; raises guard.GuardError on a refusal.
    With `record`, the launch's worst case goes into the ledger (still under
    its lock, so two runs on this machine can't pass on the same spend)."""
    lines: list[str] = []
    rows = month_rows(workspace)
    try:
        table = dict(workspace.billing.rates().items())
    except Exception as e:  # noqa: BLE001  any failure means: use the fallback rates
        lines.append(f"billing rates unavailable ({e}); using fallback constants")
        table = None
    rates = guard.rates_for(args.gpu, table)
    estimate = guard.estimate_usd(rates, args.timeout, guard.DEFAULT_CPU_CORES,
                                  guard.DEFAULT_MEMORY_GIB)
    # Another session may have run any GPU (--allow-gpu): price the lag
    # at the dearest one known.
    gpus = {*guard.FALLBACK_GPU_HOUR_USD, args.gpu}
    by_gpu = {g: guard.hourly_usd(guard.rates_for(g, table), guard.DEFAULT_CPU_CORES,
                                  guard.DEFAULT_MEMORY_GIB) for g in gpus}
    dearest = max(by_gpu.values())
    lines.append(f"rates ({rates.source}): GPU {args.gpu} ${rates.gpu_hour}/h, "
                 f"CPU ${rates.cpu_core_hour}/core-h, memory ${rates.mem_gib_hour}/GiB-h")
    with ledger() as (entries, append):
        now = dt.datetime.now(dt.timezone.utc)
        apps = list_apps()
        guard.check_no_running_apps(apps)
        guard.check_report_plausible(len(rows), apps, now)
        reported, today = guard.split_today(rows, now)
        pending = guard.ledger_pending(entries, now, apps)
        lag = guard.lag_allowance(apps, now, dearest, per_hour_by_gpu=by_gpu)
        spend = reported + pending + lag
        lines.append(f"this month's spend: reported ${reported:.4f} + recent launches here "
                     f"${pending:.4f} + report-lag allowance ${lag:.4f}")
        lines.append(guard.check_budget(spend, estimate, args.budget_usd))
        # Today: the report's own day, this machine's recent launches and the
        # lifetime of apps the report doesn't have yet (no floor: the
        # running-app refusal already allows one Modal run at a time).
        cap = guard.pacing_cap(args.budget_usd, reported - today, now, args.daily_budget_usd)
        today_spend = today + pending + guard.lag_allowance(apps, now, dearest, floor=Decimal(0),
                                                            per_hour_by_gpu=by_gpu)
        lines.append(guard.check_daily(today_spend, estimate, cap))
        key = ""
        if record:
            key = now.isoformat()
            append({"started_at": key, "gpu": args.gpu, "timeout_s": args.timeout,
                    "worst_case_usd": str(estimate)})
    return Preflight(estimate, reported, today_spend, cap, lines, key)


class NotLaunched(Exception):
    """The launch failed before any Modal app existed: nothing was billed."""


def mark_app(key: str, app_id: str) -> None:
    """Records which Modal app ledger entry `key` launched, so that once the
    app has stopped and the report has caught up, ledger_pending counts the
    billed cost instead of the worst case."""
    if not key:
        return
    with ledger() as (_entries, append):
        append({"app_id": app_id, "for": key})


def mark_not_launched(key: str, why: str) -> None:
    """Appends a marker for this machine's ledger entry `key` (never edits
    an entry): ledger_pending then stops counting it."""
    if not key:
        return
    with ledger() as (_entries, append):
        append({"not_launched": key, "reason": why[:200]})


def report_screenshots(result: dict, out: pathlib.Path) -> int:
    if "error" in result:
        print(f"error: {result['error']}")
        return 1
    print(result["log_tail"])
    rows = unpack_screenshots(result, out)
    bad = [r for r in rows if len(r) > 1 and r[1] != "ok"]
    status = "timed out" if result["timed_out"] else f"exit {result['returncode']}"
    print("=== screenshots summary ===")
    print(f"bundle sha: {result['sha']}")
    print(f"ci-screenshots.sh: {status}; {len(rows)} scenes, {len(bad)} not ok; unpack "
          f"{result['unpack_seconds']} s, render {result['render_seconds']} s, container "
          f"{result['container_seconds']} s")
    for r in bad:
        print(f"  {r[0]}: {r[1]}")
    print(f"output: {out / 'screenshots'}")
    return 0 if result["returncode"] == 0 and not result["timed_out"] and not bad else 1


def main(argv: list[str]) -> int:
    try:
        args = guard.parse_args(argv)
        import modal

        workspace = modal.Workspace.from_context()
        if args.spend:
            now = dt.datetime.now(dt.timezone.utc)
            reported, today = guard.split_today(month_rows(workspace), now)
            print(f"spend since {guard.month_window_start(now):%Y-%m-%d} (billing report, "
                  f"pre-credit, lags): ${reported:.6f} of the "
                  f"${guard.MONTHLY_ALLOWANCE_USD} monthly allowance; today ${today:.6f}")
            return 0
        bundle = fetch_bundle(args)
        checked = preflight(args, workspace, record=not args.dry_run)
        print("\n".join(checked.lines))
        if args.dry_run:
            return 0
    except guard.GuardError as e:
        print(f"gpu_tests: {e}", file=sys.stderr)
        return 2
    try:
        if args.screenshots:
            status = report_screenshots(launch_screenshots(args, bundle, checked.ledger_key),
                                        pathlib.Path(args.screenshots))
        else:
            result = launch(args, bundle, checked.ledger_key)
            status = report(result)
            status = report_capture(result.get("capture", {}), args.capture_out) or status
    except NotLaunched as e:
        mark_not_launched(checked.ledger_key, str(e))
        print(f"gpu_tests: not launched (nothing billed): {e}", file=sys.stderr)
        return 2
    leftovers = apps_still_running()
    if leftovers:
        print(f"WARNING: Modal apps still running: {leftovers}", file=sys.stderr)
        status = status or 1
    else:
        print("modal app list: nothing running")
    print(f"reported spend before this run: ${checked.month_spend:.6f} (the report lags; "
          "re-check with --spend in a few minutes)")
    return status


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
