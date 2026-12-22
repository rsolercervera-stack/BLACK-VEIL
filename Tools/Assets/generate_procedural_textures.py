#!/usr/bin/env python3
"""BLACK VEIL offline procedural textures (100% original, stdlib only).

Generates tileable 512x512 PNGs (base color + derived normal maps) used as
the offline fallback when no CC0 texture has been downloaded yet:
concrete floor/wall, brushed metal plate, wood planks, gravel, hazard
stripes and a training-target face. Deterministic (seeded per texture).

Usage:
  python generate_procedural_textures.py [--out DIR] [--size 512]
Output (git-ignored): Tools/Assets/Generated/Textures/
"""
import argparse
import pathlib
import random
import struct
import zlib


def write_png(path, width, height, rows_rgb):
    """rows_rgb: list of bytes objects (width*3 each), no per-row filter bytes."""
    raw = b"".join(b"\x00" + row for row in rows_rgb)
    def chunk(tag, data):
        crc = zlib.crc32(tag + data) & 0xFFFFFFFF
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", crc)
    ihdr = struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b"")
    path.write_bytes(png)


def smoothstep(t):
    return t * t * (3.0 - 2.0 * t)


class TileableNoise:
    """Value-noise fbm with wrapped lattice (tileable)."""

    def __init__(self, size, seed):
        self.size = size
        self.layers = []
        rng = random.Random(seed)
        for cells in (4, 8, 16, 32, 64):
            grid = [[rng.random() for _ in range(cells)] for _ in range(cells)]
            self.layers.append((cells, grid))
        self.weights = [0.42, 0.26, 0.16, 0.10, 0.06]

    def layer_value(self, cells, grid, x, y):
        fx = x / self.size * cells
        fy = y / self.size * cells
        x0 = int(fx) % cells
        y0 = int(fy) % cells
        x1 = (x0 + 1) % cells
        y1 = (y0 + 1) % cells
        tx = smoothstep(fx - int(fx))
        ty = smoothstep(fy - int(fy))
        top = grid[y0][x0] * (1 - tx) + grid[y0][x1] * tx
        bottom = grid[y1][x0] * (1 - tx) + grid[y1][x1] * tx
        return top * (1 - ty) + bottom * ty

    def fbm(self, x, y):
        total = 0.0
        for weight, (cells, grid) in zip(self.weights, self.layers):
            total += weight * self.layer_value(cells, grid, x, y)
        return total


def height_to_normal_rows(height, size, strength):
    rows = []
    for y in range(size):
        row = bytearray()
        yu = (y - 1) % size
        yd = (y + 1) % size
        for x in range(size):
            xl = (x - 1) % size
            xr = (x + 1) % size
            dx = (height[y][xl] - height[y][xr]) * strength
            dy = (height[yd][x] - height[yu][x]) * strength  # DirectX convention
            inv = 1.0 / max(0.0001, (dx * dx + dy * dy + 1.0) ** 0.5)
            row += bytes((
                int((dx * inv * 0.5 + 0.5) * 255),
                int((dy * inv * 0.5 + 0.5) * 255),
                int((inv * 0.5 + 0.5) * 255),
            ))
        rows.append(bytes(row))
    return rows


def clamp255(v):
    return 0 if v < 0 else (255 if v > 255 else int(v))


