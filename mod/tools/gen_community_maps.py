"""Makes data/communitymaps.json: the community's Counter-Strike 1.6 maps that the launcher (CommunityMaps.cs) downloads from their own
pages on GameBanana, for the modes that need maps of their own (Surf, Climb, Deathrun, Jailbreak, Race...). The maps aren't in the
mod: here is only where each one is, who made it, and which of its archive's files the game needs, with sizes and checksums.

Usage: python gen_community_maps.py <folder>     with <folder>/<map>/page.json (the page's data), its archive, and x/ (unpacked)
"""
import hashlib
import json
import os
import sys
import zlib

MAPS = {  # map: (page, name in the game, who made it, what it is)
    "surf_water-run": (95643, "Water Run", "*Mario, design by Nutz", "Surf over the water, with a warm-up and a shortcut."),
    "surf_ski_2": (95619, "Ski 2", "Super Mario", "The classic: ramps, a jail and guns at the end."),
    "ka_kart-race": (98478, "Kart Race", "Minnow123", "Twenty karts, one course and a very bad driver: you."),
    "deathrace_simple": (98835, "Death Race: Simple", "fR4gn0tiX!", "Lanes with boxes in the way and a button at the end."),
    "jb_oasis": (90239, "Oasis Jail", "=tObI=", "A prison in the desert, with games for the last request."),
    "jail_rehab": (89941, "Rehab", "regit", "A clean, small prison."),
    "jb_temple": (90285, "Temple Jail", "Phil42", "A prison in the ruins of a temple."),
    "jail_xgames": (90102, "X-Games Jail", ";LeaN", "A prison with more games than cells."),
    "deathrun_temple": (91346, "Temple", "xPaw", "A temple full of traps. A good first one."),
    "deathrun_crash_egypt": (90744, "Crash Egypt", "77incho_cs", "Boxes, spikes and a bandicoot's Egypt."),
    "deathrun_temple2": (91348, "Temple 2", "chaosmedia", "The traps of another temple."),
    "deathrun_skills": (91272, "Skills", "chaosmedia", "Long, with as much to jump as to dodge."),
    "kz_urban": (96914, "Urban", "Glock18", "Up through a building site and its roofs."),
    "dyd_xmas2016": (97310, "Xmas 2016", "dydka", "A winter climb."),
    "bhop_ray": (97237, "Ray", "Endymion!", "Black and white, and jumps one after the other. Ten minutes for who can."),
    "fun_allinone": (93446, "All in One", "natko", "Lots of small games in one map."),
}
TOP = ("maps", "sound", "models", "sprites", "gfx")
KEEP = (".bsp", ".wad", ".mdl", ".wav", ".mp3", ".spr", ".tga", ".bmp")
GAME = ("sprites/laserbeam.spr", "sprites/lgtning.spr", "sprites/muzzleflash", "models/player/", "de_inferno.wad")  # the game's own


def main():
    out = []
    for name, (page, title, author, about) in MAPS.items():
        folder = os.path.join(sys.argv[1], name)
        info = json.load(open(os.path.join(folder, "page.json"), encoding="utf-8"))["_aFiles"]
        file = next(f for f in info if os.path.isfile(os.path.join(folder, f["_sFile"])))
        archive = open(os.path.join(folder, file["_sFile"]), "rb").read()
        assert hashlib.md5(archive).hexdigest() == file["_sMd5Checksum"] and len(archive) == file["_nFilesize"], name
        files, seen = [], set()
        for d, _, names in sorted(os.walk(os.path.join(folder, "x"))):
            for n in sorted(names):
                path = os.path.join(d, n)
                inside = os.path.relpath(path, os.path.join(folder, "x")).replace("\\", "/")
                parts, ext = inside.lower().split("/"), os.path.splitext(n)[1].lower()
                if ext not in KEEP:
                    continue
                k = [i for i, p in enumerate(parts[:-1]) if p in TOP]
                to = "/".join(parts[k[0]:]) if k else parts[-1] if ext == ".wad" else "maps/" + parts[-1] if ext == ".bsp" else None
                if not to or to in seen or any(to.startswith(g) for g in GAME):
                    continue
                seen.add(to)
                body = open(path, "rb").read()
                files.append([inside, to, len(body), "%08x" % zlib.crc32(body)])
        assert "maps/%s.bsp" % name in seen, name
        out.append({"map": name, "name": title, "author": author, "about": about, "page": "https://gamebanana.com/mods/%d" % page,
                    "url": file["_sDownloadUrl"], "file": file["_sFile"], "size": len(archive), "sha256": hashlib.sha256(archive).hexdigest(),
                    "files": files})
        print("%-22s %2d files %6.1f MB" % (name, len(files), sum(f[2] for f in files) / 1048576))
    to = os.path.join(os.path.dirname(os.path.abspath(__file__)), "data", "communitymaps.json")
    with open(to, "w", encoding="utf-8", newline="\n") as f:
        f.write('{"about": "Counter-Strike 1.6 maps by the community, CC BY-NC-ND 4.0: downloaded from their pages, as their authors left them '
                '(gen_community_maps.py, CommunityMaps.cs)",\n "maps": [\n')
        f.write(",\n".join("  " + json.dumps(m, ensure_ascii=False) for m in out) + "\n ]}\n")


if __name__ == "__main__":
    main()
