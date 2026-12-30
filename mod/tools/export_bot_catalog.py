"""Exports what the room's AI player editor (web/bots) needs from the game files: the weapons and characters an
AI player can use, with English names and icons.

Writes web/bots/catalog.json and the icons it lacks into web/shop/icons/<itemID>.png (shared with the shop).
  primary / secondary: botassist_weapons.txt (what bots can buy; category 1 = pistol)
  melee: Item.csv category 11 (knives, axes...)
  equipment: Item.csv category 6 (grenades, launchers, Chainsaw...): for the room's weapon filters; its main weapons ("main": botassist_weapons.txt's category 6) are for the AI players too
  characters: botassist_characters.txt (class items with their team)
  wear: the accessories of the Rift Exchange (head, face, back, arm, pelvis), for AI players with a look of their own

Usage: python export_bot_catalog.py
"""
import json
import os
import tempfile

import export_shop_assets as shop

BOTASSIST = os.path.join(shop.MOD, "tools", "botassist")
OUT = os.path.join(shop.MOD, "web", "bots", "catalog.json")
# the Equipment an AI player can carry as its own: what is thrown (mines, turrets and drones need a person)
THROWN = {26, 30, 31, 174, 212, 214, 215, 247, 251, 313, 394, 720, 845, 8114, 8126, 8136, 8148, 8333, 8886, 9187, 9561, 9562, 9563, 9564, 9565}
CATEGORY_NAMES = {1: "Pistol", 2: "Shotgun", 3: "SMG", 4: "Rifle", 5: "Machine gun", 11: "Melee", 7: "Character", 6: "Equipment"}
# category 6 too, but gear everybody has and things only a mode gives
NOT_WEAPONS = {"nightvision", "kevlar", "kevlar_helmet", "defuser", "vxlgrenade",
               "fireextinguisher", "throwingstone", "throwingbottle", "herochainsaw"}
# in the lists of weapons too, but only what a mode or the game itself puts in the hands: bare hands, Studio's knife,
# Zombie Shelter's axe, a first aid kit, the Snowman's gun, and two Balrogs with no name (#281)
NOT_FOR_LISTS = {"zhehand", "standalonehands", "standaloneknife", "vxlknife", "zhebox03", "shelteraxe", "beast-snowman",
                 "balrog9wc", "balrog11wc"}
# guns people have and bots don't buy: only the room's weapon filters show them ("people" in the row, see bots.js)
# (the server keeps them from the bots by id: warbondmanager.cpp, PeopleOnly)
# Dual UZI Blank closed the game in the zombie modes when it was fired (guarded since 2.0.0: gun_fixes.inl PropOrZero, to be
# tried in game): the bots keep away from it, and no shop or box gives it
PEOPLE_GUNS = {"monkeywpnset1": ("primary", 5), "monkeywpnset2": ("secondary", 1), "dualuziw": ("primary", 3)}
# places for accessories, one of each at a time
WEAR = ["Head", "Face", "Back", "Arm", "Pelvis"]
# where the game's text and ItemNames.json have no name
NAMES = {"heartbomb": "Heart Grenade", "fgrenade2": "Frag Grenade", "mooncake": "Mooncake Grenade", "cartfrag": "Dao Grenade", "pumpkin": "Pumpkin Grenade",
         "waterbomb": "Water Balloon Grenade", "huntgrenade": "Thunder Flash V"}


def read_list(name):
    """'<id> <number> ; comment' lines -> [(id, number)]"""
    out = []
    for line in open(os.path.join(BOTASSIST, name), encoding="latin1"):
        if line.startswith(";"):
            continue
        parts = line.split(";")[0].split()
        if len(parts) >= 2 and parts[0].isdigit():
            out.append((int(parts[0]), int(parts[1])))
    return out


def known_name(known, item_id):
    v = known.get(str(item_id))
    return v.get("name") if isinstance(v, dict) else v


