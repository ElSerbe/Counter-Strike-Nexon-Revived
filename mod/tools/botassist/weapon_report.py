"""The weapons of the players' play data (play_weapons.inl: rows "w" and "d" of the .jsonl recordings), one line each.

Usage: python weapon_report.py <file, folder or zip>... [--vs zombie|human|monster] [--mode N] [--min-hits 20]
                               [--who all|me|bots] [--csv out.csv]

  hit       the damage of a hit as the game worked it out (before the room's weapon balance)
  shot      the damage per round fired (misses count); only weapons with a clip
  dps       the damage per second with the trigger held
  x bal     what the room's weapon balance did to it on average
  taken     the health a hit took in the end
"""
import argparse
import collections
import csv
import glob
import io
import json
import os
import zipfile


def recordings(paths):
    for p in paths:
        if os.path.isdir(p):
            yield from recordings(sorted(glob.glob(os.path.join(p, "*.jsonl")) + glob.glob(os.path.join(p, "*.zip"))))
        elif p.lower().endswith(".zip"):
            with zipfile.ZipFile(p) as z:
                for n in z.namelist():
                    if n.endswith(".jsonl"):
                        yield io.TextIOWrapper(z.open(n), encoding="utf-8", errors="replace")
        else:
            yield open(p, encoding="utf-8", errors="replace")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("paths", nargs="+")
    ap.add_argument("--vs", default="zombie")
    ap.add_argument("--mode", type=int)
    ap.add_argument("--min-hits", type=int, default=20)
    ap.add_argument("--who", choices=["all", "me", "bots"], default="all")
    ap.add_argument("--csv")
    a = ap.parse_args()
    tot = collections.defaultdict(collections.Counter)
    files = 0
    for f in recordings(a.paths):
        mode, seen = None, False
        with f:
            for line in f:
                try:
                    o = json.loads(line)
                except ValueError:
                    continue  # (the last line of a game that closed at once)
                k = o.get("k")
                if k == "start":
                    mode = o.get("mode")
                if k not in ("w", "d") or (a.mode is not None and mode != a.mode):
                    continue
                if a.who != "all" and (o["who"] == "me") != (a.who == "me"):
                    continue
                seen = True
                if k == "w" and not o["z"]:
                    t = tot[o["wpn"]]
                    t["fire"] += o["fire"]
                    t["held"] += o["held"]
                    t["shots"] += o["shots"]
                elif k == "d" and o["vs"] == a.vs and not o["z"]:
                    # a thrown or launched thing that isn't the weapon's own (a grenade after changing weapon) has its own line
                    t = tot[o["inf"] if "grenade" in o["inf"] else o["wpn"] or o["who"]]
                    for c in ("hits", "raw", "bal", "lost", "kills"):
                        t[c] += o[c]
                    t["dist"] += o["dist"] * o["hits"]
        files += seen
    rows = []
    for w, t in tot.items():
        h = t["hits"]
        if h < a.min_hits:
            continue
        rows.append([w, h, t["shots"], round(t["fire"], 1), round(t["raw"] / h, 1), round(t["raw"] / t["shots"], 1) if t["shots"] else "",
                     round(t["raw"] / t["fire"]) if t["fire"] >= 1 else "", round(t["bal"] / t["raw"], 2), round(t["lost"] / h, 1),
                     t["kills"], round(t["dist"] / h)])
    rows.sort(key=lambda r: -(r[6] or 0))
    head = ["weapon", "hits", "shots", "fire s", "hit", "shot", "dps", "x bal", "taken", "kills", "dist"]
    print(f"{files} recordings with weapon rows, against: {a.vs}")
    print(f"{head[0]:32}" + "".join(f"{c:>9}" for c in head[1:]))
    for r in rows:
        print(f"{r[0]:32}" + "".join(f"{c:>9}" for c in r[1:]))
    if a.csv:
        with open(a.csv, "w", newline="", encoding="utf-8") as f:
            csv.writer(f).writerows([head] + rows)


if __name__ == "__main__":
    main()
