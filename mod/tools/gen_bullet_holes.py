#!/usr/bin/env python3
"""The marks bullets leave, by what they hit (issue 357): draws them and writes mod/tools/botassist/effects/csnzr_holes.wad.

The game has one kind, five black dots of 16 x 16 pixels for concrete, metal, wood and everything else. These are 128 x 128, four of each
kind, and botassist's bullet_holes.inl puts them at the size of a real one: the engine can draw a mark at any scale. Each is a picture of
256 colours in a WAD3 file, whose last colour (0, 0, 255) is what isn't painted.

    python gen_bullet_holes.py [--sheet picture.png]
"""
import os
import struct
import sys

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "botassist", "effects", "csnzr_holes.wad")
SIZE, BIG, EACH = 128, 512, 4
Y, X = np.mgrid[0:BIG, 0:BIG]
X = (X + 0.5) / BIG * 2 - 1
Y = (Y + 0.5) / BIG * 2 - 1


def smooth(rng, cells):
    """Soft noise from 0 to 1"""
    a = rng.random((cells + 1, cells + 1)).astype(np.float32)
    return np.asarray(Image.fromarray(a).resize((BIG, BIG), Image.BICUBIC))


def shape(rng, radius, rough, waves=9, x=1.0, y=1.0, turn=0.0):
    """How far inside of an uneven circle each place is: 1 in the middle, 0 at its edge, less outside"""
    c, s = np.cos(turn), np.sin(turn)
    u, v = (X * c + Y * s) / x, (-X * s + Y * c) / y
    a = np.arctan2(v, u)
    edge = np.ones_like(a)
    for k in range(2, waves):
        edge += rough / k ** 0.6 * rng.uniform(-1, 1) * np.cos(k * a + rng.uniform(0, 6.3))
    return 1 - np.hypot(u, v) / (radius * edge)


class Mark:
    def __init__(self, seed):
        self.rng = np.random.default_rng(seed)
        self.rgb = np.zeros((BIG, BIG, 3), np.float32)
        self.alpha = np.zeros((BIG, BIG), np.float32)

    def paint(self, where, colour, grain=0.0, light=0.0, soft=0.02):
        """Paints where it's over 0; light: lit from above, so the wall of a hole is dark at the top and bright below"""
        m = np.clip(where / soft + 0.5, 0, 1)
        c = np.ones((BIG, BIG, 3), np.float32) * np.array(colour, np.float32)
        if grain:
            c *= (1 + grain * ((0.6 * smooth(self.rng, 24) + 0.4 * smooth(self.rng, 60)) * 2 - 1))[..., None]
        if light:
            c *= (1 + light * np.clip(Y / (np.hypot(X, Y) + 0.08), -1, 1))[..., None]
        self.rgb = self.rgb * (1 - m[..., None]) + c * m[..., None]
        self.alpha = np.maximum(self.alpha, m)

    def dust(self, where, colour, most):
        """The same, in loose specks: more of them the further inside"""
        self.paint(np.where(smooth(self.rng, 62) < np.clip(where, 0, 1) * most, 1.0, -1.0), colour, 0.2, soft=0.5)

    def crack(self, angle, start, end, width, colour, wander=0.35):
        a, r, at = angle, start, []
        while r < end:
            at.append((np.cos(a) * r, np.sin(a) * r, width * (1 - 0.75 * (r - start) / (end - start))))
            r += 0.012
            a += self.rng.normal(0, wander) * 0.09
        m = np.full((BIG, BIG), -1.0)
        for x, y, w in at:
            m = np.maximum(m, w - np.hypot(X - x, Y - y))
        self.paint(m, colour, soft=0.012)

    def picture(self):
        a = np.asarray(Image.fromarray(self.alpha).resize((SIZE, SIZE), Image.BOX))
        c = np.stack([np.asarray(Image.fromarray(self.rgb[..., k] * self.alpha).resize((SIZE, SIZE), Image.BOX)) for k in range(3)], -1)
        c = c / np.maximum(a, 1e-3)[..., None]
        return np.clip(c, 0, 255).astype(np.uint8), a > 0.5


