#!/usr/bin/env python3
"""Synthesises the decal textures in assets/decals/ (ROADMAP R24.1), deterministically.

The `decals-courtyard` screenshot scene (assets/scenes/decals_courtyard.json)
and the decal docs use them: a worn painted arrow, a branching crack, an oil
stain, a round metal drain grate and a moss patch. Each is RGBA albedo (the
alpha is the decal's shape) plus, where the decal has them, a tangent-space
normal map (glTF convention: +X right, +Y toward the image's top) and a
glTF-packed ORM (G roughness, B metallic).

    scripts/gen-decal-textures.py [OUT_DIR]   (default assets/decals)

Standard library only (Python 3.8+); the same bytes on every run.
"""
import math
import random
import struct
import sys
import zlib
from pathlib import Path

SIZE = 256


def write_png(path, size, rgba):
    """rgba: flat list of 0..255 ints, rows top to bottom."""
    raw = bytearray()
    stride = size * 4
    for y in range(size):
        raw.append(0)
        raw.extend(bytes(rgba[y * stride:(y + 1) * stride]))

    def chunk(kind, data):
        body = kind + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)

    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", size, size, 8, 6, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(bytes(raw), 9))
    png += chunk(b"IEND", b"")
    path.write_bytes(png)


class Noise:
    """Tileable value noise on a lattice, fractal sums of it."""

    def __init__(self, seed, cells=8):
        rng = random.Random(seed)
        self.cells = cells
        self.v = [rng.random() for _ in range(cells * cells)]

    def value(self, u, v, freq=1):
        n = self.cells * freq
        x = u * n
        y = v * n
        x0 = int(math.floor(x))
        y0 = int(math.floor(y))
        fx = x - x0
        fy = y - y0
        sx = fx * fx * (3 - 2 * fx)
        sy = fy * fy * (3 - 2 * fy)

        def at(i, j):
            return self.v[(j % self.cells) * self.cells + (i % self.cells)]

        a = at(x0, y0) + (at(x0 + 1, y0) - at(x0, y0)) * sx
        b = at(x0, y0 + 1) + (at(x0 + 1, y0 + 1) - at(x0, y0 + 1)) * sx
        return a + (b - a) * sy

    def fbm(self, u, v, octaves=4):
        total, amp, norm = 0.0, 0.5, 0.0
        for o in range(octaves):
            total += amp * self.value(u, v, 1 << o)
            norm += amp
            amp *= 0.5
        return total / norm


def clamp01(x):
    return 0.0 if x < 0.0 else 1.0 if x > 1.0 else x


def smoothstep(a, b, x):
    t = clamp01((x - a) / (b - a))
    return t * t * (3 - 2 * t)


def byte(x):
    return int(round(clamp01(x) * 255.0))


def image(fn):
    """fn(u, v) -> (r, g, b, a) floats in 0..1, sampled at texel centres."""
    out = []
    for y in range(SIZE):
        for x in range(SIZE):
            out.extend(byte(c) for c in fn((x + 0.5) / SIZE, (y + 0.5) / SIZE))
    return out


def normal_map(height, strength):
    """Tangent-space normals from a height field (rows top to bottom)."""
    out = []
    for y in range(SIZE):
        for x in range(SIZE):
            hx = height[y * SIZE + min(x + 1, SIZE - 1)] - height[y * SIZE + max(x - 1, 0)]
            hy = height[min(y + 1, SIZE - 1) * SIZE + x] - height[max(y - 1, 0) * SIZE + x]
            # +Y points toward the image's top: rows grow downward.
            nx, ny, nz = -hx * strength, hy * strength, 1.0
            inv = 1.0 / math.sqrt(nx * nx + ny * ny + nz * nz)
            out.extend((byte(nx * inv * 0.5 + 0.5), byte(ny * inv * 0.5 + 0.5),
                        byte(nz * inv * 0.5 + 0.5), 255))
    return out


def sample(fn):
    return [fn((x + 0.5) / SIZE, (y + 0.5) / SIZE) for y in range(SIZE) for x in range(SIZE)]


# ---- arrow: white road paint, worn ------------------------------------------

def arrow_shape(u, v):
    """Signed coverage of an arrow pointing to the image's top (v = 0)."""
    x = u - 0.5
    head = v < 0.45
    if head:
        half = (v - 0.08) * 0.95  # widens downward from the tip at v = 0.08
        inside = v >= 0.08 and abs(x) <= half
        return 1.0 if inside else 0.0
    return 1.0 if abs(x) <= 0.12 and v <= 0.92 else 0.0


def arrow():
    wear = Noise(11, 16)
    def albedo(u, v):
        cover = arrow_shape(u, v)
        worn = smoothstep(0.30, 0.45, wear.fbm(u, v, 5))
        a = cover * (0.25 + 0.75 * worn)
        return (0.86, 0.85, 0.80, a)
    def orm(u, v):
        return (1.0, 0.55 + 0.2 * wear.fbm(u, v), 0.0, 1.0)
    return image(albedo), image(orm)


# ---- crack: dark branching groove --------------------------------------------

