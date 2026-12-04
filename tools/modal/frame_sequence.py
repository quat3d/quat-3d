#!/usr/bin/env python3
"""One scene as a short video, rendered headless on a Modal GPU (#455's
foliage wind on the L4).

    python3 tools/modal/frame_sequence.py --bundle shots-bundle.tar \
        --assets-from <checkout> --scene mountain-forest --range 30:209 --fps 30 \
        --out modal-video [--window-size 1280x720] [--timeout 360] [--dry-run]

The bundle is scripts/pack-screenshot-bundle.sh's, from a checkout whose game
has headless present mode (S11.3, #405) and frame-sequence capture (#546).
The scene is a CI screenshot row (scripts/screenshots/<scene>.json): its own
settings, then QUAT_HEADLESS=1, QUAT_FIXED_DT=1/fps and
QUAT_SCREENSHOT_SEQUENCE=<range> (suite_remote.sequence_env). The container
encodes the frames with ffmpeg and returns only <out>/sequence.mp4 and
<out>/strip.png (four frames across the range). <out>/sequence.json records
the run.

The run goes through the same path as every other Modal run here
(gpu_tests.preflight, then the lease admission and the locked-down function
of gpu_tests._run_remote): the cost guard, block_network and
restrict_modal_access apply unchanged. Exit status: 0 for a complete video,
1 when the run or the encode failed, 2 when the guard refused or Modal failed
before a result.
"""

from __future__ import annotations

import argparse
import json
import os
import pathlib
import re
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import ci_policy as policy  # noqa: E402  (sibling modules, no package)
import gpu_guard as guard  # noqa: E402
import suite_remote  # noqa: E402

# The run renders one scene for a few seconds of game time; 360 s covers the
# container start, the frames and the encode (worst case $0.16 at L4 rates).
DEFAULT_TIMEOUT_S = "360"
_SCENE = re.compile(r"[a-z0-9][a-z0-9-]{0,63}")
_RANGE = re.compile(r"(\d{1,5}):(\d{1,5})")
_WINDOW = re.compile(r"\d{2,5}x\d{2,5}")


class SequenceArgs(argparse.Namespace):
    scene: str
    first: int
    last: int
    fps: int
    window_size: str
    out: pathlib.Path


def parse_sequence_args(argv: list[str]) -> tuple[SequenceArgs, argparse.Namespace]:
    """The sequence options, then everything else through gpu_guard's own
    parser (bundle, timeout, budgets, --assets-from, --dry-run). Raises
    guard.GuardError on a bad value."""
    p = argparse.ArgumentParser(add_help=True, description=__doc__.split("\n\n")[0])
    p.add_argument("--scene", required=True, help="a CI screenshot row's name")
    p.add_argument("--range", required=True, metavar="FIRST:LAST",
                   help="frames to capture, inclusive and 0-based (e.g. 30:209)")
    p.add_argument("--fps", type=int, default=30, help="frames per second of game time")
    p.add_argument("--window-size", default="", help="WIDTHxHEIGHT (the scene's own if unset)")
    p.add_argument("--out", required=True, help="directory for sequence.mp4 and strip.png")
    own, rest = p.parse_known_args(argv)
    if not _SCENE.fullmatch(own.scene):
        raise guard.GuardError(f"--scene {own.scene!r}: expected a screenshot row name")
    m = _RANGE.fullmatch(own.range)
    if not m:
        raise guard.GuardError(f"--range {own.range!r}: expected FIRST:LAST")
    first, last = int(m.group(1)), int(m.group(2))
    if not first <= last or last - first + 1 > suite_remote.SEQUENCE_MAX_FRAMES:
        raise guard.GuardError(f"--range {own.range}: FIRST <= LAST, at most "
                               f"{suite_remote.SEQUENCE_MAX_FRAMES} frames")
    if not 1 <= own.fps <= 120:
        raise guard.GuardError(f"--fps {own.fps}: must be 1-120")
    if own.window_size and not _WINDOW.fullmatch(own.window_size):
        raise guard.GuardError(f"--window-size {own.window_size!r}: expected WIDTHxHEIGHT")
    seq = SequenceArgs(scene=own.scene, first=first, last=last, fps=own.fps,
                       window_size=own.window_size, out=pathlib.Path(own.out))
    if "--timeout" not in rest:
        rest += ["--timeout", DEFAULT_TIMEOUT_S]
    args = guard.parse_args(rest)
    if not args.bundle or not pathlib.Path(args.bundle).is_file():
        raise guard.GuardError("--bundle FILE (scripts/pack-screenshot-bundle.sh) is required")
    return seq, args