def chipped(m, stone, dark, chip, hole, cracks, rough):
    r = m.rng
    edge = shape(r, chip, rough, 13)
    m.dust(edge + 0.45, [c * 0.8 for c in stone], 0.35)
    m.paint(edge, stone, 0.3, 0.16)
    m.paint(shape(r, chip * 0.66, rough, 11), [c * 0.72 for c in stone], 0.35, 0.3)
    for _ in range(cracks):
        m.crack(r.uniform(0, 6.3), hole * 0.8, r.uniform(chip * 1.1, 0.95), 0.028, dark)
    m.paint(shape(r, hole * 1.25, 0.16), [c * 0.38 for c in stone], 0.3, 0.35)
    m.paint(shape(r, hole, 0.14), dark, 0.3)


def concrete(m):
    chipped(m, (168, 160, 146), (24, 22, 20), m.rng.uniform(0.6, 0.78), 0.27, m.rng.integers(0, 3), 0.16)


def tile(m):
    chipped(m, (206, 201, 190), (30, 27, 25), m.rng.uniform(0.42, 0.55), 0.2, m.rng.integers(4, 7), 0.22)


def metal(m):
    r = m.rng
    m.dust(shape(r, 0.95, 0.1), (46, 45, 45), 0.62)
    m.paint(shape(r, 0.56, 0.05), (150, 153, 158), 0.12, 0.42)
    m.paint(shape(r, 0.45, 0.05), (92, 94, 98), 0.12, -0.4)
    m.paint(shape(r, 0.36, 0.07), (9, 9, 10))


def wood(m):
    r = m.rng
    lean = r.uniform(-0.12, 0.12)
    for _ in range(26):  # splinters, along the grain
        x, up = r.normal(0, 0.17), r.choice((-1, 1))
        end, w = r.uniform(0.3, 0.92), r.uniform(0.022, 0.05)
        along = np.clip(Y * up / end, 0, 1)
        m.paint(np.where((Y * up > -0.05) & (Y * up < end), w * (1 - along) - np.abs(X - x * (1 + 0.5 * along) - lean * Y), -1), np.array((186, 145, 95)) * r.uniform(0.72, 1.1), 0.15, soft=0.012)
    m.paint(shape(r, 0.4, 0.14, 12, 0.85, 1.25, lean), (112, 74, 40), 0.35, 0.2)
    m.paint(shape(r, 0.28, 0.15, 12, 0.85, 1.3, lean), (26, 16, 9), 0.3)


def dirt(m):
    r = m.rng
    m.dust(shape(r, 1.0, 0.15), (84, 66, 45), 0.75)
    m.paint(shape(r, 0.55, 0.15), (72, 55, 37), 0.45, 0.2)
    m.paint(shape(r, 0.33, 0.18), (30, 22, 15), 0.4)


def snow(m):
    r = m.rng
    m.dust(shape(r, 0.95, 0.12), (186, 196, 212), 0.7)
    m.paint(shape(r, 0.58, 0.12), (160, 173, 194), 0.12, 0.2)
    m.paint(shape(r, 0.34, 0.14), (84, 97, 122), 0.2, 0.2)


def plastic(m):
    r = m.rng
    m.dust(shape(r, 0.8, 0.1), (40, 40, 42), 0.4)
    m.paint(shape(r, 0.5, 0.06, 7), (120, 120, 124), 0.05, 0.32)
    m.paint(shape(r, 0.38, 0.08, 7), (12, 12, 13), 0.2)


