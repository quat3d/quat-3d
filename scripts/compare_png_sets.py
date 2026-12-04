#!/usr/bin/env python3
"""Compares two sets of CI screenshots scene by scene (ROADMAP S11.5): e.g.
the lavapipe renders of a commit against the same commit's renders on a
Modal GPU, before the owner re-blesses the look targets.

    scripts/compare_png_sets.py <reference dir> <candidate dir> [--markdown OUT]
    scripts/compare_png_sets.py --self-test

Reads the 8-bit RGB PNGs scripts/ppm_to_png.py writes (filter type 0 per
row) and, for each scene in both directories, prints the mean absolute
difference per channel, the largest one and the share of channels off by
more than 2; scenes in only one set are listed too. Editor captures differ
in the status bar's frame time on every run, so --ignore-bottom N skips each
image's bottom N rows (scaled with the image).

Each set's renderer comes from its renderer.txt (scripts/renderer_id.py;
lavapipe when absent) and heads the table. --same-renderer (a PR against
master: like with like) refuses, exit 2, two sets drawn by different
renderers, whose differences would be the renderer's, not the change's.
"""

from __future__ import annotations

import argparse
import pathlib
import struct
import sys
import tempfile
import zlib

PNG_MAGIC = b"\x89PNG\r\n\x1a\n"


def read_png(path: pathlib.Path) -> tuple[int, int, bytes]:
    """(width, height, RGB bytes) of an 8-bit RGB, non-interlaced PNG whose
    rows use filter 0 (what ppm_to_png.py writes). Other PNGs raise."""
    data = path.read_bytes()
    if not data.startswith(PNG_MAGIC):
        raise ValueError(f"{path}: not a PNG")
    pos, width, height, idat = 8, 0, 0, b""
    while pos < len(data):
        length, kind = struct.unpack(">I4s", data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + length]
        pos += 12 + length
        if kind == b"IHDR":
            width, height, depth, colour, _, _, interlace = struct.unpack(">IIBBBBB", body)
            if (depth, colour, interlace) != (8, 2, 0):
                raise ValueError(f"{path}: not 8-bit RGB non-interlaced")
        elif kind == b"IDAT":
            idat += body
        elif kind == b"IEND":
            break
    raw = zlib.decompress(idat)
    stride = width * 3
    rows = []
    for y in range(height):
        row = raw[y * (stride + 1):(y + 1) * (stride + 1)]
        if row[0] != 0:
            raise ValueError(f"{path}: row {y} uses PNG filter {row[0]}, only 0 is read")
        rows.append(row[1:])
    return width, height, b"".join(rows)


def compare(a: tuple[int, int, bytes], b: tuple[int, int, bytes],
            ignore_bottom: int = 0) -> dict:
    (wa, ha, pa), (wb, hb, pb) = a, b
    if (wa, ha) != (wb, hb):
        return {"size": f"{wa}x{ha} vs {wb}x{hb}"}
    rows = max(0, ha - ignore_bottom)
    n = rows * wa * 3
    if n == 0:
        return {"mean": 0.0, "max": 0, "over2": 0.0}
    total = biggest = over = 0
    for i in range(n):
        d = abs(pa[i] - pb[i])
        total += d
        if d > biggest:
            biggest = d
        if d > 2:
            over += 1
    return {"mean": total / n, "max": biggest, "over2": 100.0 * over / n}


def compare_dirs(ref: pathlib.Path, cand: pathlib.Path, ignore_bottom: int = 0,
                 editor_scenes: set[str] | None = None) -> list[tuple[str, dict]]:
    names = sorted({p.stem for p in ref.glob("*.png")} | {p.stem for p in cand.glob("*.png")})
    out = []
    for name in names:
        r, c = ref / f"{name}.png", cand / f"{name}.png"
        if not r.is_file() or not c.is_file():
            out.append((name, {"missing": "reference" if not r.is_file() else "candidate"}))
            continue
        skip = ignore_bottom if editor_scenes is None or name in editor_scenes else 0
        out.append((name, compare(read_png(r), read_png(c), skip)))
    return out


def renderer_of(directory: pathlib.Path) -> str:
    """The set's renderer.txt (lavapipe for sets from before it existed)."""
    f = directory / "renderer.txt"
    return f.read_text().strip() if f.is_file() else "lavapipe"


