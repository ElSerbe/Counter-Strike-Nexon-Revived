"""Prop Hunt on the game's own maps: the Studio map files laid over them (Data/Studio/resources/tmpl_real_<map>.vxl) and their
list, Data/Studio/realmaps.json.

Prop Hunt (mode 49) only works with a Studio map loaded: its rules, its props and the hiders' bodies are the block world's. A Studio
map is blocks over an empty .bsp (vxl_empty); botassist (studio_base_map.inl) starts one of the game's maps in its place when the
map's slot has a "base". The file made here holds what that needs and nothing of the game's: the places where players start, as
PLAYER_SPAWN devices, and Studio props spread over the map for the hiders to pass for.

A block is 40 units and the block (0, 0, 0) is at -7680 -7680 -3840 of the .bsp, which can't be moved: a prop only goes where
the map's floor is near a block's lower side (it may sink 12 units into it, which can't be told), next to a wall, and where it closes no way.
Usage: gen_real_maps.py <game folder> [map...]     (the maps come out of the game's archives with nartool)
"""
import json
import os
import random
import re
import struct
import subprocess
import sys
import tempfile
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import numpy as np

import gen_vxl

MOD = Path(__file__).resolve().parent.parent
STUDIO = MOD / "server" / "CSNZ_Server" / "bin" / "Data" / "Studio"
MAPS = {
    "de_dust2": ("Dust 2", "sand"), "de_dust": ("Dust", "sand"), "de_inferno": ("Inferno", "town"), "de_aztec": ("Aztec", "wild"),
    "de_nuke": ("Nuke", "plant"), "de_train": ("Train", "plant"), "de_cbble": ("Cobblestone", "wild"), "cs_italy": ("Italy", "town"),
    "cs_office": ("Office", "office"), "cs_assault": ("Assault", "plant"), "cs_militia": ("Militia", "town"), "cs_estate": ("Estate", "town"),
}
# one block each, or (id, blocks high): voxel/VoxelProp.json; the upper half of a tall one has its own id there ("group")
BOXES = [446, 447, 508, 1313, 1448, 603, 724, 726]
DRUMS = [486, 518, 519]
PROPS = {
    "sand": BOXES + DRUMS + [326, 395, 328, 563, 1568, (1569, 2), (1586, 2), 1581],
    "town": BOXES + [486, 326, 328, 549, 513, 1317, 994, 993, 1214, 1298, (512, 2), (1347, 2), (1348, 2), (1586, 2)],
    "wild": BOXES + [486, 563, 1564, 1568, (1569, 2), (1586, 2), 1567, (473, 2), (474, 2), 1539],
    "plant": BOXES + DRUMS + [513, 549, 563, 511, (512, 2), (1699, 2), (1772, 2), (1773, 2), 1203, (1204, 2)],
    "office": [508, 511, (512, 2), 513, 545, 549, 551, 598, 1298, 1214, 994, 993, 328, 1317] + [603, (528, 2), (1347, 2)],
}
SPAWN, SPAWN_TOP = 81, 3
TOPS = {473: 4, 474: 4, 512: 4, 528: 360, 1569: 360, 1586: 360, 1699: 360, 1772: 360, 1773: 360, 1204: 594, 1347: 3, 1348: 3}
STEP, NX, NY, NZ = 40, 384, 384, 192
WORLD = np.array([-7680, -7680, -3840])
SOLID, WATER = -2, (-3, -4, -5)
CLOSED = {"func_wall", "func_breakable", "func_pushable", "func_conveyor", "func_wall_toggle", "func_door", "func_door_rotating",
          "func_illusionary_solid", "func_plat", "func_train", "func_button", "momentary_door"}


