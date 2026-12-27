"""The maps of Big Battle: Human Scenario's rules (17) on classic maps, up to 32 people against as many soldiers.

  python mod/tools/gen_big_battle.py <folder with the maps' .bsp and .nav>

Writes, for each map of MAPS:
  - mod/tools/botassist/battles/zbs_<kind>_<map>.csv: where everybody starts, the soldiers, their waves and where they go. The launcher packs
    them for the game (launcher/ModPack.cs), which reads them as those of its own maps (mod/tools/hammer/MAPPING.md, 6).
  - mod/server/CSNZ_Server/bin/Data/BattleMaps.json: their rows for the maps' list, from BATTLE_ID on, and their names.
Only places are taken from the maps: the starting points, the bomb sites, the hostages, and the ways through the game's own navigation mesh.
How it's played (as many soldiers as people, how many have to fall) is modes/big_battle.inl."""
import csv, heapq, json, math, os, re, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "botassist", "battles")
ROWS = os.path.join(HERE, "..", "server", "CSNZ_Server", "bin", "Data", "BattleMaps.json")
BATTLE_ID = 450  # (400 on: Nexon's last maps; 500 on: the mods')
# file, name, its row of MapList.csv (for its sky and fog), its light: a letter, "m" is as the map was made. The list's own ones are too dark
# to see who shoots at you across a hall (Vertigo f, Aztec d, Inferno e)
# Soldiers don't crouch: only maps that can be walked whole standing up. (Not Nuke, Assault, Train, Italy, Militia nor Office: in Nuke and
# Assault they stood in a pile at the first low place.)
MAPS = [("de_dust2", "Dust II", 5, "h"), ("de_dust", "Dust", 4, "f"), ("de_aztec", "Aztec", 6, "h"), ("de_inferno", "Inferno", 7, "i"), ("de_cbble", "Cobble", 10, "i"),
        ("de_piranesi", "Piranesi", 14, "j"), ("de_survivor", "Survivor", 16, "o"), ("de_vertigo", "Vertigo", 18, "m"), ("de_airstrip", "Airstrip", 11, ""), ("cs_estate", "Estate", 24, "m")]
SOLDIERS, HEAVIES = 40, 8  # (modes/big_battle.inl: BB_SOLDIERS, BB_HEAVIES)
SECONDS = 480
# each round: kills that end it with 32 people, what comes (soldier: how often), rows of heavies, boss, soldiers' health and damage against KINDS'
ROUNDS = [(150, {1: 10, 2: 1}, 0, False, 1, 1), (220, {1: 8, 2: 2, 3: 1}, 4, False, 1.3, 1.2), (300, {1: 6, 2: 2, 3: 1}, 8, True, 1.6, 1.4)]
# look, damage, range, seconds between shots, health, armor, speed, money, priority, class, worth in kills, letter, spread, grenade, its wait, flinch
KINDS = {1: ("bot_light", 120, 3000, 1.2, 120, 0, 245, 300, 0, 1, 1, "L", 2.5, 200, 25, 25), 2: ("bot_sniper", 250, 5000, 4, 100, 0, 220, 400, 0, 3, 1, "S", 0.75, 0, 0, 10),
         3: ("bot_rocket", 280, 4000, 7, 120, 0, 220, 500, 0, 4, 1, "R", 4, 0, 0, 10), 4: ("bot_heavy", 170, 2500, 1, 1400, 300, 190, 1000, 1, 2, 3, "H", 3, 0, 30, 5),
         5: ("bot_heavy_boss", 200, 2500, 1, 12000, 1000, 190, 5000, 1, 2, 10, "H", 3, 0, 30, 5)}


