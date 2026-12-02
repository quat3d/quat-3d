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
import datetime as dt
import fcntl
import json
import os
import pathlib
import subprocess
import sys
import time
import zipfile
import zlib
from decimal import Decimal

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import gpu_guard as guard  # noqa: E402  (sibling module, no package)

APP_NAME = "quat-gpu-tests"
REPO = "quat3d/quat-3d"
REMOTE_BUNDLE = "/bundle/gpu-tests.tar"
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


def run_suite(gtest_filter: str, validation: bool, timeout_s: int,
              capture_frames: int = 0, capture_env: dict | None = None) -> dict:
    """Runs inside the Modal container. Self-contained (serialized by value).
    With capture_frames, the bundle's game then renders that many frames in
    headless present mode (QUAT_HEADLESS=1, no window surface) and the last
    one comes back as PPM bytes."""
    import json as _json
    import os as _os
    import pathlib as _pathlib
    import subprocess as _subprocess
    import tarfile as _tarfile
    import time as _time
    import zlib as _zlib

    # The result travels inline: with restrict_modal_access the container
    # cannot upload a blob, so a result over Modal's inline limit (about
    # 2 MiB) is lost with an AuthError and the test report with it.
    max_capture_bytes = 1_500_000

    started = _time.monotonic()

    def sh(cmd: list[str], limit: int) -> str:
        try:
            r = _subprocess.run(cmd, capture_output=True, text=True, errors="replace",
                                timeout=limit, check=False)
            return f"$ {' '.join(cmd)} (exit {r.returncode})\n{r.stdout}{r.stderr}"
        except (OSError, _subprocess.TimeoutExpired) as e:
            return f"$ {' '.join(cmd)}: {e}"

    # The bundle is mounted (add_local_file without copy) and only ever
    # opened for reading; the report records whether the mount is writable.
    bundle_writable = _os.access("/bundle/gpu-tests.tar", _os.W_OK)
    with _tarfile.open("/bundle/gpu-tests.tar", "r:") as tf:
        member = tf.extractfile("gpu-tests-bundle.json")
        if member is None:
            return {"error": "bundle has no gpu-tests-bundle.json"}
        manifest = _json.load(member)
        root = _pathlib.Path(manifest["root"])
        root.mkdir(parents=True, exist_ok=True)
        tf.extractall(root, filter="data")
    tests = root / manifest["tests"]
    # No Modal credentials or ids for the code under test (defence in depth;
    # the function also runs with restrict_modal_access and no network).
    env = {k: v for k, v in _os.environ.items() if not k.startswith("MODAL_")}
    env.update(QUAT_REQUIRE_GPU="1", QUAT_TEST_PROGRESS="1")
    if validation:
        env["QUAT_VALIDATION"] = "1"
    diagnostics = "\n".join([
        sh(["nvidia-smi"], 30),
        sh(["vulkaninfo", "--summary"], 60),
        sh(["ls", "-l", "/etc/vulkan/icd.d", "/usr/share/vulkan/icd.d"], 10),
    ])
    # Leave time to return the output before Modal's own timeout fires.
    remaining = max(30, timeout_s - int(_time.monotonic() - started) - 45)
    cmd = [str(tests), f"--gtest_filter={gtest_filter}", "--require-gpu"]
    if validation:
        cmd.append("--validation")
    run_started = _time.monotonic()
    timed_out = False
    try:
        r = _subprocess.run(cmd, cwd=root, env=env, capture_output=True, timeout=remaining,
                            check=False)
        out, err, code = r.stdout, r.stderr, r.returncode
    except _subprocess.TimeoutExpired as e:
        out, err, code, timed_out = e.stdout or b"", e.stderr or b"", None, True
    capture: dict = {}
    if capture_frames > 0:
        capture = {"error": "the bundle has no game binary (scripts/pack-gpu-tests.sh)"}
        if manifest.get("game"):
            ppm = _pathlib.Path("/tmp/quat-capture.ppm")
            cap_env = {k: v for k, v in env.items() if k not in ("QUAT_REQUIRE_GPU",
                                                                  "QUAT_VALIDATION")}
            cap_env.update(capture_env or {})
            cap_env.update(QUAT_HEADLESS="1", QUAT_MAX_FRAMES=str(capture_frames),
                           QUAT_SCREENSHOT=str(ppm), QUAT_NO_AUDIO="1")
            cap_cmd = [str(root / manifest["game"])]
            left = max(10, timeout_s - int(_time.monotonic() - started) - 30)
            cap_started = _time.monotonic()
            try:
                r = _subprocess.run(cap_cmd, cwd=root, env=cap_env, capture_output=True,
                                    timeout=left, check=False)
                log = (r.stdout + r.stderr).decode(errors="replace")
                capture = {"returncode": r.returncode, "timed_out": False}
            except _subprocess.TimeoutExpired as e:
                log = ((e.stdout or b"") + (e.stderr or b"")).decode(errors="replace")
                capture = {"returncode": None, "timed_out": True}
            lines = [ln for ln in log.splitlines() if "__unw_add_dynamic_fde" not in ln]
            capture.update(
                command=" ".join(f"{k}={v}" for k, v in sorted((capture_env or {}).items())),
                frames=capture_frames,
                log_tail="\n".join(lines[-60:]),
                seconds=round(_time.monotonic() - cap_started, 1),
                ppm_zlib=b"",
            )
            if ppm.is_file():
                packed = _zlib.compress(ppm.read_bytes(), 9)
                if len(packed) <= max_capture_bytes:
                    capture["ppm_zlib"] = packed
                else:
                    capture["error"] = (f"the frame is {len(packed)} bytes compressed, over the "
                                        f"{max_capture_bytes}-byte inline limit: capture at a "
                                        "smaller QUAT_WINDOW_SIZE")
    return {
        "capture": capture,
        "sha": manifest.get("sha"),
        "bundle_writable": bundle_writable,
        "command": " ".join(cmd),
        "diagnostics": diagnostics,
        "stdout": out.decode(errors="replace"),
        "stderr": err.decode(errors="replace"),
        "returncode": code,
        "timed_out": timed_out,
        "test_seconds": round(_time.monotonic() - run_started, 1),
        "container_seconds": round(_time.monotonic() - started, 1),
    }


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


