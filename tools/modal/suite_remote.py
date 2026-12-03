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


def run_suite(gtest_args: list[str], validation: bool, timeout_s: int,
              capture_frames: int = 0, capture_env: dict | None = None) -> dict:
    """Runs inside the Modal container. Self-contained (serialized by value).
    `gtest_args` follow the binary (gpu_guard.gtest_args); `validation` also
    sets QUAT_VALIDATION for the tests' child processes. With capture_frames,
    the bundle's game then renders that many frames in headless present mode
    (QUAT_HEADLESS=1, no window surface) and the last one comes back as
    zlib-compressed PPM bytes (S11.3)."""
    import json as _json
    import os as _os
    import pathlib as _pathlib
    import subprocess as _subprocess
    import tarfile as _tarfile
    import time as _time
    import zlib as _zlib

    # The result is streamed in chunks (stream), so no inline limit applies;
    # this only bounds what one capture can add to it.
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
    # The tests the filter selects, from the same binary (the filter alone:
    # --gtest_list_tests lists DISABLED_ tests either way, and the client
    # counts them only under --also-run-disabled): the client checks
    # that this many ran (a crash after a failed test would otherwise stop
    # the run early and still look like gtest's ordinary failure exit).
    # Its stdout only: stderr can carry loader noise between the lines.
    try:
        listing = _subprocess.run(
            [str(tests), *[a for a in gtest_args if a.startswith("--gtest_filter=")],
             "--gtest_list_tests"], cwd=root,
            env=env, capture_output=True, text=True, errors="replace", timeout=60,
            check=False).stdout
    except (OSError, _subprocess.TimeoutExpired):
        listing = ""
    # Leave time to return the output before Modal's own timeout fires.
    remaining = max(30, timeout_s - int(_time.monotonic() - started) - 45)
    cmd = [str(tests), *gtest_args]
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
                                        f"{max_capture_bytes}-byte capture limit: capture at a "
                                        "smaller QUAT_WINDOW_SIZE")
    return {
        "capture": capture,
        "sha": manifest.get("sha"),
        "bundle_writable": bundle_writable,
        "command": " ".join(cmd),
        "diagnostics": diagnostics,
        "test_listing": listing,
        "stdout": out.decode(errors="replace"),
        "stderr": err.decode(errors="replace"),
        "returncode": code,
        "timed_out": timed_out,
        "test_seconds": round(_time.monotonic() - run_started, 1),
        "container_seconds": round(_time.monotonic() - started, 1),
    }


# Results leave the container as a generator of chunks. A spawned (async)
# call is returned inline only up to 8 KiB and a synchronous one up to
# 2 MiB; anything larger goes through Modal's blob store, which
# restrict_modal_access=True rightly forbids the container (2026-12-02: the
# screenshot run's 30 MB result failed with a 401 after rendering). Generator
# items are synchronous outputs, so each chunk stays well under 2 MiB.
STREAM_CHUNK = 1 << 20
STREAM_VERSION = 1


def _jsonable(value):
    if isinstance(value, (bytes, bytearray)):
        import base64

        return {"__bytes__": base64.b64encode(bytes(value)).decode("ascii")}
    if isinstance(value, dict):
        return {str(k): _jsonable(v) for k, v in value.items()}
    if isinstance(value, (list, tuple)):
        return [_jsonable(v) for v in value]
    return value


def encode_result(result: dict):
    """Yields `result` as JSON (bytes as base64) in STREAM_CHUNK pieces: a
    header with the total length, then the pieces."""
    import json

    data = json.dumps(_jsonable(result)).encode()
    yield {"stream": STREAM_VERSION, "length": len(data)}
    for i in range(0, len(data), STREAM_CHUNK):
        yield data[i:i + STREAM_CHUNK]


def decode_result(items) -> dict:
    """The inverse of encode_result. The client trusts nothing in it: a
    wrong header, a short or long stream or bad JSON raises ValueError."""
    import base64
    import json

    items = iter(items)
    header = next(items, None)
    if not (isinstance(header, dict) and header.get("stream") == STREAM_VERSION
            and isinstance(header.get("length"), int) and header["length"] >= 0):
        raise ValueError(f"unexpected result stream header: {header!r:.200}")
    parts, total = [], 0
    for piece in items:
        if not isinstance(piece, bytes) or len(piece) > STREAM_CHUNK:
            raise ValueError("unexpected result stream piece")
        total += len(piece)
        if total > header["length"]:
            raise ValueError("result stream longer than announced")
        parts.append(piece)
    if total != header["length"]:
        raise ValueError(f"result stream ended at {total} of {header['length']} bytes")

    def hook(obj):
        if set(obj) == {"__bytes__"} and isinstance(obj["__bytes__"], str):
            return base64.b64decode(obj["__bytes__"], validate=True)
        return obj
    result = json.loads(b"".join(parts), object_hook=hook)
    if not isinstance(result, dict):
        raise ValueError("result is not an object")
    return result


def stream(name: str, *args):
    """Runs run_suite and streams its result."""
    funcs = {"run_suite": run_suite}
    if name not in funcs:
        raise ValueError(f"unknown remote function {name!r}")
    yield from encode_result(funcs[name](*args))