def crack():
    rng = random.Random(23)
    depth = [0.0] * (SIZE * SIZE)

    def walk(x, y, angle, length, width):
        for _ in range(length):
            angle += rng.uniform(-0.35, 0.35)
            x += math.cos(angle)
            y += math.sin(angle)
            if not (2 <= x < SIZE - 2 and 2 <= y < SIZE - 2):
                return
            r = max(width, 0.6)
            for dy in range(-2, 3):
                for dx in range(-2, 3):
                    d = math.hypot(dx, dy)
                    if d <= r + 1.0:
                        i = (int(y) + dy) * SIZE + int(x) + dx
                        depth[i] = max(depth[i], clamp01(r + 1.0 - d))
            width *= 0.997
            if rng.random() < 0.012 and width > 0.8:
                walk(x, y, angle + rng.choice((-1, 1)) * rng.uniform(0.5, 1.1),
                     length // 2, width * 0.6)

    walk(20.0, 128.0, 0.1, 260, 1.8)
    walk(128.0, 128.0, -2.4, 150, 1.2)
    albedo = []
    for d in depth:
        albedo.extend((byte(0.06), byte(0.055), byte(0.05), byte(d)))
    height = [-d for d in depth]
    # The normal map reaches past the dark groove: its shoulders bend light.
    blurred = list(height)
    for _ in range(2):
        nxt = list(blurred)
        for y in range(1, SIZE - 1):
            for x in range(1, SIZE - 1):
                i = y * SIZE + x
                nxt[i] = (blurred[i] * 4 + blurred[i - 1] + blurred[i + 1] + blurred[i - SIZE]
                          + blurred[i + SIZE]) / 8.0
        blurred = nxt
    return albedo, normal_map(blurred, 3.0)


# ---- oil stain: dark, glossy ---------------------------------------------------

def stain():
    edge = Noise(41, 8)
    def albedo(u, v):
        r = math.hypot(u - 0.5, (v - 0.5) * 1.25) * 2.0
        wobble = 0.35 * (edge.fbm(u, v, 4) - 0.5)
        a = 1.0 - smoothstep(0.55, 0.9, r + wobble)
        core = 1.0 - smoothstep(0.0, 0.7, r)
        return (0.035 + 0.02 * core, 0.03, 0.028, 0.92 * a)
    def orm(u, v):
        r = math.hypot(u - 0.5, (v - 0.5) * 1.25) * 2.0
        return (1.0, 0.08 + 0.25 * smoothstep(0.3, 0.9, r), 0.0, 1.0)
    return image(albedo), image(orm)


# ---- drain grate: round metal plate with slots ---------------------------------

def grate_height(u, v):
    x = u - 0.5
    y = v - 0.5
    r = math.hypot(x, y)
    if r > 0.48:
        return 0.0
    h = 1.0 - smoothstep(0.44, 0.48, r) * 0.6  # bevelled rim
    if r < 0.40:
        # Parallel slots across the plate.
        slot = abs(((y + 0.5) * 9.0) % 1.0 - 0.5)
        if slot < 0.18 and abs(x) < math.sqrt(max(0.40 ** 2 - y * y, 0.0)) - 0.03:
            h = 0.15
    return h


def grate():
    rust = Noise(53, 8)
    heights = sample(grate_height)
    albedo = []
    orm = []
    for i, h in enumerate(heights):
        u = ((i % SIZE) + 0.5) / SIZE
        v = ((i // SIZE) + 0.5) / SIZE
        r = math.hypot(u - 0.5, v - 0.5)
        a = 1.0 - smoothstep(0.47, 0.49, r)
        rusty = smoothstep(0.55, 0.75, rust.fbm(u, v, 5))
        slot = h < 0.2
        base = (0.05, 0.05, 0.05) if slot else (0.42 + 0.2 * rusty, 0.40 + 0.05 * rusty, 0.38 - 0.1 * rusty)
        albedo.extend((byte(base[0]), byte(base[1]), byte(base[2]), byte(a)))
        metal = 0.0 if slot else 1.0 - 0.8 * rusty
        rough = 0.9 if slot else 0.35 + 0.5 * rusty
        orm.extend((255, byte(rough), byte(metal), 255))
    return albedo, normal_map(heights, 6.0), orm


# ---- moss: green patch for a wall ------------------------------------------------

def moss():
    n = Noise(67, 8)
    def albedo(u, v):
        r = math.hypot(u - 0.5, v - 0.5) * 2.0
        grow = n.fbm(u, v, 5)
        a = smoothstep(0.42, 0.6, grow + 0.35 * (1.0 - r)) * (1.0 - smoothstep(0.85, 1.0, r))
        g = 0.18 + 0.12 * n.fbm(u * 3 % 1.0, v * 3 % 1.0, 3)
        return (0.07 + 0.05 * grow, g, 0.04, a)
    def orm(u, v):
        return (1.0, 0.95, 0.0, 1.0)
    return image(albedo), image(orm)


def main():
    out = Path(sys.argv[1]) if len(sys.argv) > 1 else Path("assets/decals")
    out.mkdir(parents=True, exist_ok=True)
    a, o = arrow()
    write_png(out / "arrow_albedo.png", SIZE, a)
    write_png(out / "arrow_orm.png", SIZE, o)
    a, nrm = crack()
    write_png(out / "crack_albedo.png", SIZE, a)
    write_png(out / "crack_normal.png", SIZE, nrm)
    a, o = stain()
    write_png(out / "oil_stain_albedo.png", SIZE, a)
    write_png(out / "oil_stain_orm.png", SIZE, o)
    a, nrm, o = grate()
    write_png(out / "grate_albedo.png", SIZE, a)
    write_png(out / "grate_normal.png", SIZE, nrm)
    write_png(out / "grate_orm.png", SIZE, o)
    a, o = moss()
    write_png(out / "moss_albedo.png", SIZE, a)
    write_png(out / "moss_orm.png", SIZE, o)


if __name__ == "__main__":
    main()
