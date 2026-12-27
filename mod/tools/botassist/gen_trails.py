#!/usr/bin/env python3
"""botassist: what recorded players teach the bots (the play data of play_record.inl, shared in the project's thread).

For each map with a mesh in nav/<map>.navtxt and recordings of people playing it:
  nav/<map>.trail   where people walked, a point every TRAIL_STEP u ("p x y z" lines). Zombie Escape's bots prefer the
                    mesh near it (modes/zombie_escape.inl ZeRouteCost), so they take the players' way, not any way.
  nav/<map>.links   the ways the mesh lacks that a player took: a jump over a gap, a drop off a ledge, a walk over
                    something the mesh has no floor for. The same file as the links drawn in game with wp_add / wp_link
                    (nav_tools.inl), all one way (the way the player went). A file with links from elsewhere (gen_nav.py
                    --gaps, drawn ones) keeps them: ours go between the "; learned" line and the end.
                    Also the jumps that cut a way the mesh has only much longer (SHORTCUT_FACTOR): a gap jumped instead of
                    the stairs round it, a roof's corner cut. Those start where the player left the ground and end where he
                    landed, with his speed then ("speed n": the run-up the bot takes before it, botassist.cpp NavTraverse).

For each map played in a zombie mode where players are the zombies (Original, Mutation, Hero...):
  nav/<map>.spots   where the recorded humans held out: "hold x y z seconds" lines, the places a player stayed at
                    (within SPOT_RADIUS for SPOT_MIN_STAY s or more, with zombies about), the longest held first. The
                    human bots' groups take these before the spots botassist picks from the mesh (zombie_holdout.inl).

For each map played in a mode fought with guns (Original, Deathmatch, Team Deathmatch, Gun Deathmatch, Fight Yard...):
                    "vantage x y z kills hits" lines in the same nav/<map>.spots: where recorded players stood when they
                    hit and killed from VANTAGE_FAR or further. The bots' snipers take their posts there first
                    (weapon_tactics.inl WtPickPost) and the roaming bots go there among their other places.

For each Zombie Escape map:
                    "press x y z yaw pitch rounds seconds" lines in the same nav/<map>.spots: where recorded humans
                    stood and looked when they pressed the use key (the map's buttons: gates, lifts, the radio), in how
                    many rounds, and when in the round (the middle of them). The human bots press those buttons first and
                    from there (modes/zombie_escape.inl ZeLearnedPresses); on a map with them, a button no player
                    pressed is left alone.

Movement tech (--tech): what the recordings show of how people move, for the bots' own moves: how fast they climb
ladders and with which keys (NavTraverse's fast climb comes from it), how often a jump gains speed in the air, how
often they land and jump again at once, and on Zombie Escape how much they run with the knife out.

Usage: python gen_trails.py <folder with play_*.jsonl, searched in depth> [--maps ze_] [--nav nav] [--dry] [--bsp <maps>]

With --bsp (a folder with the maps' .bsp) a jump with a wall of the map between its two ends is left out: the recordings
say where a player left the floor and where he stood next, not that he swam round the end of a wall in between.

A link is only made when: the player was alive 3 s later, walked it himself (not carried by a train or a boat: his own
speed explains the move), didn't teleport, and the mesh has no way from one end to the other about as short.
"""
import argparse, glob, heapq, json, math, os, sys

TRAIL_STEP = 64.0      # between two trail points
REACH_FACTOR = 3.0     # the mesh's way may be this much longer than the player's before a link is made
REACH_EXTRA = 300.0
WALL = 12.0            # a jump with more than this of the map's own between its ends, at every height, goes through a wall
SAME = 110.0           # two links of a kind whose ends are both this close are one
JUMP_MAX = 190.0       # the longest jump kept, edge to edge
TELEPORT = 420.0       # further than this between two samples: a teleport (or a new life)
CHAIN_STEP = 72.0      # between two points of a chain over ground the mesh lacks
HULL = 36.0            # origin above the feet (18 crouched)
SHORTCUT_MIN = 48.0    # a jump this long or more (flat) may be a shortcut
SHORTCUT_FACTOR = 2.0  # when the mesh's way between its two ends is longer than this many times the jump
SHORTCUT_EXTRA = 160.0 # plus this
SHORTCUT_DROP = 200.0  # landing at most this much lower (more is a drop, learned as one)
SHORTCUT_ALIVE = 3.0   # and the player still alive this long after landing


