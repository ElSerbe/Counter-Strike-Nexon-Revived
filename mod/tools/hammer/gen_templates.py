"""templates/*.map: the maps the launcher's Map Editor starts a new one from (New map...). Plain arenas drawn here, with every
entity a map of that kind needs: sealed, lit, and textured with the game's own .wad files. %WADS% is filled in by the launcher.
Usage: python gen_templates.py          (writes templates/, checks every brush)
"""
import os

HERE = os.path.dirname(os.path.abspath(__file__))
FLOOR, WALL, SKY, BOX, BOX_TOP, TRIGGER = "SandRoad", "csSandWall2", "sky", "SandCrtLrgSd", "SandCrtLrgTp", "AAATRIGGER"
WADS = ["halflife.wad", "cs_dust.wad"]


def face(a, b, c, texture, normal):
    # Valve 220: the texture's two axes lie on the face
    u, v = ("1 0 0", "0 -1 0") if normal == 2 else ("1 0 0", "0 0 -1") if normal == 1 else ("0 1 0", "0 0 -1")
    pts = " ".join("( %d %d %d )" % p for p in (a, b, c))
    return "%s %s [ %s 0 ] [ %s 0 ] 0 1 1" % (pts, texture, u, v)


def box(lo, hi, side, top=None, bottom=None):
    (x0, y0, z0), (x1, y1, z1) = lo, hi
    assert x0 < x1 and y0 < y1 and z0 < z1, (lo, hi)
    planes = [
        ((x0, y0, z0), (x0, y0 + 1, z0), (x0, y0, z0 + 1), 0, -1, side), ((x1, y0, z0), (x1, y0, z0 + 1), (x1, y0 + 1, z0), 0, 1, side),
        ((x0, y0, z0), (x0, y0, z0 + 1), (x0 + 1, y0, z0), 1, -1, side), ((x0, y1, z0), (x0 + 1, y1, z0), (x0, y1, z0 + 1), 1, 1, side),
        ((x0, y0, z0), (x0 + 1, y0, z0), (x0, y0 + 1, z0), 2, -1, bottom or side), ((x0, y0, z1), (x0, y0 + 1, z1), (x0 + 1, y0, z1), 2, 1, top or side),
    ]
    out = ["{"]
    for a, b, c, axis, sign, texture in planes:
        u, v = [a[i] - b[i] for i in range(3)], [c[i] - b[i] for i in range(3)]
        n = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
        assert n[axis] * sign > 0, (lo, hi, axis, sign, n)  # (a face seen from outside)
        out.append(face(a, b, c, texture, axis))
    return out + ["}"]


def entity(classname, brushes=(), **keys):
    out = ["{", '"classname" "%s"' % classname] + ['"%s" "%s"' % (k, v) for k, v in keys.items()]
    for b in brushes:
        out += b
    return out + ["}"]


def room(x, y, z, crates):
    """A closed room x by y by z inside, its floor at 0 and its middle at the origin, the sky for a ceiling."""
    a, b, t = x // 2, y // 2, 32
    walls = [
        box((-a, -b, -t), (a, b, 0), FLOOR), box((-a, -b, z), (a, b, z + t), SKY),
        box((-a - t, -b, -t), (-a, b, z + t), WALL), box((a, -b, -t), (a + t, b, z + t), WALL),
        box((-a - t, -b - t, -t), (a + t, -b, z + t), WALL), box((-a - t, b, -t), (a + t, b + t, z + t), WALL),
    ]
    for cx, cy, size in crates:
        walls.append(box((cx - size // 2, cy - size // 2, 0), (cx + size // 2, cy + size // 2, size if size < 128 else 128), BOX, BOX_TOP))
    return walls


def world(title, brushes):
    return entity("worldspawn", brushes, mapversion="220", wad="%WADS%", message=title, MaxRange="8192")


def sun():
    return entity("light_environment", origin="0 0 400", pitch="-60", angles="0 35 0", _light="255 235 200 180", _diffuse_light="170 190 220 60")


def spawns(classname, points, yaw, **keys):
    out = []
    for x, y in points:
        out += entity(classname, origin="%d %d 40" % (x, y), angles="0 %d 0" % yaw, **keys)
    return out


def grid(x, y, step, columns, rows):
    return [(x + step * c, y + step * (r - (rows - 1) / 2)) for c in range(columns) for r in range(rows)]


def standard():
    crates = [(0, 0, 192), (0, 300, 96), (0, -300, 96), (-400, 480, 128), (400, -480, 128), (-380, -520, 96), (380, 520, 96), (-120, 720, 128), (120, -720, 128)]
    out = world("New map", room(2560, 2048, 512, crates)) + sun()
    out += spawns("info_player_start", grid(-1180, 0, 96, 2, 8), 0) + spawns("info_player_deathmatch", grid(1084, 0, 96, 2, 8), 180)
    out += entity("func_buyzone", [box((-1280, -1024, 0), (-960, 1024, 128), TRIGGER)], team="2")
    out += entity("func_buyzone", [box((960, -1024, 0), (1280, 1024, 128), TRIGGER)], team="1")
    out += entity("func_bomb_target", [box((-500, 640, 0), (-200, 940, 128), TRIGGER)])
    out += entity("func_bomb_target", [box((-500, -940, 0), (-200, -640, 128), TRIGGER)])
    return out


def scenario(humans):
    crates = [(-700, 0, 192), (-700, 420, 128), (-700, -420, 128), (-250, 220, 96), (-250, -220, 96), (200, 560, 128), (200, -560, 128), (500, 0, 192), (900, 400, 128), (900, -400, 128)]
    out = world("New map", room(3584, 2048, 512, crates)) + sun()
    out += entity("info_player_start", origin="-1600 0 40", angles="0 0 0")
    out += spawns("playerspawn", grid(-1500, 0, 112, 2, 5), 0, id="1")
    for i, y in enumerate((-800, -480, -160, 160, 480, 800), 1):
        keys = {"id": str(i)}
        if humans:
            keys["path"] = str((i + 1) // 2)
        out += entity("zombiespawn", origin="1680 %d 40" % y, angles="0 180 0", **keys)
    if humans:
        for route, y in ((1, -420), (2, 0), (3, 420)):
            for x, dy, stand in ((560, 90, 0), (120, -90, 1), (-350, 60, 1)):
                out += entity("csnz_attackpoint", origin="%d %d 40" % (x, y + dy), angles="0 180 0", id=str(route), stand=str(stand))
    out += entity("func_buyzone", [box((-1792, -1024, 0), (-900, 1024, 128), TRIGGER)])
    return out


if __name__ == "__main__":
    os.makedirs(os.path.join(HERE, "templates"), exist_ok=True)
    for name, lines in (("standard", standard()), ("human_scenario", scenario(True)), ("zombie_scenario", scenario(False))):
        with open(os.path.join(HERE, "templates", name + ".map"), "w", newline="\r\n") as f:
            f.write("\n".join(lines) + "\n")
        print(name, sum(l.startswith('"classname"') for l in lines), "entities")
