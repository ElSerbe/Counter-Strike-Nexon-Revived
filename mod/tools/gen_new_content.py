"""Nexon's last updates (maps, voices...) that the End of Service client never got: writes the lists the launcher builds
Data/newcso.nar and Data/newvoice_<language>.nar from, on each PC, with files it downloads from gaz's repository
(https://git.gtahub.st/gaz/test, which gaz keeps and lets the players download from). Names, sizes and checksums only: no
game file is in this mod's repository.

The launcher (launcher/NewContent.cs) reads only the files of the lists out of the repository's zip of one commit (HTTP
ranges: a map's files, not the 680 MB), checks each one's CRC-32 and writes the archives; botassist (new_content.inl)
mounts them after the game's own folders, so the game's own files win. More files in a list later: only those are downloaded.

Out: mod/tools/data/newcontent/
  newcso.json            {"commit", "url", "nar", "folder", "edits", "files": [[path in the repository, name in the archive, size, CRC-32], ...]}
                         edits: {name in the archive: {"from": another name in it, "drop": [first cells], "add": [rows]}}, tables the
                         launcher makes from one of theirs (a .cso is decrypted and encrypted again). Only {"from"}: that file
                         under another name
  newvoice_<zh|ko>.json  the same, for the voices (optional downloads)
  maps.json              {"rows": [MapList.csv rows], "texts": {token: text}}: the server's (custommaps.cpp), put in its Data
                         folder by the launcher once the archive is there
  ../../server/CSNZ_Server/bin/Data/NewItems.json  the weapons, the characters, the accessories, the sprays and the zombies' looks: {"rows": [Item.csv rows], "texts", "bases"} (customitems.cpp)
Usage: python mod/tools/gen_new_content.py <clone of the repository, at COMMIT> [--no-voices]
"""
import csv
import io
import json
import os
import re
import struct
import subprocess
import sys
import tempfile
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import csodec  # noqa: E402
from export_shop_assets import run_nartool  # noqa: E402

COMMIT = "1c224550dc817dcc8b9f537f5eff059128e92736"
URL = "https://git.gtahub.st/gaz/test/archive/%s.zip" % COMMIT
OUT = os.path.join(HERE, "data", "newcontent")
MAPLIST = os.path.join(HERE, "..", "server", "CSNZ_Server", "bin", "Data", "MapList.csv")

