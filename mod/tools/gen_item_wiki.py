"""The wiki with the number of every item of the game: docs/wiki/*.md.

    python -X utf8 mod/tools/gen_item_wiki.py <cso_na_en.txt> [--out folder] [--wiki]

cso_na_en.txt is the game's own list of English texts (it's Nexon's: it isn't in this repository, take it from your game).
--wiki writes the links the way a GitHub wiki wants them (without ".md").
"""
import argparse
import collections
import csv
import io
import json
import re
from pathlib import Path

HERE = Path(__file__).resolve().parent
DATA = HERE.parent / "server" / "CSNZ_Server" / "bin" / "Data"
REPO = "https://github.com/ElSerbe/Counter-Strike-Nexon-Revived"

WEAPON_PAGES = {"1": "Pistols", "2": "Shotguns", "3": "Submachine guns", "4": "Rifles and snipers", "5": "Machine guns",
                "6": "Equipment and grenades", "11": "Melee"}
CLASS_PAGES = {
    "Class": "Characters", "ClassMod": "Character traits", "HeadCostume": "Costumes", "FaceCostume": "Costumes",
    "BackCostume": "Costumes", "PelvisCostume": "Costumes", "ArmCostume": "Costumes", "PetCostume": "Pets",
    "ZombieSkinCostume": "Zombie skins", "zbRespawnEffect": "Zombie skins", "WeaponPaintItem": "Weapon paints",
    "WeaponPaintRemoveItem": "Weapon paints", "SkinItem": "Weapon paints", "WeaponParts": "Weapon parts",
    "LotteryKeyItem": "Decoders", "RewardItem": "Boxes and rewards", "RewardItemMerged": "Boxes and rewards",
    "GiftItem": "Boxes and rewards", "EventItem": "Tickets and event items", "LobbyBG": "Nameplates", "Tattoo": "Tattoos",
    "zbsaddonitem": "Zombie Scenario add-ons", "CombatInfoItem": "Damage fonts and kill taunts",
}
GROUPS = [
    ("Weapons", ["Pistols", "Shotguns", "Submachine guns", "Rifles and snipers", "Machine guns", "Melee", "Equipment and grenades"]),
    ("Characters and looks", ["Characters", "Character traits", "Costumes", "Pets", "Zombie skins", "Tattoos", "Sprays",
                              "Damage fonts and kill taunts", "Nameplates"]),
    ("Weapon upgrades", ["Weapon paints", "Weapon parts", "Crafting"]),
    ("Boxes, decoders and tickets", ["Decoders", "Boxes and rewards", "Tickets and event items"]),
    ("Everything else", ["Skill Perks", "Zombie Scenario add-ons", "Passes, boosts and other items"]),
]
SLOTS = {"HeadCostume": "Head", "FaceCostume": "Face", "BackCostume": "Back", "PelvisCostume": "Pelvis", "ArmCostume": "Arm"}


def clean(text):
    text = re.sub(r"<[0-9a-fA-F]{6}>|\\[nwyrd]", " ", text)
    return re.sub(r"\s+", " ", text).strip()


def cell(text):
    return text.replace("|", "\\|").replace("<", "&lt;").replace("*", "\\*").replace("_", "\\_")


def slug(page):
    return page.replace(",", "").replace(" ", "-")


class Items:
    def __init__(self, texts):
        raw = Path(texts).read_bytes()
        raw = raw.decode("utf-16" if raw[:2] in (b"\xff\xfe", b"\xfe\xff") else "utf-8-sig", "replace")
        self.texts = {k.lower(): v for k, v in re.findall(r'^\s*"([^"]+)"\s+"((?:[^"\\]|\\.)*)"', raw, re.M)}
        self.names = json.loads((DATA / "ItemNames.json").read_text(encoding="utf-8-sig"))
        text = (DATA / "Item.csv").read_text(encoding="utf-8-sig", errors="replace")
        rows = [r for r in csv.reader(io.StringIO(text)) if r and r[0].isdigit()]
        new = [next(csv.reader([r])) for r in json.loads((DATA / "NewItems.json").read_text(encoding="utf-8-sig"))["rows"]]
        self.new = {r[0] for r in new}
        seen, self.rows = set(), []
        for r in new + rows: # (a new one's row is the good one)
            if r[0] not in seen:
                seen.add(r[0])
                self.rows.append(r)
        self.rows.sort(key=lambda r: int(r[0]))

    def name(self, r):
        for key in ("cso_item_name_" + r[2], "cso_" + r[2]):
            text = clean(self.texts.get(key.lower(), ""))
            if text and all(ord(c) < 0x3000 for c in text):
                return text
        if r[0] in self.names:
            return clean(self.names[r[0]])
        if r[1] and r[1].isascii() and r[1].lower() != r[2].lower():
            return clean(r[1])
        return ""


