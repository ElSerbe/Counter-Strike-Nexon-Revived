#!/usr/bin/env python3
"""The weapons only one shop sells for good ("Exclusive": true in Data/ShopGear.json).

Takes them out of the permanent prizes of the game's boxes (Data/BoxContents.json): a box that is only theirs, or where one is
chosen, lends them for DAYS days. Run it after gen_box_contents.py or after marking another weapon; running it twice changes
nothing. It also says if anything else gives one of them.

  python -X utf8 mod/tools/exclusive_weapons.py
"""
import json, os, re

DAYS = 7
BIN = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "server", "CSNZ_Server", "bin")
DATA = os.path.join(BIN, "Data")


def bare(path):
    s = open(path, encoding="utf-8-sig", errors="replace").read()
    s = re.sub(r'("(?:\\.|[^"\\])*")|//[^\n]*|/\*.*?\*/', lambda m: m[1] or "", s, flags=re.S)
    return re.sub(r",(\s*[}\]])", r"\1", s)


gear = json.loads(bare(os.path.join(DATA, "ShopGear.json")))
only = {g["ItemID"]: g["Name"] for shop in ("BlackMarket", "RiftExchange") for g in gear[shop] if g.get("Exclusive")}
path = os.path.join(DATA, "BoxContents.json")
raw = open(path, "rb").read().decode("utf-8")
nl = "\r\n" if "\r\n" in raw else "\n"
out, how, box, changed = [], "", "", 0
for line in raw.split(nl):
    head = re.match(r'\t\t"(\d+)": \{(.*), "Prizes": \[$', line)
    if head:
        box, how = head[1], json.loads("{" + head[2] + "}")["Open"]
    prize = re.match(r'(\t\t\t)(\{.*\})(,?)$', line)
    p = json.loads(prize[2]) if prize else {}
    theirs = [i for i in p.get("Items", []) if i in only]
    if not theirs or p.get("Days"):
        out.append(line)
        continue
    changed += 1
    rest = [i for i in p["Items"] if i not in only]
    rows = [dict(p, Items=rest)] if rest else []
    if not rest or how == "Choose":
        lent = dict(p, Items=theirs, Days=DAYS)
        lent["Label"] = re.sub(r" \(permanent\)$", "", p["Label"]) + f" ({DAYS} days)"
        rows.append(lent)
    out += [prize[1] + json.dumps(r, ensure_ascii=False) + ("," if n + 1 < len(rows) else prize[3]) for n, r in enumerate(rows)]
open(path, "wb").write(nl.join(out).encode("utf-8"))
print(len(only), "exclusive weapons;", changed, "prizes changed in the boxes")

for f in ("Data/Warbonds.json", "Data/RewardBoxes.json", "Data/SupplyBoxes.json", "Data/ModeRewards.json", "Data/RedeemCodes.json", "Data/DailyLogin.json",
          "Data/DailyDecoders.json", "Data/WeaponAscend.csv", "Data/Synthesis.csv", "ItemBox.json", "ItemRewards.json"):
    full = os.path.join(BIN, f)
    if os.path.exists(full):
        for i in sorted({int(n) for n in re.findall(r"(?<![\w.])\d{2,5}(?![\w.])", bare(full))} & set(only)):
            print("  also in", f + ":", i, only[i])