# a mode and its column in MapList.csv
COLUMN = {0: 3, 1: 4, 2: 5, 3: 6, 4: 7, 5: 8, 8: 11, 9: 31, 14: 46, 22: 64, 23: 65, 24: 66, 29: 76, 40: 88, 45: 93, 54: 101, 57: 106}
DM = [1, 2, 4, 5, 8, 9, 14, 22, 24, 29, 40, 45, 54]
# the maps: file -> Nexon's own number and modes (MapLoading.csv, MapLoadingTip.csv; the last two have no tips: those of the
# game's maps of their kind, de_akshalic and dm_ironwork), its name's token, Original's mission (1 bomb)
MAPS = {
    "dm_watergrotto": (407, DM, "CSO_watergrotto", ""),
    "dm_dragonpeak": (408, [m for m in DM if m != 29] + [57], "CSO_dragonpeak", ""),
    "de_roseheats": (409, [0, 3] + DM, "CSO_roseheats", "1"),
    "dm_magictree": (410, DM, "CSO_magictree", ""),
}
# tables of theirs with everything the game's has and more: read instead of the game's (new_content.inl)
# the weapons: what each one is (tools/botassist/mods/nexon_weapons/mod.json) and where the server's rows of them go
WEAPONS = os.path.join(HERE, "botassist", "mods", "nexon_weapons", "mod.json")
SERVER_DATA = os.path.join(HERE, "..", "server", "CSNZ_Server", "bin", "Data")
# the Zombie Scenario maps: file -> (number, its place in the list, only of the first: the others follow it by themselves, the
# hardest difficulty). Their columns are those of the game's own scenarios of three maps (zs_obstacle1-3)
SCENARIOS = {
    "zs_nowayout1": (403, 20403, 7),
    "zs_nowayout2": (404, 0, 6),
    "zs_nowayout3": (405, 0, 6),
}
SCENARIO_COLUMNS = {13: "1", 21: "l", 28: "10", 32: "3.3", 33: "3.3", 48: "1", 49: "4", 50: "6", 51: "1", 52: "4", 58: "1", 67: "9", 68: "1", 75: "1"}
# what their boss's attacks show and sound like (tools/botassist/no_way_out.inl): nothing in the maps names it
SCENARIO_FILES = r"models/boss/zbs94/.*\.mdl|sprites/zbs94/.*|sound/zombi/zbs94z?/.*|sound/zs_nowayout/.*|resource/helperhud/bosshp_.*zbs94.*"
SCENARIO_TEXTS = r"(?i)CSO_(nowayout\d(_goal)?|MapInfo_zs_nowayout\d|MaploadingTip_Scen_nowayout\d|Loading_(Ep|Story)_zs_nowayout\d|ZS94_MSG_\w+)"
TABLES = {          "maps/ZBS_message.cso": "newcso_tables/zbs_message.cso",  # (all the game's, and No Way Out's)
          "gfx/tattoo/tattoo.cso": "newcso_tables/tattoo.cso",
          # (these are written again, edits(): the repository has them with Unix's line ends, and the game's reader of tables (hw.dll
          # 0x02758910) only knows \r\n: the whole table was one row, and every accessory hung from the head)
          "Resource/MapLoading/MapLoading.csv": "newcso_tables/from/maploading.csv",
          "Resource/MapLoading/MapLoadingTip.csv": "newcso_tables/from/maploadingtip.csv",
          "classes2/emotion.csv": "newcso_tables/from/emotion.csv",
          # (the hands of the emotes, in first person: the game's own ends before the new characters', issue 351)
          "models/v_emotion1.mdl": "newcso_tables/v_emotion1.mdl",
          "titles.txt": "newcso_tables/titles.txt",  # (the menus of those emotes: the game's own texts, and four more)
          "models/costume/costume_class.csv": "newcso_tables/from/costume_class.csv",
          # (and these with changes)
          "Resource/shop_class_animation.csv": "newcso_tables/from/shop_class_animation.csv",
          "Resource/buff/ClassModPreset.csv": "newcso_tables/from/classmodpreset.csv",
          "Resource/buff/BuffWeapon.cso": "newcso_tables/from/buffweapon.cso",
          "Resource/ZBSVER2/ZBS_class.cso": "newcso_tables/from/zbs_class.cso",
          "models/costume/costume.csv": "newcso_tables/from/costume.csv",
          "models/costume/costume_variation.csv": "newcso_tables/from/costume_variation.csv",
          "models/ZombieSkinItem.csv": "newcso_tables/from/zombieskinitem.csv",
          "Resource/spray.csv": "newcso_tables/from/spray.csv",
          "Resource/WeaponPaint/WeaponPaint_Texture.csv": "newcso_tables/from/weaponpaint_texture.csv"}
# what is worn or painted: Nexon's number -> the number here, where Nexon's is one of this mod's own items
COSMETICS = {9908: 9921, 9909: 9922, 9911: 9925, 9912: 9926, 9913: 9927, 9914: 9933, 9910: 9934}
COSMETICS.update({n: n for n in (9915, 9916, 9917, 9929, 9930, 9931, 9932, 9952, 9953, 9954, 9957, 9958, 9982, 9989, 9995, 31072, 31073, 31075, 31076,
                                 31077, 31078, 31079, 31080, 31081, 31084, 31087, 31088, 31090, 31092, 31101, 31102, 31103, 31111, 31112,
                                 31074, 9955, 9993)})  # (these and 9910, weapon paints)
# (left out: 32000, a zombie gaz was trying things with: it has no name nor picture)
NOT_OURS = ("32000",)
WOMEN = (36, 37, 38)  # of CHARACTERS
# the characters: resource -> number here (Nexon's, but for Kai: 9907 is this mod's Teleport item), Nexon's, the class number
# (tools/botassist/new_characters.inl), its mark's sprite and number, and its traits: the ones this game can do. Tripi's own skill
# (a sanctuary that hurts, and shields) and Airi's (+20 % attack, health back from damage) came after it: they have the nearest
# ones it has, Status Effect Zone's (9759) and the Feast of Blood (9742)
CHARACTERS = {
    "buffclasspass26s2tr": (9920, 9907, 35, "killmark_pass26s2tr", 58, "1,9720,9722,9724,9725,9742,9781,9784,-1,-1,-1,9810"),
    "buffclass26s3ct": (9956, 9956, 36, "killmark_26s3ct", 59, "1,9720,9721,9724,9725,9759,9782,9786,-1,-1,-1,9806"),
    "buffclass26s4tr": (31110, 31110, 37, "killmark_26s4tr", 60, "1,9720,9722,9724,9725,9742,9785,9784,-1,-1,-1,9812"),
    "buffclasspass26s3ct": (31071, 31071, 38, "killmark_pass26s3ct", 61, "1,9720,9721,9724,9725,9760,9781,9784,-1,-1,-1,9817"),
}
# weapons whose model for the inventory and the shop has another name (issue 353: nothing was seen in the character's hands)
SHOP_MODELS = {"roboarm1": "roboarm", "roboarm2": "roboarm"}
SKY = ["up", "dn", "lf", "rt", "ft", "bk"]


