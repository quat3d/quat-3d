#!/usr/bin/env python3
"""Writes assets/meshes/morph/flapping_bird.gltf: a flamingo-pink bird whose
wings flap through two morph targets (#302, glTF 2.0 3.7.2.2).

    scripts/gen-morph-bird.py [OUT]       write the model (default: the asset)
    scripts/gen-morph-bird.py --check     fail when the committed asset is stale

Generated here, so it is CC0 like the rest of the repository's own data.
Nodes: Bird (the placed root, not animated) > Rig (bobs) > Body (plumage and
beak) and Wings. The wings' targets bend them up ("Up") and down ("Down"),
the tip more than the root, normals included; the "Flap" clip cycles the
weights with CUBICSPLINE keys (Catmull-Rom tangents, periodic) and bobs the
Rig with LINEAR keys, so it exercises weights, cubic and node animation.
Output is byte-stable: plain float32 packing and fixed JSON formatting.
"""

from __future__ import annotations

import base64
import json
import math
import pathlib
import struct
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
ASSET = ROOT / "assets" / "meshes" / "morph" / "flapping_bird.gltf"

PERIOD = 0.8  # seconds per wing beat
WING_SPAN = 0.85
WING_THICKNESS = 0.012
SHOULDER = (0.12, 0.06)  # |x|, y of the wing root
SPAN_STEPS, CHORD_STEPS = 12, 4
UP_DEG, DOWN_DEG = 70.0, -45.0


def norm(v):
    length = math.sqrt(sum(c * c for c in v))
    return tuple(c / length for c in v) if length > 0 else v


def sub(a, b):
    return tuple(x - y for x, y in zip(a, b))


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def dot(a, b):
    return sum(x * y for x, y in zip(a, b))


class Prim:
    def __init__(self):
        self.pos, self.nrm, self.idx = [], [], []

    def vertex(self, p, n):
        self.pos.append(tuple(p))
        self.nrm.append(tuple(norm(n)))
        return len(self.pos) - 1

    def tri(self, a, b, c, facing):
        """A triangle wound counter-clockwise as seen from `facing`."""
        n = cross(sub(self.pos[b], self.pos[a]), sub(self.pos[c], self.pos[a]))
        self.idx += [a, b, c] if dot(n, facing) >= 0 else [a, c, b]


def ellipsoid(prim, centre, radii, rings, segments):
    grid = []
    for i in range(rings + 1):
        theta = math.pi * i / rings
        row = []
        for j in range(segments):
            phi = 2.0 * math.pi * j / segments
            d = (math.sin(theta) * math.cos(phi), math.sin(theta) * math.sin(phi), math.cos(theta))
            p = tuple(c + r * k for c, r, k in zip(centre, radii, d))
            n = tuple(k / r for k, r in zip(d, radii))
            row.append(prim.vertex(p, n))
        grid.append(row)
    for i in range(rings):
        for j in range(segments):
            a, b = grid[i][j], grid[i][(j + 1) % segments]
            c, d = grid[i + 1][(j + 1) % segments], grid[i + 1][j]
            out = sub(prim.pos[a], centre)
            if i > 0:
                prim.tri(a, b, c, out)
            if i < rings - 1:
                prim.tri(a, c, d, out)


def cone(prim, base, tip, radius, segments):
    axis = norm(sub(tip, base))
    side = norm(cross(axis, (1.0, 0.0, 0.0)))
    up = cross(side, axis)
    ring = []
    for j in range(segments):
        a = 2.0 * math.pi * j / segments
        d = tuple(math.cos(a) * s + math.sin(a) * u for s, u in zip(side, up))
        p = tuple(b + radius * k for b, k in zip(base, d))
        ring.append((prim.vertex(p, d), d))
    for j in range(segments):
        (a, da), (b, db) = ring[j], ring[(j + 1) % segments]
        n = norm(tuple(x + y for x, y in zip(da, db)))
        t = prim.vertex(tip, n)
        prim.tri(a, b, t, n)


def bend(u, amplitude_deg):
    """The wing's angle at span fraction u: the tip bends more than the root."""
    return math.radians(amplitude_deg) * (0.55 * u + 0.45 * u * u)


