"""Writes botassist_balance.txt: what the weapon balance (zombie modes, the room's option; weapon_balance.inl) knows of each weapon.

  @target <group> <damage a second>            what the weapons of a group are brought near to
  @mode <game mode> <person> <AI player>       how much more or less the same weapon does there than in Zombie Hero
  <class name> <group> <damage a second> <seconds measured> ; <item name>

- The class name is the weapon entity's ("weapon_" + Item.csv's resource name, or what the recordings call it), what botassist sees in
  a player's hand. A melee weapon's entity is always weapon_knife: there it's the name of its model ("p_<name>.mdl").
- The group is the type times 10 plus 1 for slow-firing guns: 1 pistol, 2 shotgun, 3 SMG, 4 rifle, 5 machine gun, 6 special (Soul Reaper,
  cannons, launchers...), 11 melee: 40 automatic rifles, 41 snipers and other slow rifles...
- The damage a second comes from weapon_measures.csv (gen_weapon_measures.py: the players' recordings). For what nobody has used enough,
  from the shop's numbers, by how these foretell the measured ones in each type (the typical error is x1.8): zombie_damage times the shots
  a second of the FiringSpeed bar. The two are mixed by the seconds measured (SHOP_SECONDS).
- The melee weapons come from weapon_measures_melee.csv, each measured in the real game (gen_melee_measures.py).
- Nexon's last weapons (mods/nexon_weapons) come from weapon_measures_new.csv, measured in the real game by firing them at
  zombies next to weapons already known.

Mode weapons (the hero's, Zombie Shelter's, voxel tools...) and what's thrown are left out: they're never evened out.

Usage: python gen_weapon_balance.py"""
import csv
import math
import os
import re

HERE = os.path.dirname(os.path.abspath(__file__))
DATA = os.path.join(HERE, "..", "..", "server", "CSNZ_Server", "bin", "Data")
SKIP = re.compile(r"^(vxl|zhe|standalone|zsh_|zbs|monkeywpnset|hand|dummy|cartfrag|huntgrenade)|toolbox|firstaid|hero|grenade|shelter", re.I)
# the other shape of a weapon that has two (SCAR light and heavy...): an entity and a number of its own, no item -> the number of the one sold
SHAPES = {32: 31, 34: 33, 37: 36, 92: 91, 94: 93, 143: 142, 645: 644}
# special weapons the shop gives no figures of (the others without them are thrown or worn)
SPECIALS = ("at4", "bunkerbuster", "divinetitan", "divinetitanex", "sfturret", "wolfpack")
MELEE = {"defaultknife": "weapon_knife"}
COL_DAMAGE, COL_RATE, COL_ZOMBIE_DAMAGE = 21, 24, 49

# What each group is brought near to. By the risk and the cost of using it, as what's measured already has the misses, the reloads and the
# distance in it: a shotgun and a knife have to be near, a pistol is what's left when the other is empty, a special weapon is heavy.
TARGET = {10: 600, 11: 650, 20: 950, 21: 950, 30: 750, 40: 800, 41: 850, 50: 800, 60: 1000, 61: 1000, 110: 1200}
SHOP_SECONDS, SURE = 60.0, 300

# the FiringSpeed bar against the seconds between shots, from Counter-Strike's weapons (AWP 26: 1.45 s, Scout 48:
# 1.25 s, M3 54: 0.88 s, XM1014 83: 0.25 s, Glock 86, M249 90: 0.1 s, AK-47 91, MP5 92: 0.075 s)
RATE_POINTS = [(0, 2.0), (26, 1.45), (48, 1.25), (54, 0.88), (70, 0.5), (83, 0.25), (86, 0.15), (90, 0.1),
               (91, 0.09), (92, 0.075), (95, 0.06), (100, 0.04)]
SLOW = 0.35  # seconds between shots from which a gun is in its type's slow group


def interval(bar):
    for (a, ia), (b, ib) in zip(RATE_POINTS, RATE_POINTS[1:]):
        if a <= bar <= b:
            return ia + (ib - ia) * (bar - a) / (b - a)
    return RATE_POINTS[-1][1]


def biggest(cell):
    return max([float(x) for x in re.findall(r"\d+(?:\.\d+)?", re.sub(r"(?<=\d),(?=\d{3}\b)", "", cell or ""))] or [0.0])


def measures(name):
    weapons, places = {}, {}
    try:
        with open(os.path.join(HERE, name), encoding="ascii") as f:
            for row in csv.reader(line for line in f if line[0] != ";"):
                if row[0] == "place":
                    places.setdefault(int(row[1]), {})[int(row[2])] = float(row[3])
                else:
                    weapons[row[1]] = (row[2], float(row[3]), float(row[4]))
    except FileNotFoundError:
        pass
    return weapons, places


def entities():
    with open(os.path.join(HERE, "weapon_entities.csv"), encoding="ascii") as f:
        return {int(r[0]): r[1] for r in csv.reader(line for line in f if line[0] != ";")}