def month_spend(workspace) -> tuple[Decimal, int]:
    """Billing-report total over the spend window (gpu_guard.report_windows)
    and its row count."""
    total, rows = Decimal(0), 0
    for start, end in guard.report_windows(dt.datetime.now(dt.timezone.utc)):
        items = [dict(row.items()) for row in
                 workspace.billing.report(start=start, end=end, resolution="d")]
        total += guard.total_cost(items)
        rows += len(items)
    return total, rows


def list_apps() -> list[dict]:
    """`modal app list`; any failure refuses the run."""
    r = subprocess.run(["modal", "app", "list", "--json", "--limit", "0"], capture_output=True,
                       text=True, check=False)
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


def launch(args, bundle: pathlib.Path) -> dict:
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
        .add_local_file(bundle, REMOTE_BUNDLE)
    )
    app = modal.App(APP_NAME)
    cores = guard.DEFAULT_CPU_CORES
    mib = guard.DEFAULT_MEMORY_GIB * 1024
    # (request, limit) tuples: the container can't use (or be billed for)
    # more than the estimate assumes.
    fn = app.function(image=image, gpu=args.gpu, timeout=args.timeout,
                      cpu=(cores, cores), memory=(mib, mib),
                      max_containers=1, retries=0, single_use_containers=True,
                      restrict_modal_access=True, block_network=True,
                      serialized=True, name="run_suite")(run_suite)
    with modal.enable_output(), app.run():
        return fn.remote(args.filter, not args.no_validation, args.timeout,
                         args.capture_frames, args.capture_env)