def bent_mid(u, amplitude_deg, side):
    """Mid-surface point (x, y) at span fraction u of a wing bent by amplitude."""
    steps = 256
    x = y = 0.0
    for k in range(steps):
        t = u * (k + 0.5) / steps
        a = bend(t, amplitude_deg)
        x += math.cos(a) * u * WING_SPAN / steps
        y += math.sin(a) * u * WING_SPAN / steps
    return side * (SHOULDER[0] + x), SHOULDER[1] + y


def wing_normal(u, amplitude_deg, side):
    a = bend(u, amplitude_deg)
    return (-side * math.sin(a), math.cos(a), 0.0)


def wings():
    """Both wings (top and bottom faces) and their Up / Down deltas."""
    prim = Prim()
    targets = {UP_DEG: ([], []), DOWN_DEG: ([], [])}
    for side in (1.0, -1.0):
        for face in (1.0, -1.0):  # top, bottom
            grid = []
            for i in range(SPAN_STEPS + 1):
                u = i / SPAN_STEPS
                chord = 0.42 * (1.0 - u) + 0.12 * u
                leading = 0.20 - 0.10 * u
                row = []
                for j in range(CHORD_STEPS + 1):
                    z = leading - chord * j / CHORD_STEPS
                    x, y = bent_mid(u, 0.0, side)
                    n0 = tuple(face * c for c in wing_normal(u, 0.0, side))
                    p0 = (x + n0[0] * WING_THICKNESS / 2, y + n0[1] * WING_THICKNESS / 2, z)
                    row.append(prim.vertex(p0, n0))
                    for amp, (dp, dn) in targets.items():
                        bx, by = bent_mid(u, amp, side)
                        n1 = tuple(face * c for c in wing_normal(u, amp, side))
                        p1 = (bx + n1[0] * WING_THICKNESS / 2, by + n1[1] * WING_THICKNESS / 2, z)
                        dp.append(sub(p1, p0))
                        dn.append(sub(n1, n0))
                grid.append(row)
            facing = (0.0, face, 0.0)
            for i in range(SPAN_STEPS):
                for j in range(CHORD_STEPS):
                    a, b = grid[i][j], grid[i + 1][j]
                    c, d = grid[i + 1][j + 1], grid[i][j + 1]
                    prim.tri(a, b, c, facing)
                    prim.tri(a, c, d, facing)
    return prim, targets


class Buffer:
    def __init__(self):
        self.data = bytearray()
        self.views, self.accessors = [], []

    def add(self, fmt, values, count, acc_type, component=5126, target=None, bounds=False):
        while len(self.data) % 4:
            self.data.append(0)
        offset = len(self.data)
        self.data += struct.pack("<" + fmt * len(values), *values)
        view = {"buffer": 0, "byteOffset": offset, "byteLength": len(self.data) - offset}
        if target is not None:
            view["target"] = target
        self.views.append(view)
        acc = {"bufferView": len(self.views) - 1, "componentType": component, "count": count,
               "type": acc_type}
        if bounds:
            width = len(values) // count
            acc["min"] = [min(values[k::width]) for k in range(width)]
            acc["max"] = [max(values[k::width]) for k in range(width)]
            acc["min"] = [struct.unpack("<f", struct.pack("<f", v))[0] for v in acc["min"]]
            acc["max"] = [struct.unpack("<f", struct.pack("<f", v))[0] for v in acc["max"]]
        self.accessors.append(acc)
        return len(self.accessors) - 1

    def vec3s(self, vs, bounds=False, target=34962):
        flat = [c for v in vs for c in v]
        return self.add("f", flat, len(vs), "VEC3", target=target, bounds=bounds)

    def primitive(self, prim, material, targets=None):
        out = {"attributes": {"POSITION": self.vec3s(prim.pos, bounds=True),
                              "NORMAL": self.vec3s(prim.nrm)},
               "indices": self.add("H", prim.idx, len(prim.idx), "SCALAR", 5123, 34963),
               "material": material}
        if targets:
            out["targets"] = [{"POSITION": self.vec3s(dp, bounds=True, target=None),
                               "NORMAL": self.vec3s(dn, target=None)} for dp, dn in targets]
        return out


def catmull_rom(values, dt):
    """Periodic tangents (units per second) for keys whose last equals the first."""
    n = len(values) - 1
    out = []
    for k in range(len(values)):
        prev_v = values[(k - 1) % n] if k > 0 else values[n - 1]
        next_v = values[(k + 1) % n] if k < n else values[1]
        out.append((next_v - prev_v) / (2.0 * dt))
    return out