def main():
    entity = entities()  # (an item isn't always called as its entity: SCAR is weapon_scarl, buffak weapon_buffak47)
    seen, places = measures("weapon_measures.csv")
    items, by_id, melee = {}, {}, {}
    with open(os.path.join(DATA, "Item.csv"), encoding="latin1") as f:
        for row in csv.reader(f):
            if not row or not row[0].isdigit() or len(row) <= COL_ZOMBIE_DAMAGE:
                continue
            res, cls, cat = row[2].strip(), row[3].strip(), row[4].strip()
            if not res or SKIP.search(res) or cls not in ("Equipment", "PeriodicItem"):
                continue
            low = res.lower()
            if cat == "11":
                melee[int(row[0])] = MELEE.get(low, "weapon_" + low)
                items.setdefault(MELEE.get(low, "weapon_" + low), (110, 0.0, row[1].strip()))
                continue
            if cls != "Equipment" or cat not in ("1", "2", "3", "4", "5", "6"):
                continue
            rate, hit = biggest(row[COL_RATE]), biggest(row[COL_ZOMBIE_DAMAGE]) or biggest(row[COL_DAMAGE])
            if cat == "6" and hit <= 0 and low not in SPECIALS:
                continue  # thrown or worn
            gap = interval(rate)
            entry = (int(cat) * 10 + (1 if gap >= SLOW else 0), hit / gap, row[1].strip())
            number = int(row[5]) if row[5].strip().isdigit() else 0
            items.setdefault(entity.get(number, "weapon_" + low), entry)
            if "weapon_" + low in entity.values():  # (weapon_ak47l and weapon_ak47l2: the same one for two modes)
                items.setdefault("weapon_" + low, entry)
            by_id.setdefault(row[5].strip(), entry)
    for number, sold in SHAPES.items():
        if str(sold) in by_id:
            items.setdefault(entity[number], by_id[str(sold)])
    # the variants the recordings know by a class of their own (weapon_mg3xmas): what they are, by their in-game number
    for w, (number, _, _) in seen.items():
        if w.startswith("weapon_") and w not in items and not SKIP.search(w[7:]) and w != "weapon_knife" and number in by_id:
            items[w] = by_id[number]
    if os.path.exists(os.path.join(HERE, "weapon_measures_few.csv")): # guns nobody used much: fired in the real game, worth a minute
        for w, (group, d, secs) in measures("weapon_measures_few.csv")[0].items():
            if w in seen:
                g, was, t = seen[w]
                seen[w] = (g, math.exp((math.log(was) * t + math.log(d) * secs) / (t + secs)), t + secs)
            elif w in items: # in no recording at all
                seen[w] = (group, d, secs)
    # how the shop's numbers foretell the measured ones, type by type
    line = {}
    for kind in range(1, 7):
        v = [(math.log(d), math.log(seen[w][1])) for w, (g, d, _) in items.items() if g // 10 == kind and d > 0 and w in seen and seen[w][2] >= 40]
        mx, my = sum(a for a, _ in v) / len(v), sum(b for _, b in v) / len(v)
        slope = sum((a - mx) * (b - my) for a, b in v) / sum((a - mx) ** 2 for a, _ in v)
        line[kind] = (my - slope * mx, slope)
    rows = {}
    for w, (g, d, name) in items.items():
        if g == 110:
            rows[w] = (g, seen["weapon_knife"][1], 0, name)
            continue
        a, b = line[g // 10]
        guess = a + b * math.log(d) if d > 0 else a + b * 6.5
        secs = seen[w][2] if w in seen else 0
        if secs:
            guess = (guess * SHOP_SECONDS + math.log(seen[w][1]) * secs) / (SHOP_SECONDS + secs)
        rows[w] = (g, math.exp(guess), min(secs, SURE), name)
    for w, (group, d, secs) in measures("weapon_measures_new.csv")[0].items():
        rows[w] = (int(group), d, min(secs, SURE), "Nexon's last weapons")
    if os.path.exists(os.path.join(HERE, "weapon_measures_melee.csv")): # (gen_melee_measures.py)
        for w, (group, d, secs) in measures("weapon_measures_melee.csv")[0].items():
            rows[w] = (int(group), d, min(secs, SURE), rows[w][3] if w in rows else "")
    with open(os.path.join(HERE, "botassist_balance.txt"), "w", encoding="ascii", errors="replace") as f:
        f.write("; weapon balance (zombie modes, the room's option): <class name> <group> <damage a second> <seconds measured> ; <item>\n")
        f.write("; group = type * 10 + 1 for slow guns (1 pistol, 2 shotgun, 3 SMG, 4 rifle, 5 machine gun, 6 special, 11 melee)\n")
        f.write("; @target <group> <damage a second it's brought near to>; @mode <mode> <person> <AI player>: times what it does in Zombie Hero\n")
        f.write("; generated by gen_weapon_balance.py; botassist goes on measuring in every match\n")
        f.write("; @melee <item number> <class name>: which one of them a player has in hand (they're all weapon_knife for the game)\n")
        for g, t in sorted(TARGET.items()):
            f.write(f"@target {g} {t}\n")
        for m, p in sorted(places.items()):
            # (few seconds of a person in a mode say little: then by what the AI players do there, twice)
            me = p.get(1, min(1.5, 2 * p.get(0, 0.5)))
            f.write(f"@mode {m} {max(me, 0.25):.2f} {p.get(0, me / 2):.2f}\n")
        for number, w in sorted(melee.items()):
            f.write(f"@melee {number} {w}\n")
        for key, (group, dps, secs, name) in sorted(rows.items()):
            f.write(f"{key} {group} {dps:.0f} {secs:.0f} ; {name}\n")
    groups = {}
    for r in rows.values():
        groups[r[0]] = groups.get(r[0], 0) + 1
    print(len(rows), "weapons by group:", dict(sorted(groups.items())), "measured 30 s or more:", sum(r[2] >= 30 for r in rows.values()))


if __name__ == "__main__":
    main()
