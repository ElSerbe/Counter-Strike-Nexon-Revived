"""Draws an ai_record recording (Bin/botassist_rec_<map>_<time>.csv, botassist's ai_record.inl) over its map, top down.

Writes into the output folder:
- paths.png: every bot's way through the recording (red T, blue CT, white the players), its shots (small red dots) and
  where it first noticed an enemy (yellow rings);
- frames/frame_NNNN.png: one picture every --step seconds: each bot a dot with a tick the way it looks, a line to whom
  it's about coloured by its state (yellow noticing, as long as how far it got; orange aiming in its reaction; red ready
  to fire; blue remembering), the players white;
- summary.txt: per bot, the share of its time in each state, its spots (how long each took), its shots.
The map comes from its .nav (the game's, v5) and .bsp (solid brushes). No libraries needed.

Usage: python gen_ai_record.py <rec.csv> --nav <map.nav> --bsp <map.bsp> -o <out dir> [--step 2] [--box x0 y0 x1 y1]
"""
import argparse
import csv
import math
import os
import re
import struct
import zlib

STATE_NAMES = ["game AI", "noticing", "aiming", "firing", "remembering", "botassist"]
STATE_COLORS = {1: (255, 220, 40), 2: (255, 140, 30), 3: (255, 40, 40), 4: (70, 130, 255), 5: (120, 255, 120)}
TEAM_COLORS = {1: (230, 70, 60), 2: (80, 140, 255)}


def read_nav(path):
    d = open(path, "rb").read()
    o = [0]

    def rd(f):
        v = struct.unpack_from(f, d, o[0])
        o[0] += struct.calcsize(f)
        return v
    magic, ver, _ = rd("<III")
    if magic != 0xFEEDFACE:
        raise SystemExit("not a .nav")
    if ver >= 5:
        (np_,) = rd("<H")
        for _ in range(np_):
            (ln,) = rd("<H")
            o[0] += ln
    (na,) = rd("<I")
    areas = []
    for _ in range(na):
        rd("<IB")
        lx, ly, lz, hx, hy, hz = rd("<6f")
        rd("<2f")
        for _d in range(4):
            (c,) = rd("<I")
            o[0] += 4 * c
        (hs,) = rd("<B")
        o[0] += hs * 17
        (ap,) = rd("<B")
        o[0] += ap * 14
        (ep,) = rd("<I")
        for _e in range(ep):
            o[0] += 10
            (sc,) = rd("<B")
            o[0] += sc * 5
        o[0] += 2
        areas.append((min(lx, hx), min(ly, hy), max(lx, hx), max(ly, hy), (lz + hz) / 2))
    return areas


