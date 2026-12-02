"""The function tools/modal/gpu_tests.py runs inside the Modal container.

A module of its own, with no imports from its siblings, so the image can ship
it (`Image.add_local_python_source("suite_remote")`) and the container can
import it however the client was started (run directly or imported by
ci_gpu.py). Serialised by reference otherwise, a function from an imported
module fails to load in the container, and Modal restarts it until the
client gives up (2026-12-02: a ten-minute crash loop).
"""

from __future__ import annotations

BUNDLE = "/bundle/gpu-tests.tar"


def run_suite(gtest_filter: str, validation: bool, timeout_s: int) -> dict:
    """Runs inside the Modal container. Self-contained (serialized by value)."""
    import json as _json
    import os as _os
    import pathlib as _pathlib
    import subprocess as _subprocess
    import tarfile as _tarfile
    import time as _time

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
    bundle_writable = _os.access(BUNDLE, _os.W_OK)
    with _tarfile.open(BUNDLE, "r:") as tf:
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
    return {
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
