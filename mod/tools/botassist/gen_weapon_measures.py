"""Writes weapon_measures.csv: how much each weapon does to zombies a second of a fight, from the players' play data.

Usage: python gen_weapon_measures.py <folder or zip of recordings>...      (each recording counts once, by its name)

- A fight: the 5 second rows ("d", play_weapons.inl) in which somebody hits zombies or a scenario's monsters with the weapon; its damage before the
  room's weapon balance over that time. So misses, reloads and the walk to the next one count.
- The same weapon does more in the scenarios (many together) than in Darkness, and in a person's hands than in an AI player's. Each
  number is fitted as weapon x place (mode, person or AI player), and given for a person in Zombie Hero (14). The places go to the file too.
- weapon_knife is every melee weapon: the recordings don't tell them apart.
Only totals leave the recordings: no names, no players, no dates."""
import collections
import csv
import io
import json
import math
import multiprocessing
import os
import sys
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
MODES = {8, 9, 11, 14, 15, 20, 29, 32, 45, 46, 55, 56, 58, 59}
WINDOW = 5.0  # PW_FLUSH


def one(job):
    path, inner = job
    out, ids = collections.defaultdict(lambda: [0.0, 0]), collections.defaultdict(collections.Counter)
    mode, seen = None, set()
    try:
        if inner:
            with zipfile.ZipFile(path) as z:
                lines = io.TextIOWrapper(z.open(inner), encoding="utf-8", errors="replace").readlines()
        else:
            lines = open(path, encoding="utf-8", errors="replace").readlines()
    except Exception:
        return {}, {}
    for line in lines:
        if '"k":"d"' not in line and '"k":"w"' not in line and '"k":"start"' not in line:
            continue
        try:
            o = json.loads(line)
        except ValueError:
            continue
        if o["k"] == "start":
            mode = o.get("mode")
        elif o.get("z") or mode not in MODES:
            continue
        elif o["k"] == "w":
            ids[o["wpn"]][str(o["id"])] += 1
        elif o["vs"] in ("zombie", "monster"):
            w = o["inf"] if "grenade" in o["inf"] else o["wpn"]
            if not w:
                continue
            key = (w, mode, o["who"] == "me")
            out[key][0] += o["raw"]
            when = (o["who"], w, round(o["t"], 1))
            if when not in seen:
                seen.add(when)
                out[key][1] += 1
    return {k: v for k, v in out.items()}, {k: dict(v) for k, v in ids.items()}


def jobs(paths):
    names, found = set(), []

    def add(p, inner=None):
        b = os.path.basename(inner or p)
        if b.endswith(".jsonl") and b not in names:
            names.add(b)
            found.append((p, inner))

    def zipped(p):
        try:
            with zipfile.ZipFile(p) as z:
                for n in z.namelist():
                    add(p, n)
        except zipfile.BadZipFile:
            pass

    for p in paths:
        if p.endswith(".zip"):
            zipped(p)
        for d, _, fs in os.walk(p):
            for f in sorted(fs):
                (zipped if f.endswith(".zip") else add)(os.path.join(d, f))
    return found


def main():
    todo = jobs(sys.argv[1:])
    tot, ids = collections.defaultdict(lambda: [0.0, 0]), collections.defaultdict(collections.Counter)
    with multiprocessing.Pool(6) as pool:
        for a, i in pool.imap_unordered(one, todo, 8):
            for k, v in a.items():
                tot[k][0] += v[0]
                tot[k][1] += v[1]
            for k, v in i.items():
                ids[k].update(v)
    seen = [(w, (m, me), math.log(raw / (n * WINDOW)), min(n, 60) ** 0.5) for (w, m, me), (raw, n) in sorted(tot.items()) if n >= 2 and raw > 0]
    weapon, place = collections.defaultdict(float), collections.defaultdict(float)
    for _ in range(40):
        for e, ix, other, hold in ((weapon, 0, place, 0.5), (place, 1, weapon, 2.0)):
            s, n = collections.defaultdict(float), collections.defaultdict(float)
            for o in seen:
                s[o[ix]] += o[3] * (o[2] - other[o[1 - ix]])
                n[o[ix]] += o[3]
            for x in s:
                e[x] = s[x] / (n[x] + hold)
    ref = place[(14, True)]
    secs = collections.Counter()
    for (w, _, _), (_, n) in tot.items():
        secs[w] += n * WINDOW
    with open(os.path.join(HERE, "weapon_measures.csv"), "w", encoding="ascii", errors="replace", newline="\n") as f:
        f.write("; written by gen_weapon_measures.py from %d recordings: weapon,<class>,<in-game id>,<damage a second>,<seconds> and place,<mode>,<1 person>,<times>\n" % len(todo))
        for (m, me), v in sorted(place.items()):
            f.write("place,%d,%d,%.2f\n" % (m, me, math.exp(v - ref)))
        for w, v in sorted(weapon.items()):
            known = [i for i, _ in ids[w].most_common() if i != "0"] if w in ids else []
            f.write("weapon,%s,%s,%.0f,%.0f\n" % (w, known[0] if known else "", math.exp(v + ref), secs[w]))
    print(len(todo), "recordings,", len(weapon), "weapons,", len(place), "places")


if __name__ == "__main__":
    main()