def markdown(rows: list[tuple[str, dict]], ref_label: str, cand_label: str) -> str:
    lines = [f"Renderers: {ref_label} vs {cand_label}", "",
             "| scene | mean abs diff | max | channels > 2 |", "|---|---|---|---|"]
    for name, m in rows:
        if "missing" in m:
            lines.append(f"| {name} | only in {cand_label if m['missing'] == 'reference' else ref_label} | | |")
        elif "size" in m:
            lines.append(f"| {name} | size differs: {m['size']} | | |")
        else:
            lines.append(f"| {name} | {m['mean']:.2f} | {m['max']} | {m['over2']:.1f}% |")
    return "\n".join(lines) + "\n"


def _write_png(path: pathlib.Path, w: int, h: int, pixels: bytes) -> None:
    raw = b"".join(b"\x00" + pixels[y * w * 3:(y + 1) * w * 3] for y in range(h))

    def chunk(kind: bytes, body: bytes) -> bytes:
        return (struct.pack(">I", len(body)) + kind + body
                + struct.pack(">I", zlib.crc32(kind + body) & 0xFFFFFFFF))
    path.write_bytes(PNG_MAGIC + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
                     + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))


def _self_test() -> int:
    failures = []
    with tempfile.TemporaryDirectory() as tmp:
        a, b = pathlib.Path(tmp, "a"), pathlib.Path(tmp, "b")
        a.mkdir()
        b.mkdir()
        _write_png(a / "same.png", 2, 2, bytes([10] * 12))
        _write_png(b / "same.png", 2, 2, bytes([10] * 12))
        _write_png(a / "diff.png", 2, 2, bytes([10] * 12))
        _write_png(b / "diff.png", 2, 2, bytes([10] * 6 + [20] * 6))  # bottom row +10
        _write_png(a / "only.png", 1, 1, bytes(3))
        res = dict(compare_dirs(a, b))
        if res["same"] != {"mean": 0.0, "max": 0, "over2": 0.0}:
            failures.append(f"same: {res['same']}")
        if res["diff"]["max"] != 10 or abs(res["diff"]["over2"] - 50.0) > 1e-9:
            failures.append(f"diff: {res['diff']}")
        if res["only"] != {"missing": "candidate"}:
            failures.append(f"only: {res['only']}")
        if dict(compare_dirs(a, b, ignore_bottom=1))["diff"]["max"] != 0:
            failures.append("ignore-bottom did not skip the bottom row")
        if "| diff | 5.00 | 10 | 50.0% |" not in markdown(list(res.items()), "a", "b"):
            failures.append("markdown row")
        (b / "renderer.txt").write_text("nvidia-l4\n")
        if (renderer_of(a), renderer_of(b)) != ("lavapipe", "nvidia-l4"):
            failures.append("renderer.txt")
        if main([str(a), str(b), "--same-renderer"]) != 2:
            failures.append("--same-renderer accepted two renderers")
    for f in failures:
        print(f"compare_png_sets self-test: {f}", file=sys.stderr)
    if not failures:
        print("compare_png_sets self-test: ok", file=sys.stderr)
    return 1 if failures else 0


def main(argv: list[str]) -> int:
    p = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    p.add_argument("reference", nargs="?")
    p.add_argument("candidate", nargs="?")
    p.add_argument("--ignore-bottom", type=int, default=0,
                   help="skip each image's bottom N rows (editor status bar)")
    p.add_argument("--editor-scenes", default="",
                   help="comma-separated scenes --ignore-bottom applies to (default: all)")
    p.add_argument("--markdown", help="also write the table here")
    p.add_argument("--same-renderer", action="store_true",
                   help="refuse (exit 2) sets drawn by different renderers (renderer.txt)")
    p.add_argument("--self-test", action="store_true")
    args = p.parse_args(argv)
    if args.self_test:
        return _self_test()
    if not args.reference or not args.candidate:
        p.error("reference and candidate directories are required")
    editors = set(filter(None, args.editor_scenes.split(","))) or None
    ref, cand = pathlib.Path(args.reference), pathlib.Path(args.candidate)
    ref_r, cand_r = renderer_of(ref), renderer_of(cand)
    if args.same_renderer and ref_r != cand_r:
        print(f"compare_png_sets: the reference was drawn by {ref_r}, the candidate by "
              f"{cand_r}: compare runs of the same renderer", file=sys.stderr)
        return 2
    rows = compare_dirs(ref, cand, args.ignore_bottom, editors)
    table = markdown(rows, f"reference `{ref_r}`", f"candidate `{cand_r}`")
    print(table, end="")
    if args.markdown:
        pathlib.Path(args.markdown).write_text(table)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