def main():
    items = shop.load_items()
    weapons = read_list("botassist_weapons.txt")
    characters = read_list("botassist_characters.txt")
    melee = [i for i, it in items.items() if it["category"] == "11" and it["class"] in ("Equipment", "PeriodicItem")]

    entries = {}
    mains = {item_id for item_id, cat in weapons if cat == 6}
    for item_id, cat in weapons:
        if cat == 6:
            continue  # (with the equipment, below)
        entries[item_id] = {"slot": "secondary" if cat == 1 else "primary", "category": cat}
    for item_id in melee:
        entries[item_id] = {"slot": "melee", "category": 11}
    for item_id, team in characters:
        entries[item_id] = {"slot": "character", "category": 7, "team": team}

    for item_id, it in items.items():
        if it["category"] == "6" and it["class"] in ("Equipment", "PeriodicItem") and it["resource"].lower() not in NOT_WEAPONS:
            entries[item_id] = {"slot": "equipment", "category": 6, "main": item_id in mains}
        elif it["resource"].lower() in PEOPLE_GUNS:
            slot, cat = PEOPLE_GUNS[it["resource"].lower()]
            entries[item_id] = {"slot": slot, "category": cat, "people": True}
        elif item_id == 438:
            entries[item_id] = {"slot": "primary", "category": 3, "as": "MP7A1"}
        elif item_id == 408:
            entries[item_id] = {"slot": "primary", "category": 4, "as": "AK47 Custom"}
    for item_id in [i for i in entries if items.get(i, {}).get("resource", "").lower() in NOT_FOR_LISTS]:
        del entries[item_id]

    available = shop.nar_files()
    candidates = {}
    for item_id in entries:
        res = items.get(item_id, {}).get("resource")
        if not res:
            continue
        cands = [f"gfx/vgui/basket/{res}.tga"]
        for cut in range(len(res) - 1, 3, -1):
            path = f"gfx/vgui/basket/{res[:cut]}.tga"
            if path in available:
                cands.append(path)
                break
        candidates[item_id] = cands

    os.makedirs(shop.ICON_DIR, exist_ok=True)
    made = 0
    with tempfile.TemporaryDirectory() as tmp:
        wanted = sorted({c for cands in candidates.values() for c in cands})
        # one nartool call per chunk keeps the command line short
        for i in range(0, len(wanted), 400):
            shop.run_nartool(wanted[i:i + 400], tmp)
        shop.run_nartool(["resource/cso_na_en.txt"], tmp)
        loc = shop.load_names(os.path.join(tmp, "resource", "cso_na_en.txt"))
        for item_id, cands in candidates.items():
            path = next((c for c in cands if os.path.exists(os.path.join(tmp, c))), None)
            if not path:
                continue
            dst = os.path.join(shop.ICON_DIR, f"{item_id}.png")
            if not os.path.exists(dst):
                try:
                    open(dst, "wb").write(shop.tga_to_png(open(os.path.join(tmp, path), "rb").read()))
                    made += 1
                except ValueError as e:
                    print(f"skip {path}: {e}")
                    continue
            entries[item_id]["icon"] = True

    # the items the game's text has no name for (the Umbra and Blank ones...): the names the shop uses
    known = json.load(open(os.path.join(shop.SERVER_DATA, "ItemNames.json"), encoding="utf-8"))
    catalog = {"primary": [], "secondary": [], "melee": [], "character": [], "equipment": []}
    twins, copies = [], []
    first = {}  # (slot, resource, name) -> its row: MG3 148, 6002 and 6006 are the same gun three times (#251)
    for item_id, e in sorted(entries.items()):
        it = items.get(item_id, {})
        res = it.get("resource", "")
        name = (NAMES.get(res.lower()) or loc.get(f"cso_item_name_{res}") or loc.get(f"cso_{res}") or known_name(known, item_id) or it.get("name")
                or str(item_id))
        if e.get("as"):  # another item of a gun in the lists: chosen with it
            twins.append((item_id, e))
            continue
        same = first.get((e["slot"], res, name)) if res and e["slot"] != "character" else None
        if res.lower().endswith("zhc"):  # Zombie Hero Classic's version: who picks the gun gets it there (botassist zhc_guns.inl)
            copies.append((item_id, e["slot"], {"buffm4a1zhc": "buffm4", "buffak47zhc": "buffak"}.get(res.lower(), res.lower()[:-3]), name))
            if any(r.lower() == copies[-1][2] and s == e["slot"] for s, r, _ in first):
                continue
        if same:
            same.setdefault("also", []).append(item_id)  # (what's saved with this id still finds it: bots.js byId)
            continue
        row = {"id": item_id, "name": name, "category": CATEGORY_NAMES.get(e["category"], "")}
        if e.get("icon"):
            row["icon"] = f"/shop/icons/{item_id}.png"
        if "team" in e:
            row["team"] = e["team"]
        if e.get("people"):
            row["people"] = True
        if e.get("main"):
            row["main"] = True
        if item_id in THROWN:
            row["thrown"] = True
        first[e["slot"], res, name] = row
        catalog[e["slot"]].append(row)
    for item_id, e in twins:
        row = next((r for r in catalog[e["slot"]] if r["name"] == e["as"]), None)
        if row:
            row.setdefault("also", []).append(item_id)
    for item_id, slot, res, name in copies:
        row = next((x for (s, r, _), x in first.items() if s == slot and r.lower() == res), None)
        if row and row["id"] != item_id and item_id not in row.get("also", []):
            row.setdefault("also", []).append(item_id)
            catalog[slot] = [x for x in catalog[slot] if x["id"] != item_id]
    for rows in catalog.values():
        rows.sort(key=lambda r: (r["category"], r["name"].lower()))

    # accessories: the Rift Exchange's list has them named and sorted out already (gen_rift_exchange.py)
    rift = json.load(open(os.path.join(shop.SERVER_DATA, "RiftExchange.json"), encoding="utf-8"))["Items"]
    catalog["wear"] = []
    for it in sorted((x for x in rift if x["Kind"] in WEAR), key=lambda x: (WEAR.index(x["Kind"]), x["Name"].lower())):
        row = {"id": it["ItemID"], "name": it["Name"], "category": it["Kind"]}
        if os.path.exists(os.path.join(shop.ICON_DIR, f"{it['ItemID']}.png")):
            row["icon"] = f"/shop/icons/{it['ItemID']}.png"
        catalog["wear"].append(row)

    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    json.dump(catalog, open(OUT, "w", encoding="utf-8"), ensure_ascii=False, separators=(",", ":"))
    print({k: len(v) for k, v in catalog.items()}, f"{made} new icons -> {shop.ICON_DIR}", f"catalog -> {OUT}")


if __name__ == "__main__":
    main()
