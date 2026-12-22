"""Nexon's last updates (maps, voices...) that the End of Service client never got: writes the lists the launcher builds
Data/newcso.nar and Data/newvoice_<language>.nar from, on each PC, with files it downloads from gaz's repository
(https://git.gtahub.st/gaz/test, which gaz keeps and lets the players download from). Names, sizes and checksums only: no
game file is in this mod's repository.

The launcher (launcher/NewContent.cs) reads only the files of the lists out of the repository's zip of one commit (HTTP
ranges: a map's files, not the 680 MB), checks each one's CRC-32 and writes the archives; botassist (new_content.inl)
mounts them after the game's own folders, so the game's own files win. More files in a list later: only those are downloaded.

Out: mod/tools/data/newcontent/
  newcso.json            {"commit", "url", "nar", "folder", "files": [[path in the repository, name in the archive, size, CRC-32], ...]}
  newvoice_<zh|ko>.json  the same, for the voices (optional downloads)
  maps.json              {"rows": [MapList.csv rows], "texts": {token: text}}: the server's (custommaps.cpp), put in its Data
                         folder by the launcher once the archive is there
  ../../server/CSNZ_Server/bin/Data/NewItems.json  the weapons: {"rows": [Item.csv rows], "texts", "bases"} (customitems.cpp)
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
TABLES = {"Resource/MapLoading/MapLoading.csv": "newcso_tables/maploading.csv",
          "Resource/MapLoading/MapLoadingTip.csv": "newcso_tables/maploadingtip.csv"}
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
        self.names = {n.lower(): n for n in names}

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


def refs_of_model(name, data):
    """a studio model's other files: its textures' and its sequence groups'"""
    out = set()
    if data[:4] != b"IDST" or len(data) < 244:
        return out
    groups, textures = struct.unpack_from("<i", data, 172)[0], struct.unpack_from("<i", data, 180)[0]
    if textures == 0:
        out.add(name[:-4] + "t.mdl")
    out.update("%s%02d.mdl" % (name[:-4], i) for i in range(1, groups))
    return out


def in_game(names):
    """which of these the game has"""
    with tempfile.TemporaryDirectory() as tmp:
        run_nartool(sorted(names), tmp)
        return {os.path.relpath(os.path.join(r, f), tmp).replace("\\", "/").lower() for r, _, fs in os.walk(tmp) for f in fs}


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


def archive(repo, name, folder, files):
    """files: {path in the repository (lower case): name in the archive}"""
    rows = []
    for low in sorted(files, key=files.get):
        body = repo.read(low)
        rows.append([repo.names[low], files[low], len(body), "%08x" % zlib.crc32(body)])
    write_json(name + ".json", {"commit": COMMIT, "url": URL, "nar": name + ".nar", "folder": folder, "files": rows})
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
        want.update({view[:-4] + ".json", "models/shop/s_weapon/s_%s.mdl" % w["id"], "gfx/vgui/basket/%s.tga" % w["id"], "gfx/vgui/basket/desc/%s.tga" % w["id"]})
        want.update(n for n in repo.names if n.startswith("models/texture/") and re.search(r"(?<![a-z])%s(?![a-z])" % re.escape(stem), n.rsplit("/", 1)[1].replace("_", " ").replace("256256", " ")))
        want |= events_of_model(repo.read(view))
        if view[:-4] + ".json" in repo.names:
            want.update(s.lower() for s in re.findall(r'"(sprites/[^"]*\.spr)"', text_of(repo.read(view[:-4] + ".json"))))
        for need in ("gfx/vgui/basket/%s.tga" % w["id"], view):
            if need not in repo.names:
                fail("the repository has no " + need)
    # (nobody has these: the game draws the carrier's or nothing)
    return {n for n in want if n in repo.names or not n.startswith(("models/shop/", "gfx/", "models/v_"))}


def weapon_rows(repo):
    """Nexon's rows of the weapons for the server (Data/NewItems.json): in the match each is its carrier's weapon"""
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
    with open(os.path.join(SERVER_DATA, "NewItems.json"), "w", encoding="utf-8", newline="\n") as f:
        json.dump({"rows": out, "texts": texts, "bases": bases}, f, ensure_ascii=False, indent=1)
        f.write("\n")
    print("weapons:", ", ".join(w["name"] for w in weapon_list()))


def maps(repo):
    want, seen = weapon_files(repo), set()
    for m in MAPS:
        want.update(n for n in repo.names if re.fullmatch(r"(maps|overviews)/%s[._].*" % m, n))
        want.update({"gfx/maps/%s_cso.tga" % m, "resource/maploading/loadingbg_%s.tga" % m})
        missing = [n for n in ("maps/%s.bsp" % m, "maps/%s.nav" % m, "gfx/maps/%s_cso.tga" % m) if n not in repo.names]
        if missing:
            fail("the repository has no " + ", ".join(missing))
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
                want |= refs_of_model(n, repo.read(n))
    game = in_game(ask | take)
    lost = sorted(ask - game)
    if lost:
        print("neither the game nor the repository has:", ", ".join(lost))
    files = {n: n for n in take - game}
    files.update({k.lower(): v for k, v in TABLES.items()})
    archive(repo, "newcso", "newcso", files)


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
    write_json("maps.json", {"rows": out, "texts": texts})
    print("maps:", ", ".join(texts[MAPS[m][2]] for m in MAPS))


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
    weapon_rows(repo)
    if "--no-voices" not in sys.argv:  # (they take two minutes, and only change with COMMIT)
        voices(repo)


if __name__ == "__main__":
    main()
