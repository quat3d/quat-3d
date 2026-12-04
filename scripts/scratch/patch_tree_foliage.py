#!/usr/bin/env python3
"""Scratch (#455 wind-trees video): adds quat_foliage extras to the twig materials
of the cooked Poly Haven tree GLBs (the cook manifests carry no foliage block).

    patch_tree_foliage.py GLB...
"""
import json, struct, sys

FOLIAGE = {"quat_foliage": {
    "transmission": 0.65, "scatter": 0.6, "wrap": 0.4, "canopy_extinction": 0.0,
    "flutter": 0.05, "flutter_hz": 1.6,
    "wind": {"bend": 0.03, "branch": 0.14, "sway": 0.4, "frequency_hz": 0.35}}}

for path in sys.argv[1:]:
    b = open(path, "rb").read()
    magic, ver, total = struct.unpack("<4sII", b[:12])
    jlen, jtype = struct.unpack("<I4s", b[12:20])
    assert magic == b"glTF" and jtype == b"JSON"
    j = json.loads(b[20:20 + jlen])
    rest = b[20 + jlen:]
    n = 0
    for m in j["materials"]:
        if "twig" in m.get("name", ""):
            m["extras"] = {**m.get("extras", {}), **FOLIAGE}
            n += 1
    js = json.dumps(j, separators=(",", ":")).encode()
    js += b" " * (-len(js) % 4)
    out = b"glTF" + struct.pack("<II", ver, 12 + 8 + len(js) + len(rest)) \
        + struct.pack("<I4s", len(js), b"JSON") + js + rest
    open(path, "wb").write(out)
    print(path, "twig materials patched:", n)
