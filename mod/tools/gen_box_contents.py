#!/usr/bin/env python3
"""Data/BoxContents.json: what the game's own boxes have inside.

Nexon kept the contents on its servers, but most boxes say in their description what they gave. This reads those descriptions
(the client's English texts), turns the names into items and writes the contents. A box whose description only hints at it
("one of the JANUS guns") gets the items that fit; one that says nothing gets a mix that fits its name. The last two kinds get
"Text", so the game shows what is inside.

  python -X utf8 mod/tools/gen_box_contents.py <cso_na_en.txt in UTF-8> [report.txt]
"""
import collections, csv, json, os, random, re, sys

HERE = os.path.dirname(os.path.abspath(__file__))
BIN = os.path.join(HERE, "..", "server", "CSNZ_Server", "bin")
rnd = random.Random(20261222)


def load(path):
    s = open(os.path.join(BIN, path), encoding="utf-8-sig").read()
    s = re.sub(r'("(?:\\.|[^"\\])*")|//[^\n]*|/\*.*?\*/', lambda m: m[1] or "", s, flags=re.S)
    return json.loads(re.sub(r",(\s*[}\]])", r"\1", s))


rows = [r for r in csv.reader(open(os.path.join(BIN, "Data/Item.csv"), encoding="utf-8-sig", errors="replace")) if r]
head = next(r for r in rows if r[0].lstrip(";") == "ID")
COL = {n: i for i, n in enumerate(head)}
NO_MODEL = {8892, 8893}  # Sephiroth and CS Devil: in the game's tables, but their models never came with it (#343)
ITEM = {int(r[0]): r for r in rows if r[0].isdigit() and int(r[0]) not in NO_MODEL}
NAMES = {int(k): v for k, v in load("Data/ItemNames.json").items() if k.isdigit()}
TEXT = {}
for line in open(sys.argv[1], encoding="utf-8", errors="replace"):
    m = re.match(r'\s*"CSO_Item_(Name|Desc)_([^"]+)"\s*"(.*)"', line)
    if m:
        TEXT[m[1], m[2].lower()] = m[3]
REWARDS = {int(k) for k in load("ItemRewards.json") if k.isdigit()}
OURS = {int(k) for k in load("Data/RewardBoxes.json")["Boxes"]}
crafting = json.dumps(load("Data/Crafting.json"))


def res(i): return ITEM[i][2]
def cls(i): return ITEM[i][3]
def cat(i): return int(ITEM[i][4] or 0)
def grade(i): return int(ITEM[i][COL["ItemGrade"]] or 0)
def name(i): return re.sub(r"\s+", " ", TEXT.get(("Name", res(i).lower())) or NAMES.get(i) or "").strip()
def desc(i):
    d = re.sub(r"<[0-9a-fA-F]{6}>", "", TEXT.get(("Desc", res(i).lower())) or "").replace("\\n", "\n")
    return d.replace("%%", "%")


def shown(i):  # a few items have no text in the client
    n = {8576: "Exploration Success Rate-Up (+10)", 8658: "Exploration Success Rate-Up (+20)", 8324: "Exploration Slot Expansion"}.get(i) or name(i)
    return n.replace("%", "")


def norm(s):
    s = s.replace("’", "'").lower().replace("ⅴ", "v")
    s = re.sub(r"\b(the|a|an)\b", "", s)
    return re.sub(r"[^\w+]", "", s)


INDEX = collections.defaultdict(list)
for i in ITEM:
    if name(i):
        INDEX[norm(name(i))].append(i)