def page_of(r, name):
    kind, category = r[3], r[4]
    if kind.startswith("SkillPerk"):
        return "Skill Perks"
    if kind.startswith("Fab") or kind in ("wpnascendpart", "ClassModMaterial"):
        return "Crafting"
    if kind in CLASS_PAGES:
        return CLASS_PAGES[kind]
    if category in WEAPON_PAGES and kind in ("Equipment", "PeriodicItem"):
        return WEAPON_PAGES[category]
    if r[2].lower().startswith("floatingd"):
        return "Damage fonts and kill taunts"
    if re.search(r"spray|emoticon", r[2] + name, re.I):
        return "Sprays"
    return "Passes, boosts and other items"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("texts")
    ap.add_argument("--out", default=str(HERE.parent.parent / "docs" / "wiki"))
    ap.add_argument("--wiki", action="store_true")
    a = ap.parse_args()
    items = Items(a.texts)
    link = lambda page: f"[{page}]({slug(page)}{'' if a.wiki else '.md'})"
    pages = collections.defaultdict(list)
    for r in items.rows:
        name = items.name(r)
        pages[page_of(r, name)].append((r, name))
    known = [p for _, g in GROUPS for p in g]
    assert not set(pages) - set(known), set(pages) - set(known)

    out = Path(a.out)
    out.mkdir(parents=True, exist_ok=True)
    for page, rows in pages.items():
        weapons, costumes = page in WEAPON_PAGES.values(), page == "Costumes"
        head = ["ID", "Name", "Internal name", "Put it in your inventory"]
        if weapons:
            head.append("Get it during a match")
        if costumes:
            head.insert(2, "Goes on")
        t = [f"# {page}", "", f"{len(rows)} items. {link('Home')}: how to use the commands.", ""]
        t += ["| " + " | ".join(head) + " |", "|" + " --- |" * len(head)]
        for r, name in rows:
            c = [r[0], cell(name) if name else "*(no name in the game)*", f"`{r[2]}`", f"`/additem {r[0]}`"]
            if weapons:
                c.append(f"`give {r[0]}`")
            if costumes:
                c.insert(2, SLOTS[r[3]])
            t.append("| " + " | ".join(c) + " |")
        (out / f"{slug(page)}.md").write_text("\n".join(t) + "\n", encoding="utf-8", newline="\n")

    index = []
    for title, group in GROUPS:
        index += [f"### {title}", ""] + [f"- {link(p)} ({len(pages[p])})" for p in group if p in pages] + [""]
    home = f"""# Item IDs

Every item of the game with its number, and how to get it: {len(items.rows)} items.

## Put an item in your inventory

Write this in the **chat** of the lobby or of a room:

```
/additem <ID> <amount> <days>
```

- `/additem 14` gives you the AWP forever.
- `/additem 165 50` gives you 50 decoders.
- `/additem 14 1 7` gives you the AWP for 7 days.

The amount is 1 and the days are forever when you leave them out. Characters, costumes, paints, boxes and tickets work the same way.

## Get a weapon during a match

Open the **console** in a match that you host and write these two lines:

```
sv_cheats 1
give 14
```

- The number is the item's ID: pistols, rifles, knives, grenades and the weapons from Nexon's last updates all work.
- The weapon is yours until you die or drop it. For good, use `/additem`.
- The weapons from mods use `cw_give` and their internal name. `cw_list` shows them all.
- `sv_cheats 1` lowers the medals you get for that match.
- Some modes don't let you carry other weapons (Zombie Hero as the hero, All Star, Gun Deathmatch...).

## The lists

{chr(10).join(index)}
*Made by [`gen_item_wiki.py`]({REPO}/blob/main/mod/tools/gen_item_wiki.py) from the game's own item list. Something wrong? [Tell us]({REPO}/issues).*
"""
    (out / "Home.md").write_text(home, encoding="utf-8", newline="\n")
    side = [link("Home") if a.wiki else "[Item IDs](Home.md)", ""]
    for title, group in GROUPS:
        side += [f"**{title}**", ""] + [f"- {link(p)}" for p in group if p in pages] + [""]
    if a.wiki:
        (out / "_Sidebar.md").write_text("\n".join(side), encoding="utf-8", newline="\n")
    print(len(items.rows), "items,", len(pages), "pages;", sum(1 for p in pages.values() for _, n in p if not n), "without a name;",
          {p: len(v) for p, v in pages.items()})


if __name__ == "__main__":
    main()