def write_result(result: dict, out: pathlib.Path) -> list[pathlib.Path]:
    """Writes the MP4 and strip a run returned, and sequence.json (the run's
    record, without the bytes). Returns the media files written."""
    out.mkdir(parents=True, exist_ok=True)
    written = []
    for key, name in (("mp4", "sequence.mp4"), ("strip_png", "strip.png")):
        data = result.get(key)
        if isinstance(data, (bytes, bytearray)) and data:
            (out / name).write_bytes(data)
            written.append(out / name)
    record = {k: v for k, v in result.items() if not isinstance(v, (bytes, bytearray))}
    (out / "sequence.json").write_text(json.dumps(record, indent=2, sort_keys=True) + "\n")
    return written


def judge(result: dict) -> str | None:
    """Why a returned run is not a complete video, or None."""
    if result.get("timed_out"):
        return "the render timed out"
    if result.get("returncode") != 0:
        return f"the game exited {result.get('returncode')}"
    if "error" in result:
        return str(result["error"])
    if not result.get("mp4") or not result.get("strip_png"):
        return "no MP4 or strip returned"
    return None


def main(argv: list[str]) -> int:
    policy.normalise_secrets(os.environ)
    try:
        seq, args = parse_sequence_args(argv)
    except SystemExit as e:  # argparse: --help (0) or a usage error (2)
        return 0 if e.code in (0, None) else 2
    except guard.GuardError as e:
        print(f"frame_sequence: {e}", file=sys.stderr)
        return 2
    import gpu_tests

    checked = None
    try:
        import modal

        checked = gpu_tests.preflight(args, modal.Workspace.from_context())
        print("\n".join(checked.lines))
        if args.dry_run:
            return 0
        result = gpu_tests.launch_sequence(args, pathlib.Path(args.bundle), checked, seq.scene,
                                           seq.first, seq.last, seq.fps, seq.window_size)
    except (guard.GuardError, gpu_tests.NotAdmitted) as e:
        # Our own refusal text, as in gpu_tests.main; it never reads the credential env.
        print(f"frame_sequence: {e}", file=sys.stderr)
        return 2
    except Exception as e:  # noqa: BLE001  any Modal failure: reported, nothing written
        # A Modal or SDK message can echo the credentials, so only its type is
        # printed: the detail is not redacted into the log, it never reaches it.
        print(f"frame_sequence: Modal run failed: {type(e).__name__} (its message is "
              f"withheld because it can quote credentials; `modal app logs` has the "
              f"run's own log)", file=sys.stderr)
        return 2
    finally:
        if checked is not None and checked.app_id:
            leftover = gpu_tests.app_still_running(checked.app_id)
            if leftover:
                print(f"WARNING: this run's Modal app is not stopped: {leftover}",
                      file=sys.stderr)
    print(result.get("log_tail", ""))
    written = write_result(result, seq.out)
    why = judge(result)
    print(f"{seq.scene} {seq.first}:{seq.last} at {seq.fps} fps: "
          f"{result.get('frames_written', 0)}/{result.get('frames_expected', '?')} frames, "
          f"render {result.get('render_seconds')} s, container "
          f"{result.get('container_seconds')} s; worst-case reservation ${checked.estimate}")
    for path in written:
        print(f"wrote {path} ({path.stat().st_size} bytes)")
    if why:
        print(f"frame_sequence: incomplete: {why}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