def fail(why):
    sys.exit("gen_new_content: " + why)


class Repo:
    def __init__(self, root):
        self.root = root
        head = subprocess.run(["git", "-C", root, "rev-parse", "HEAD"], capture_output=True, text=True).stdout.strip()
        if head != COMMIT:
            fail("the clone is at %s, expected %s" % (head, COMMIT))
        names = subprocess.run(["git", "-C", root, "-c", "core.quotepath=off", "ls-tree", "-r", "--name-only", "HEAD"],
                               capture_output=True, text=True, encoding="utf-8").stdout.splitlines()
        self.names = {self.in_game_name(n): n for n in names}

    @staticmethod
    def in_game_name(name):
        """models and paints ask for pictures whose names have #, $ and @: the repository writes them out"""
        low = name.lower()
        if low.startswith(("models/", "resource/weaponpaint/")):
            for written, sign in (("_num_", "#"), ("_dol_", "$"), ("_at_", "@")):
                low = low.replace(written, sign)
        return low

    def read(self, low):
        with open(os.path.join(self.root, *self.names[low].split("/")), "rb") as f:
            return f.read()


def refs_of_map(data):
    """the models, sprites, sounds, textures and sky a .bsp asks for"""
    at, size = struct.unpack_from("<ii", data, 4)
    text = data[at:at + size].decode("latin1")
    out = set()
    for value in re.findall(r'"[^"]*"\s+"([^"]*)"', text):
        v = value.lower().replace("\\", "/").strip().lstrip("/*!")
        if v.endswith((".mdl", ".spr")):
            out.add(v)
        elif v.endswith(".wav"):
            out.add(v if v.startswith("sound/") else "sound/" + v)
    for wads in re.findall(r'"wad"\s+"([^"]*)"', text):
        out.update(w.replace("\\", "/").rsplit("/", 1)[-1].lower() for w in wads.split(";") if w)
    for sky in re.findall(r'"skyname"\s+"([^"]*)"', text):
        out.update("gfx/env/%s%s.tga" % (sky.lower(), s) for s in SKY)
    return out


def refs_of_model(repo, name, data):
    """a studio model's other files: its textures' and its sequence groups'"""
    out = set()
    if data[:4] != b"IDST" or len(data) < 244:
        return out
    groups, textures = struct.unpack_from("<i", data, 172)[0], struct.unpack_from("<i", data, 180)[0]
    if textures == 0:
        out.add(name[:-4] + "t.mdl")
    out.update("%s%02d.mdl" % (name[:-4], i) for i in range(1, groups))
    at = struct.unpack_from("<i", data, 184)[0]
    for i in range(textures if 0 < at < len(data) else 0):  # the pictures kept apart: only those the repository has count
        picture = data[at + 80 * i:at + 80 * i + 64].split(b"\0")[0].decode("latin1").lower()
        out.update(p for p in ("models/texture/" + picture, name.rsplit("/", 1)[0] + "/" + picture, "models/" + picture) if p in repo.names)
    return out


def in_game(names):
    """which of these the game has"""
    with tempfile.TemporaryDirectory() as tmp:
        run_nartool(sorted(names), tmp)
        have = {os.path.relpath(os.path.join(r, f), tmp).replace("\\", "/").lower() for r, _, fs in os.walk(tmp) for f in fs}
    # a game with this content installed has it all: what the last list brings isn't the game's
    ours = os.path.join(OUT, "newcso.json")
    if os.path.exists(ours):
        with open(ours, encoding="utf-8") as f:
            have -= {name.lower() for row in json.load(f)["files"] for name in row[:2]}
    return have


def text_of(data):
    if data[:2] in (b"\xff\xfe", b"\xfe\xff"):
        return data.decode("utf-16")
    return data.decode("utf-8-sig", "replace")


def write_json(name, value):
    with open(os.path.join(OUT, name), "w", encoding="utf-8", newline="\n") as f:
        if "files" in value:  # a file a line
            head = {k: v for k, v in value.items() if k != "files"}
            f.write(json.dumps(head, ensure_ascii=False)[:-1] + ', "files": [\n')
            f.write(",\n".join(json.dumps(e, ensure_ascii=False) for e in value["files"]) + "\n]}\n")
        else:
            json.dump(value, f, ensure_ascii=False, indent=1)
            f.write("\n")


def table(data):
    return [r for r in csv.reader(io.StringIO(data.decode("latin1").rstrip("\0"), newline="")) if r]