def read_bsp_solids(path):
    if not path or not os.path.exists(path):
        return []
    b = open(path, "rb").read()
    lumps = [struct.unpack_from("<ii", b, 4 + 8 * i) for i in range(15)]
    txt = b[lumps[0][0]:lumps[0][0] + lumps[0][1]].decode("latin-1")
    mo, ml = lumps[14]
    models = [struct.unpack_from("<9f", b, mo + 64 * i) for i in range(ml // 64)]
    out = []
    for blk in re.findall(r"\{([^}]*)\}", txt):
        e = dict(re.findall(r'"([^"]*)"\s+"([^"]*)"', blk))
        m = e.get("model", "")
        if e.get("classname") in ("func_wall", "func_breakable") and m.startswith("*") and int(m[1:]) < len(models):
            mn = models[int(m[1:])]
            out.append((mn[0], mn[1], mn[3], mn[4]))
    return out


class Canvas:
    F = {"0": "111101101101111", "1": "010110010010111", "2": "111001111100111", "3": "111001111001111", "4": "101101111001001",
         "5": "111100111001111", "6": "111100111101111", "7": "111001001001001", "8": "111101111101111", "9": "111101111001111",
         ".": "000000000000010", "-": "000000111000000", "s": "000011100001110", " ": "000000000000000", ":": "000010000010000"}

    def __init__(self, box, width):
        self.minx, self.miny, self.maxx, self.maxy = box
        self.W = width
        self.S = width / (self.maxx - self.minx)
        self.H = max(1, int((self.maxy - self.miny) * self.S))
        self.img = bytearray(b"\x18\x1a\x20" * (self.W * self.H))

    def copy(self):
        c = Canvas.__new__(Canvas)
        c.__dict__.update(self.__dict__)
        c.img = bytearray(self.img)
        return c

    def px(self, x, y):
        return int((x - self.minx) * self.S), int((self.maxy - y) * self.S)

    def put(self, X, Y, c):
        if 0 <= X < self.W and 0 <= Y < self.H:
            i = 3 * (Y * self.W + X)
            self.img[i:i + 3] = bytes(c)

    def rect(self, x0, y0, x1, y1, c):
        X0, Y1 = self.px(x0, y0)
        X1, Y0 = self.px(x1, y1)
        for Y in range(max(0, Y0), min(self.H, Y1 + 1)):
            for X in range(max(0, X0), min(self.W, X1 + 1)):
                self.put(X, Y, c)

    def disc(self, x, y, r, c):
        X, Y = self.px(x, y)
        for dy in range(-r, r + 1):
            for dx in range(-r, r + 1):
                if dx * dx + dy * dy <= r * r:
                    self.put(X + dx, Y + dy, c)

    def ring(self, x, y, r, c):
        X, Y = self.px(x, y)
        for i in range(int(2 * math.pi * r) + 8):
            a = i / max(r, 1)
            self.put(int(X + r * math.cos(a)), int(Y + r * math.sin(a)), c)

    def line(self, x0, y0, x1, y1, c, w=1):
        X0, Y0 = self.px(x0, y0)
        X1, Y1 = self.px(x1, y1)
        n = max(abs(X1 - X0), abs(Y1 - Y0), 1)
        for i in range(n + 1):
            X = X0 + (X1 - X0) * i // n
            Y = Y0 + (Y1 - Y0) * i // n
            for a in range(-(w // 2), w // 2 + 1):
                self.put(X + a, Y, c)
                self.put(X, Y + a, c)

    def text(self, X, Y, s, c, k=2):
        for ch in s:
            g = self.F.get(ch, self.F[" "])
            for r in range(5):
                for q in range(3):
                    if g[r * 3 + q] == "1":
                        for a in range(k):
                            for bb in range(k):
                                self.put(X + q * k + a, Y + r * k + bb, c)
            X += 4 * k

    def save(self, path):
        raw = b"".join(b"\x00" + bytes(self.img[3 * self.W * y:3 * self.W * (y + 1)]) for y in range(self.H))

        def chunk(t, data):
            return struct.pack(">I", len(data)) + t + data + struct.pack(">I", zlib.crc32(t + data) & 0xFFFFFFFF)
        png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", self.W, self.H, 8, 2, 0, 0, 0))
        png += chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b"")
        open(path, "wb").write(png)


def base_map(areas, solids, box, width):
    c = Canvas(box, width)
    zs = sorted(a[4] for a in areas)
    zlo, zhi = zs[len(zs) // 50], zs[-len(zs) // 50 - 1]
    for a in sorted(areas, key=lambda a: a[4]):
        if a[2] < box[0] or a[0] > box[2] or a[3] < box[1] or a[1] > box[3]:
            continue
        t = min(max((a[4] - zlo) / max(zhi - zlo, 1), 0), 1)
        c.rect(a[0], a[1], a[2], a[3], (int(45 + 70 * t), int(55 + 70 * t), int(65 + 60 * t)))
    for s in solids:
        c.rect(s[0], s[1], s[2], s[3], (120, 80, 45))
    return c


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("rec")
    ap.add_argument("--nav", required=True)
    ap.add_argument("--bsp")
    ap.add_argument("-o", "--out", required=True)
    ap.add_argument("--step", type=float, default=2.0)
    ap.add_argument("--box", type=float, nargs=4)
    ap.add_argument("--width", type=int, default=1100)
    a = ap.parse_args()
    rows = []
    with open(a.rec, newline="", encoding="utf-8", errors="replace") as f:
        for r in csv.DictReader(f):
            try:
                r["t"] = float(r["t"])
                for k in ("x", "y", "z", "yaw", "pitch", "hp", "aware"):
                    r[k] = float(r[k])
                for k in ("team", "player", "state", "firing"):
                    r[k] = int(r[k])
                rows.append(r)
            except (ValueError, KeyError):
                pass
    if not rows:
        raise SystemExit("no rows")
    areas = read_nav(a.nav)
    solids = read_bsp_solids(a.bsp)
    if a.box:
        box = (min(a.box[0], a.box[2]), min(a.box[1], a.box[3]), max(a.box[0], a.box[2]), max(a.box[1], a.box[3]))
    else:
        xs = [r["x"] for r in rows] + [ar[0] for ar in areas] + [ar[2] for ar in areas]
        ys = [r["y"] for r in rows] + [ar[1] for ar in areas] + [ar[3] for ar in areas]
        box = (min(xs) - 150, min(ys) - 150, max(xs) + 150, max(ys) + 150)
    os.makedirs(os.path.join(a.out, "frames"), exist_ok=True)
    base = base_map(areas, solids, box, a.width)

    # paths, shots, first spots
    p = base.copy()
    by = {}
    for r in rows:
        by.setdefault(r["name"], []).append(r)
    stats = {}
    for name, rs in by.items():
        col = (240, 240, 240) if rs[0]["player"] else TEAM_COLORS.get(rs[0]["team"], (200, 200, 200))
        for r0, r1 in zip(rs, rs[1:]):
            if r1["t"] - r0["t"] < 1.0 and math.dist((r0["x"], r0["y"]), (r1["x"], r1["y"])) < 400 and r1["hp"] > 0:
                p.line(r0["x"], r0["y"], r1["x"], r1["y"], col)
        st = stats.setdefault(name, {"time": [0.0] * 6, "spots": [], "shots": 0, "team": rs[0]["team"], "player": rs[0]["player"],
                                     "plans": {}, "still_shots": 0, "moving_shots": 0})
        noticing_since = {}
        prev = None
        for r in rs:
            if prev and r["t"] - prev["t"] < 1.0:
                st["time"][prev["state"]] += r["t"] - prev["t"]
            if r["firing"]:
                st["shots"] += 1
                p.disc(r["x"], r["y"], 2, (255, 60, 60))
                if prev and 0 < r["t"] - prev["t"] < 0.6:
                    moved = math.dist((r["x"], r["y"]), (prev["x"], prev["y"])) / (r["t"] - prev["t"])
                    st["still_shots" if moved < 60 else "moving_shots"] += 1
            plan = r.get("plan") or ""
            if plan and (not prev or (prev.get("plan") or "") != plan):
                st["plans"][plan] = st["plans"].get(plan, 0) + 1
            if r["state"] == 1 and (not prev or prev["state"] != 1):
                noticing_since["?"] = r["t"]
            if r["state"] in (2, 3) and (not prev or prev["state"] not in (2, 3)):
                t0 = noticing_since.pop("?", None)
                st["spots"].append((r["about"], (r["t"] - t0) if t0 is not None else None))
                p.ring(r["x"], r["y"], 6, (255, 220, 40))
            prev = r
    p.text(6, 6, "%ds" % int(rows[-1]["t"] - rows[0]["t"]), (230, 230, 230))
    p.save(os.path.join(a.out, "paths.png"))

    # frames
    t0, t1 = rows[0]["t"], rows[-1]["t"]
    frames = 0
    t = t0
    while t <= t1:
        c = base.copy()
        latest = {}
        for r in rows:
            if t - 0.3 <= r["t"] <= t:
                latest[r["name"]] = r
        pos = {n: (r["x"], r["y"]) for n, r in latest.items()}
        for n, r in latest.items():
            if r["hp"] <= 0:
                continue
            col = (240, 240, 240) if r["player"] else TEAM_COLORS.get(r["team"], (200, 200, 200))
            if r["state"] in STATE_COLORS and r["about"] in pos:
                ax, ay = pos[r["about"]]
                f = r["aware"] if r["state"] == 1 else 1.0
                c.line(r["x"], r["y"], r["x"] + (ax - r["x"]) * f, r["y"] + (ay - r["y"]) * f, STATE_COLORS[r["state"]],
                       3 if r["state"] == 3 else 1)
            elif r["state"] == 4 and r["about"] in pos:
                c.line(r["x"], r["y"], pos[r["about"]][0], pos[r["about"]][1], STATE_COLORS[4])
            c.disc(r["x"], r["y"], 4, col)
            yaw = math.radians(r["yaw"])
            c.line(r["x"], r["y"], r["x"] + math.cos(yaw) * 90, r["y"] + math.sin(yaw) * 90, col)
            if r["firing"]:
                c.ring(r["x"], r["y"], 7, (255, 60, 60))
        c.text(6, 6, "%.1fs" % (t - t0), (230, 230, 230))
        c.save(os.path.join(a.out, "frames", "frame_%04d.png" % frames))
        frames += 1
        t += a.step

    with open(os.path.join(a.out, "summary.txt"), "w") as f:
        f.write("%s: %.0f s, %d rows, %d frames every %.1f s\n\n" % (os.path.basename(a.rec), t1 - t0, len(rows), frames, a.step))
        for name, st in sorted(stats.items(), key=lambda kv: (kv[1]["player"], kv[1]["team"], kv[0])):
            total = sum(st["time"]) or 1
            parts = ", ".join("%s %.0f%%" % (STATE_NAMES[i], 100 * v / total) for i, v in enumerate(st["time"]) if v > 0)
            spots = [s for s in st["spots"] if s[1] is not None]
            sp = ("%d spots, %.2f s on average" % (len(spots), sum(s[1] for s in spots) / len(spots))) if spots else "%d spots" % len(st["spots"])
            plans = ", ".join("%s %d" % kv for kv in sorted(st["plans"].items())) or "none"
            f.write("%-10s %s team %d: %s; %s; %d firing samples (%d standing, %d moving); lost sight: %s\n" % (
                name, "player" if st["player"] else "bot", st["team"], parts, sp, st["shots"], st["still_shots"], st["moving_shots"], plans))
    print("wrote", os.path.join(a.out, "paths.png"), "and", frames, "frames, summary.txt")


if __name__ == "__main__":
    main()