ALIAS = {norm(a): b for a, b in {
    "Claymore Mind MDS": "Claymore Mine MDS", "Star Chaser": "Star Chaser SR", "Transcendence Ji Yoon Choi": "Transcendent Choi Ji Yoon",
    "Transcendence Yuri": "Transcendent Yuri", "Transcendence Michaela": "Transcendent Michaela", "Rose Phonix": "Rose Phoenix",
    "D. Eagle Crimson Hunter": "Desert Eagle Crimson Hunter", "D.Eagle Crimson Hunter": "Desert Eagle Crimson Hunter",
    "Flane Jackhammer": "Flame Jackhammer", "Aetheris's Beacon": "Aetheris' Beacon", "Kalael's Wings": "Kal-El's Wings", "Kalael": "Kal-El",
    "Leveling Amplifier": "Level Up Amplifier", "Advanced Stamina Formula": "Advanced Stamina Drug", "Random -1 Dehancement": "Random -1 Anti-Enhancement Material",
    "Random -1 Dehancement Material": "Random -1 Anti-Enhancement Material", "Awakening Materials: Change Stat": "Awakening Materials: Change Stats",
    "Spring Flowers Nameplate": "Spring Flower Nameplate", "Spring Flowers Font": "Spring Flower Font", 
    "Special Transcendence Weapon Box": "Special Transcendence Weapon Selection Box", "[ZHC] Dragon Sword": "[ZHC] Green Dragon Sword",
    "Vendetta": "Bendita", "Lace": "Race", "Indian Shield": "Ceremonial Shield", "JANUS-7 Xmas Edition": "JANUS-7 Christmas Edition",
    "Awakening of the Zhu Bajie Minigun": "Zhu Bajie Minigun", "Awakening of the Sha Wujing Dual Handgun": "Sha Wujing Dual Handgun", "Awakening of the Ruyi Stick": "Ruyi Stick",
    "Santa Light Zombie": "Santa Light Zombie (Costume)", "Santa Heavy Zombie": "Santa Heavy Zombie (Costume)", "Cute Bunny Balloon Nameplate": "Bunny Balloon Nameplate", "Cute SD Character Nameplate": "Cute SD Character's Nameplate",
    "Basic Stamina Formula": "Low-Level Stamina Drug", "Basic Power Amplifier": "Low-Level Power Amplifier", "Basic Body Armor": "Low-Level Body Armor", "Basic Magazine": "Low-Level Magazine", "Basic Boots": "Low-Level Boots",
    "Sylphid Moonglow": "Sylphid", "Whip Sword Moonglow": "Whip Sword", "Death Eater Moonglow": "Death Eater", "[ZHC] Dual Infinity Final Moonglow": "[ZHC] Dual Infinity Final", "Dual Infinity Final Moonglow": "Dual Infinity Final",
    "Dehancement Material Parts Rate Box": "Dehancement Material Rate Box", "Dehancement Material": "Dehancement Material Box",
}.items()}
BY_ID = {norm(a): b for a, b in {
    "Weapon Paint - KR": 8001, "Weapon Paint - CN": 8002, "50 Weapon Enhancement EXP": 8566, "100 Weapon Enhancement EXP": 8481, "200 Weapon Enhancement EXP": 8482,
    "Damage Dehancement Material": 5251, "Weight Dehancement Material": 5252, "Accuracy Dehancement Material": 5253, "Rate of Fire Dehancement Material": 5254, "Recoil Dehancement Material": 5255, "Ammo Count Dehancement Material": 5256,
    "50 Weapon Enhancement EXP Coupon": 8566, "100 Weapon Enhancement EXP Coupon": 8481, "200 Weapon Enhancement EXP Coupon": 8482,
    "Weapon Enhancement EXP Coupon 100": 8481, "Weapon Enhancement EXP Coupon 200": 8482, "Weapon Enhancement EXP Coupon (100)": 8481,
    "Weapon Enhancement EXP Coupon (200)": 8482, "Exploration Success Rate-Up +10%": 8576, "Exploration Success Rate-Up (+10%)": 8576,
    "Exploration Success Rate-Up +20%": 8658, "Exploration Success Rate-Up (+20%)": 8658, "Exploration Slot Expansion Coupon": 8324,
}.items()}
WEAPON_CATS = (1, 2, 3, 4, 5, 6, 11)
problems = []