def edits(repo):
    """the tables made from theirs: Kai's other number, the traits this game can do, the marks"""
    theirs = [str(c[1]) for c in CHARACTERS.values()]
    zbs = {r[0]: r for r in table(csodec.decrypt(repo.read("resource/zbsver2/zbs_class.cso")))}
    made = {
        "shop_class_animation.csv": ["%d,resource/shop_weapon_animation.csv" % c[0] for c in CHARACTERS.values()],
        "classmodpreset.csv": ["%d,%s%s,%s" % (c[0], c[5], ",-1" * 9, res) for res, c in CHARACTERS.items()],
        "zbs_class.cso": [",".join([str(c[0])] + zbs[str(c[1])][1:]) for c in CHARACTERS.values()],
        # (as the game's last character's: the bonus of having it, and its mark, type 20)
        "buffweapon.cso": [",".join([str(c[0])] + [str(c[4]) if i == 9 and r[7] == "20" else x for i, x in enumerate(r)][1:])
                           for c in CHARACTERS.values() for r in table(csodec.decrypt(repo.read("resource/buff/buffweapon.cso"))) if r[0] == "9889"],
    }
    out = {"newcso_tables/" + n: {"from": "newcso_tables/from/" + n, "drop": theirs, "add": rows} for n, rows in made.items()}
    out.update({"newcso_tables/" + n: {"from": "newcso_tables/from/" + n, "drop": [], "add": []}
                for n in ("maploading.csv", "maploadingtip.csv", "emotion.csv", "costume_class.csv")})
    out.update({"models/shop/s_weapon/s_%s.mdl" % w: {"from": "models/shop/s_weapon/s_%s.mdl" % name} for w, name in SHOP_MODELS.items()})
    moved = {str(a): str(b) for a, b in COSMETICS.items() if a != b}

    def change(name, path, renumber, drop=()):
        """the rows renumber(row) gives another version of, and those left out"""
        rows = [(r, renumber(list(r))) for r in table(repo.read(path))[1:]]
        changed = [(a, b) for a, b in rows if a != b]
        out["newcso_tables/" + name] = {"from": "newcso_tables/from/" + name, "drop": sorted({a[0] for a, _ in changed} | set(drop)),
                                        "add": [",".join(b) for a, b in rows if a[0] in {c[0] for c, _ in changed}]}
    change("costume.csv", "models/costume/costume.csv", lambda r: [moved.get(r[0], r[0])] + r[1:])
    change("zombieskinitem.csv", "models/zombieskinitem.csv", lambda r: [moved.get(r[0], r[0])] + r[1:], NOT_OURS)
    change("spray.csv", "resource/spray.csv", lambda r: r[:5] + [moved.get(r[5].strip(), r[5])] + r[6:])
    # (its rows go by the model's name: all of a model's are written again)
    change("weaponpaint_texture.csv", "resource/weaponpaint/weaponpaint_texture.csv", lambda r: r[:2] + [moved.get(r[2].strip(), r[2])] + r[3:])
    # an accessory's model for a woman: theirs gives two of them one number (8289 is the mask, 8348 the cap), and has no row
    # of the last characters
    rows = table(repo.read("models/costume/costume_variation.csv"))[1:]
    both = [r for r in rows if r[0].endswith("8289")]
    own = {int(r[0]) % 10000: r[1] for r in rows if r[1].endswith("_w") and not r[1].startswith(("xmashat", "y20s1armygat"))}
    own[8348] = "y20s1armygat_head_w"
    have = {r[0] for r in rows}
    out["newcso_tables/costume_variation.csv"] = {
        "from": "newcso_tables/from/costume_variation.csv", "drop": sorted({r[0] for r in both}),
        "add": [",".join([r[0][:-4] + "8348" if r[1].startswith("y20s1armygat") else r[0]] + r[1:]) for r in both]
        + ["%d,%s" % (c * 10000 + n, m) for c in WOMEN for n, m in sorted(own.items()) if str(c * 10000 + n) not in have]}
    return out


def server_tables(repo):
    """the server's copies of two of them"""
    folder = os.path.join(SERVER_DATA, "..")
    for name, made in (("ClassModPreset.csv", "classmodpreset.csv"), ("ZBS_class.csv", "zbs_class.cso")):
        path, rows = os.path.join(folder, name), edits(repo)["newcso_tables/" + made]["add"]
        with open(path, encoding="latin1", newline="") as f:
            text = f.read()
        mine = {r.split(",")[0] for r in rows}
        kept = [l for l in text.splitlines() if l.split(",")[0] not in mine]
        with open(path, "w", encoding="latin1", newline="") as f:
            f.write("\r\n".join(kept + rows) + "\r\n")


