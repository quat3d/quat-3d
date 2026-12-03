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


def run_screenshots(timeout_s: int, scenes: str = "", determinism: str = "") -> dict:
    """Runs CI's screenshot suite (scripts/ci-screenshots.sh) in headless
    present mode (HEADLESS=1, ROADMAP S11.3) on the container's GPU and
    returns its output directory (PNGs, results.tsv, luma.tsv, logs) as a
    gzipped tar. `scenes` narrows it to a space-separated list (SCENES).

    `determinism` (space-separated scenes; CI's full tier) re-renders those
    scenes once more on the same GPU and compares the two frames byte for
    byte (scripts/compare_ppm.py), as the lavapipe shards' Determinism check
    (#128) does: `determinism` in the result maps each to compare_ppm's
    verdict, or to why it couldn't be compared."""
    import io as _io
    import json as _json
    import os as _os
    import pathlib as _pathlib
    import subprocess as _subprocess
    import tarfile as _tarfile
    import time as _time

    started = _time.monotonic()
    with _tarfile.open(BUNDLE, "r:") as tf:
        member = tf.extractfile("gpu-tests-bundle.json")
        if member is None:
            return {"error": "bundle has no gpu-tests-bundle.json"}
        manifest = _json.load(member)
        if not manifest.get("game"):
            return {"error": "the bundle has no game binary (scripts/pack-screenshot-bundle.sh)"}
        root = _pathlib.Path(manifest["root"])
        root.mkdir(parents=True, exist_ok=True)
        tf.extractall(root, filter="data")
    unpack_seconds = round(_time.monotonic() - started, 1)
    out = root / "screenshots"
    env = {k: v for k, v in _os.environ.items() if not k.startswith("MODAL_")}
    # NVIDIA's ICD as Modal mounts it (ci-screenshots.sh otherwise looks for
    # lavapipe's); HEADLESS=1: no window surface (S11.3).
    env.update(HEADLESS="1", VK_ICD_FILENAMES="/etc/vulkan/icd.d/nvidia_icd.json")
    env.pop("SHARD", None)
    if scenes:
        env["SCENES"] = scenes
    twice = [s for s in determinism.split() if not scenes or s in scenes.split()]
    if twice:
        env["KEEP_PPM"] = " ".join(twice)
    remaining = max(30, timeout_s - int(_time.monotonic() - started) - 45)
    cmd = ["bash", str(root / "scripts" / "ci-screenshots.sh"), str(root / manifest["game"]),
           str(out)]
    run_started = _time.monotonic()
    timed_out = False
    try:
        r = _subprocess.run(cmd, cwd=root, env=env, capture_output=True, timeout=remaining,
                            check=False)
        log, code = (r.stdout + r.stderr).decode(errors="replace"), r.returncode
    except _subprocess.TimeoutExpired as e:
        log = ((e.stdout or b"") + (e.stderr or b"")).decode(errors="replace")
        code, timed_out = None, True
    render_seconds = round(_time.monotonic() - run_started, 1)
    compared: dict[str, str] = {}
    if twice and not timed_out:
        again = root / "determinism"
        left = max(10, timeout_s - int(_time.monotonic() - started) - 30)
        det_env = dict(env, SCENES=" ".join(twice), KEEP_PPM=" ".join(twice),
                       GITHUB_STEP_SUMMARY="")
        try:
            _subprocess.run(["bash", str(root / "scripts" / "ci-screenshots.sh"),
                             str(root / manifest["game"]), str(again)], cwd=root, env=det_env,
                            capture_output=True, timeout=left, check=False)
        except _subprocess.TimeoutExpired:
            pass
        for scene in twice:
            first, second = out / f"{scene}.ppm", again / f"{scene}.ppm"
            if not first.is_file() or not second.is_file():
                compared[scene] = "missing: no capture in one of the two renders"
                continue
            r = _subprocess.run(["python3", str(root / "scripts" / "compare_ppm.py"), str(first),
                                 str(second)], capture_output=True, text=True, check=False)
            verdict = (r.stdout + r.stderr).strip()
            compared[scene] = verdict if r.returncode == 0 else f"differs: {verdict}"
    buf = _io.BytesIO()
    if out.is_dir():
        with _tarfile.open(fileobj=buf, mode="w:gz") as tf:
            # The PPMs stay behind: the PNGs, tables and logs are what CI uploads.
            tf.add(out, arcname="screenshots",
                   filter=lambda ti: None if ti.name.endswith(".ppm") else ti)
    return {
        "sha": manifest.get("sha"),
        "returncode": code,
        "timed_out": timed_out,
        "log_tail": "\n".join(log.splitlines()[-80:]),
        "unpack_seconds": unpack_seconds,
        "render_seconds": render_seconds,
        "determinism": compared,
        "container_seconds": round(_time.monotonic() - started, 1),
        "output_tar_gz": buf.getvalue(),
    }



