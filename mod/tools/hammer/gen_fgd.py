"""csnz.fgd: the map entities Counter-Strike Nexon adds to Counter-Strike 1.6's, for Hammer and J.A.C.K. (load it after the
editor's own Counter-Strike 1.6 .fgd). Names and keys only, worked out from the game: the classes mp.dll exports and the keys the
game's own maps set on them, with the value they use most as the default. What's known of each is in ABOUT and KEYS.
Also wads.txt, the names of the game's texture files: the launcher (MapTools.cs) takes those out of the player's own game.
Usage: python gen_fgd.py <folder with the game's maps, .bsp> <text file with the game's file names, one per line>
"""
import collections
import glob
import os
import re
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
OWN = re.compile(r"^(button_|chall_|env_explosion_ex|env_visioncolor|func_(barrelbomb|button_noclip|gauge_button|pressmachine|"
                 r"zombie_safetyzone)|info_(sudden_death_spawn|turret_point)|trigger_(agit|bgm|bp|clearpoint|dynamicfog|"
                 r"elitemonster|firefire|jumppad|nextmap|onroundstart|playercount|playerzone|seethru|showmessage|"
                 r"wave|turret)|zbs?_|zs_|ze_|zg_)")
ABOUT = {
    "chall_start": "Challenge: the start line", "chall_finish": "Challenge: the finish line",
    "chall_check0": "Challenge: first checkpoint", "chall_check1": "Challenge: second checkpoint",
    "chall_check2": "Challenge: third checkpoint", "chall_return": "Challenge: back to the last checkpoint",
    "env_visioncolor": "Tints the players' view", "func_barrelbomb": "An explosive barrel",
    "func_button_noclip": "A button players walk through", "func_gauge_button": "A button held down until its bar fills",
    "func_zombie_safetyzone": "Zombie Escape: the safe zone", "trigger_bgm": "Plays one of the game's MP3s (the .mp3 files in Bin)",
    "trigger_dynamicfog": "Changes the fog", "trigger_jumppad": "Throws players towards its target",
    "trigger_playercount": "Fires when enough players are inside", "trigger_nextmap": "Ends the map and goes to the next one",
    "ze_breakable": "Zombie Escape: breakable, its health grows with the players", "ze_button": "Zombie Escape: button",
    "ze_counter": "A countdown on the screen", "ze_exit": "Zombie Escape: the way out",
    "ze_hotspot": "Zombie Escape: the place a ze_button names", "ze_message": "Shows one of the game's messages",
    "zbs_wave_trigger": "Zombie Scenario: controls the waves", "zs_supply": "Zombie Scenario: supplies",
    "zs_destination": "Zombie Scenario: arrows on the screen to the next place", "zs_safezone": "Zombie Scenario: a safe zone",
}
KEYS = {
    "targetname": ("target_source", "Name"), "target": ("target_destination", "Target"), "angles": ("string", "Pitch Yaw Roll (Y Z X)"),
    "delay": ("string", "Delay (seconds)"), "wait": ("string", "Wait (seconds)"), "health": ("integer", "Health"),
    "holdtime": ("string", "Seconds to hold"), "label": ("string", "Text (a # token of the game, or your own)"),
    "filename": ("string", "MP3 file"), "speed": ("string", "Speed"), "damage": ("string", "Damage"), "dmg": ("string", "Damage"),
    "rendermode": ("integer", "Render mode"), "renderamt": ("integer", "FX amount (1 - 255)"), "rendercolor": ("color255", "FX colour"),
    "renderfx": ("integer", "Render FX"), "spawnflags": ("integer", "Flags"), "density": ("string", "Fog density"),
    "playercount": ("integer", "Players needed"), "triggertarget": ("target_destination", "Target"),
}
SKIP = {"origin", "model", "style", "classname"}


def scan(folder):
    found = {}
    for path in sorted(glob.glob(os.path.join(folder, "*.bsp"))):
        data = open(path, "rb").read()
        at, size = struct.unpack_from("<II", data, 4)
        for body in re.findall(rb"\{([^{}]*)\}", data[at:at + size]):
            kv = {k.decode("latin1"): v.decode("latin1") for k, v in re.findall(rb'"([^"]*)"\s*"([^"]*)"', body)}
            name = kv.get("classname", "")
            if not OWN.match(name):
                continue
            c = found.setdefault(name, {"n": 0, "brush": 0, "keys": collections.defaultdict(collections.Counter)})
            c["n"] += 1
            c["brush"] += kv.get("model", "").startswith("*")
            for k, v in kv.items():
                if k not in SKIP and re.match(r"^[A-Za-z_][A-Za-z0-9_]*$", k):
                    c["keys"][k][v] += 1
    return found


def line(key, values):
    kind, title = KEYS.get(key, (None, key.replace("_", " ").strip().capitalize()))
    default = values.most_common(1)[0][0]
    if kind is None:
        kind = "integer" if all(re.match(r"^-?\d{1,9}$", v) for v in values) else "string"
    if kind.startswith("target"):
        return '\t%s(%s) : "%s"' % (key, kind, title)
    if kind == "integer":
        return '\t%s(integer) : "%s" : %s' % (key, title, default if re.match(r"^-?\d+$", default) else "0")
    return '\t%s(%s) : "%s" : "%s"' % (key, kind, title, default.replace('"', ""))


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    found = scan(sys.argv[1])
    out = ["// Counter-Strike Nexon: Revived - the game's own map entities, for Hammer and J.A.C.K.",
           "// Load it after the editor's Counter-Strike 1.6 .fgd. Made by gen_fgd.py from the game's maps."]
    for name in sorted(found):
        c = found[name]
        brush = c["brush"] * 2 > c["n"]
        head = "@SolidClass" if brush else "@PointClass size(-16 -16 -36, 16 16 36) color(80 200 160)"
        spawn = re.match(r"^chall_spawn(ct|tr)(\d)$", name) or re.match(r"^info_sudden_death_spawn_()(\d)$", name)
        about = ABOUT.get(name) or ("A place to spawn" if spawn else name.replace("_", " "))
        out += ["", '%s = %s : "%s"' % (head, name, about), "["]
        # (a key one map in fifty sets by accident is noise)
        out += [line(k, v) for k, v in sorted(c["keys"].items(), key=lambda kv: (kv[0] != "targetname", kv[0])) if sum(v.values()) * 50 >= c["n"]]
        out.append("]")
    with open(os.path.join(HERE, "csnz.fgd"), "w", newline="\r\n") as f:
        f.write("\n".join(out) + "\n")
    names = sorted({l.strip().lower().split("/")[-1] for l in open(sys.argv[2], encoding="utf-8") if l.strip().lower().endswith(".wad")} - {"iga_static.wad"})  # (not a texture file, for all its name)
    with open(os.path.join(HERE, "wads.txt"), "w", newline="\n") as f:
        f.write("\n".join(names) + "\n")
    print(len(found), "entities,", len(names), "wads")


if __name__ == "__main__":
    main()