def weapon(i): return cls(i) == "Equipment" and cat(i) in WEAPON_CATS
def find(n):
    k = norm(n)
    if k in BY_ID:
        return BY_ID[k] if BY_ID[k] in ITEM else 0
    if k in ALIAS:
        k = norm(ALIAS[k])
    ids = INDEX.get(k) or INDEX.get(k.rstrip("s")) or []
    if not ids:
        return 0
    order = lambda i: (not (weapon(i) or cls(i) == "Class"), cls(i) == "EventItem", not known(i), i)
    return min(ids, key=order)


def known(i): return cls(i) != "RewardItem" or reward_id(i) in REWARDS or i in OURS
def reward_id(i):
    v = ITEM[i][COL["rewardID"]]
    return int(v) if v.isdigit() else 0


# ---- the kinds of prizes a box can have
decoders = load("ItemBox.json")
POOL = collections.defaultdict(set)  # grade -> weapons and characters that the decoders give (all of them work)
for d in decoders.values():
    if isinstance(d, dict):
        for rate in d.get("Rate", {}).values():
            for i in rate["Items"]:
                if i in ITEM:
                    POOL["class" if cls(i) == "Class" else "weapon", grade(i)].add(i)


def pool(kind, *grades): return sorted(set().union(*(POOL[kind, g] for g in grades)))
def series(rx, *no):
    return sorted(i for i in ITEM if weapon(i) and re.search(rx, name(i)) and not any(re.search(n, name(i)) for n in no) and known(i))


def of_class(*names): return sorted(i for i in ITEM if cls(i) in names and name(i))
MAXLV = {int(r[0]): int(r[1] or 0) for r in csv.reader(open(os.path.join(BIN, "Data/ReinforceMaxLv.csv"), encoding="utf-8-sig")) if r and r[0].isdigit()}


def P(items, weight=1, days=0, count=1, top=0, label="", level=0, parts=None):
    items = [items] if isinstance(items, int) else list(items)
    if level:  # what can't be enhanced that far
        if len(items) > 1: items = [i for i in items if MAXLV.get(i, 0) >= level]
        else: level = min(level, MAXLV.get(items[0], 0))
    p = {"Weight": weight, "Items": items}
    if count > 1 or top > count: p["Min"] = count; p["Max"] = max(count, top)
    if days: p["Days"] = days
    if level: p["Level"] = level
    if parts: p["Parts"] = parts
    if not label:
        label = shown(items[0]) if len(items) == 1 else "?"
        if level: label += " +%d" % level
        if days: label += " (%d days)" % days if days > 1 else " (1 day)"
        if count > 1 or top > count: label = ("%d-%d" % (count, top) if top > count else str(count)) + " x " + label
    p["Label"] = label
    return p


def medals(lo, hi=0, weight=1):
    hi = max(lo, hi)
    return {"Weight": weight, "Kind": "Medals", "Min": lo, "Max": hi, "Label": "%d medals" % lo if lo == hi else "%d-%d medals" % (lo, hi)}


ADDONS = lambda w, lo, hi: {"Weight": w, "Kind": "Addon", "Min": lo, "Max": hi, "Label": "%d-%d Zombie Scenario add-ons" % (lo, hi) if hi > lo else "%d Zombie Scenario add-ons" % lo}
EXT = 676
DEC = dict(event=803, rare=8310, unique=8308, trans=8292, transp=8293, epic=2198, cls=8311, clsp=8312, paint=9084, allin=9184, supreme=806)
DEHANCE = [5251, 5252, 5253, 5254, 5255, 5256]
DEHANCE_PART = [5257, 5258, 5259, 5260, 5261, 5262]
def parts(g): return list(range(4600 + 1, 4618 + 1)) if g == 6 else [4000 + 5 * k + g for k in range(19)]
def festive(good=1.0):
    """an event's box that doesn't say what it had"""
    return [medals(20, 80, 30), P([DEC["event"], DEC["rare"], DEC["unique"], DEC["cls"]], 22, count=1, top=3, label="1-3 decoders"), P(EXT, 16, count=3, top=10, label="3-10 Extension Coupons"),
            P([8481, 8482], 12, count=2, top=5, label="2-5 Weapon Enhancement EXP"), P(pool("weapon", 4), 13, 7, label="Unique weapon (7 days)"),
            P(pool("weapon", 5), 6 * good, 7, label="Transcendence weapon (7 days)"), P(pool("weapon", 4), 0.7 * good, label="Unique weapon (permanent)")]