def character_files(repo):
    want = set()
    for res, c in CHARACTERS.items():
        ours = {n for n in repo.names if n.startswith(("models/player/%s/" % res, "models/shop/s_player/%s-shop" % res, "gfx/tattoo/%s_" % res))
                or re.fullmatch(r"sound/(player|radio|vox)/%s/.*" % res, n)}
        ours |= {"resource/hud/portrait/hud_%s.tga" % res, "classes2/%s.res" % res, "gfx/vgui/%s.tga" % res, "gfx/vgui/basket/%s.tga" % res,
                 "gfx/vgui/basket/small/%s.tga" % res, "sprites/%s.spr" % c[3], "models/player/%s/%s.mdl" % (res, res)}
        missing = sorted(ours - set(repo.names))
        if missing:
            fail("the repository has no " + ", ".join(missing))
        want |= ours
    return want


def cosmetic_files(repo):
    """the accessories', the sprays' and the zombies' looks' own files; the models the game gives the old ones on each character"""
    theirs = {r[0]: r for r in csv.reader(repo.read("resource/item.csv").decode("latin1").splitlines()) if r}
    sprays = {r[5].strip(): r for r in table(repo.read("resource/spray.csv"))[1:]}
    paints = table(repo.read("resource/weaponpaint/weaponpaint_texture.csv"))
    want = {n for n in repo.names if n.startswith(("spray/", "sprites/hhq_"))}
    for number in COSMETICS:
        res, kind = theirs[str(number)][2].lower(), theirs[str(number)][3]
        need = {"gfx/vgui/basket/%s.tga" % res}
        if kind == "PeriodicItem":
            need.add(sprays[str(number)][4].strip().lower() + ".tga")
        elif kind == "WeaponPaintItem":
            need |= {r[3].strip().lower() for r in paints if r[2].strip() == str(number)}
            want |= {n for n in repo.names if re.fullmatch(r"gfx/vgui/basket/\w+%s\.tga" % res[len("weapon"):], n)}  # each weapon with it
        elif kind == "ZombieSkinCostume":
            need |= {"models/player/%s_%s/%s_%s.mdl" % (res, k, res, k) for k in ("host", "origin")}
            need |= {"models/v_knife_%s.mdl" % res, "models/v_zombibomb_%s.mdl" % res}
            want |= {n for n in repo.names if res in n}  # (its sounds: tools/botassist/female_zombie.inl plays them)
        else:
            need.add("models/costume/%s.mdl" % res)
            want |= {n for n in repo.names if n.startswith("models/costume/" + res) or n == "sprites/ef_%s.spr" % res}
        missing = sorted(need - set(repo.names))
        if missing:
            fail("the repository has no " + ", ".join(missing))
        want |= need
    want |= {"models/costume/%s.mdl" % r[1].strip().lower() for r in table(repo.read("models/costume/costume_variation.csv"))[1:]}
    want.add("models/costume/xmashat_ct_m.mdl")
    for n in [n for n in want if n.startswith("models/costume/") and n.endswith(".json")]:
        want |= {s.lower() for s in re.findall(r'"([^"]*/[^"]*\.(?:spr|mdl))"', text_of(repo.read(n)))}
    return want


def archive(repo, name, folder, files, more=None):
    """files: {path in the repository (lower case): name in the archive}"""
    rows = []
    for low in sorted(files, key=files.get):
        body = repo.read(low)
        rows.append([repo.names[low], files[low], len(body), "%08x" % zlib.crc32(body)])
    write_json(name + ".json", {"commit": COMMIT, "url": URL, "nar": name + ".nar", "folder": folder, **(more or {}), "files": rows})
    print("%s: %d files, %.1f MB" % (name, len(rows), sum(r[2] for r in rows) / 1e6))


def weapon_list():
    text = open(WEAPONS, encoding="utf-8").read()
    return json.loads(re.sub(r"(?m)^\s*//.*$", "", text))["weapons"]


def strings(value):
    if isinstance(value, str):
        yield value
    elif isinstance(value, (dict, list)):
        for v in value.values() if isinstance(value, dict) else value:
            yield from strings(v)


def events_of_model(data):
    """the sounds and the muzzle flashes of a view model's animations"""
    out = set()
    count, at = struct.unpack_from("<ii", data, 164)
    for i in range(count):
        n, first = struct.unpack_from("<ii", data, at + 176 * i + 48)
        for k in range(n):
            what = struct.unpack_from("<i", data, first + 76 * k + 4)[0]
            text = data[first + 76 * k + 12:first + 76 * k + 76].split(b"\0")[0].decode("latin1").strip().lower()
            if what == 5004 and text:
                out.add("sound/" + text)
            elif 5001 <= what <= 5049 and text.startswith("#i"):
                out.add("sprites/muzzleflash%s.spr" % re.match(r"#i(\d+)", text).group(1))
    return out


