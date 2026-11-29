#!/usr/bin/env python3
"""quat-3d's icon set from its one source, assets/branding/quat-3d.svg (#236).

Generate (needs rsvg-convert, from librsvg: apt install librsvg2-bin /
brew install librsvg):

    python3 -I scripts/gen-branding-icons.py

writes, next to the SVG:
  png/quat-3d-<size>.png  16 .. 1024 px: the runtime window icon, Linux
                          hicolor icons, the macOS iconset (packaging builds
                          AppIcon.icns from these with iconutil)
  quat-3d.ico             16/24/32/48/64/256, PNG-compressed entries (the
                          Windows executables embed it, packaging/windows)
  icons.json              the SVG's SHA-256 and every output's, so a check can
                          tell a stale icon set from a current one

Check (no renderer needed; the branding_icons CTest runs it):

    python3 -I scripts/gen-branding-icons.py --check

fails when a size is missing or has the wrong dimensions, when a file differs
from what icons.json records, or when the SVG changed since the set was
generated.
"""

import argparse
import hashlib
import json
import pathlib
import shutil
import struct
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
BRANDING = ROOT / "assets" / "branding"
SVG = BRANDING / "quat-3d.svg"
PNG_DIR = BRANDING / "png"
ICO = BRANDING / "quat-3d.ico"
MANIFEST = BRANDING / "icons.json"

PNG_SIZES = [16, 24, 32, 48, 64, 128, 256, 512, 1024]
ICO_SIZES = [16, 24, 32, 48, 64, 256]
PNG_SIGNATURE = b"\x89PNG\r\n\x1a\n"


def png_path(size: int) -> pathlib.Path:
    return PNG_DIR / f"quat-3d-{size}.png"


def sha256(path: pathlib.Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def png_dimensions(data: bytes) -> tuple[int, int]:
    """Width and height from a PNG's IHDR chunk; (0, 0) when not a PNG."""
    if len(data) < 24 or not data.startswith(PNG_SIGNATURE) or data[12:16] != b"IHDR":
        return (0, 0)
    return struct.unpack(">II", data[16:24])


def ico_bytes(images: list[bytes]) -> bytes:
    """An ICO container holding PNG-compressed images (Windows Vista and later)."""
    header = struct.pack("<HHH", 0, 1, len(images))
    offset = len(header) + 16 * len(images)
    entries = b""
    for data in images:
        w, h = png_dimensions(data)
        # 256 is stored as 0 in the one-byte width / height fields.
        entries += struct.pack("<BBBBHHII", w % 256, h % 256, 0, 0, 1, 32, len(data), offset)
        offset += len(data)
    return header + entries + b"".join(images)


def ico_sizes(data: bytes) -> list[int]:
    """The square sizes of an ICO's images, read from the embedded PNGs."""
    if len(data) < 6:
        return []
    reserved, kind, count = struct.unpack("<HHH", data[:6])
    if reserved != 0 or kind != 1:
        return []
    sizes = []
    for i in range(count):
        entry = data[6 + 16 * i: 22 + 16 * i]
        if len(entry) < 16:
            return []
        _, _, _, _, _, _, length, offset = struct.unpack("<BBBBHHII", entry)
        w, h = png_dimensions(data[offset: offset + length])
        if w != h or w == 0:
            return []
        sizes.append(w)
    return sizes


def generate() -> int:
    renderer = shutil.which("rsvg-convert")
    if renderer is None:
        print("rsvg-convert not found (apt install librsvg2-bin / brew install librsvg)",
              file=sys.stderr)
        return 1
    version = subprocess.run([renderer, "--version"], check=True, capture_output=True,
                             text=True).stdout.strip()
    PNG_DIR.mkdir(parents=True, exist_ok=True)
    for size in PNG_SIZES:
        subprocess.run([renderer, "--width", str(size), "--height", str(size),
                        "--keep-aspect-ratio", "--output", str(png_path(size)), str(SVG)],
                       check=True)
    ICO.write_bytes(ico_bytes([png_path(s).read_bytes() for s in ICO_SIZES]))
    manifest = {
        "source": SVG.name,
        "source_sha256": sha256(SVG),
        "renderer": version,
        "png": {str(s): sha256(png_path(s)) for s in PNG_SIZES},
        "ico": {"sizes": ICO_SIZES, "sha256": sha256(ICO)},
    }
    MANIFEST.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(f"wrote {len(PNG_SIZES)} PNGs, {ICO.name} and {MANIFEST.name} ({version})")
    return 0


def check() -> int:
    errors = []
    try:
        manifest = json.loads(MANIFEST.read_text(encoding="utf-8"))
    except (OSError, ValueError) as e:
        print(f"cannot read {MANIFEST}: {e}", file=sys.stderr)
        return 1
    if not isinstance(manifest, dict):
        print(f"{MANIFEST} is not a JSON object", file=sys.stderr)
        return 1
    if manifest.get("source_sha256") != sha256(SVG):
        errors.append(f"{SVG.name} changed since the icons were generated")
    pngs = manifest.get("png") if isinstance(manifest.get("png"), dict) else {}
    for size in PNG_SIZES:
        path = png_path(size)
        if not path.is_file():
            errors.append(f"missing {path.relative_to(ROOT)}")
            continue
        if png_dimensions(path.read_bytes()) != (size, size):
            errors.append(f"{path.relative_to(ROOT)} is not {size}x{size}")
        if pngs.get(str(size)) != sha256(path):
            errors.append(f"{path.relative_to(ROOT)} differs from {MANIFEST.name}")
    ico = manifest.get("ico") if isinstance(manifest.get("ico"), dict) else {}
    if not ICO.is_file():
        errors.append(f"missing {ICO.relative_to(ROOT)}")
    else:
        if ico_sizes(ICO.read_bytes()) != ICO_SIZES:
            errors.append(f"{ICO.name} does not hold the sizes {ICO_SIZES}")
        if ico.get("sha256") != sha256(ICO):
            errors.append(f"{ICO.name} differs from {MANIFEST.name}")
    for e in errors:
        print(f"branding icons: {e}", file=sys.stderr)
    if errors:
        print("regenerate with: python3 -I scripts/gen-branding-icons.py", file=sys.stderr)
        return 1
    print(f"branding icons: {len(PNG_SIZES)} PNG sizes and the .ico match {SVG.name}")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--check", action="store_true",
                        help="verify the generated set instead of writing it")
    args = parser.parse_args()
    return check() if args.check else generate()


if __name__ == "__main__":
    sys.exit(main())