# ---- reading the descriptions
def tokens(text):
    """'AK-47 +6 (15 Days), Queen x1' -> [(name, days, count, level)]"""
    out = []
    for t in text:
        t = t.strip().strip(".").strip()
        t = re.sub(r"^(?:or|and) ", "", t)
        if not t: continue
        days, count, level = [0], 1, 0
        m = re.search(r"\((\d+(?:/\d+)*) ?Days?[^)]*\)", t, re.I)
        if m:
            days = [int(x) for x in m[1].split("/")]; t = t[:m.start()] + t[m.end():]
        t = re.sub(r"\((?:Permanent|Bound|Costume|Unlimited)\)", "", t, flags=re.I)
        m = re.search(r"\(?\bx ?(\d+)\)?\s*(?:each)?\s*$", t)
        if m:
            count = int(m[1]); t = t[:m.start()]
        m = re.search(r"\s\+(\d)\s*$", t)
        if m and not re.search(r"Rate-Up", t):
            level = int(m[1]); t = t[:m.start()]
        out.append((t.strip(), days, count, level))
    return out


def bullets(d): return [m[1].strip() for m in re.finditer(r"^\s*[-·•ㄴ]\s*(.+)$", d, re.M)]
def commas(s): return [re.sub(r"^(?:or|and) ", "", x.strip()) for x in re.split(r",\s*(?!\d{3}\b)(?![^()]*\))|\s+or\s+(?![^()]*\))|,?\s+and\s+(?=[A-Z\[])", s) if x.strip()]
def prose(d):
    m = re.search(r"(?:Contents|Available Items|Items Obtained|below)\s*:?\s*(?:\(Permanent\))?\s*:?\s*\n?\s*([^\n]+)", d)
    return m[1].strip() if m else ""


def mileage(n): return max(1, round(n / 50))


def resolve(box, toks, equal):
    out = []
    for n, days, count, level in toks:
        m = re.match(r"([\d,]+) ?mileage(?: Coupon)?$", n, re.I)
        if m:
            out.append(medals(mileage(int(m[1].replace(",", ""))) * count, weight=12)); continue
        m = re.match(r"(\d+) Premium CP$|(?:Free )?CP$", n)
        if m:
            out.append(medals(int(m[1] or 1) * (count if not m[1] else 1), weight=12)); continue
        m = re.match(r"(\d+) (?:enhanced )?(Transcendence )?[Ww]eapons?\b(?! (?:Enhancement|Paint))", n)
        if m:
            ids = pool("weapon", 5) if "Trans" in n else pool("weapon", 4, 5)
            for dd in days:
                out.append(P(rnd.sample(ids, min(int(m[1]), len(ids))), 1 if dd == 0 else 12, dd, label="One of %s %sweapons%s" % (m[1], m[2] or "", " (%d days)" % dd if dd else " (permanent)")))
            continue
        m = re.match(r"(.+?) \((.+)\)$", n)
        if m and re.match(r"(RED|VETERAN|CAMO) Series", n):
            for g in commas(m[2]):
                word = {"RED": "RED", "VETERAN": "Veteran", "CAMO": "Camo"}[m[1].split()[0]]
                key = norm(g.replace("Desert Eagle", "Eagle"))
                hit = [i for i in ITEM if weapon(i) and re.search(word, name(i), re.I) and key.replace("-", "") in norm(name(i))]
                if hit: out.append(P(hit[0]))
                else: problems.append("%d %s: %s %s" % (box, name(box), word, g))
            continue
        if n == "Top.7":
            out.append(P([i for i in map(find, "Hunter Killer X-15|Dual Infinity Final|mg3|Red Dragon Cannon|BOUNCER|Blade Runebreaker|SG552 Lycanthrope".split("|")) if i], 1, label="One of the Top 7 weapons"))
            continue
        i = find(n)
        if not i:
            problems.append("%d %s: %s" % (box, name(box), n)); continue
        for dd in days:
            strong = weapon(i) or cls(i) == "Class"
            w = 1 if equal else 12 if dd or not strong else 0.4 if grade(i) >= 6 else 1
            if not equal and not dd and "Costume" in cls(i): w = 4
            out.append(P(i, w, dd, count, level=level))
    return out