# One scene as a frame sequence (#455's wind video): the engine writes every
# frame of a range (QUAT_SCREENSHOT_SEQUENCE, #546) and the container encodes
# them, so only an MP4 and a small strip leave it.
SEQUENCE_MAX_FRAMES = 3600  # the engine's own limit on one range
SEQUENCE_MAX_MP4_BYTES = 64 << 20
SEQUENCE_PATTERN = "frame_%05d.ppm"


def sequence_env(row: str, frames_dir: str, first: int, last: int, fps: int,
                 window_size: str = "") -> dict[str, str]:
    """The game's environment for one sequence run of the scene a
    screenshot_rows.py `rows` line describes (name|frames|timeout|editor|
    checks|env|assets|caption): its own env words, then headless present
    mode (S11.3), a fixed step of 1/fps and the frame range. Raises
    ValueError for a row it can't run that way."""
    fields = row.rstrip("\n").split("|")
    if len(fields) < 8 or not fields[0]:
        raise ValueError(f"not a screenshot row: {row!r}")
    if fields[3] == "1":
        raise ValueError(f"{fields[0]} is an editor row: sequences render game scenes only")
    if not 0 <= first <= last or last - first + 1 > SEQUENCE_MAX_FRAMES:
        raise ValueError(f"range {first}:{last}: 0 <= first <= last, at most "
                         f"{SEQUENCE_MAX_FRAMES} frames")
    if not 1 <= fps <= 120:
        raise ValueError(f"fps {fps}: must be 1-120")
    env: dict[str, str] = {}
    for word in fields[5].replace("@OUT@", frames_dir).split():
        name, sep, value = word.partition("=")
        if not sep or not name.startswith("QUAT_"):
            raise ValueError(f"{fields[0]}: unexpected env word {word!r}")
        env[name] = value
    env.update(QUAT_HEADLESS="1", QUAT_NO_AUDIO="1", QUAT_NO_VSYNC="1",
               QUAT_NON_FINITE_CHECK="1", QUAT_FIXED_DT=f"{1.0 / fps:.7f}",
               QUAT_SCREENSHOT_SEQUENCE=f"{first}:{last}",
               QUAT_SCREENSHOT=f"{frames_dir}/{SEQUENCE_PATTERN}")
    env.pop("QUAT_MAX_FRAMES", None)  # the range bounds the run (#546)
    if window_size:
        env["QUAT_WINDOW_SIZE"] = window_size
    return env


def encode_sequence(frames_dir: str, first: int, last: int, fps: int, out_dir: str,
                    timeout_s: int) -> dict:
    """Encodes frames_dir/frame_NNNNN.ppm (first..last) as H.264 and a
    4-frame strip with ffmpeg. Returns `mp4` and `strip_png` bytes, or
    `error`, plus the frame counts."""
    import pathlib as _pathlib
    import subprocess as _subprocess

    frames = _pathlib.Path(frames_dir)
    present = [k for k in range(first, last + 1)
               if (frames / (SEQUENCE_PATTERN % k)).is_file()]
    out: dict = {"frames_expected": last - first + 1, "frames_written": len(present)}
    if len(present) != last - first + 1:
        missing = [k for k in range(first, last + 1) if k not in set(present)]
        out["error"] = (f"{len(missing)} of {last - first + 1} frames missing "
                        f"(first: {missing[:5]})")
        return out
    mp4 = _pathlib.Path(out_dir) / "sequence.mp4"
    strip = _pathlib.Path(out_dir) / "strip.png"
    picks = [first + round(i * (last - first) / 3) for i in range(4)]
    cmds = [
        ["ffmpeg", "-nostdin", "-y", "-loglevel", "error", "-framerate", str(fps),
         "-start_number", str(first), "-i", str(frames / SEQUENCE_PATTERN),
         "-frames:v", str(last - first + 1), "-c:v", "libx264", "-crf", "18",
         "-pix_fmt", "yuv420p", "-movflags", "+faststart", str(mp4)],
        ["ffmpeg", "-nostdin", "-y", "-loglevel", "error",
         *[a for k in picks for a in ("-i", str(frames / (SEQUENCE_PATTERN % k)))],
         "-filter_complex", "[0][1][2][3]hstack=inputs=4,scale=1920:-2", str(strip)],
    ]
    for cmd in cmds:
        try:
            r = _subprocess.run(cmd, capture_output=True, text=True, errors="replace",
                                timeout=max(10, timeout_s), check=False)
        except (OSError, _subprocess.TimeoutExpired) as e:
            out["error"] = f"ffmpeg: {e}"
            return out
        if r.returncode != 0:
            out["error"] = f"ffmpeg exited {r.returncode}: {r.stderr.strip()[-500:]}"
            return out
    if mp4.stat().st_size > SEQUENCE_MAX_MP4_BYTES:
        out["error"] = (f"the MP4 is {mp4.stat().st_size} bytes, over "
                        f"{SEQUENCE_MAX_MP4_BYTES}: use a smaller window or range")
        return out
    out.update(mp4=mp4.read_bytes(), strip_png=strip.read_bytes(), strip_frames=picks)
    return out