def glass(m):
    r = m.rng
    white, turn, rays = (228, 236, 240), r.uniform(0, 6.3), int(r.integers(9, 13))
    angles = [turn + 6.283 * (k + r.uniform(-0.3, 0.3)) / rays for k in range(rays)]
    for a in angles:
        m.crack(a, 0.05, r.uniform(0.55, 0.98), 0.016, white, 0.2)
    for ring in (0.24, 0.42):
        for k in range(rays):
            if r.random() < (0.8 if ring < 0.3 else 0.45):
                a, b = angles[k], angles[(k + 1) % rays] + (6.283 if k == rays - 1 else 0)
                p, q = np.array((np.cos(a), np.sin(a))) * ring * r.uniform(0.85, 1.1), np.array((np.cos(b), np.sin(b))) * ring * r.uniform(0.85, 1.1)
                t = np.clip(((X - p[0]) * (q - p)[0] + (Y - p[1]) * (q - p)[1]) / max(1e-6, ((q - p) ** 2).sum()), 0, 1)
                m.paint(0.011 - np.hypot(X - p[0] - t * (q - p)[0], Y - p[1] - t * (q - p)[1]), white, soft=0.01)
    m.dust(shape(r, 0.34, 0.2), white, 0.75)
    m.paint(shape(r, 0.13, 0.2), (240, 245, 248), 0.1)
    m.paint(shape(r, 0.085, 0.15), (24, 27, 30))


KINDS = {"c": concrete, "m": metal, "w": wood, "t": tile, "d": dirt, "p": plastic, "g": glass, "n": snow}  # (bullet_holes.inl knows them by these letters)


def lump(rgb, inside):
    im = Image.fromarray(rgb).quantize(255, method=Image.MEDIANCUT, dither=Image.NONE)
    px = np.asarray(im).copy()
    px[~inside] = 255
    pal = (bytes(im.getpalette()) + bytes(765))[:765] + b"\0\0\xff"
    return px, pal


def miptex(name, px, pal):
    levels = [px[:: 1 << k, :: 1 << k].tobytes() for k in range(4)]
    at, offs = 40, []
    for level in levels:
        offs.append(at)
        at += len(level)
    data = struct.pack("<16sII4I", name.encode(), SIZE, SIZE, *offs) + b"".join(levels) + struct.pack("<H", 256) + pal
    return data + bytes(-len(data) % 4)


def main():
    lumps, sheet = [], Image.new("RGB", (EACH * SIZE * 3, len(KINDS) * SIZE * 3))
    walls = {"c": (150, 142, 128), "m": (96, 104, 112), "w": (134, 96, 58), "t": (188, 184, 174), "d": (128, 104, 74), "p": (88, 90, 96), "g": (92, 116, 128), "n": (222, 228, 236)}
    for row, (k, draw) in enumerate(KINDS.items()):
        for n in range(EACH):
            m = Mark(1000 * row + n + 7)
            draw(m)
            rgb, inside = m.picture()
            px, pal = lump(rgb, inside)
            lumps.append(("{csnzr_%s%d" % (k, n + 1), miptex("{csnzr_%s%d" % (k, n + 1), px, pal)))
            seen = np.where(inside[..., None], rgb, np.array(walls[k], np.uint8)).astype(np.uint8)
            sheet.paste(Image.fromarray(seen).resize((SIZE * 3, SIZE * 3), Image.BILINEAR), (n * SIZE * 3, row * SIZE * 3))
    body, table, at = b"", b"", 12
    for name, data in lumps:
        table += struct.pack("<iiibbh16s", at, len(data), len(data), 0x43, 0, 0, name.encode())
        body += data
        at += len(data)
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, "wb") as f:
        f.write(struct.pack("<4sii", b"WAD3", len(lumps), at) + body + table)
    print("%s: %d marks, %d bytes" % (os.path.relpath(OUT, HERE), len(lumps), os.path.getsize(OUT)))
    if "--sheet" in sys.argv:
        sheet.save(sys.argv[sys.argv.index("--sheet") + 1])


if __name__ == "__main__":
    main()