BOX = {}
UNNAMED = {"LuckyBag01": "Lucky Bag", "LuckyBag02": "Lucky Bag 2", "LuckyBag03": "Lucky Bag 3", "LuckyBag06": "Lucky Bag 6", "ZBox": "Z Box", "familyeventbadge": "Family Event Badge", "EventItemBox": "Event Box", "pandora2017": "Pandora's Box",
           "summerweaponbox": "Summer Weapon Box", "zombieclassicsupplybox": "Zombie Classic Supply Box", "seasoncommonbox": "Season Box", "seasonpartsbox3": "Season Parts Box (Grade 3)", "seasonpartsbox4": "Season Parts Box (Grade 4)",
           "seasonpartsbox5": "Season Parts Box (Grade 5)", "seasonmileagebox1": "Season Medal Box", "100cheeruppoint": "Cheer Points (100)", "1000cheeruppoint": "Cheer Points (1,000)", "sgmissilempartsbox": "Weapon with Parts Box",
           "m95tigermpartsbox": "Weapon with Parts Box 2", "y21s1jetgunmdpartsbox": "Weapon with Parts Box 3"}
def put(i, open_, prizes, text=False, source=""):
    prizes = [p for p in prizes if p and (p.get("Kind") or p["Items"])]
    if not prizes:
        problems.append("%d %s: EMPTY" % (i, name(i) or res(i))); return
    b = {"Name": name(i) or UNNAMED.get(i) or UNNAMED.get(res(i)) or res(i), "Open": open_}
    if not name(i): b["Unnamed"] = True
    if text:
        b["Text"] = text if isinstance(text, str) else re.sub(r"\n+", "\n", re.sub(r"^\s*\*.*(?:%s|unused|removed|[Dd]rop rate|Homepage).*$", "", desc(i), flags=re.M)).strip().replace("%", "")
    b["Prizes"] = prizes
    b["_"] = source
    BOX[i] = b


ALL, ONE, PICK = "All", "Spin", "Choose"
def by_text(i):
    d = desc(i)
    b = bullets(d)
    list_ = []
    if b:
        for x in b:
            m = re.search(r"\s*\(\d+(?:/\d+)+ Days[^)]*\)$", x)
            if m and len(commas(x)) > 1:  # "A, B and C (3/5/7 Days)": all of them
                list_ += [y + m[0] for y in commas(x[:m.start()])]; continue
            list_ += commas(x) if len(commas(x)) > 1 and not re.match(r"(RED|CAMO|VETERAN) Series", x) and not find(re.sub(r"\s*\(.*|\s+x\d+$", "", x)) else [x]
    elif prose(d):
        list_ = commas(re.sub(r"(Costume|Spray|Nameplate) \(((?:[^()]|\([^()]*\))*)\)", lambda m: m[0].replace(", ", "\0"), prose(d)).replace("\0", "\1"))
        list_ = [x.replace("\1", ", ") for x in list_]
    if not list_: return False
    flat = []
    for x in list_:  # "Costume (A, B), Spray (C, D)" and "50/100/200 Weapon Enhancement EXP Coupon x10 each"
        m, k = re.match(r"(Costume|Spray|Nameplate) \((.+)\)$", x), re.match(r"(\d+)/(\d+)/(\d+) (Weapon Enhancement EXP.*)", x)
        if m: flat += [re.sub(r"^(.+?)( \(Yuri\))?$", r"\1 Spray\2", y) if m[1] == "Spray" else y + (" Nameplate" if m[1] == "Nameplate" else "") for y in re.split(r", ", m[2])]
        elif k: flat += [n + " " + k[4] for n in k.groups()[:3]]
        else: flat.append(x)
    list_ = flat
    if re.search(r"[Cc]hoose|[Ss]elect|of your choice", d) and not re.search(r"grants the 2026", d): how = PICK
    elif re.search(r"Set\b|[Ss]et used|Package|Receive [Aa]ll|all of the f|[Oo]btained? [Ii]tems|Items Obtained|Reward Set|Rookie Set|contains each|contains all|its contents\b(?!.*automatically)|Obtained:", d + name(i)): how = ALL
    else: how = ONE
    if re.search(r"1 of|one of (?:a|the|several|\d+)|Provides 1 Item|Receive 1|chance", d) and how == ALL and not re.search(r"Receive [Aa]ll|all of the f|Items? Obtained|Obtained Items", d): how = ONE
    if i in (2870, 2908, 2921): how = ALL
    if i in (2624, 2667): how = ONE  # permanent and for some days of the same things: one of them
    toks = tokens(list_)
    prizes = resolve(i, toks, how != ONE or all(t[1] == [0] and (weapon(find(t[0]) or 1) or cls(find(t[0]) or 1) == "Class") for t in toks))
    if not prizes: return False
    put(i, how, prizes, source="description")
    return True