def report_capture(capture: dict, out: str) -> int:
    """Prints the headless capture's outcome and writes its PPM to `out`."""
    if not capture:
        return 0
    print("=== headless capture (QUAT_HEADLESS=1) ===")
    if "log_tail" not in capture:
        print(f"capture error: {capture.get('error')}")
        return 1
    print(capture["log_tail"])
    status = "timed out" if capture["timed_out"] else f"exit {capture['returncode']}"
    print(f"capture: {capture['frames']} frames, {capture['command'] or '(defaults)'}: "
          f"{status} in {capture['seconds']} s")
    if not capture["ppm_zlib"]:
        print(f"capture: no frame returned{': ' + capture['error'] if 'error' in capture else ''}")
        return 1
    ppm = zlib.decompress(capture["ppm_zlib"])
    pathlib.Path(out).write_bytes(ppm)
    print(f"capture: {len(ppm)} bytes ({len(capture['ppm_zlib'])} compressed) -> {out}")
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


def main(argv: list[str]) -> int:
    try:
        args = guard.parse_args(argv)
        import modal

        workspace = modal.Workspace.from_context()
        reported, rows = month_spend(workspace)
        if args.spend:
            start = guard.month_window_start(dt.datetime.now(dt.timezone.utc))
            print(f"spend since {start:%Y-%m-%d} (billing report, pre-credit, lags): "
                  f"${reported:.6f} of the ${guard.MONTHLY_ALLOWANCE_USD} monthly allowance")
            return 0
        bundle = fetch_bundle(args)
        try:
            table = dict(workspace.billing.rates().items())
        except Exception as e:  # noqa: BLE001  any failure means: use the fallback rates
            print(f"billing rates unavailable ({e}); using fallback constants")
            table = None
        rates = guard.rates_for(args.gpu, table)
        estimate = guard.estimate_usd(rates, args.timeout, guard.DEFAULT_CPU_CORES,
                                      guard.DEFAULT_MEMORY_GIB)
        # Another session may have run any GPU (--allow-gpu): price the lag
        # at the dearest one known.
        gpus = {*guard.FALLBACK_GPU_HOUR_USD, args.gpu}
        dearest = max(guard.hourly_usd(guard.rates_for(g, table), guard.DEFAULT_CPU_CORES,
                                       guard.DEFAULT_MEMORY_GIB) for g in gpus)
        print(f"rates ({rates.source}): GPU {args.gpu} ${rates.gpu_hour}/h, "
              f"CPU ${rates.cpu_core_hour}/core-h, memory ${rates.mem_gib_hour}/GiB-h")
        with ledger() as (entries, append):
            now = dt.datetime.now(dt.timezone.utc)
            apps = list_apps()
            guard.check_no_running_apps(apps)
            guard.check_report_plausible(rows, apps, now)
            pending = guard.ledger_pending(entries, now)
            lag = guard.lag_allowance(apps, now, dearest)
            spend = reported + pending + lag
            print(f"this month's spend: reported ${reported:.4f} + "
                  f"recent launches here ${pending:.4f} + report-lag allowance ${lag:.4f}")
            print(guard.check_budget(spend, estimate, args.budget_usd))
            if args.dry_run:
                return 0
            append({"started_at": now.isoformat(), "gpu": args.gpu, "timeout_s": args.timeout,
                    "worst_case_usd": str(estimate)})
    except guard.GuardError as e:
        print(f"gpu_tests: {e}", file=sys.stderr)
        return 2
    result = launch(args, bundle)
    status = report(result)
    status = report_capture(result.get("capture", {}), args.capture_out) or status
    leftovers = apps_still_running()
    if leftovers:
        print(f"WARNING: Modal apps still running: {leftovers}", file=sys.stderr)
        status = status or 1
    else:
        print("modal app list: nothing running")
    print(f"reported spend before this run: ${reported:.6f} (the report lags; "
          "re-check with --spend in a few minutes)")
    return status


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