def weapon_files(repo):
    want = set()
    for w in weapon_list():
        for s in strings(w):
            s = s.lower()
            if s.endswith((".mdl", ".spr")):
                want.add(s)
            elif s.endswith(".wav"):
                want.add("sound/" + s)
        view = w["viewModel"].lower()
        stem = view[len("models/v_"):-4]
        want.update({view[:-4] + ".json", "models/shop/s_weapon/s_%s.mdl" % SHOP_MODELS.get(w["id"], w["id"]), "gfx/vgui/basket/%s.tga" % w["id"], "gfx/vgui/basket/desc/%s.tga" % w["id"]})
        want.update(n for n in repo.names if n.startswith("models/texture/") and re.search(r"(?<![a-z])%s(?![a-z])" % re.escape(stem), n.rsplit("/", 1)[1].replace("_", " ").replace("256256", " ")))
        want |= events_of_model(repo.read(view))
        # its effects, sounds and crosshair, by its name ("roboarm" of roboarm1): the code plays them
        own = re.escape(re.sub(r"(?<=[a-z])[123]$", "", w["id"]))
        want |= {n for n in repo.names if re.match(r"(models/ef_|sprites/(ef_)?|sound/weapons/)%s\d?(?![a-z0-9])" % own, n)}
        # its silhouette on the HUD, its sign when it kills and its ammunition's icons (botassist, mod_pictures.inl)
        for hud in ("sprites/weapon_%s.txt" % w["id"], "sprites/weapon_knife_%s.txt" % w["id"]):
            if hud in repo.names:
                want.add(hud)
                want.update("sprites/%s.spr" % sheet.lower() for sheet in re.findall(r"^\w+\s+640\s+(\S+)", text_of(repo.read(hud)), re.M))
        if view[:-4] + ".json" in repo.names:
            want.update(s.lower() for s in re.findall(r'"(sprites/[^"]*\.spr)"', text_of(repo.read(view[:-4] + ".json"))))
        for need in ("gfx/vgui/basket/%s.tga" % w["id"], view):
            if need not in repo.names:
                fail("the repository has no " + need)
    # what a model named there needs: the .json that plays its sprites, and those
    for n in [n for n in want if n.endswith(".mdl") and n[:-4] + ".json" in repo.names]:
        want.add(n[:-4] + ".json")
        want.update(s.lower() for s in re.findall(r'"(sprites/[^"]*\.spr)"', text_of(repo.read(n[:-4] + ".json"))))
    # (nobody has these: the game draws the carrier's or nothing)
    return {n for n in want if n in repo.names or not n.startswith(("models/shop/", "gfx/", "models/v_"))}