def make_concrete(size, seed, base, formwork=False):
    noise = TileableNoise(size, seed)
    rng = random.Random(seed + 7)
    stains = [(rng.random() * size, rng.random() * size, size * (0.08 + rng.random() * 0.16)) for _ in range(5)]
    cracks = []
    for _ in range(4):
        cx, cy = rng.random() * size, rng.random() * size
        pts = []
        for _i in range(60):
            pts.append((int(cx) % size, int(cy) % size))
            cx += rng.uniform(-2.2, 2.2)
            cy += rng.uniform(-2.2, 2.2)
        cracks.append(pts)
    crack_set = set()
    for pts in cracks:
        crack_set.update(pts)
    rows = []
    height = [[0.0] * size for _ in range(size)]
    for y in range(size):
        row = bytearray()
        for x in range(size):
            v = noise.fbm(x, y)
            h = v
            val = base + (v - 0.5) * 0.34 + rng.uniform(-0.035, 0.035)
            for sx, sy, sr in stains:
                d = ((x - sx) ** 2 + (y - sy) ** 2) ** 0.5
                if d < sr:
                    val -= 0.10 * (1.0 - d / sr)
            if (x, y) in crack_set:
                val -= 0.22
                h -= 0.15
            if formwork and (y % (size // 4) < 2):
                val -= 0.06
            height[y][x] = h
            row += bytes((clamp255(val * 255), clamp255(val * 250), clamp255(val * 240)))
        rows.append(bytes(row))
    return rows, height


def make_metal(size, seed):
    noise = TileableNoise(size, seed + 11)
    rng = random.Random(seed + 13)
    scratches = []
    for _ in range(70):
        y0 = int(rng.random() * size)
        x0 = int(rng.random() * size)
        length = int(10 + rng.random() * 90)
        scratches.append((x0, y0, length))
    rows = []
    height = [[0.0] * size for _ in range(size)]
    for y in range(size):
        row = bytearray()
        for x in range(size):
            streak = noise.layer_value(64, noise.layers[4][1], x, int(y * 0.15) % size)
            v = 0.46 + (streak - 0.5) * 0.12 + rng.uniform(-0.02, 0.02)
            h = streak
            if x % (size // 2) < 2 or y % (size // 2) < 2:
                v -= 0.18  # panel seams
                h -= 0.1
            for sx, sy, ln in scratches:
                if sy == y and sx <= x < sx + ln:
                    v += 0.10
                    break
            if x in (14, size - 15) and y in (14, size - 15):
                v += 0.12  # rivet hints at corners
            height[y][x] = h
            row += bytes((clamp255(v * 250), clamp255(v * 255), clamp255(v * 262)))
        rows.append(bytes(row))
    return rows, height


def make_wood(size, seed):
    noise = TileableNoise(size, seed + 21)
    rng = random.Random(seed + 23)
    planks = size // 6
    tints = [0.82 + rng.random() * 0.32 for _ in range(6)]

    def ring_grain(x, y):
        return noise.layer_value(16, noise.layers[2][1], x, y)

    rows = []
    height = [[0.0] * size for _ in range(size)]
    for y in range(size):
        row = bytearray()
        plank = min(5, y // planks)
        for x in range(size):
            grain = ring_grain(x, y)
            v = (0.42 + grain * 0.20) * tints[plank]
            v += 0.05 * ((x * 0.9 + y * 2.0) % 11) / 11.0
            h = grain
            if y % planks < 2:
                v *= 0.45
                h -= 0.2
            if (x + plank * 37) % (size // 2) < 2:
                v *= 0.8
            height[y][x] = h
            row += bytes((clamp255(v * 285), clamp255(v * 215), clamp255(v * 150)))
        rows.append(bytes(row))
    return rows, height


def make_gravel(size, seed):
    rng = random.Random(seed + 31)
    grid = [[0.42 + rng.uniform(-0.05, 0.05) for _ in range(size)] for _ in range(size)]
    stones = []
    for _ in range(size * 6):
        stones.append((rng.random() * size, rng.random() * size, 1.0 + rng.random() * 3.0, 0.3 + rng.random() * 0.45))
    rows = []
    height = [[0.0] * size for _ in range(size)]
    stone_map = {}
    for sx, sy, r, shade in stones:
        xi, yi, ri = int(sx), int(sy), int(r) + 1
        for yy in range(yi - ri, yi + ri + 1):
            for xx in range(xi - ri, xi + ri + 1):
                if (xx - sx) ** 2 + (yy - sy) ** 2 <= r * r:
                    stone_map[(xx % size, yy % size)] = shade
    for y in range(size):
        row = bytearray()
        for x in range(size):
            v = stone_map.get((x, y), grid[y][x])
            height[y][x] = v
            row += bytes((clamp255(v * 235), clamp255(v * 230), clamp255(v * 220)))
        rows.append(bytes(row))
    return rows, height


def make_hazard(size, seed):
    rng = random.Random(seed + 41)
    period = size // 8
    rows = []
    for y in range(size):
        row = bytearray()
        for x in range(size):
            stripe = ((x + y) // period) % 2 == 0
            grunge = rng.uniform(-0.05, 0.05)
            if stripe:
                r, g, b = 0.80 + grunge, 0.58 + grunge * 0.7, 0.07
            else:
                r = g = b = 0.09 + grunge * 0.4
            row += bytes((clamp255(r * 255), clamp255(g * 255), clamp255(b * 255)))
        rows.append(bytes(row))
    return rows, None


def make_target_face(size):
    rows = []
    cx = cy = size / 2.0
    rings = [(0.46, (0.10, 0.10, 0.10)), (0.38, (0.90, 0.88, 0.84)), (0.30, (0.10, 0.10, 0.10)),
             (0.22, (0.90, 0.88, 0.84)), (0.14, (0.10, 0.10, 0.10)), (0.07, (0.78, 0.12, 0.08))]
    for y in range(size):
        row = bytearray()
        for x in range(size):
            d = (((x - cx) / size) ** 2 + ((y - cy) / size) ** 2) ** 0.5
            r, g, b = 0.90, 0.88, 0.84
            for radius, color in rings:
                if d <= radius:
                    r, g, b = color
            if abs(x - cx) < 1.5 or abs(y - cy) < 1.5:
                if d < 0.48:
                    r = g = b = 0.10
            row += bytes((clamp255(r * 255), clamp255(g * 255), clamp255(b * 255)))
        rows.append(bytes(row))
    return rows, None


TEXTURES = [
    ("T_BV_ConcreteFloor", lambda s: make_concrete(s, 101, 0.52), 1.4),
    ("T_BV_ConcreteWall", lambda s: make_concrete(s, 211, 0.58, formwork=True), 1.2),
    ("T_BV_MetalPlate", lambda s: make_metal(s, 307), 0.8),
    ("T_BV_WoodPlanks", lambda s: make_wood(s, 401), 1.0),
    ("T_BV_Gravel", lambda s: make_gravel(s, 503), 1.6),
    ("T_BV_Hazard", lambda s: make_hazard(s, 601), None),
    ("T_BV_TargetFace", lambda s: make_target_face(s), None),
]


def main():
    parser = argparse.ArgumentParser(description="Generate BLACK VEIL procedural fallback textures.")
    root = pathlib.Path(__file__).resolve().parent
    parser.add_argument("--out", default=str(root / "Generated" / "Textures"))
    parser.add_argument("--size", type=int, default=512)
    args = parser.parse_args()
    out_dir = pathlib.Path(args.out)
    out_dir.mkdir(parents=True, exist_ok=True)
    for name, maker, normal_strength in TEXTURES:
        rows, height = maker(args.size)
        write_png(out_dir / (name + ".png"), args.size, args.size, rows)
        print("wrote %s.png" % name)
        if height is not None and normal_strength:
            nrows = height_to_normal_rows(height, args.size, normal_strength)
            write_png(out_dir / (name + "_N.png"), args.size, args.size, nrows)
            print("wrote %s_N.png (normal)" % name)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
