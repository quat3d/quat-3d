#!/usr/bin/env python3
"""Gives the engine's built-in assets their `.meta` files (ROADMAP E2.2,
docs/design/asset-db.md D5 and the owner's Q4: committed, fixed GUIDs).

    scripts/gen-builtin-asset-metas.py            # write the missing metas
    scripts/gen-builtin-asset-metas.py --check    # list them, exit 1 if any

Run it once for the first commit and again only when an asset is added: it
creates a meta only where there is none and never rewrites an existing one, so
GUIDs, once committed, are frozen (a built-in's id must not change between
engine versions). The meta text is byte-identical to what the engine writes
(engine/asset_db/asset_meta.hpp: serialize_meta), and the kinds follow
src/asset/asset_kind.cpp. Shaders (.slang) and text/markdown files are not
assets the AssetManager loads and get no meta; hidden files are skipped.
"""

import argparse
import json
import secrets
import sys
from pathlib import Path

# src/asset/asset_kind.cpp's table, minus the kinds that get no meta.
KINDS = {
    ".gltf": "model", ".glb": "model",
    ".png": "texture", ".jpg": "texture", ".jpeg": "texture", ".ktx2": "texture", ".exr": "texture",
    ".hdr": "hdri",
    ".wav": "audio", ".flac": "audio", ".mp3": "audio", ".ogg": "audio",
    ".json": "data",
    ".lua": "script", ".cube": "lut",
    ".ttf": "font", ".otf": "font",
}


def kind_of(path: Path) -> str | None:
    kind = KINDS.get(path.suffix.lower())
    if kind == "data":
        # A saved scene is a `scene` (asset.list's content check): {"entities": [...]}.
        try:
            doc = json.loads(path.read_text(encoding="utf-8"))
            if isinstance(doc, dict) and isinstance(doc.get("entities"), list):
                return "scene"
        except (OSError, ValueError):
            pass
    return kind


def meta_text(guid: str, kind: str) -> str:
    return (f'{{\n  "format": 1,\n  "guid": "{guid}",\n  "kind": "{kind}",\n  "import": {{}}\n}}\n')


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--root", default="assets", help="folder to scan (default: assets)")
    parser.add_argument("--check", action="store_true", help="only report files without a meta")
    args = parser.parse_args()
    root = Path(args.root)
    if not root.is_dir():
        print(f"error: no folder '{root}' (run from the repository root)", file=sys.stderr)
        return 2
    missing = []
    for path in sorted(root.rglob("*")):
        if not path.is_file() or path.name.startswith(".") or path.suffix == ".meta":
            continue
        if any(part.startswith(".") for part in path.relative_to(root).parts):
            continue
        kind = kind_of(path)
        meta = path.with_name(path.name + ".meta")
        if kind is None or meta.exists():
            continue
        missing.append((path, meta, kind))
    for path, meta, kind in missing:
        if args.check:
            print(f"missing: {meta}")
        else:
            meta.write_text(meta_text(secrets.token_hex(16), kind), encoding="utf-8", newline="\n")
            print(f"wrote {meta}")
    if args.check and missing:
        print(f"{len(missing)} asset(s) without a .meta: run scripts/gen-builtin-asset-metas.py", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