def item_rows(repo):
    """Nexon's rows of the weapons and characters for the server (Data/NewItems.json): in the match a weapon is its carrier's"""
    def rows(text):
        return {r[0]: r for r in csv.reader(text.splitlines()) if r}
    with open(os.path.join(SERVER_DATA, "Item.csv"), encoding="latin1", newline="") as f:
        ours = rows(f.read())
    theirs = rows(repo.read("resource/item.csv").decode("latin1"))
    names = {k.lower(): v for k, v in re.findall(r'^\s*"([^"]+)"\s+"((?:[^"\\]|\\.)*)"', text_of(repo.read("resource/cso_na_en.txt")), re.M)}
    top = max(int(r[47]) for r in ours.values() if len(r) > 47 and r[4] in ("1", "2", "3", "4", "5", "6", "11") and r[47].isdigit())
    out, texts, bases = [], {}, {}
    for w in weapon_list():
        number, base = str(w["item"]), ours[str(w["base"])]
        if number in ours:
            fail("Item.csv has an item %s already" % number)
        r = list(theirs[number])
        if len(r) != len(base):
            fail("the row of %s has %d cells, not %d" % (number, len(r), len(base)))
        r[2] = w["id"]
        r[5], r[54] = base[5], base[54]          # the weapon it is in a match, and the parts it takes
        r[47] = str(min(int(r[47] or 0), top))   # (their game has one grade more)
        out.append(",".join('"%s"' % c if "," in c else c for c in r))
        about = names.get("cso_item_desc_" + w["id"], "")
        # some tell a long story: its first paragraph
        about = re.sub(r'\\"', "'", about).split("\\n\\n")[0].replace("\\n", "\n")
        texts["CSO_Item_Name_" + w["id"]] = texts["CSO_" + w["id"]] = w["name"]
        texts["CSO_Item_Desc_" + w["id"]] = about
        bases[number] = w["base"]
    for res, c in CHARACTERS.items():
        number, r = str(c[0]), list(theirs[str(c[1])])
        if number in ours:
            fail("Item.csv has an item %s already" % number)
        if len(r) != len(ours["9889"]) or r[5] != str(c[2]):
            fail("the row of %s isn't as expected" % res)
        r[0] = number
        out.append(",".join('"%s"' % x if "," in x else x for x in r))
        name = names["cso_item_name_" + res]
        clean = lambda key: re.sub(r'\\"', "'", names.get(key, "")).replace("\\n", "\n")
        for key in ("CSO_", "CSO_Item_Name_", "Cstrike_%s_Name"):
            texts[key % res if "%" in key else key + res] = name
        texts["Cstrike_%s_Label" % res] = clean("cstrike_%s_label" % res)
        texts["CSO_Item_Desc_" + res] = clean("cso_item_desc_" + res)
        # (their line with one weapon isn't in this game's code)
        texts["CSO_Item_Buff_Desc_" + res] = "\n".join(l for l in clean("cso_item_buff_desc_" + res).split("\n") if "unique line when" not in l)
    for number, here in COSMETICS.items():
        r = list(theirs[str(number)])
        if str(here) in ours or len(r) != len(ours["9889"]):
            fail("the row of %s doesn't fit" % number)
        r[0], res = str(here), r[2]
        r[47] = str(min(int(r[47] or 0), top))
        out.append(",".join('"%s"' % x if "," in x else x for x in r))
        clean = lambda key: re.sub(r'\\"', "'", names.get(key.lower(), "")).replace("\\n", "\n")
        texts["CSO_Item_Name_" + res] = texts["CSO_" + res] = clean("cso_item_name_" + res) or fail("no name of " + res)
        texts["CSO_Item_Desc_" + res] = clean("cso_item_desc_" + res)
        if clean("cso_spray_" + res):
            texts["CSO_Spray_" + res] = clean("cso_spray_" + res)
    # which weapons each paint goes on: the ones its pictures show with it (Data/WeaponPaints.json is the game's own list)
    numbers = {r[2].lower(): int(n) for n, r in ours.items() if len(r) > 4 and r[4] in ("1", "2", "3", "4", "5", "6", "11")}
    numbers.update({w["id"].lower(): w["item"] for w in weapon_list()})
    paints = {}
    for number, here in COSMETICS.items():
        if theirs[str(number)][3] != "WeaponPaintItem":
            continue
        tail = theirs[str(number)][2].lower()[len("weapon"):]
        on = [m.group(1) for m in (re.fullmatch(r"gfx/vgui/basket/(\w+)%s\.tga" % tail, n) for n in repo.names) if m and m.group(1) != "weapon"]
        if not on or [w for w in on if w not in numbers]:
            fail("weapons of %s: %s" % (tail, on))
        for w in on:
            paints.setdefault(str(numbers[w]), []).append(here)
    paints = dict(sorted(paints.items(), key=lambda p: int(p[0])))
    with open(os.path.join(SERVER_DATA, "NewItems.json"), "w", encoding="utf-8", newline="\n") as f:
        json.dump({"rows": out, "texts": texts, "bases": bases, "paints": paints}, f, ensure_ascii=False, indent=1)
        f.write("\n")
    print("weapons:", ", ".join(w["name"] for w in weapon_list()))
    print("characters:", ", ".join(texts["CSO_" + res] for res in CHARACTERS))
    print("worn and painted:", ", ".join(texts["CSO_Item_Name_" + theirs[str(n)][2]] for n in COSMETICS))