def entities(bsp):
    d = open(bsp, "rb").read()
    o, n = struct.unpack("<ii", d[4:12])
    models = struct.unpack("<ii", d[4 + 14 * 8:12 + 14 * 8])[0]
    out = [dict(re.findall(r'"([^"]*)" "([^"]*)"', b)) for b in re.findall(r"\{([^}]*)\}", d[o:o + n].decode("latin1"))]
    for e in out:
        at = [float(x) for x in (e.get("origin") or "0 0 0").split()]
        if e.get("model", "").startswith("*"):
            b = struct.unpack("<6f", d[models + int(e["model"][1:]) * 64:][:24])
            at = [at[i] + (b[i] + b[i + 3]) / 2 for i in range(3)]
        e["at"] = at
    return out


class Mesh:
    def __init__(self, path):
        b, self.at, o = open(path, "rb").read(), {}, 0

        def g(f):
            nonlocal o
            v = struct.unpack_from("<" + f, b, o)
            o += struct.calcsize("<" + f)
            return v[0] if len(v) == 1 else v
        assert g("I") == 0xFEEDFACE
        ver = g("I")
        if ver >= 4:
            g("I")
        if ver >= 5:
            for _ in range(g("H")):
                n = g("H")
                o += n
        self.box, self.to, self.flags = {}, {}, {}
        for _ in range(g("I")):
            i, self_flags = g("I"), g("B")
            lo, hi, ne, sw = g("fff"), g("fff"), g("f"), g("f")
            self.to[i] = [a for _ in range(4) for a in [g("I") for _ in range(g("I"))]]
            for size in (17, 14):
                n = g("B")
                o += n * size
            for _ in range(g("I")):
                o += 10
                n = g("B")
                o += n * 5
            if ver >= 5:
                g("H")
            self.box[i], self.flags[i] = (lo, hi), self_flags
            self.at[i] = ((lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, (lo[2] + hi[2] + ne + sw) / 4)

    def near(self, p):
        def far(i):
            lo, hi = self.box[i]
            return math.dist(p, (min(max(p[0], lo[0]), hi[0]), min(max(p[1], lo[1]), hi[1]), self.at[i][2]))
        return min(self.at, key=far)

    def ways(self, start, dear=()):  # how far everything is from there, and the way
        dist, came, heap = {start: 0}, {}, [(0, start)]
        while heap:
            d, i = heapq.heappop(heap)
            if d > dist[i]:
                continue
            for j in self.to[i]:
                if j not in self.at:
                    continue
                n = d + math.dist(self.at[i], self.at[j]) * (4 if j in dear else 1)
                if n < dist.get(j, 1e9):
                    dist[j], came[j] = n, i
                    heapq.heappush(heap, (n, j))
        return dist, came

    def way(self, came, end):
        out = [end]
        while out[-1] in came:
            out.append(came[out[-1]])
        return out[::-1]


def group(mesh, dist, around, most=5):  # places to stand near an area, apart from each other
    local = mesh.ways(around)[0]
    ok = [i for i, d in local.items() if d < 420 and i in dist and not mesh.flags[i] & 1 and min(mesh.box[i][1][k] - mesh.box[i][0][k] for k in (0, 1)) >= 50]
    got = [around]
    while len(got) < most:
        best = max((i for i in ok if i not in got), key=lambda i: min(math.dist(mesh.at[i], mesh.at[g]) for g in got), default=None)
        if best is None or min(math.dist(mesh.at[best], mesh.at[g]) for g in got) < 70:
            break
        got.append(best)
    return [mesh.at[i] for i in got]


def tables(name, folder):
    ents, mesh = entities(os.path.join(folder, name + ".bsp")), Mesh(os.path.join(folder, name + ".nav"))
    of = lambda *names: [e for e in ents if e.get("classname") in names]
    people, enemies = of("info_player_start"), of("info_player_deathmatch")
    centre = lambda es: [sum(e["at"][k] for e in es) / len(es) for k in range(3)]
    base, camp = mesh.near(centre(people)), mesh.near(centre(enemies))
    dist, came = mesh.ways(camp)
    if base not in dist:
        sys.exit(name + ": the mesh has no way from one base to the other")
    whole = dist[base]
    standing = lambda i: not any(mesh.flags[a] & 1 for a in mesh.way(came, i))
    if not standing(base):
        sys.exit(name + ": soldiers can't crouch, and the way from one base to the other has a low place")
    # three different ways to the people's base, and the places half way and near the end of each
    goals, dear = [("base", base)], set()
    for k in range(3):
        d, c = mesh.ways(camp, dear)
        way = mesh.way(c, base)
        dear |= set(way[2:-2])
        for part in (0.5, 0.78):
            at = min(way, key=lambda i: abs(dist[i] - whole * part))
            if standing(at) and all(math.dist(mesh.at[at], mesh.at[g]) > 350 for _, g in goals):
                goals.append(("way %d, %d %%" % (k + 1, part * 100), at))
    for e in of("func_bomb_target", "info_bomb_target", "hostage_entity", "monster_scientist"):
        i = mesh.near(e["at"])
        if i in dist and standing(i) and dist[i] > whole * 0.3 and all(math.dist(mesh.at[i], mesh.at[g]) > 350 for _, g in goals):
            goals.append((e["classname"], i))
    # A route's three columns are its steps, one after another, each with up to three places to choose from: a soldier who has shot somebody on
    # its way only walks again if there's another step (with one step they stood where the first player had come into sight). So: its place, one
    # nearer to the people, their base. After that, "propensity" 1 sends it after a player.
    left = mesh.ways(base)[0]
    left = [left.get(i, 1e9) for _, i in goals]
    routes = []
    for k, (_, i) in enumerate(goals):
        if not k:  # straight to the people, by the places nearest to them
            routes.append([sorted(range(1, len(goals)), key=lambda g: left[g])[:2], [0]])
            continue
        far = mesh.ways(i)[0]
        nearer = sorted((g for g in range(1, len(goals)) if left[g] < left[k] * 0.75), key=lambda g: far.get(goals[g][1], 1e9))[:2]
        routes.append([[k]] + ([nearer] if nearer else []) + [[0]])
    # a third of them go straight for the people, the rest by the other places
    order = []
    for k in range(1, max(2, len(goals))):
        order += ([0] if k % 2 else []) + [k if k < len(goals) else 0]
    num = lambda v: "%g" % round(v, 1)
    yaw = lambda e: num(float((e.get("angles") or "0 0 0").split()[1]) if "angles" in e else float(e.get("angle", 0)))
    sp = ["P,1,%s,0,%s,0,2" % (",".join(map(num, e["at"])), yaw(e)) for e in people]
    sp += ["Z,%d,%s,0,%s,0,1" % (k + 1, ",".join(map(num, e["at"])), yaw(e)) for k, e in enumerate(enemies)]
    ap = ["id,x,y,z,standAttack"] + ["%d,%s,1" % (k + 1, ",".join(map(num, p))) for k, (_, i) in enumerate(goals) for p in group(mesh, dist, i, 8 if k else 12)]
    move = ["id,path0,path1,path2"] + ["%d,%s" % (k + 1, ",".join([" ".join(str(g + 1) for g in s) for s in r if s] + [""] * (3 - len([s for s in r if s])))) for k, r in enumerate(routes)]
    zt = ["id,appearance,attackDamage,attackRange,attackInterval,health,armor,speed,bonusMoney,priority,skill,color,Killtype,EventClass,propensity,clearpoint,"
          "dropItem,specialty,searchInterval,attackSpread,bombDamage,bombCoolTime,flinchAvoidRatio"]
    wave = ["waveID,spawnPoint,startTime,endTime,intervalTime,zombi,zombiRatio,eventmessage,MovePath"]
    rounds = ["gametype,2", "roundTime,180", "wall,0", "wall,0", "RewardRound,0",
              "round,waveTypes,limit time,damageAdd,attackRangeAdd,healthAdd,armorAdd,speedAdd,IntervalAdd,moneyAdd,BGM,PlayerSpawn"]
    for r, (kills, who, heavies, boss, tough, hard) in enumerate(ROUNDS):
        for k, (look, dmg, rng, every, hp, armor, speed, money, first, kind, worth, letter, spread, bomb, wait, flinch) in KINDS.items():
            zt.append(",".join(map(str, [r * 10 + k, look, round(dmg * hard), rng, every, round(hp * tough) if k < 4 else hp, armor, speed, money, first, 0, "255 255 255", 0, kind, 0 if letter == "S" else 1, "%.4g" % (100 * worth / kills),
                                         11 if k == 5 else 10, letter, 0.05, spread, bomb, wait, flinch])))
        ids, often = " ".join(str(r * 10 + k) for k in who), " ".join(map(str, who.values()))
        # (a row has one soldier alive at a time: as many rows as soldiers)
        for n in range(SOLDIERS):
            wave.append("%d,%d,%d,%d,4,%s,%s,,%d" % (r + 1, n % len(enemies) + 1, 3 + n // 8, SECONDS - 5, ids, often, order[n % len(order)] + 1))
        for n in range(heavies):
            wave.append("%d,%d,%d,%d,25,%d,1,,%d" % (r + 1, (n * 3) % len(enemies) + 1, 40 + n * 10, SECONDS - 5, r * 10 + 4, order[(n * 2) % len(order)] + 1))
        if boss:
            wave.append("%d,1,60,60,0,%d,1,,1" % (r + 1, r * 10 + 5))
        rounds.append("%d,%d,%d,0,0,0,0,0,0,0,%d,1" % (r + 1, r + 1, SECONDS, 6 if boss else 5))
    print("%-11s %d + %d starting places, %.0f units apart; %s" % (name, len(people), len(enemies), whole, ", ".join(g for g, _ in goals)))
    return {"": rounds, "sp_": sp, "ap_": ap, "move_": move, "zt_": zt, "wave_": wave}


def row(k, name, like, light):
    c = [""] * len(like)
    c[0], c[1], c[2], c[28] = str(BATTLE_ID + k), "#CSO_battle_" + name, name, "32"
    for i in (21, 22, 23, 24, 25, 26, 29):  # bright, skybox, density of the fog and its colour, d3d_bright
        c[i] = light if i in (21, 29) else like[i]
    for i in (13, 14, 15, 16, 17, 18, 19, 20, 32, 33, 35, 83):  # the weapon restrictions a room can pick, full rewards
        c[i] = "1"
    c[48], c[49], c[50], c[51], c[52] = "1", "4", "6", "1", "4"  # how the result is counted, the tab of the room window
    c[57], c[58] = str(20000 + BATTLE_ID + k), "2"
    return ",".join(c)


def main():
    folder = sys.argv[1]
    os.makedirs(OUT, exist_ok=True)
    with open(os.path.join(os.path.dirname(ROWS), "MapList.csv"), encoding="latin1", newline="") as f:
        listed = {r[0]: r for r in csv.reader(f) if r}
    rows, texts = [], {}
    for k, (name, title, like, light) in enumerate(MAPS):
        for kind, lines in tables(name, folder).items():
            with open(os.path.join(OUT, "zbs_%s%s.csv" % (kind, name)), "w", encoding="utf-8", newline="\n") as f:
                f.write("\n".join(lines) + "\n")
        rows.append(row(k, name, listed[str(like)], light))
        about = ("Everybody in the room against as many soldiers: up to 32 against 32. Whoever falls is back in a few seconds. "
                 "Three rounds: bring their bar down before the time is over.")
        texts["CSO_battle_" + name], texts["CSO_MapInfo_" + name], texts["CSO_Loading_Story_" + name] = "Big Battle: " + title, about, about
    with open(ROWS, "w", encoding="utf-8", newline="\n") as f:
        json.dump({"rows": rows, "texts": texts}, f, ensure_ascii=False, indent=1)
        f.write("\n")


if __name__ == "__main__":
    main()
