#!/usr/bin/env python3
"""Which renderer (GPU and driver family) rendered a set of CI screenshots,
as a short id that names look-target directories (tests/looks/<renderer>/)
and labels published runs (review of #407, C4: one reference per renderer).

    scripts/renderer_id.py logs OUT_DIR       # from OUT_DIR/*.log
    scripts/renderer_id.py merge FILE...      # several shards' renderer.txt
    scripts/renderer_id.py --self-test

The id comes from what the run itself reports, the RHI's
"[rhi] selected GPU: <device name> (Vulkan ..." log line, never from a
setting: Mesa's lavapipe (device "llvmpipe ...") is `lavapipe`, anything
else is its device name in lower case with every other character run as a
hyphen ("NVIDIA L4" -> `nvidia-l4`). Prints `unknown` when no log names a
device, and `mixed` when the logs (or shards) disagree; look_targets.py
refuses both.
"""

from __future__ import annotations

import pathlib
import re
import sys

LAVAPIPE = "lavapipe"
UNKNOWN = "unknown"
MIXED = "mixed"
ID_RE = re.compile(r"^[a-z0-9]+(?:-[a-z0-9]+)*$")
_SELECTED = re.compile(r"^\[rhi\] selected GPU: (.+?) \(Vulkan \d")


def renderer_of(device: str) -> str:
    if "llvmpipe" in device.lower():
        return LAVAPIPE
    slug = re.sub(r"[^a-z0-9]+", "-", device.lower()).strip("-")
    return slug or UNKNOWN


def from_log(text: str) -> str | None:
    for line in text.splitlines():
        m = _SELECTED.match(line.strip())
        if m:
            return renderer_of(m.group(1))
    return None


def combine(ids) -> str:
    found = {i for i in ids if i and i != UNKNOWN}
    if MIXED in found or len(found) > 1:
        return MIXED
    return found.pop() if found else UNKNOWN


def from_dir(out: pathlib.Path) -> str:
    return combine(from_log(p.read_text(errors="replace")) for p in sorted(out.glob("*.log")))


def _self_test() -> int:
    fails = []

    def expect(got, want, what):
        if got != want:
            fails.append(f"{what}: got {got!r}, want {want!r}")
    expect(renderer_of("llvmpipe (LLVM 20.1.2, 256 bits)"), LAVAPIPE, "lavapipe")
    expect(renderer_of("NVIDIA L4"), "nvidia-l4", "L4")
    expect(renderer_of("NVIDIA GeForce RTX 3070"), "nvidia-geforce-rtx-3070", "3070")
    expect(renderer_of("Apple M2 Pro"), "apple-m2-pro", "M2")
    expect(renderer_of("???"), UNKNOWN, "no letters")
    log = ("[rhi] driver: llvmpipe Mesa 26.0.8 on llvmpipe (LLVM 20.1.2, 256 bits)\n"
           "[rhi] selected GPU: llvmpipe (LLVM 20.1.2, 256 bits) (Vulkan 1.4.335, queues g=0)\n")
    expect(from_log(log), LAVAPIPE, "log")
    expect(from_log("[rhi] selected GPU: NVIDIA L4 (Vulkan 1.4.312, queues)"), "nvidia-l4",
           "L4 log")
    expect(from_log("no device line"), None, "no line")
    expect(combine(["nvidia-l4", None, "nvidia-l4"]), "nvidia-l4", "agree")
    expect(combine(["nvidia-l4", LAVAPIPE]), MIXED, "disagree")
    expect(combine([MIXED]), MIXED, "a mixed shard")
    expect(combine([None, UNKNOWN]), UNKNOWN, "nothing")
    for good in (LAVAPIPE, "nvidia-l4"):
        expect(bool(ID_RE.match(good)), True, good)
    for bad in ("", "-x", "a--b", "A", "a/b", "../x"):
        expect(bool(ID_RE.match(bad)), False, bad)
    for f in fails:
        print(f"renderer_id self-test: {f}", file=sys.stderr)
    if not fails:
        print("renderer_id self-test: ok", file=sys.stderr)
    return 1 if fails else 0


def main(argv: list[str]) -> int:
    if argv == ["--self-test"]:
        return _self_test()
    if len(argv) == 2 and argv[0] == "logs":
        print(from_dir(pathlib.Path(argv[1])))
        return 0
    if len(argv) >= 2 and argv[0] == "merge":
        ids = []
        for name in argv[1:]:
            p = pathlib.Path(name)
            ids.append(p.read_text().strip() if p.is_file() else None)
        print(combine(ids))
        return 0
    print(__doc__.split("\n\n")[1], file=sys.stderr)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