def maps(repo):
    want, seen = weapon_files(repo) | character_files(repo) | cosmetic_files(repo), set()
    for m in MAPS:
        want.update(n for n in repo.names if re.fullmatch(r"(maps|overviews)/%s[._].*" % m, n))
        want.update({"gfx/maps/%s_cso.tga" % m, "resource/maploading/loadingbg_%s.tga" % m})
        missing = [n for n in ("maps/%s.bsp" % m, "maps/%s.nav" % m, "gfx/maps/%s_cso.tga" % m) if n not in repo.names]
        if missing:
            fail("the repository has no " + ", ".join(missing))
    for m in SCENARIOS:
        want.update(n for n in repo.names if re.fullmatch(r"(maps/(zbs_(\w+_)?)?|overviews/)%s\..*" % m, n))
        want.update({"gfx/maps/%s_cso.tga" % m, "resource/maploading/scen/loadingbg_%s.tga" % m})
        missing = [n for n in ["maps/%s.bsp" % m, "maps/%s.nav" % m] + ["maps/zbs_%s%s.cso" % (t, m) for t in ("", "sk_", "trg_", "wave_", "zt_", "difficulty_")] if n not in repo.names]
        if missing:
            fail("the repository has no " + ", ".join(missing))
    want.update(n for n in repo.names if re.fullmatch(SCENARIO_FILES, n))
    take, ask = set(), set()
    while want - seen:
        for n in sorted(want - seen):
            seen.add(n)
            if n not in repo.names:
                ask.add(n)
                continue
            take.add(n)
            if n.endswith(".bsp"):
                want |= refs_of_map(repo.read(n))
            elif n.endswith(".mdl"):
                want |= refs_of_model(repo, n, repo.read(n))
                if n[:-4] + ".json" in repo.names:
                    want.add(n[:-4] + ".json")
            elif n.startswith("models/") and n.endswith(".json"):  # the sprites on its textures: hw.dll closed the game without one
                want |= {s.lower() for s in re.findall(r'"(sprites/[^"]*\.spr)"', text_of(repo.read(n)))}
    game = in_game(ask | take)
    lost = sorted(ask - game)
    if lost:
        print("neither the game nor the repository has:", ", ".join(lost))
    files = {n: n for n in take - game}
    files.update({k.lower(): v for k, v in TABLES.items()})
    archive(repo, "newcso", "newcso", files, {"edits": edits(repo)})


def map_rows(repo):
    with open(MAPLIST, encoding="latin1", newline="") as f:
        rows = list(csv.reader(f))
    width, used = len(rows[0]), {r[0] for r in rows}
    names = {k.lower(): v for k, v in re.findall(r'^\s*"([^"]+)"\s+"((?:[^"\\]|\\.)*)"', text_of(repo.read("resource/cso_na_en.txt")), re.M)}
    out, texts = [], {}
    for m, (number, modes, token, mission) in sorted(MAPS.items(), key=lambda kv: kv[1][0]):
        if str(number) in used:
            fail("MapList.csv has a map %d already" % number)
        c = [""] * width
        c[0], c[1], c[2] = str(number), "#" + token, m
        for mode in modes:
            c[COLUMN[mode]] = str(20000 + number)  # its place in the mode's list, after the game's
        for i in (13, 14, 15, 16, 17, 18, 19, 20, 32, 33, 35, 83):  # the weapon rules a room can pick, full rewards
            c[i] = "1"
        c[28] = "32"
        c[60] = mission
        c[96] = "1"
        out.append(",".join(c))
        about = names["cso_mapinfo_" + m].replace("\\n", "\n")
        texts[token] = names[token.lower()]
        texts["CSO_MapInfo_" + m] = about
    for m, (number, place, hardest) in SCENARIOS.items():
        if str(number) in used:
            fail("MapList.csv has a map %d already" % number)
        c = [""] * width
        c[0], c[1], c[2] = str(number), "#CSO_" + m[3:], m
        for i, v in SCENARIO_COLUMNS.items():
            c[i] = v
        sky = re.search(rb'"skyname"\s+"([^"]*)"', repo.read("maps/%s.bsp" % m))
        c[22] = c[38] = sky.group(1).decode("latin1") if sky else ""
        c[47], c[102] = str(place), str(hardest)
        out.append(",".join(c))
    for k, v in re.findall(r'^\s*"([^"]+)"\s+"((?:[^"\\]|\\.)*)"', text_of(repo.read("resource/cso_na_en.txt")), re.M):
        if re.fullmatch(SCENARIO_TEXTS, k):
            texts[k] = v.replace("\\n", "\n").replace('\\"', '"')
    write_json("maps.json", {"rows": out, "texts": texts})
    print("maps:", ", ".join([texts[MAPS[m][2]] for m in MAPS] + [m for m in SCENARIOS]))


def voices(repo):
    for lang in ("zh", "ko"):
        at = "voz_%s/" % lang
        archive(repo, "newvoice_" + lang, "newvoice_" + lang, {n: "voz/" + n[len(at):] for n in repo.names if n.startswith(at)})


def main():
    if len([a for a in sys.argv if a != "--no-voices"]) != 2:
        sys.exit(__doc__)
    os.makedirs(OUT, exist_ok=True)
    repo = Repo(sys.argv[1])
    maps(repo)
    map_rows(repo)
    item_rows(repo)
    server_tables(repo)
    if "--no-voices" not in sys.argv:  # (they take two minutes, and only change with COMMIT)
        voices(repo)


if __name__ == "__main__":
    main()
