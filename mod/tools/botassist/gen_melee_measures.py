"""The melee weapons' own damage -> weapon_measures_melee.csv, and that of the guns few people have used -> weapon_measures_few.csv. Both
are read by gen_weapon_balance.py.

A melee weapon's entity is always weapon_knife and the recordings say no more, so all of them had the knife's figure. These were measured
in the real game (2027-01-01): a player with each in hand, three zombies held still at arm's length, the right button every 3 seconds, and
botassist writes what it did by the item in hand (Bin/botassist_weapon_damage.txt). Known guns go through the same test: what people do
with them in the recordings over what they did there is the factor for all (people miss, walk and reload).

Usage: python gen_melee_measures.py <botassist_weapon_damage.txt> [more of them...] [--guns name,name...]
--guns: the guns that were fired that way (the AI players' own ones are in the file too, and those weren't)
--ai file[,file...]: files of matches in which only the AI players fired the guns (rota.py); they have a factor of their own, from all the guns
that people have used for long
"""
import csv
import math
import statistics
import sys

from gen_weapon_balance import DATA, MELEE
import os

LEAST = 10  # seconds of blows
KNOWN = "ak47 m4a1 deagle m249 p90 m3 xm1014 awp galil".split() # guns with long recordings of people, measured here too


def main():
    args, fired = sys.argv[1:], set()
    if "--guns" in args:
        at = args.index("--guns")
        fired = {"weapon_" + n for n in args[at + 1].split(",")}
        del args[at:at + 2]
    aiFiles = []
    if "--ai" in args:
        at = args.index("--ai")
        aiFiles = args[at + 1].split(",")
        del args[at:at + 2]
    names = {}
    with open(os.path.join(DATA, "Item.csv"), encoding="latin1") as f:
        for row in csv.reader(f):
            if row and row[0].isdigit() and row[4].strip() == "11" and row[3].strip() in ("Equipment", "PeriodicItem"):
                low = row[2].strip().lower()
                names.setdefault(MELEE.get(low, "weapon_" + low), row[1].strip())
    got, guns, group = {}, {}, {}
    for path in args:
        for line in open(path):
            part = line.split()
            if line[0] != ";" and len(part) >= 3:
                x = (got if part[0] in names else guns).setdefault(part[0], [0.0, 0.0])
                x[0] += float(part[1])
                x[1] += float(part[2])
    here = os.path.dirname(os.path.abspath(__file__))
    people, few = {}, {}
    for row in csv.reader(open(os.path.join(here, "weapon_measures.csv"))):
        if row and row[0] == "weapon":
            (people if float(row[4]) >= 60 else few)[row[1]] = float(row[3])
            group[row[1]] = row[2]
    each = {w: people[w] / (d / t) for w, (d, t) in guns.items() if w[7:] in KNOWN and w in people and t >= 5 and d > 0}
    for w, k in sorted(each.items()):
        print("known", w, "people", round(people[w]), "here", round(people[w] / k), "x%.2f" % k)
    factor = statistics.median(each.values())
    print("factor %.2f" % factor)
    # the AI players' own guns, of every file
    ai = {w: list(x) for w, x in guns.items() if w not in fired and w[7:] not in KNOWN}
    for path in aiFiles:
        for line in open(path):
            part = line.split()
            if line[0] != ";" and len(part) >= 3 and part[0] not in names:
                x = ai.setdefault(part[0], [0.0, 0.0])
                x[0] += float(part[1])
                x[1] += float(part[2])
    ratios = sorted(people[w] / (d / t) for w, (d, t) in ai.items() if w in people and t >= 30 and d > 0)
    aiFactor = statistics.median(ratios) if ratios else 0
    if ratios:
        print("AI players' factor %.2f of %d guns, half of them between %.2f and %.2f" % (aiFactor, len(ratios), ratios[len(ratios) // 4], ratios[len(ratios) * 3 // 4]))
    rows = [(w, d / t * factor, t) for w, (d, t) in sorted(got.items()) if t >= LEAST and d > 0]
    with open(os.path.join(here, "weapon_measures_melee.csv"), "w", newline="\n", encoding="ascii") as f:
        f.write("; melee weapons measured one by one (gen_melee_measures.py): weapon,<class or model>,110,<damage a second>,<seconds>\n")
        for w, d, t in rows:
            f.write(f"weapon,{w},110,{d:.0f},{max(t, 40):.0f}\n")
    with open(os.path.join(here, "weapon_measures_few.csv"), "w", newline="\n", encoding="ascii") as f:
        f.write("; guns with little in the recordings, fired in the real game (gen_melee_measures.py): weapon,<class>,<group>,<damage a second>,<seconds>\n")
        for w in sorted((set(few) | fired | set(ai)) - set(people)):
            hand, bots = None, None
            if w in fired and w in guns and guns[w][1] >= LEAST and guns[w][0] > 0:
                hand = guns[w][0] / guns[w][1] * factor
            if w in ai and ai[w][1] >= LEAST and ai[w][0] > 0 and aiFactor:
                bots = ai[w][0] / ai[w][1] * aiFactor
            if not hand and not bots:
                continue
            # a fight of half a minute says more than standing in front of three monsters
            d = bots if bots and (not hand or ai[w][1] >= 30) else hand
            f.write(f"weapon,{w},{group.get(w, 0)},{d:.0f},60\n")
            print("few", w, "recordings", round(few.get(w, 0)), "by hand", hand and round(hand), "AI players", bots and round(bots), ai.get(w, (0, 0))[1])
    v = [d for _, d, _ in rows]
    print(len(rows), "of", len(names), "measured; the middle one", round(statistics.median(v)), "from", round(min(v)), "to", round(max(v)))
    print("not yet:", " ".join(sorted(w[7:] for w in names if w not in {r[0] for r in rows})))


if __name__ == "__main__":
    main()