def run_sequence(timeout_s: int, scene: str, first: int, last: int, fps: int,
                 window_size: str = "") -> dict:
    """Renders `scene` (a screenshot row) headless on the container's GPU
    for frames first..last at 1/fps and returns the encoded MP4 and strip
    (encode_sequence); the frames themselves stay in the container."""
    import json as _json
    import os as _os
    import pathlib as _pathlib
    import subprocess as _subprocess
    import tarfile as _tarfile
    import time as _time

    started = _time.monotonic()
    with _tarfile.open(BUNDLE, "r:") as tf:
        member = tf.extractfile("gpu-tests-bundle.json")
        if member is None:
            return {"error": "bundle has no gpu-tests-bundle.json"}
        manifest = _json.load(member)
        if not manifest.get("game"):
            return {"error": "the bundle has no game binary (scripts/pack-screenshot-bundle.sh)"}
        root = _pathlib.Path(manifest["root"])
        root.mkdir(parents=True, exist_ok=True)
        tf.extractall(root, filter="data")
    rows = _subprocess.run(["python3", str(root / "scripts" / "screenshot_rows.py"), "rows",
                            "--scenes", scene], cwd=root, capture_output=True, text=True,
                           check=False)
    lines = [ln for ln in rows.stdout.splitlines() if ln.split("|", 1)[0] == scene]
    if rows.returncode != 0 or len(lines) != 1:
        return {"error": f"no screenshot row {scene!r}: {rows.stderr.strip()[-300:]}"}
    frames_dir = root / "sequence"
    frames_dir.mkdir(parents=True, exist_ok=True)  # the engine does not create it
    try:
        scene_env = sequence_env(lines[0], str(frames_dir), first, last, fps, window_size)
    except ValueError as e:
        return {"error": str(e)}
    env = {k: v for k, v in _os.environ.items()
           if not k.startswith("MODAL_") and k not in ("DISPLAY", "SDL_VIDEO_DRIVER")}
    env.update(scene_env, VK_ICD_FILENAMES="/etc/vulkan/icd.d/nvidia_icd.json")
    # Leave a minute to encode and return before Modal's own timeout.
    remaining = max(30, timeout_s - int(_time.monotonic() - started) - 60)
    run_started = _time.monotonic()
    timed_out = False
    try:
        r = _subprocess.run([str(root / manifest["game"])], cwd=root, env=env,
                            capture_output=True, timeout=remaining, check=False)
        log, code = (r.stdout + r.stderr).decode(errors="replace"), r.returncode
    except _subprocess.TimeoutExpired as e:
        log = ((e.stdout or b"") + (e.stderr or b"")).decode(errors="replace")
        code, timed_out = None, True
    render_seconds = round(_time.monotonic() - run_started, 1)
    result = {"sha": manifest.get("sha"), "scene": scene, "range": f"{first}:{last}",
              "fps": fps, "returncode": code, "timed_out": timed_out,
              "log_tail": "\n".join(ln for ln in log.splitlines()[-60:]
                                    if "__unw_add_dynamic_fde" not in ln),
              "render_seconds": render_seconds}
    if not timed_out:
        left = max(10, timeout_s - int(_time.monotonic() - started) - 15)
        result.update(encode_sequence(str(frames_dir), first, last, fps, str(root), left))
    result["container_seconds"] = round(_time.monotonic() - started, 1)
    return result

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
    """Runs run_suite, run_screenshots or run_sequence and streams its result."""
    funcs = {"run_suite": run_suite, "run_screenshots": run_screenshots,
             "run_sequence": run_sequence}
    if name not in funcs:
        raise ValueError(f"unknown remote function {name!r}")
    yield from encode_result(funcs[name](*args))
