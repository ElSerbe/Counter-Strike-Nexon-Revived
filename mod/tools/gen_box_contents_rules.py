# the boxes gen_box_contents.py can't read from a list: what they say in a sentence, or their family (run inside it)

def ids(*names):
    out = [find(n) for n in names]
    for n, i in zip(names, out):
        if not i: problems.append("rules: " + n)
    return [i for i in out if i]


def each(names, days=0, count=1): return [P(i, 1, days, count) for i in ids(*names.split("|"))]
def pick(items, days=0): return [P(i, 1, days) for i in items]
SERIES_HELP = lambda: P(pool("weapon", 3, 4), 45, 7, label="Weapon good against zombies (7 days)")


def rules(i):
    n, d, r = name(i), desc(i), res(i)
    m = re.match(r"([\d,]+) Mileage Coupon", n)
    if m:
        k = 20 if i == 2545 else mileage(int(m[1].replace(",", "")))  # (nine of them in each Season Pass: the user, 2026-12-28)
        put(i, ALL, [medals(k)], "Press [Use] to exchange it for %d medals.\n(Mileage isn't used here.)" % k, "mileage"); return True
    m = re.match(r"Mileage Coupon Lv\.(\d)", n)
    if m:
        k = mileage(500 * int(m[1]))
        put(i, ONE, [medals(max(1, k // 5), k)], "Press [Use] to exchange it for up to %d medals.\n(Mileage isn't used here.)" % k, "mileage"); return True
    m = re.match(r"(\d+)cheeruppoint", r)
    if m:
        put(i, ALL, [medals(max(1, int(m[1]) // 20))], source="points"); return True
    m = re.match(r"([\d,]+) Epic Fragments? Ticket", n)
    if m:
        k = max(1, round(int(m[1].replace(",", "")) / 100))
        put(i, ALL, [P(DEC["epic"], count=k)], "Epic Fragments aren't used here: press [Use] to exchange it for %d Epic Decoders." % k, "fragments"); return True
    m = re.match(r"Grade (\d) Parts Reward Box", n)
    if m:
        g = int(m[1]); put(i, ONE, [P(parts(g), label="Grade %d part" % g)], source="description"); return True
    m = re.search(r"random Part of rank (\d)-(\d)", d)
    if m:
        lo, hi = int(m[1]), int(m[2])
        put(i, ONE, [P(parts(g), 3 ** (hi - g) if hi - g < 4 else 60, label="Grade %d part" % g) for g in range(lo, hi + 1)], source="description"); return True
    if n == "Parts Reward Box 04":  # the only one that doesn't say its ranks: 03 has 2-3 and 05 has 2-6
        put(i, ONE, [P(parts(g), 3 ** (5 - g), label="Grade %d part" % g) for g in range(2, 6)], True, "between its neighbours"); return True
    m = re.match(r"seasonpartsbox(\d)", r)
    if m:
        g = int(m[1]); put(i, ONE, [P(parts(g), label="Grade %d part" % g)], source="name"); return True
    m = re.match(r"Daily Reward Box \((Easy|Normal|Hard) ?(\d*)\)", n)
    if m:  # it says "upgraded with harder difficulties", nothing else
        k = {"Easy": 0, "Normal": 2, "Hard": 2}[m[1]] + int(m[2] or 0)  # 1 to 11 or so
        g = min(5, 1 + k // 3)
        put(i, ONE, [medals(5 + 2 * k, 10 + 4 * k, 34), P(parts(g), 26, label="Grade %d part" % g), ADDONS(20, 1, 1 + k // 4), P([DEC["event"], DEC["rare"], DEC["unique"]], 12, label="A decoder"),
                     P([8566, 8481], 7, count=1, top=2 + k // 3, label="Weapon Enhancement EXP"), P(parts(min(6, g + 1)), 1 + k / 4, label="Grade %d part" % min(6, g + 1))], True, "difficulty"); return True
    m = re.search(r"Obtain (\d+) (Epic Decoders|All-in-One Boxes)( and Giga Mechanic Tail)?", d)
    if m:
        what = DEC["epic"] if "Decoder" in m[2] else 2738
        put(i, ALL, [P(what, count=int(m[1]))] + (each("Giga Mechanic Tail") if m[3] else []), source="description"); return True
    m = re.match(r"A package that gives you (?:(\d+) )?(.+?)(?: \((\d) Days\))? and a Grade 3 Parts Reward Box", d)
    if m:
        w = {"Preview Prizes": "Prize Preview"}.get(m[2], m[2])
        w = [] if "Special Mission" in w else ids(w)  # (that mission counter isn't in the game any more: medals)
        put(i, ALL, [P(x, 1, int(m[3] or 0), int(m[1] or 1)) for x in w] + ([] if w else [medals(20)]) + each("Grade 3 Parts Reward Box"), source="description"); return True
    m = re.match(r"\* Use to obtain an? (.+?) \((\d+) Days\) with (?:an? )?(.+?) and (?:an? )?(.+?) equipped", d)
    if m:
        part = lambda s: ids(re.sub(r"(?: Part)? - Grade", " Part - Grade", s))
        w = ids(m[1])
        if w: put(i, ALL, [P(w[0], 1, int(m[2]), parts=part(m[3]) + part(m[4]))], source="description"); return True
    m = re.match(r"(Normal|Advanced|Special) Modification Material x(\d)", n)
    if m:
        put(i, ALL, each(m[1] + " Modification Material", 0, int(m[2])), source="description"); return True
    m = re.search(r"[Ii]mmediately grants (.+?) \(Permanent\) and (.+?) \(Permanent\)", d)
    if m:
        put(i, ALL, each(m[1] + "|" + m[2]), source="description"); return True
    m = re.search(r"[Oo]btain (.+?) \((\d+) Days\) and (.+?) \(\d+ Days\) immediately", d)
    if m:
        put(i, ALL, each(m[1] + "|" + m[3], int(m[2])), source="description"); return True
    m = re.search(r"Contains (?:five|5|50) (Epic Decoders|Transcendence Decoders|Class Decoders|Awakening Gears)", d)
    if m:
        put(i, ALL, each(m[1][:-1], 0, 50 if "Gears" in m[1] else 5), source="description"); return True
    if re.search(r"Shop Discount Coupon|Fee Discount|Pass Discount", n):
        put(i, ALL, [medals(30)], "There are no discounts here: press [Use] to exchange it for 30 medals.", "discount"); return True
    m = re.search(r"Obtain a?n? ?((?:.+? x\d+(?: \+ )?)+) upon use after", d)
    if m and " + " in m[1]:
        put(i, ALL, resolve(i, tokens(m[1].split(" + ")), True), source="description"); return True
    if re.match(r"Zombie Scenario Add-On (Box|Rate Box)$", n):
        put(i, ONE, [ADDONS(1, 1, 1)], source="description"); return True
    # "Nameplate + Letter <C>": the letters were a finished event's; a weapon that comes with a nameplate
    if "Nameplate + " in n or "+ Nameplate" in n:
        w = {2627: "Twin Shadow Axes|Twin Shadow Axes Nameplate", 2680: "Sandalphon|Sandalphon Nameplate"}.get(i)
        k = re.search(r"New Year (\d{4})", d)
        put(i, ALL, each(w or ("Happy New Year Nameplate (%s)" % k[1] if k else "RAZE Nameplate")), source="description"); return True
    if i in (2183, 2184, 2590, 2591):
        put(i, ALL, each(n.replace(" + ", "|")), source="its name"); return True
    m = re.match(r"(.+ EXP Coupon) x(\d+)$", n)
    if m:
        put(i, ALL, each(m[1], 0, int(m[2])), source="description"); return True
    # items of the lottery and the shop that are a weapon by themselves: the box has the weapon's name and picture
    if d and not re.search(r"[Bb]ox|\bUse\b|\buse\b|[Cc]oupon|[Tt]icket", n) and re.search(r"-round|[Ww]eapon", d) and n not in ("Life weapon box",):
        base = re.sub(r"\s*\(?\+(\d)\)?$", "", n.replace(" + Exclusive Weapon Paint", ""))
        lv = re.search(r"\+(\d)\)?$", n)
        w = [x for x in INDEX.get(norm(base), []) if weapon(x)] or [x for x in INDEX.get(norm(base.replace("-", " ", 1)), []) if weapon(x)]
        if w: put(i, ALL, [P(w[0], level=int(lv[1]) if lv else 0)], source="its name"); return True
    m = re.match(r"\+6 (.+) Exchange Coupon", n)
    if m:
        w = {"M4A1 Dark Knight": "M4A1 Dark Knight", "AK47 Paladin": "AK-47 Paladin"}[m[1]]
        put(i, ALL, [P(ids(w)[0], level=6)], source="description"); return True
    f = FAMILY.get(n) or FAMILY.get(r)
    if f:
        f(i); return True
    return False


def one(prizes, text=True): return lambda i: put(i, ONE, prizes(), text, "what it says")
def every(prizes, text=True): return lambda i: put(i, ALL, prizes(), text, "what it says")
def choose(items, text=True, days=0): return lambda i: put(i, PICK, pick(items(), days) if not callable(days) else items(), text, "what it says")
def brand(rx, label, *no):
    def f(i):
        s = series(rx, *no)
        put(i, ONE, [P(s, 50, 10, label="%s weapon (10 days)" % label), P(s, 5, label="%s weapon (permanent)" % label), SERIES_HELP()], True, "what it says")
    return f


def costumes(kinds=("HeadCostume", "BackCostume", "ArmCostume", "PelvisCostume", "FaceCostume")): return of_class(*kinds)
def gone(days, *grades): return P(pool("weapon", *grades), 1, days)
def mixed(*top):  # "permanent or for some days, enhanced up to +9; a chance of <top> for good"
    def f():
        out = [P(pool("weapon", 4), 40, 15, label="Unique weapon (15 days)"), P(pool("weapon", 5), 30, 15, label="Transcendence weapon (15 days)"),
               P(pool("weapon", 5), 14, 15, level=6, label="Transcendence weapon +6 (15 days)"), P(pool("weapon", 5), 4, 15, level=9, label="Transcendence weapon +9 (15 days)"),
               P(pool("weapon", 4), 8, label="Unique weapon (permanent)"), P(pool("weapon", 5), 3, label="Transcendence weapon (permanent)")]
        t = ids(*top)
        if t: out.append(P(t, 1, label=" or ".join(name(x) for x in t[:3]) + (" or another Epic weapon" if len(t) > 3 else "") + " (permanent)"))
        return out
    return f


ZHC = lambda: series(r"^\[ZHC\]")
PAINTS = lambda: of_class("WeaponPaintItem")
XMAS = lambda: series(r"Xmas|Christmas")
newbie = lambda: [P(pool("weapon", 4), days=7, label="Unique weapon (7 days)"), P(pool("weapon", 5), days=3, label="Transcendence weapon (3 days)"), P(pool("class", 3, 4, 5), days=7, label="Character (7 days)"),
                  P(DEC["unique"], count=2), P(DEC["cls"], count=2), P(EXT, count=10), P(8481, count=5), medals(100)]
zs = lambda k: [ADDONS(40, k, 2 * k), P(parts(k + 1), 25, label="Grade %d part" % (k + 1)), medals(10 * k, 30 * k, 25), P([DEC["rare"], DEC["unique"]], 10, count=1, top=k, label="Decoders")]
FAMILY = {
    "Dr. A's General Supplies": one(lambda: zs(1)), "Dr. A's Low-Level Supplies": one(lambda: zs(1)), "Dr. A's Mid-Range Supplies": one(lambda: zs(2)), "Dr. A's Advanced Supplies": one(lambda: zs(3)),
    "New and Welcome Back Supply Box": every(newbie), "New User Package": every(newbie), "New User Package 2": every(newbie), "New user package": every(newbie),
    "Supply for General of the Armies": every(lambda: [P(1032, count=5), P(DEC["trans"], count=3), P(DEC["supreme"], count=2), P(EXT, count=50), P(pool("weapon", 5), days=30, label="Transcendence weapon (30 days)")]),
    "Lucky Pouch": one(lambda: [P([165, 173, DEC["event"], DEC["rare"]], 60, label="A decoder"), P([165, 173, DEC["event"], DEC["rare"]], 30, count=2, top=3, label="2-3 decoders"), P([165, 173, DEC["event"], DEC["rare"], DEC["unique"]], 10, count=5, label="5 decoders")]),
    "Normal Blueprint Exchange Coupon": one(lambda: [P([x for x in ITEM if re.match(r"Normal .*Blueprint$", name(x))], label="Normal blueprint")], False),
    "Advanced Blueprint Exchange Coupon": one(lambda: [P([x for x in ITEM if re.match(r"Advanced .*Blueprint$", name(x))], label="Advanced blueprint")], False),
    "Costume Box Season 1": one(lambda: [P(costumes()[:26], label="One of 26 costumes (permanent)")], False),
    "Costume Box 2": one(lambda: [P(costumes()[26:60], label="A costume (permanent)")]),
    "Old-Time Costume Box": one(lambda: [P(costumes()[:60], 12, label="A costume (permanent)"), P(costumes()[:60], 60, 15, label="A costume (15 days)"), P(pool("class", 2, 3), 3, label="A character (permanent)"), P(pool("class", 2, 3), 25, 15, label="A character (15 days)")]),
    "Enhancement Box (Anti-Elemental)": every(lambda: [P(5204, count=50), P(DEHANCE, count=2, label="2 Dehancement Material")], False),
    "Enhancement Box (Perfect Enhancement)": every(lambda: [P(5204, count=10), P(list(range(5218, 5224)), count=3, label="3 Perfect Enhancement Material")], False),
    "ZBox": one(lambda: [P(pool("weapon", 4), 92, 10, label="Weapon good against zombies (10 days)"), P(pool("weapon", 4), 8, label="Weapon good against zombies (permanent)")]),
    "Silver Bell": one(festive), "Golden Bell": one(lambda: festive(3)), "Silver Fortune Cookie": one(festive), "Golden Fortune Cookie": one(lambda: festive(3)),
    "Silver Medal": one(festive), "Gold Medal": one(lambda: festive(3)), "Golden Rice Cake": one(lambda: festive(2)),
    "B BOX": brand(r"BALROG", "BALROG"), "S BOX": brand(r"SKULL", "SKULL"), "J BOX": brand(r"JANUS", "JANUS"),
    "mboxbrand": brand(r"Maverick|MAVERICK", "MAVERICK"), "MBox": brand(r"^M14 EBR|^M1 Garand|^M14|^M16|^M24|^M60|^M95", "M series"),
    "Blue B-BOX": choose(lambda: series(r"Blue BALROG|BALROG.*Blue")), "Summer Games Box": one(lambda: [P(series(r"VICTORY|Victory"), label="VICTORY weapon (permanent)")], False),
    "Life weapon box": one(lambda: [P(pool("weapon", 4), days=15, label="Unique weapon (15 days)")]), "Transcendent Living Weapon Box": one(lambda: [P(pool("weapon", 5), days=7, label="Transcendence weapon (7 days)")]),
    "Mileage Box": one(lambda: [medals(10, 40, 70), medals(50, 100, 25), medals(200, 200, 5)]), "seasonmileagebox1": one(lambda: [medals(2, 8, 75), medals(10, 20, 20), medals(75, 75, 5)]),
    "CSOGS Reward Box": one(lambda: festive(3)), "10th Anniversary Weapon Box": one(lambda: [P(pool("weapon", 4), 80, 30, label="Unique weapon (30 days)"), P(pool("weapon", 4), 20, label="Unique weapon (permanent)")]),
    "Epic Fragment Box": one(lambda: [P(DEC["epic"], 85), P(DEC["epic"], 15, count=2, top=3)]), "Giga Core Box": one(lambda: [P(DEC["epic"], 70, count=2), P(DEC["epic"], 30, count=3, top=5)]),
    "Epic Box": every(lambda: each("Void Avenger"), False), "CSO Reward Package": every(lambda: [P(DEC["trans"], count=2), P(DEC["cls"], count=3), P(EXT, count=20), P(8482, count=5), medals(100)]),
    "Hopeful Chest": one(mixed("Arbalest", "Space Arbalest", "Twin Shadow Axes", "Twin Light Axes", "Gravity Repulsor", "Abyss Repulsor")), "Transcendence Chest": one(mixed()),
    "Bronze Box": choose(lambda: ids("Thunder Ghost Walker", "Infinity Laser Fist"), False), "Silver Box": choose(lambda: ids("Dual Sword Phantom Slayer", "Barrett M95 White Tiger"), False),
    "Gold Box": choose(lambda: ids("Dual Beretta Gunslinger", "Trinity Grenade", "X-TRACKER"), False), "Epic Swag Box": every(lambda: each("Infernal Cannon") + [P(p) for p in parts(6) if name(p)], False),
    "Basket of Candy": one(lambda: each("Green Candy|Pink Candy|Red Candy|Blue Candy"), False),
    "Mission Supplies": one(lambda: [P([x for x in of_class("PeriodicItem") if name(x).endswith("Spray")], 20, 30, label="A spray (30 days)"), P(ids("Grade 3 Parts Reward Box", "Grade 4 Parts Reward Box"), 30, label="Parts Reward Box"), P([DEC["event"], DEC["rare"], DEC["unique"]], 30, label="A decoder"), P(EXT, 20, count=3, top=6)]),
    "Influencer Dedication Honor Box": every(lambda: [P(DEC["epic"], count=3), P(DEC["trans"], count=5), medals(500)]), "Zombie Evolution Reward Box": one(lambda: festive(3)),
    "eventweaponbox": every(lambda: [P(pool("weapon", 4, 5), days=2, label="Weapon (2 days)"), P([DEC["event"], DEC["unique"]], count=2, label="2 decoders"), P(EXT, count=5), medals(20)]),
    "Parts Weapon Selection Box": choose(lambda: [int(x) for x in load("ItemRewards.json")["2214"]["Items"]], False), "Guided Parts Weapon Box": every(lambda: [P(pool("weapon", 4), days=30, label="Unique weapon (30 days)") for _ in range(10)]),
    "summerweaponbox": one(lambda: [P(series(r"Summer|Water|Beach|Aqua|Squirt|Splash") or pool("weapon", 4), 92, 15, label="Summer weapon (15 days)"), P(series(r"Summer|Water|Beach|Aqua|Squirt|Splash") or pool("weapon", 4), 8, label="Summer weapon (permanent)")]),
    "Transcendence Weapon Pass": every(lambda: [P(2592, days=30)], "Press [Use] to get a Transcendence Weapon Pass (30 days)."),
    "Achievement Point Box": every(lambda: [medals(50)], "Press [Use] to get 50 medals."), "Autumn Leaves Box": one(festive), "Halloween Box": one(festive),
    "Transcendence Enhanced Weapon Selection Box": lambda i: put(i, PICK, [P(x, level=6) for x in ids("SG552 Lycanthrope", "Desert Eagle Crimson Hunter", "Magnum Drill", "Warhammer Storm Giant", "AK-47 Paladin", "M4A1 Dark Knight", "Python Desperado", "Red Dragon Cannon", "Blade Runebreaker")], False, "what it says"),
    "Zombie Scenario Add-On Selection Box": lambda i: put(i, PICK, [P(x, count=20) for x in ADDON_ITEMS()[:12]], False, "description"), "Zombie Scenario Add-On Selection Box 2": lambda i: put(i, PICK, [P(x) for x in ADDON_ITEMS()], False, "description"),
    "Gold Weapon Selection Box": choose(lambda: series(r"Gold\b|Golden")[:24], False), "Gold Weapon Selection Ticket": choose(lambda: series(r"Gold\b|Golden")[:24], False), "Christmas Weapon Selection Ticket": choose(lambda: XMAS()[:7], False),
    "Starlight Box": one(festive), "5 Type DESERT Weapon Selection Box": choose(lambda: series(r"DESERT")[:5]), "3 Type DESERT Weapon Selection Box": choose(lambda: series(r"DESERT")[5:8]),
    "Anniversary Box": one(mixed("Void Avenger", "Divine Blaster")), "10th Anniversary Box": one(mixed("Twin Light Axes", "Belial")), "11th Anniversary Box": one(mixed("Arbalest", "Sandalphon")),
    "All-in-One Box": one(lambda: [P(pool("weapon", 4), 40, 15, label="Unique weapon (15 days)"), P(pool("weapon", 4), 14, 15, level=6, label="Unique weapon +6 (15 days)"), P(pool("weapon", 5), 24, 15, label="Transcendence weapon (15 days)"), P(pool("class", 5), 14, 15, label="Transcendence character (15 days)"),
                                P(pool("weapon", 4), 4, label="Unique weapon (permanent)"), P(pool("weapon", 5), 2, label="Transcendence weapon (permanent)"), P(pool("class", 5), 1.5, label="Transcendence character (permanent)"), P(ids("Quantum Horizon"), 0.3)]),
    "Golden Zombie Weapon Box": choose(lambda: series(r"Gold\b|Golden")[:24]), "Creator Spray Selection Box": choose(lambda: [x for x in of_class("PeriodicItem") if re.search(r"Muine|Broadcaster|Good (?:Shot|Week)|RatterGood", name(x)) and "Spray" in name(x)]),
    "Tactical Triumph Crate": one(lambda: [P([DEC["trans"], DEC["cls"], DEC["unique"]], 35, count=1, top=2, label="1-2 decoders"), P([8481, 8482], 30, count=2, top=5, label="2-5 Weapon Enhancement EXP"), P(pool("weapon", 5), 14, 7, label="Transcendence weapon (7 days)"), P(pool("class", 5), 11, 7, label="Transcendence character (7 days)"),
                                         P(costumes(), 7, 30, label="A costume (30 days)"), P(costumes(), 2, label="A costume (permanent)"), P(pool("weapon", 5), 1, label="Transcendence weapon (permanent)")]),
    "Unique Bound Weapon Selection Box": choose(lambda: rnd.sample(pool("weapon", 4), 17)), "Dehancement Material Box": lambda i: put(i, ONE, [P(DEHANCE, label="Dehancement Material")], False, "description"),
    "Dehancement Material Parts Box": lambda i: put(i, ONE, [P(DEHANCE, count=10, label="10 Dehancement Material")], False, "description"),
    "Dehancement Material Rate Box": lambda i: put(i, ONE, [P(DEHANCE_PART, count=10, label="10 Dehancement Material Parts")], False, "description"), "Dehancement Material Collection Box": lambda i: put(i, PICK, [P(x, count=5) for x in DEHANCE_PART], False, "description"),
    "Zombie Hero Supply Box": one(lambda: [P(ZHC() or pool("weapon", 4), 60, 7, label="[ZHC] weapon (7 days)"), P(pool("weapon", 4), 33, 7, label="Unique weapon (7 days)"), P(ZHC(), 7, label="[ZHC] weapon (permanent)")]),
    "zombieclassicsupplybox": one(lambda: [P(ZHC(), 93, 7, label="[ZHC] weapon (7 days)"), P(ZHC(), 7, label="[ZHC] weapon (permanent)")]),
    "[ZHC] Survivor Supply Box": choose(lambda: ZHC()[0::3], True, 30), "[ZHC] Chaser Supply Box": choose(lambda: ZHC()[1::3], True, 30), "[ZHC] Hero Supply Box": choose(lambda: ZHC()[2::3], True, 30),
    "Weapon Paint Selection Box": choose(lambda: PAINTS()[:40]), "Weapon Paint Collection Box": choose(lambda: PAINTS()[-30:]), "Weapon Paint Color Pack": choose(lambda: [x for x in PAINTS() if re.search(r"- (Red|Blue|Green|Purple|Yellow|Orange|Pink|Black|White|Sky|Navy|Gray|Grey|Brown|Mint)", name(x))]), "Season Weapon Paint Selection Box": choose(lambda: [x for x in PAINTS() if "Season" in name(x)] or PAINTS()[-20:]),
    "Year-End Gift Exchange Coupon": one(lambda: festive(3)), "Drakar Set": every(lambda: each("Drakar I|Drakar II|Drakar III"), False), "Drakar I": None,
    "Transcendence Class Selection Ticket": choose(lambda: [x for x in CLASSES("2[45]") if "s5" not in res(x)]), "Transcendence Weapon Selection Ticket": choose(lambda: [x for x in ITEM if weapon(x) and grade(x) == 5 and 8980 < x < 9640 and known(x) and name(x) and "[ZHC]" not in name(x)][-8:]), "All-Star Selection Box": choose(lambda: [x for x in CLASSES("25") if re.search("s[34]", res(x))]),
    "Lotus Leaf Rice Box": one(lambda: [medals(20, 60, 30), P([DEC["cls"], DEC["unique"]], 30, label="A decoder"), P([8481, 8482], 20, count=1, top=3, label="Weapon Enhancement EXP"), P(pool("class", 4, 5), 18, 7, label="A character (7 days)"), P(pool("class", 4, 5), 2, label="A character (permanent)")]),
    "VIP Goodie Box": one(lambda: festive(2)), "Zombie Scenario Costume Selection Box": choose(lambda: ZSC()), "Zombie Scenario Event Box": choose(lambda: ZSC()), "Zombie Scenario Costume Box": one(lambda: [P(ZSC(), 80, 15, label="Zombie Scenario costume (15 days)"), P(ZSC(), 20, label="Zombie Scenario costume (permanent)")]),
    "Exploration Level Enhancement EXP Coupon x5": every(lambda: [P(8657, count=5)], False), "Exploration Support Box": every(lambda: [P(8657, count=5), P(8576, count=2), P(8658), P(8324, days=1)], False), "Mythical Beast Coin": one(festive), "Ice Box": one(festive),
    "Find the Zombie Spray Box": one(lambda: [P([x for x in of_class("PeriodicItem") if name(x).endswith("Spray") and "Zombie" in name(x)], label="A zombie spray (permanent)")]), "Find the Zombie Nameplate Box": one(lambda: [P([x for x in of_class("LobbyBG") if "Zombie" in name(x)], label="A zombie nameplate (permanent)")]),
    "Find the Zombie Costume Box": one(lambda: [P(of_class("ZombieSkinCostume"), label="A zombie costume (permanent)")]), "Find the Zombie Weapon Box": one(lambda: [P(series(r"Find the Zombie|Zombie") or pool("weapon", 3), label="A zombie weapon (permanent)")]),
    "Stage 1: Temporary Chick Hat": every(lambda: each("Chick Hat", 3), False), "Stage 2: All-in-One Pass (1 Day) Bundle": every(lambda: each("All-in-One Pass", 1) + each("Transcendence Decoder|Class Decoder"), False), "Stage 3: All-in-One Pass (2 Days) Bundle": every(lambda: each("All-in-One Pass", 2) + each("Transcendence Decoder|Class Decoder", 0, 3), False),
    "Stage 4: Chick Hat (Permanent) Bundle": every(lambda: each("Chick Hat") + each("All-in-One Pass", 3) + each("Transcendence Premium Decoder|Premium Class Decoder"), False), "Magma Weapon Selection Box": choose(lambda: series(r"Magma")),
    "Epic Fortune Ticket": choose(lambda: ids("Arbalest", "Space Arbalest", "Twin Shadow Axes", "Twin Light Axes", "Sandalphon", "Belial", "Quantum Horizon", "Void Avenger", "Divine Blaster", "OICW Hellfire", "Infernal Cannon", "Astra")),
    "Glass Shard x1 + Exploration Slot Expansion Coupon (7 Days)": every(lambda: each("Glass Shard") + [P(8324, days=7)], False),
    "Special Ops Supply Box": one(lambda: [P(5902, 40, count=1, top=3), P(pool("weapon", 5), 35, 7, label="Transcendence weapon (7 days)"), P(pool("weapon", 6), 24, 3, label="Epic weapon (3 days)"), P(pool("weapon", 6), 1, label="Epic weapon (permanent)")]), "Operation Key": one(lambda: festive(2)),
    "Season Badge 1000": every(lambda: [medals(100)], "Season Badges aren't used here: press [Use] to exchange it for 100 medals."), "Awakening Gear Box": one(lambda: [P(find("Awakening Gear"), 60, count=1, top=3), P(find("Awakening Gear"), 30, count=5), P(find("Awakening Gear"), 10, count=10)], False),
    "Dragon Boat Festival Event Rewards Selection Box": choose(lambda: [x for x in ITEM if re.search(r"Dragon Boat|Dano|Swing", name(x)) and cls(x) != "RewardItem"] or costumes()[-12:]), "Cheer Cube Fragment x50": every(lambda: each("Cheer Cube Fragment", 0, 50), False),
    "Tiamat MK-4 Part Box": lambda i: put(i, ALL, [P(ids("Tiamat MK-4")[0], parts=ids("Gun Boost Part - Grade 5", "Vampiric Part - Grade 5"))], False, "description"),
    "sgmissilempartsbox": every(lambda: [P(pool("weapon", 5), days=7, label="Transcendence weapon with parts (7 days)", parts=ids("Gun Boost Part - Grade 5", "Vampiric Part - Grade 5"))], False), "seasoncommonbox": one(festive),
    "Scenario Reward Box": choose(lambda: [x for x in ids("Advanced Stamina Drug", "Advanced Power Amplifier", "Advanced Body Armor", "Advanced Magazine", "Advanced Boots", "Level Up Amplifier")], True, 7),
    "2024 Event Rewards Selection Box": choose(lambda: costumes()[-24:-9] + [x for x in of_class("PeriodicItem") if name(x).endswith("Font")][-3:]), "2025 Event Reward Box": choose(lambda: costumes()[-9:] + [x for x in of_class("PeriodicItem") if name(x).endswith("Font")][-6:-1]),
    "Epic Essential Package": every(lambda: each("Giga Break|Happy New Year Nameplate (2026)"), False), "Newcomen Behemoth (+6)": every(lambda: [P(ids("Newcomen")[0], level=6)], False),
    "Star Forge": every(lambda: each("Star Forge"), False), "Enhancement Item Box": None, "CSN Guaranteed Weapon Box": None,
    "Awakening Starter Box": every(lambda: [P([9870], label="Awakening Materials: Extract Trait"), P([9868], label="Awakening Materials: Change Stats"),
                                            P([9869], count=3, top=3, label="3 x Awakening Materials: Unlock Slot")], text=False),
    "Zombie Starter Package": every(lambda: [P(pool("weapon", 4, 5), days=7, label="Weapon (7 days)") for _ in range(4)] + [P(pool("weapon", 4, 5), days=7, level=6, label="Weapon +6 (7 days)") for _ in range(5)], False),
    "Zombie Beginner Weapon Set": every(lambda: [P(pool("weapon", 4, 5), days=7, label="Weapon (7 days)") for _ in range(12)] + [P(pool("weapon", 4, 5), days=7, level=6, label="Weapon +6 (7 days)") for _ in range(7)], False),
    "Winter Snowflake Box": every(lambda: [P(pool("weapon", 5), days=1, label="Transcendence weapon (1 day)") for _ in range(2)] + each("Daily Attendance Reward Box") + [P(pool("weapon", 5), days=1, level=6, label="Transcendence weapon +6 (1 day)") for _ in range(2)], False),
    "familyeventbadge": one(festive), "EventItemBox": one(festive), "pandora2017": one(festive), "LuckyBag01": one(festive), "LuckyBag02": one(festive), "LuckyBag03": one(festive), "LuckyBag06": one(festive),
}
FAMILY["Tactical Triumph Crate "] = FAMILY["Tactical Triumph Crate"]
for k in ("m95tigermpartsbox", "y21s1jetgunmdpartsbox"): FAMILY[k] = FAMILY["sgmissilempartsbox"]
FAMILY["Counter-Strike Illusion Weapon Box"] = choose(lambda: ids("Magnum Shooter", "SG552 Cerberus", "Laser Ripper"), False)
def ADDON_ITEMS(): return [x for x in of_class("zbsaddonitem")]
def ZSC(): return [x for x in costumes() if re.search(r"Scenario|Dr\. ?A|Dione|Phobos|Angra|Ganymede|Revenant|Oberon|Fallen Titan", name(x))]
def CLASSES(years): return [x for x in of_class("Class") if re.match(r"buffclass(?:%s)s\dt?r?c?t?$" % years, res(x))]