class Mesh:
    def __init__(self, path):
        self.areas = []   # x0 y0 z0 x1 y1 z1 neZ swZ
        self.ids = {}
        self.out = []
        raw = []
        rides = []
        for line in open(path, encoding="utf-8"):
            w = line.split()
            if not w or w[0] in ("#", "version"):
                continue
            if w[0] == "ride":
                rides.append((int(w[2]), int(w[3])))
                continue
            if not w[0].isdigit():
                continue
            self.ids[int(w[0])] = len(self.areas)
            self.areas.append([float(x) for x in w[2:10]])
            raw.append(w[10:14])
        for r in raw:
            s = set()
            for d in r:
                if d != "-":
                    s.update(int(x) for x in d.split(","))
            self.out.append(s)
        self.out = [{self.ids[i] for i in s if i in self.ids} for s in self.out]
        for a, b in rides:
            if a in self.ids and b in self.ids:
                self.out[self.ids[a]].add(self.ids[b])
        # a grid over the areas, to find the one under a point
        self.cell = 128.0
        self.grid = {}
        for i, a in enumerate(self.areas):
            for gx in range(int(math.floor((a[0] - 1) / self.cell)), int(math.floor((a[3] + 1) / self.cell)) + 1):
                for gy in range(int(math.floor((a[1] - 1) / self.cell)), int(math.floor((a[4] + 1) / self.cell)) + 1):
                    self.grid.setdefault((gx, gy), []).append(i)

    def z_at(self, a, x, y):
        w, h = a[3] - a[0], a[4] - a[1]
        u = min(max((x - a[0]) / w, 0), 1) if w > 0 else 0
        v = min(max((y - a[1]) / h, 0), 1) if h > 0 else 0
        north = a[2] + u * (a[6] - a[2])
        south = a[7] + u * (a[5] - a[7])
        return north + v * (south - north)

    def area_at(self, x, y, z, up=24.0, down=24.0):
        """the area whose floor is at the feet (z): within `down` under them or `up` over them"""
        best = None
        for i in self.grid.get((int(math.floor(x / self.cell)), int(math.floor(y / self.cell))), ()):
            a = self.areas[i]
            if a[0] - 1 <= x <= a[3] + 1 and a[1] - 1 <= y <= a[4] + 1:
                dz = z - self.z_at(a, x, y)
                if -up <= dz <= down and (best is None or abs(dz) < best[0]):
                    best = (abs(dz), i)
        return best[1] if best else None

    def center(self, i):
        a = self.areas[i]
        return ((a[0] + a[3]) / 2, (a[1] + a[4]) / 2, (a[2] + a[5]) / 2)

    def reach(self, a, b, limit):
        """whether the mesh leads from area a to b within about `limit` u"""
        if a == b or b in self.out[a]:
            return True
        ca = self.center(a)
        dist = {a: 0.0}
        heap = [(0.0, a)]
        while heap:
            d, cur = heapq.heappop(heap)
            if cur == b:
                return True
            if d > dist.get(cur, 1e18):
                continue
            c0 = self.center(cur)
            for nb in self.out[cur]:
                c1 = self.center(nb)
                nd = d + math.dist(c0, c1)
                if nd < dist.get(nb, 1e18) and nd <= limit + math.dist(ca, c0) * 0:
                    dist[nb] = nd
                    heapq.heappush(heap, (nd, nb))
        return False


ZOMBIE_MODES = {8, 9, 11, 14, 24, 44, 45, 54, 58}
SPOT_RADIUS = 140.0    # a stay: within this of where it began
SPOT_MIN_STAY = 20.0   # for this long
SPOT_MERGE = 320.0     # stays this close are one spot
SPOT_MIN_TOTAL = 40.0  # a spot is kept from this many seconds, all stays together
SPOT_MAX = 6