class Bsp:
    def __init__(self, b):
        lump = lambda i: struct.unpack_from("<2i", b, 4 + 8 * i)
        raw = lambda i: b[lump(i)[0]:sum(lump(i))]
        assert struct.unpack_from("<i", b)[0] == 30
        self.entities = [dict(re.findall(r'"([^"]*)"\s+"([^"]*)"', e)) for e in re.findall(r"\{[^{}]*\}", raw(0).decode("latin1"))]
        self.planes = np.frombuffer(raw(1), "<f4").reshape(-1, 5)[:, :4].astype(float)
        nodes = np.frombuffer(raw(5), np.dtype([("plane", "<i4"), ("kids", "<i2", 2), ("rest", "V16")]))
        self.plane, self.kids = nodes["plane"], nodes["kids"].astype(int)
        self.leaf = np.frombuffer(raw(10), np.dtype([("c", "<i4"), ("rest", "V24")]))["c"]
        self.models = [struct.unpack_from("<9f7i", raw(14), i * 64) for i in range(lump(14)[1] // 64)]

    def at(self, head, p):
        """what each of the points is in, by a model's tree"""
        n = np.full(len(p), head)
        while True:
            go = np.flatnonzero(n >= 0)
            if not len(go):
                return self.leaf[~n]
            pl = self.planes[self.plane[n[go]]]
            n[go] = self.kids[n[go], (np.einsum("ij,ij->i", pl[:, :3], p[go]) < pl[:, 3]).astype(int)]

    def closed(self, p):
        r = self.at(self.models[0][9], p)
        for e in self.entities:
            m = re.fullmatch(r"\*(\d+)", e.get("model", ""))
            if not m or e.get("classname") not in CLOSED:
                continue
            model = self.models[int(m[1])]
            q = p - np.array([float(v) for v in e.get("origin", "0 0 0").split()])
            near = np.flatnonzero(np.all((q >= model[0:3]) & (q <= model[3:6]), axis=1))
            if len(near):
                inside = near[self.at(model[9], q[near]) == SOLID]
                r[inside] = SOLID
        return r


class Cells:
    """the map in blocks, each looked at (4 x 4 points every 4 units up) the first time it's asked for"""

    def __init__(self, bsp):
        self.bsp = bsp
        self.known = {}  # cell: (how many of the 16 points are solid at each of the 10 heights, water)
        at, up = [5, 15, 25, 35], range(2, 40, 4)
        self.points = np.array([(x, y, z) for z in up for x in at for y in at], float)

    def look(self, cells):
        new = [c for c in dict.fromkeys(cells) if c not in self.known]
        for i in range(0, len(new), 4096):
            part = new[i:i + 4096]
            p = (np.array(part) * STEP + WORLD)[:, None, :] + self.points[None]
            r = self.bsp.closed(p.reshape(-1, 3).astype(float)).reshape(len(part), 10, 16)
            for c, solid, water in zip(part, (r == SOLID).sum(2), np.isin(r, WATER).any((1, 2))):
                self.known[c] = solid, bool(water)

    def solid(self, c):
        if c not in self.known:
            self.look([c])
        return self.known[c][0]

    def wet(self, c):
        return self.known[c][1]

    def free(self, c):
        return not self.solid(c).any()

    def stand(self, c):
        x, y, z = c
        return self.free(c) and self.free((x, y, z + 1)) and self.solid((x, y, z - 1)).max() >= 6


def lay(name, bsp, props):
    rng = random.Random(name)
    cells = Cells(bsp)

    def floor(x, y, z):
        """how far below the block's lower side most of it has a floor, in units; None past a block"""
        below = cells.solid((x, y, z - 1))
        return next((d * 4 for d in range(10) if below[9 - d] >= 12), None)

    starts = [np.array([float(v) for v in e["origin"].split()]) for e in bsp.entities
              if e.get("classname") in ("info_player_start", "info_player_deathmatch") and "origin" in e]
    spawns = []
    for s in starts:
        c = np.floor((s - (0, 0, 36) - WORLD) / STEP).astype(int)
        best = None
        for dz in (0, 1, -1, 2):
            for dx in (0, 1, -1):
                for dy in (0, 1, -1):
                    at = tuple(int(v) for v in c + (dx, dy, dz))
                    if cells.stand(at) and not cells.wet(at):
                        score = abs(dx) + abs(dy) + 2 * abs(dz)
                        if at not in spawns and (best is None or score < best[0]):
                            best = score, at
        if best:
            spawns.append(best[1])

    # everywhere the players can walk to
    def steps(x, y, z):
        for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            for dz in (0, 1, -1, -2, -3):
                c = x + dx, y + dy, z + dz
                if cells.stand(c):
                    yield c
                    break

    seen = set(spawns)
    todo = list(spawns)
    while todo:
        cells.look([(x + dx, y + dy, z + dz) for x, y, z in todo for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)) for dz in range(-4, 3)])
        todo = [c for c in dict.fromkeys(c for t in todo for c in steps(*t)) if c not in seen]
        seen.update(todo)

    # the props: on the floor, against a wall, with the ground around still joined
    put = {}
    base = {}  # the layer a prop stands in: its place's, or the one below when the floor is just over that one's lower side
    blocked = set()

    def joined(cell):
        x, y, z = cell
        around = set()
        for a in range(x - 2, x + 3):
            for b in range(y - 2, y + 3):
                for c in range(z - 2, z + 3):
                    if (a, b, c) in seen and (a, b, c) not in blocked and (a, b, c) != cell:
                        around.add((a, b, c))
        next_to = [c for c in steps(*cell) if c in around]
        if not next_to:
            return False
        got, q = {next_to[0]}, [next_to[0]]
        while q:
            for c in steps(*q.pop()):
                if c in around and c not in got:
                    got.add(c)
                    q.append(c)
        return all(c in got for c in next_to)

    places = []
    for c in sorted(seen):
        x, y, z = c
        d = floor(x, y, z)
        if d is None or 4 < d < 28 or cells.wet(c):
            continue
        walls = sum(bool((cells.solid((a, b, z)) >= 8).all()) for a, b in ((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)))
        if walls and all(max(abs(x - s[0]), abs(y - s[1])) > 2 or abs(z - s[2]) > 2 for s in spawns):
            places.append((c, walls, z if d <= 4 else z - 1))
    rng.shuffle(places)
    places.sort(key=lambda p: -p[1])  # corners first
    want = max(60, min(160, len(seen) // 18))
    groups = {}
    for (x, y, z), _, low in places:
        if len(put) >= want:
            break
        near = [p for p in put if abs(p[0] - x) + abs(p[1] - y) <= 6 and abs(p[2] - z) <= 2]
        # two or three together at most, then room until the next
        touching = [p for p in near if abs(p[0] - x) + abs(p[1] - y) == 1]
        if near and (not touching or len(near) > 2 or rng.random() < 0.5):
            continue
        if not joined((x, y, z)):
            continue
        prop = groups.get(touching[0]) if touching and rng.random() < 0.6 else rng.choice(props)
        groups[x, y, z] = prop
        put[x, y, z] = prop
        base[x, y, z] = low
        blocked.add((x, y, z))

    blocks = {}
    for c, prop in put.items():
        block, high = prop if isinstance(prop, tuple) else (prop, 1)
        c = c[0], c[1], base[c]
        blocks[c] = block
        for h in range(1, high):
            blocks[c[0], c[1], c[2] + h] = TOPS[block]
    for x, y, z in spawns[:32]:
        blocks[x, y, z] = SPAWN
        blocks[x, y, z + 1] = SPAWN_TOP
    chunks = {}
    for (x, y, z), b in blocks.items():
        chunks.setdefault((x // 16, y // 16, z // 16), [0] * 4096)[z % 16 * 256 + y % 16 * 16 + x % 16] = b
    line = (f"{name}: {len(spawns)} of {len(starts)} starts, {len(seen)} blocks of floor, {len(places)} places, {len(put)} props")
    return chunks, line


def make(name, bsp):
    chunks, line = lay(name, Bsp(bsp), PROPS[MAPS[name][1]])
    body = gen_vxl.world([gen_vxl.chunk(*c, v) for c, v in sorted(chunks.items())])
    body = body.replace(gen_vxl.binary("gamemode", struct.pack("<I", 39)), gen_vxl.binary("gamemode", struct.pack("<I", 49)))
    body = body.replace(gen_vxl.binary("fog_on", b"\x01"), gen_vxl.binary("fog_on", b"\x00"))
    raw = gen_vxl.pack(body)
    assert gen_vxl.unpack(raw) == body
    (STUDIO / "resources" / f"tmpl_real_{name}.vxl").write_bytes(raw)
    return line


def main():
    game = Path(sys.argv[1])
    names = sys.argv[2:] or list(MAPS)
    with tempfile.TemporaryDirectory() as temp:
        listing = Path(temp) / "files.txt"
        listing.write_text("\n".join(f"maps/{m}.bsp" for m in names))
        for _ in range(2):  # (it once closed by itself right after starting)
            subprocess.run([MOD / "tools" / "nartool" / "nartool.exe", game / "Bin", game, temp, f"@{listing}"], cwd=game / "Bin",
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            if all((Path(temp) / "maps" / f"{m}.bsp").exists() for m in names):
                break
        with ProcessPoolExecutor(min(4, os.cpu_count() or 1)) as pool:
            for line in pool.map(make, names, [(Path(temp) / "maps" / f"{m}.bsp").read_bytes() for m in names]):
                print(line, flush=True)
    rows = [json.dumps({"id": f"real_{m}", "title": f"{t} (real map)", "base": m, "resource_id": f"tmpl_real_{m}", "resource_mode": 49,
                        "resource_max_player": 24, "creator_nickname": "Studio",
                        "description": f"Prop Hunt on {m}: the game's own map, with Studio props to hide among."}) for m, (t, _) in MAPS.items()
            if (STUDIO / "resources" / f"tmpl_real_{m}.vxl").exists()]
    (STUDIO / "realmaps.json").write_text('{\n\t"maps": [\n\t\t' + ",\n\t\t".join(rows) + "\n\t]\n}\n", encoding="utf-8", newline="\n")


if __name__ == "__main__":
    main()