HAND = {}
def hand(*ids):
    def deco(f):
        for i in ids: HAND[i] = f
        return f
    return deco


exec(open(os.path.join(HERE, "gen_box_contents_rules.py"), encoding="utf-8").read())

todo = [i for i in ITEM if cls(i) == "RewardItem" and i not in OURS and not (reward_id(i) in REWARDS and i not in HAND)
        and not re.search(r"\b%d\b" % i, crafting) and not (5001 <= i <= 5058)]  # (the weapon blueprints are the workshop's)
silent = []
for i in sorted(todo):
    if i in HAND: HAND[i](i)
    elif rules(i): pass
    elif by_text(i): pass
    else: silent.append(i)
for i in silent:
    if name(i): put(i, ONE, festive(), True, "fits its name")
left = [i for i in todo if i not in BOX]

unnamed = {str(i): shown(i) for i in sorted({i for b in BOX.values() for p in b["Prizes"] for i in p.get("Items", [])}) if i not in NAMES and shown(i)}
out = os.path.join(BIN, "Data/BoxContents.json")
with open(out, "w", encoding="utf-8", newline="\n") as f:
    f.write("// What the game's own boxes have inside (src/manager/rewardboxes.cpp). Made by tools/gen_box_contents.py from the boxes' descriptions:\n"
            "// a change here is lost the next time it runs, so put yours in RewardBoxes.json, which wins over this file (same format).\n"
            "// Open: \"All\" = everything in it; \"Choose\" = one of all of them, chosen; \"Spin\" = one at random, by Weight. Days 0 = permanent.\n"
            "// Level: the weapon's enhancement. Parts: the parts it has on. Text: shown in the game, for boxes whose own text doesn't say what's inside.\n{\n\t\"Boxes\": {\n")
    lines = []
    for i, b in sorted(BOX.items()):
        b = {k: v for k, v in b.items() if k != "_"}
        pr = b.pop("Prizes")
        lines.append('\t\t"%d": {%s, "Prizes": [\n%s\n\t\t]}' % (i, json.dumps(b, ensure_ascii=False)[1:-1], ",\n".join("\t\t\t" + json.dumps(p, ensure_ascii=False) for p in pr)))
    f.write(",\n".join(lines) + "\n\t},\n\t\"Names\": " + json.dumps(unnamed, ensure_ascii=False) + "\n}\n")
print(len(BOX), "boxes:", dict(collections.Counter((b["_"], b["Open"]) for b in BOX.values())))
print("nothing for", len(left), [(i, res(i)) for i in left][:200])
print(len(problems), "problems"); print("\n".join(problems))
if len(sys.argv) > 2:
    with open(sys.argv[2], "w", encoding="utf-8") as f:
        for i, b in sorted(BOX.items()):
            f.write("%d %s [%s, %s] %s\n" % (i, b["Name"], b["Open"], b["_"], "; ".join("%s(%g)" % (p["Label"], p["Weight"]) for p in b["Prizes"])[:900]))