def stays(life):
    """(x, y, z, seconds) of each stay of a life with zombies about"""
    out = []
    i, n = 0, len(life)
    while i < n:
        a = life[i]
        j = i
        zombies = 0
        while j + 1 < n and math.dist((life[j + 1]["x"], life[j + 1]["y"]), (a["x"], a["y"])) < SPOT_RADIUS and abs(life[j + 1]["fz"] - a["fz"]) < 70:
            j += 1
            zombies += 1 if life[j].get("enemies") else 0
        t = life[j]["t"] - a["t"]
        if t >= SPOT_MIN_STAY and zombies > (j - i) / 2:
            k = life[i:j + 1]
            out.append((sum(s["x"] for s in k) / len(k), sum(s["y"] for s in k) / len(k), sorted(s["fz"] for s in k)[len(k) // 2], t))
            i = j + 1
        else:
            i += 1
    return out


def spots(all_stays):
    groups = []   # [x, y, z, seconds, stays]
    for x, y, z, t in sorted(all_stays, key=lambda s: -s[3]):
        for g in groups:
            if math.dist((x, y), (g[0], g[1])) < SPOT_MERGE and abs(z - g[2]) < 90:
                g[3] += t
                g[4] += 1
                break
        else:
            groups.append([x, y, z, t, 1])
    groups = [g for g in groups if g[3] >= SPOT_MIN_TOTAL]
    groups.sort(key=lambda g: -g[3])
    return groups[:SPOT_MAX]


GUN_MODES = {0, 1, 2, 3, 4, 5, 6, 7, 22, 31}
VANTAGE_FAR = 300.0    # a hit from this far or further counts
VANTAGE_MERGE = 180.0
VANTAGE_MAX = 12


def vantage_events(path):
    """(x, y, feet z, kill?) of each hit and kill the player made from afar in a recording"""
    out, last = [], None
    for line in open(path, encoding="utf-8", errors="replace"):
        try:
            o = json.loads(line)
        except ValueError:
            continue
        if o.get("k") == "s":
            last = o
        elif o.get("k") == "e" and o["ev"] in ("hit", "kill") and last and o.get("dist", 0) >= VANTAGE_FAR and o["t"] - last["t"] < 0.6:
            out.append((last["x"], last["y"], last["z"] - (18.0 if last["duck"] else HULL), o["ev"] == "kill"))
    return out


def vantages(events):
    groups = []   # [x, y, z, kills, hits]
    for x, y, z, kill in events:
        for g in groups:
            if math.dist((x, y), (g[0], g[1])) < VANTAGE_MERGE and abs(z - g[2]) < 60:
                n = g[3] + g[4]
                g[0], g[1] = (g[0] * n + x) / (n + 1), (g[1] * n + y) / (n + 1)
                g[3 if kill else 4] += 1
                break
        else:
            groups.append([x, y, z, 1 if kill else 0, 0 if kill else 1])
    groups = [g for g in groups if g[3] >= 2 or g[3] * 3 + g[4] >= 8]
    groups.sort(key=lambda g: -(g[3] * 3 + g[4]))
    return groups[:VANTAGE_MAX]


def tech(files):
    """prints what the recordings show of the players' movement tech"""
    climbs, jumps, hops, ze = [], [], [0, 0], {"run": 0, "knife": 0}
    for f in files:
        mode, prev, run, air, landed = -1, None, [], [], None
        for line in open(f, encoding="utf-8", errors="replace"):
            try:
                o = json.loads(line)
            except ValueError:
                continue
            k = o.get("k")
            if k == "start":
                mode, prev = o["mode"], None
            if k == "e" and o["ev"] == "land":
                landed = o["t"]
            if k == "e" and o["ev"] == "jump":
                hops[1] += 1
                hops[0] += 1 if landed is not None and 0 <= o["t"] - landed < 0.12 else 0
            if k != "s" or o["hp"] <= 0 or o["wpn"] == "":
                continue
            sp = math.hypot(o["vx"], o["vy"])
            if mode == 20 and sp > 150:
                ze["run"] += 1
                ze["knife"] += "knife" in o["wpn"]
            # a climb: on a ladder (version 2 says so; before it: off the ground, rising steadily, hardly moving sideways)
            on = o["mt"] == 5 if "mt" in o else (not o["ground"] and 120 < o["vz"] < 420 and sp < 120 and prev is not None
                                               and not prev["ground"] and abs(prev["vz"] - o["vz"]) < 25)
            if on and o["vz"] > 60:
                run.append(o)
            else:
                if len(run) >= 6:
                    keys = max(set(r["btn"] & 0x608 for r in run), key=[r["btn"] & 0x608 for r in run].count)
                    climbs.append((sum(r["vz"] for r in run) / len(run), keys, sum(r["pitch"] for r in run) / len(run)))
                run = []
            if not o["ground"]:
                air.append(sp)
            else:
                if len(air) >= 3 and air[0] > 200:
                    jumps.append(max(air) - air[0])
                air = []
            prev = o
    names = {8: "forward", 0x208: "forward + left", 0x408: "forward + right", 0x200: "left", 0x400: "right", 0: "no key"}
    print(f"movement tech, {len(files)} recordings")
    for keys in sorted(set(c[1] for c in climbs)):
        v = sorted(c[0] for c in climbs if c[1] == keys)
        pitch = sum(c[2] for c in climbs if c[1] == keys) / len(v)
        print("  ladders, %-16s %3d climbs: %.0f u/s (median %.0f, best %.0f), looking %.0f degrees up" %
              (names.get(keys, hex(keys)) + ":", len(v), sum(v) / len(v), v[len(v) // 2], v[-1], -pitch))
    if jumps:
        print("  running jumps: %d, %.0f%% gained more than 15 u/s in the air (strafing)" %
              (len(jumps), 100 * sum(1 for j in jumps if j > 15) / len(jumps)))
    if hops[1]:
        print("  jumps right after landing (bunny hops): %d of %d" % (hops[0], hops[1]))
    if ze["run"]:
        print("  Zombie Escape: running with the knife out %.0f%% of the time" % (100 * ze["knife"] / ze["run"]))


ZE_MODE = 20
IN_USE = 32
PRESS_MERGE = 72.0       # presses this close are the same button
PRESS_AGAIN = 4.0        # the same press held or repeated within this many seconds counts once


def press_events(path):
    """Zombie Escape: (round, seconds into it, x, y, z, yaw, pitch) of each press of the use key as a human"""
    out, mode, prev, last, rnd, start = [], -1, 0, None, 0, None
    for line in open(path, encoding="utf-8", errors="replace"):
        try:
            o = json.loads(line)
        except ValueError:
            continue
        k = o.get("k")
        if k == "start":
            mode = o["mode"]
            continue
        if k != "s" or mode != ZE_MODE:
            continue
        human = o["hp"] > 0 and o.get("team") == 2 and o["wpn"] != ""
        # a new round: the human back far from where it was (the start), alive with full health
        if last is None or (human and math.dist((o["x"], o["y"]), (last["x"], last["y"])) > 600 and o["t"] - last["t"] < 30):
            rnd += 1
            start = o["t"]
        b = o.get("btn", 0)
        if human and b & IN_USE and not prev & IN_USE:
            p = (rnd, o["t"] - start, o["x"], o["y"], o["z"], o.get("yaw", 0.0), o.get("pitch", 0.0))
            if not (out and out[-1][0] == rnd and p[1] - out[-1][1] < PRESS_AGAIN and math.dist(p[2:5], out[-1][2:5]) < PRESS_MERGE):
                out.append(p)
        prev, last = b, o
    return out


def presses(events):
    """the presses grouped by place: (x, y z, yaw, pitch, rounds, seconds into the round), in the order of the round"""
    groups = []
    for e in events:
        for g in groups:
            if math.dist(e[2:5], g["at"]) < PRESS_MERGE:
                g["ev"].append(e)
                break
        else:
            groups.append({"at": e[2:5], "ev": [e]})
    out = []
    for g in groups:
        ev = g["ev"]
        n = len(ev)
        x, y, z = (sum(e[i] for e in ev) / n for i in (2, 3, 4))
        # the view of the press nearest the middle (yaws don't average)
        mid = min(ev, key=lambda e: math.dist(e[2:5], (x, y, z)))
        secs = sorted(e[1] for e in ev)[n // 2]
        out.append((x, y, z, mid[5], mid[6], len({e[0] for e in ev}), secs))
    out.sort(key=lambda g: g[6])
    return out


def lives(path):
    """the samples of each life of the player in a recording, as a human: lists of dicts with the feet's place"""
    out, cur, mp, mode = [], [], None, -1
    def close():
        nonlocal cur
        if len(cur) > 20:
            out.append(cur)
        cur = []
    for line in open(path, encoding="utf-8", errors="replace"):
        try:
            o = json.loads(line)
        except ValueError:
            continue
        k = o.get("k")
        if k == "start":
            mp, mode = o["map"], o["mode"]
        elif k == "e" and o["ev"] in ("death", "spawn", "end"):
            close()
        elif k == "e" and o["ev"] == "ladder" and o.get("on") == 1 and cur and "x" in o:
            # where he got onto a ladder, kept on the sample before (a ladder reached by a jump: learn())
            cur[-1]["grab"] = (o["x"], o["y"], o["z"] - HULL)
        elif k == "s":
            if o["hp"] <= 0 or o["wpn"] == "":   # dead, or a zombie (no weapon model)
                close()
                continue
            o["fz"] = o["z"] - (18.0 if o["duck"] else HULL)
            if cur and (o["t"] < cur[-1]["t"] or o["t"] - cur[-1]["t"] > 2.0):
                close()
            cur.append(o)
    close()
    return mp, mode, out


def edge(mesh, p, q, up):
    """p moved toward q as far as the mesh's floor goes at p's height (the edge a jump or a drop starts from), 8 u back"""
    flat = math.dist(p[:2], q[:2])
    if flat < 1:
        return p
    ux, uy = (q[0] - p[0]) / flat, (q[1] - p[1]) / flat
    t, best = 0.0, 0.0
    while t <= flat:
        if mesh.area_at(p[0] + ux * t, p[1] + uy * t, p[2], up=up, down=24.0) is None:
            break
        best = t
        t += 4.0
    best = max(0.0, min(best, flat - 8.0) - 8.0) if best > 0 else 0.0
    return (p[0] + ux * best, p[1] + uy * best, p[2])


def add(links, stats, p, q, kind, speed=0.0):
    """a link, unless one of its kind already joins about the same two places (a jump: the fastest run-up of them kept)"""
    for i, (a, b, k, sp) in enumerate(links):
        if k == kind and math.dist(a, p) < SAME and math.dist(b, q) < SAME:
            if speed > sp:
                links[i] = (a, b, k, speed)
            return
    links.append((p, q, kind, speed))


def walled(world, p, q):
    """no way through for a crouched body, at any height a jump gets to (link_walls.inl does the same in the game)"""
    top, least = max(p[2], q[2]), math.inf
    for up in range(0, 80, 8):
        for za, zb in ((p[2], q[2]), (top, top)):
            a, b = (p[0], p[1], za + 19 + up), (q[0], q[1], zb + 19 + up)
            t, r = world.trace(3, a, b), world.trace(3, b, a)
            if t.startsolid or r.startsolid:
                continue
            least = min(least, math.dist(a, b) * max(0.0, 1.0 - t.fraction - r.fraction))
    return WALL < least < math.inf


def unwalled(bsp, links, stats):
    """the learned links without the jumps that go through a wall"""
    if not bsp or not os.path.exists(bsp):
        print(f"   {bsp or 'no --bsp'}: walls between the jumps' ends not looked for")
        return links
    import gen_nav
    world = gen_nav.Collision(gen_nav.Bsp(bsp))
    kept = [l for l in links if l[2] != "jump" or not walled(world, l[0], l[1])]
    if len(kept) < len(links):
        stats["through a wall"] = len(links) - len(kept)
    return kept


def learn(mesh, life, links, stats):
    """the links one life teaches, added to links: (from, to, kind)"""
    n = len(life)
    area = [mesh.area_at(s["x"], s["y"], s["fz"], up=24.0, down=24.0 if s["ground"] else 80.0) for s in life]
    last = None   # index of the last sample on the mesh, on the ground
    i = 0
    while i < n:
        s = life[i]
        if area[i] is None or not s["ground"]:
            i += 1
            continue
        if last is None:
            last = i
            i += 1
            continue
        a, b = area[last], area[i]
        p, q = life[last], s
        walked = sum(math.dist((life[j]["x"], life[j]["y"]), (life[j + 1]["x"], life[j + 1]["y"])) for j in range(last, i))
        if a != b and not mesh.reach(a, b, walked * REACH_FACTOR + REACH_EXTRA):
            ok = True
            why = ""
            # teleported, or carried by something that moves (his own speed doesn't explain the move)
            carried = 0
            for j in range(last, i):
                u, v = life[j], life[j + 1]
                step = math.dist((u["x"], u["y"], u["z"]), (v["x"], v["y"], v["z"]))
                dt = max(v["t"] - u["t"], 0.05)
                if step > TELEPORT:
                    ok, why = False, "teleport"
                own = max(math.hypot(u["vx"], u["vy"], u["vz"]), math.hypot(v["vx"], v["vy"], v["vz"]))
                if step > 24 and step / dt > own * 1.6 + 60:
                    carried += 1
            if ok and carried > max(1, (i - last) // 4):
                ok, why = False, "carried"
            # alive 3 s later
            if ok and not any(life[j]["t"] - s["t"] >= 3.0 for j in range(i, n)):
                ok, why = False, "end of life"
            if not ok:
                stats[why] = stats.get(why, 0) + 1
            else:
                # the chain: the mesh's last point, what he stood on between (off the mesh, on the ground), the mesh again
                chain = [last]
                for j in range(last + 1, i):
                    u = life[j]
                    if u["ground"] and area[j] is None and math.dist((u["x"], u["y"], u["fz"]), (life[chain[-1]]["x"], life[chain[-1]]["y"], life[chain[-1]]["fz"])) >= CHAIN_STEP:
                        chain.append(j)
                chain.append(i)
                for c0, c1 in zip(chain, chain[1:]):
                    u, v = life[c0], life[c1]
                    dz = v["fz"] - u["fz"]
                    between = life[c0:c1 + 1]
                    air = any(not w["ground"] for w in between)
                    jumped = any(w["btn"] & 2 for w in between) or (air and max(w["vz"] for w in between) > 120)
                    duck = sum(1 for w in between if w["duck"]) > len(between) / 2
                    flat = math.dist((u["x"], u["y"]), (v["x"], v["y"]))
                    if dz > 70 and flat < 60 and not jumped:
                        continue   # a ladder: botassist finds the map's ladders itself (BuildLadders)
                    elif dz < -64:
                        kind = "drop"
                    elif jumped and dz > -64:
                        kind = "jump"
                    elif duck:
                        kind = "crouch"
                    else:
                        kind = "walk"
                    if kind == "jump" and dz > 70:
                        # a ladder whose foot is out of reach, taken with a jump (ze_hitchhiking's gate ladders start 120 u
                        # up: players climb a tractor and jump onto them): the jump to where he caught it, then the climb.
                        # (Caught at the height he jumped from: a ladder with its foot on the floor, BuildLadders' business)
                        grab = next((w["grab"] for w in between if "grab" in w), None)
                        if grab and 24 <= grab[2] - u["fz"] <= 64 and math.dist((u["x"], u["y"]), grab[:2]) <= JUMP_MAX:
                            p0 = (u["x"], u["y"], u["fz"])
                            if area[c0] is not None:
                                p0 = edge(mesh, p0, grab, 24.0)
                            add(links, stats, p0, grab, "jump")
                            add(links, stats, grab, (v["x"], v["y"], v["fz"]), "ladder")
                            continue
                        stats["jump too high"] = stats.get("jump too high", 0) + 1
                        continue   # a boost, a push: not a jump a bot makes
                    p, q = (u["x"], u["y"], u["fz"]), (v["x"], v["y"], v["fz"])
                    if kind in ("jump", "drop"):
                        # from the mesh's edge to where the mesh begins again (the samples are up to 70 u apart)
                        if area[c0] is not None:
                            p = edge(mesh, p, q, 24.0)
                        if kind == "jump" and area[c1] is not None:
                            q = edge(mesh, q, p, 24.0)
                        if kind == "jump" and math.dist(p[:2], q[:2]) > JUMP_MAX:
                            stats["jump too long"] = stats.get("jump too long", 0) + 1
                            continue   # a push, a speed boost: further than a bot jumps
                    if math.dist(p, q) < 6:
                        continue
                    add(links, stats, p, q, kind)
        last = i
        i += 1


def jump_events(path):
    """every jump a living human made and where it landed: (takeoff feet, landing feet, speed at takeoff, ducked in the air,
    seconds in the air), only when he was still alive SHORTCUT_ALIVE s later and didn't teleport on the way"""
    out, last, jump, mode = [], None, None, -1
    rows = []
    for line in open(path, encoding="utf-8", errors="replace"):
        try:
            o = json.loads(line)
        except ValueError:
            continue
        rows.append(o)
    for i, o in enumerate(rows):
        k = o.get("k")
        if k == "start":
            mode = o["mode"]
        elif k == "s":
            if last and (math.dist((o["x"], o["y"]), (last["x"], last["y"])) > TELEPORT * 2 or o["hp"] <= 0):
                jump = None
            last = o
        elif k == "e" and o.get("ev") == "jump" and last and last["hp"] > 0 and last["wpn"] and (mode != ZE_MODE or last["team"] == 2):
            jump = (o, last)
        elif k == "e" and o.get("ev") == "land" and jump:
            j, before = jump
            jump = None
            air = o["t"] - j["t"]
            if not 0.15 <= air <= 1.6:
                continue
            # alive and in the same life a while later
            alive = False
            for r in rows[i + 1:]:
                if r.get("k") != "s":
                    continue
                if r["hp"] <= 0 or math.dist((r["x"], r["y"]), (o["x"], o["y"])) > TELEPORT * 2:
                    break
                if r["t"] - o["t"] >= SHORTCUT_ALIVE:
                    alive = True
                    break
            if not alive:
                continue
            ducked = bool(j.get("duck")) or bool(j.get("btn", 0) & 4)
            hull = 18.0 if j.get("duck") else HULL
            p = (j["x"], j["y"], j["z"] - hull)
            q = (o["x"], o["y"], o["z"] - HULL)
            out.append((p, q, math.hypot(j["vx"], j["vy"]), ducked, air))
    return out


def shortcuts(mesh, jumps, links, stats):
    """the jumps that take a way the mesh only has much longer (or not at all): a gap jumped instead of the stairs around it,
    a corner of a roof cut, a rail hopped. The link starts where the player left the ground and ends where he landed, so the
    bot takes off at the same place with the same run-up (its speed then is kept on the link)."""
    for p, q, speed, ducked, air in jumps:
        flat = math.dist(p[:2], q[:2])
        dz = q[2] - p[2]
        if flat < SHORTCUT_MIN or flat > JUMP_MAX or dz > 64 or dz < -SHORTCUT_DROP:
            continue
        a = mesh.area_at(*p, up=24.0, down=40.0)
        b = mesh.area_at(*q, up=24.0, down=40.0)
        if a is None or b is None or a == b:
            stats["jump off the mesh"] = stats.get("jump off the mesh", 0) + 1
            continue
        if mesh.reach(a, b, flat * SHORTCUT_FACTOR + SHORTCUT_EXTRA):
            continue   # the mesh's way is about as short: walking it is as good
        add(links, stats, p, q, "jump", speed)
        stats["shortcut jumps"] = stats.get("shortcut jumps", 0) + 1


BOT_STUCK_SECS = 12.0    # a bot of the recording that stood within BOT_STUCK_MOVE this long, alive, on its side: stuck
BOT_STUCK_MOVE = 40.0
BOT_STUCK_MERGE = 150.0  # stuck places this close are one
BOT_STUCK_BOTS = 3       # a place is kept when this many bots got stuck there
BOT_STUCK_TOTAL = 300.0  # for this many seconds, all of them together
BOT_STUCK_RAISED = 20.0  # standing this much above the lowest floor nearby (on a car, a crate): not a corridor's floor
BOT_STUCK_RAISED_MAX = 80.0  # (and not more: higher up it's a platform or a walkway, a way of its own)
AVOID_RADIUS = 96.0      # botassist avoids the raised areas this close to it (modes/zombie_escape.inl ZeLoadAvoid)
AVOID_KEEP_OFF = 250.0   # never near a learned link's ends (the tractor a ladder is reached from is climbed, not avoided)


def bot_stuck_events(path):
    """Zombie Escape recordings: where the room's human bots stood stuck ("b" rows, once a second): (x, y, feet, secs, bot)"""
    hist = {}
    for line in open(path, encoding="utf-8", errors="replace"):
        if not line.startswith('{"k":"b"'):
            continue
        try:
            o = json.loads(line)
        except ValueError:
            continue
        for b in o.get("bots", []):
            if len(b) >= 7:
                hist.setdefault(b[0], []).append((o["t"], b[1], b[2], b[3], b[4] - HULL, b[6]))
    out = []
    for name, h in hist.items():
        i = 0
        while i < len(h):
            t, team, x, y, z, hp = h[i]
            if hp <= 0 or team != 2:
                i += 1
                continue
            j = i
            while j + 1 < len(h) and h[j + 1][0] - h[j][0] < 3 and h[j + 1][1] == team and h[j + 1][5] > 0 and \
                    math.dist(h[j + 1][2:5], (x, y, z)) < BOT_STUCK_MOVE:
                j += 1
            if h[j][0] - t >= BOT_STUCK_SECS:
                out.append((x, y, z, h[j][0] - t, name))
            i = j + 1
    return out


def avoids(mesh, events, links):
    """the raised places where several bots got stuck for long (Sandallama's ze_hitchhiking: 15 bots on a police car's
    bonnet, the ground around it free): (x, y, feet, bot-seconds, bots)"""
    groups = []
    for x, y, z, secs, name in events:
        for g in groups:
            if math.dist(g["at"][:2], (x, y)) < BOT_STUCK_MERGE and abs(g["at"][2] - z) < 48:
                g["secs"] += secs
                g["bots"].add(name)
                g["pts"].append((x, y, z, secs))
                break
        else:
            groups.append({"at": (x, y, z), "secs": secs, "bots": {name}, "pts": [(x, y, z, secs)]})
    ends = [p for a, b, _, _ in links for p in (a, b)]
    out = []
    for g in groups:
        if len(g["bots"]) < BOT_STUCK_BOTS or g["secs"] < BOT_STUCK_TOTAL:
            continue
        at = max(g["pts"], key=lambda p: p[3])[:3]   # where the longest of them stood
        if any(math.dist(at[:2], e[:2]) < AVOID_KEEP_OFF for e in ends):
            continue
        # the lowest floor near it: stuck on something standing on that floor, or in a corridor (left alone)
        low = None
        for i in mesh.grid.get((int(math.floor(at[0] / mesh.cell)), int(math.floor(at[1] / mesh.cell))), ()):
            a = mesh.areas[i]
            if a[0] - 96 <= at[0] <= a[3] + 96 and a[1] - 96 <= at[1] <= a[4] + 96:
                z = min(a[2], a[5], a[6], a[7])
                if z > at[2] - 200 and (low is None or z < low):
                    low = z
        if low is None or not BOT_STUCK_RAISED <= at[2] - low <= BOT_STUCK_RAISED_MAX:
            continue
        out.append((at[0], at[1], at[2], g["secs"], len(g["bots"])))
    out.sort(key=lambda g: -g[3])
    return out


def trail(lifes):
    pts = []
    seen = set()
    for life in lifes:
        lastp = None
        for s in life:
            if not s["ground"]:
                continue
            p = (s["x"], s["y"], s["fz"])
            if lastp and math.dist(p, lastp) < TRAIL_STEP:
                continue
            lastp = p
            key = (round(p[0] / TRAIL_STEP), round(p[1] / TRAIL_STEP), round(p[2] / TRAIL_STEP))
            if key not in seen:
                seen.add(key)
                pts.append(p)
    return pts


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("data")
    ap.add_argument("--maps", default="ze_", help="only maps whose name starts with this")
    ap.add_argument("--nav", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), "nav"))
    ap.add_argument("--bsp", default="", help="folder with the maps' .bsp: jumps through a wall are left out")
    ap.add_argument("--dry", action="store_true", help="tell what would be written, write nothing")
    ap.add_argument("--tech", action="store_true", help="only tell the movement tech the recordings show")
    a = ap.parse_args()
    if a.tech:
        tech(sorted(set(glob.glob(os.path.join(a.data, "**", "*.jsonl"), recursive=True))))
        return
    by_map, held, shot_from, pressed, jumped, stuck, learned = {}, {}, {}, {}, {}, {}, {}
    for f in sorted(set(glob.glob(os.path.join(a.data, "**", "*.jsonl"), recursive=True))):
        mp, mode, ls = lives(f)
        if mp and mode == ZE_MODE:
            # (rounds of different recordings kept apart)
            pressed.setdefault(mp.lower(), []).extend(((f, e[0]),) + e[1:] for e in press_events(f))
            stuck.setdefault(mp.lower(), []).extend(bot_stuck_events(f))
        if mp and mode in GUN_MODES:
            shot_from.setdefault(mp.lower(), []).extend(vantage_events(f))
        if mp and mode in ZOMBIE_MODES:
            for life in ls:
                held.setdefault(mp.lower(), []).extend(stays(life))
        if mp and mp.lower().startswith(a.maps) and ls:
            by_map.setdefault(mp.lower(), []).extend(ls)
            jumped.setdefault(mp.lower(), []).extend(jump_events(f))
    for mp, ls in sorted(by_map.items()):
        navtxt = os.path.join(a.nav, mp + ".navtxt")
        if not os.path.exists(navtxt):
            print(f"{mp}: no mesh ({navtxt}), skipped")
            continue
        mesh = Mesh(navtxt)
        links, stats = [], {}
        for life in ls:
            learn(mesh, life, links, stats)
        shortcuts(mesh, jumped.get(mp, []), links, stats)
        links = unwalled(a.bsp and os.path.join(a.bsp, mp + ".bsp"), links, stats)
        learned[mp] = links
        pts = trail(ls)
        kinds = {}
        for _, _, k, _ in links:
            kinds[k] = kinds.get(k, 0) + 1
        print(f"{mp}: {len(ls)} lives, {sum(len(l) for l in ls)} samples, trail {len(pts)} points, links {kinds}, not learned {stats}")
        for p, q, k, sp in links:
            print("   %-6s (%.0f %.0f %.0f) -> (%.0f %.0f %.0f)  %.0f u, %+.0f up%s" % (k, *p, *q, math.dist(p[:2], q[:2]), q[2] - p[2],
                                                                            ", run-up %.0f u/s" % sp if sp else ""))
        if a.dry:
            continue
        with open(os.path.join(a.nav, mp + ".trail"), "w", encoding="utf-8", newline="\n") as f:
            f.write(f"; where players walked on {mp} (tools/botassist/gen_trails.py, from shared play data)\n")
            for p in pts:
                f.write("p %.0f %.0f %.0f\n" % p)
        lpath = os.path.join(a.nav, mp + ".links")
        keep_pts, keep_links = [], []
        if os.path.exists(lpath):
            for line in open(lpath, encoding="utf-8"):
                if line.startswith("; learned"):
                    break
                if line.startswith("point"):
                    keep_pts.append(line.rstrip("\n"))
                elif line.strip():
                    keep_links.append(line.rstrip("\n"))
        if not links and not keep_pts:
            continue
        with open(lpath, "w", encoding="utf-8", newline="\n") as f:
            # the file's points are numbered in their order, whatever lines are between them
            for line in keep_pts + keep_links:
                f.write(line + "\n")
            f.write(f"; learned from players' recordings (tools/botassist/gen_trails.py)\n")
            base = len(keep_pts)
            for i, (p, q, k, sp) in enumerate(links):
                f.write("point %.1f %.1f %.1f\npoint %.1f %.1f %.1f\n" % (*p, *q))
            for i, (p, q, k, sp) in enumerate(links):
                f.write(f"link {base + 2 * i} {base + 2 * i + 1} {k} oneway" + (f" speed {sp:.0f}" if sp else "") + "\n")
    for mp in sorted(set(held) | set(shot_from) | set(pressed)):
        sp = spots(held.get(mp, []))
        va = vantages(shot_from.get(mp, []))
        pr = presses(pressed.get(mp, []))
        navtxt = os.path.join(a.nav, mp + ".navtxt")
        av = avoids(Mesh(navtxt), stuck[mp], learned.get(mp, [])) if stuck.get(mp) and os.path.exists(navtxt) else []
        print(f"{mp}: {len(sp)} holdout spots: " + ", ".join("(%.0f %.0f %.0f) %.0f s in %d" % tuple(g) for g in sp) +
              f"; {len(va)} vantage points: " + ", ".join("(%.0f %.0f %.0f) %d kills %d hits" % tuple(g) for g in va) +
              f"; {len(pr)} presses: " + ", ".join("(%.0f %.0f %.0f) in %d rounds at %.0f s" % (g[0], g[1], g[2], g[5], g[6]) for g in pr) +
              f"; {len(av)} places the bots got stuck on: " + ", ".join("(%.0f %.0f %.0f) %.0f s, %d bots" % g for g in av))
        if a.dry or not (sp or va or pr or av):
            continue
        with open(os.path.join(a.nav, mp + ".spots"), "w", encoding="utf-8", newline="\n") as f:
            f.write(f"; what recorded players teach about {mp} (tools/botassist/gen_trails.py): where they held out against\n"
                    f"; the zombies (hold x y z seconds), where they shot from (vantage x y z kills hits) and where they\n"
                    f"; pressed the use key on Zombie Escape (press x y z yaw pitch rounds seconds-into-the-round), and where\n"
                    f"; the room's bots got stuck on something the players walk past (avoid x y feet radius bot-seconds bots)\n")
            for g in sp:
                f.write("hold %.0f %.0f %.0f %.0f\n" % tuple(g[:4]))
            for g in va:
                f.write("vantage %.0f %.0f %.0f %d %d\n" % tuple(g))
            for g in pr:
                f.write("press %.0f %.0f %.0f %.0f %.0f %d %.0f\n" % g)
            for g in av:
                f.write("avoid %.0f %.0f %.0f %.0f %.0f %d\n" % (g[0], g[1], g[2], AVOID_RADIUS, g[3], g[4]))


if __name__ == "__main__":
    main()