def model() -> dict:
    buf = Buffer()
    body = Prim()
    ellipsoid(body, (0.0, 0.0, 0.0), (0.16, 0.15, 0.42), 12, 16)
    ellipsoid(body, (0.0, 0.17, 0.43), (0.10, 0.10, 0.10), 8, 12)
    beak = Prim()
    cone(beak, (0.0, 0.15, 0.51), (0.0, 0.11, 0.66), 0.035, 10)
    wing, targets = wings()

    meshes = [
        {"name": "Body", "primitives": [buf.primitive(body, 0), buf.primitive(beak, 1)]},
        {"name": "Wings", "primitives": [buf.primitive(wing, 2, [targets[UP_DEG], targets[DOWN_DEG]])],
         "weights": [0.0, 0.0], "extras": {"targetNames": ["Up", "Down"]}},
    ]

    step = PERIOD / 4
    times = [step * k for k in range(5)]
    up = [1.0, 0.0, 0.0, 0.0, 1.0]
    down = [0.0, 0.0, 1.0, 0.0, 0.0]
    tu, td = catmull_rom(up, step), catmull_rom(down, step)
    weights = []
    for k in range(5):  # per key: in-tangents, values, out-tangents (Appendix C)
        weights += [tu[k], td[k], up[k], down[k], tu[k], td[k]]
    bob = [0.0, 0.03, 0.06, 0.03, 0.0]  # the downstroke lifts the body
    t_in = buf.add("f", times, 5, "SCALAR", target=None, bounds=True)
    w_out = buf.add("f", weights, len(weights), "SCALAR", target=None)
    b_out = buf.add("f", [c for y in bob for c in (0.0, y, 0.0)], 5, "VEC3", target=None)

    doc = {
        "asset": {"version": "2.0", "generator": "quat-3d scripts/gen-morph-bird.py",
                  "copyright": "CC0 1.0 Universal (generated)"},
        "scene": 0,
        "scenes": [{"nodes": [0]}],
        "nodes": [
            {"name": "Bird", "children": [1]},
            {"name": "Rig", "children": [2, 3]},
            {"name": "Body", "mesh": 0},
            {"name": "Wings", "mesh": 1},
        ],
        "meshes": meshes,
        "materials": [
            {"name": "Plumage", "pbrMetallicRoughness": {"baseColorFactor": [0.90, 0.42, 0.52, 1.0],
                                                          "metallicFactor": 0.0, "roughnessFactor": 0.75}},
            {"name": "Beak", "pbrMetallicRoughness": {"baseColorFactor": [0.08, 0.07, 0.07, 1.0],
                                                       "metallicFactor": 0.0, "roughnessFactor": 0.4}},
            {"name": "Wing", "pbrMetallicRoughness": {"baseColorFactor": [0.93, 0.50, 0.58, 1.0],
                                                       "metallicFactor": 0.0, "roughnessFactor": 0.8}},
        ],
        "animations": [{
            "name": "Flap",
            "samplers": [{"input": t_in, "output": w_out, "interpolation": "CUBICSPLINE"},
                         {"input": t_in, "output": b_out, "interpolation": "LINEAR"}],
            "channels": [{"sampler": 0, "target": {"node": 3, "path": "weights"}},
                         {"sampler": 1, "target": {"node": 1, "path": "translation"}}],
        }],
        "accessors": buf.accessors,
        "bufferViews": buf.views,
        "buffers": [{"byteLength": len(buf.data),
                     "uri": "data:application/octet-stream;base64," +
                            base64.b64encode(bytes(buf.data)).decode("ascii")}],
    }
    return doc


def render() -> bytes:
    return (json.dumps(model(), indent=1, sort_keys=False) + "\n").encode("utf-8")


def main(argv: list[str]) -> int:
    if argv == ["--check"]:
        if not ASSET.exists() or ASSET.read_bytes() != render():
            print(f"{ASSET.relative_to(ROOT)} is stale: run scripts/gen-morph-bird.py", file=sys.stderr)
            return 1
        return 0
    if len(argv) > 1 or (argv and argv[0].startswith("--")):
        print(__doc__, file=sys.stderr)
        return 2
    out = pathlib.Path(argv[0]) if argv else ASSET
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(render())
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
