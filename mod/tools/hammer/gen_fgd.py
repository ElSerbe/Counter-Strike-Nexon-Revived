"""csnz.fgd: the map entities Counter-Strike Nexon adds to Counter-Strike 1.6's, for Hammer and J.A.C.K. (load it after the
editor's own Counter-Strike 1.6 .fgd). Names and keys only, worked out from the game: the classes mp.dll exports and the keys the
game's own maps set on them, with the value they use most as the default. What's known of each is in ABOUT and KEYS.
Also wads.txt and files.txt, the names of the game's texture files and of its models, sprites, skies, sounds and maps a mapper
uses: the launcher (MapTools.cs) takes those out of the player's own game, and the editor shows the entities with them.
Usage: python gen_fgd.py <folder with the game's maps, .bsp, or a .json of theirs: {map: [entity, ...]}> <text file with the game's file names, one per line>
"""
import collections
import glob
import json
import os
import re
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
OWN = re.compile(r"^(button_|chall_|env_explosion_ex|env_visioncolor|func_(barrelbomb|button_noclip|gauge_button|pressmachine|"
                 r"zombie_safetyzone)|info_(sudden_death_spawn|turret_point)|trigger_(agit|bgm|bp|clearpoint|dynamicfog|"
                 r"elitemonster|firefire|jumppad|nextmap|onroundstart|playercount|playerzone|seethru|showmessage|"
                 r"wave|turret)|zbs?_|zs_|ze_|zg_|"
                 r"(playerspawn|zombiespawn|zbstrigger|zbstrigger_spawn|zbsbreak|zbsbreak_dontupgrade|zbstarget|boss_action|boss_room|"
                 r"func_escapezone|ballspawn[123]|(ct|tr)(goal|goalpoint|safezone|keeperzone|attackspawn)|goalprotect|"
                 r"snowman_(ct|tr)_(core|controller)|shelter_\w+|particle_(emitter|off)|(ampsuit_)?cycler_mdl|cutscene_camera|"
                 r"br_\w+|esc_\w+|cover_spot|mount_weapon|naval_weapon|weapon_cradle|monster_spawn_point|bot_spawn_point|boss_room_wall|"
                 r"tdm_item|weaponbox3|weaponbox_spawner|customwb|knifebox|trap_point|invisible_entity|remove_module_area|parts_spawner|"
                 r"parts_generator|spring_cooler|decoder_\w+|obj_(exp|break)|angra_detect|shooting_range_pad|dynamic_culling|revenant_groggy|"
                 r"kraken_c4|trigger_(speed|endsection|break)|activate_last_soldier|restart_round_once)$)")
ABOUT = {
    "chall_start": "Challenge: the start line", "chall_finish": "Challenge: the finish line",
    "chall_check0": "Challenge: first checkpoint", "chall_check1": "Challenge: second checkpoint",
    "chall_check2": "Challenge: third checkpoint", "chall_return": "Challenge: back to the last checkpoint",
    "env_visioncolor": "Tints the players' view", "func_barrelbomb": "An explosive barrel",
    "func_button_noclip": "A button players walk through", "func_gauge_button": "A button held down until its bar fills",
    "func_zombie_safetyzone": "The safe zone of the big zombie maps (bzm_)", "trigger_bgm": "Plays one of the game's MP3s (the .mp3 files in Bin)",
    "trigger_dynamicfog": "Changes the fog", "trigger_jumppad": "Throws players towards its target",
    "trigger_playercount": "Fires when enough players are inside", "trigger_nextmap": "Ends the map and goes to the next one",
    "ze_breakable": "Zombie Escape: breakable, its health grows with the players", "ze_button": "Zombie Escape: button",
    "ze_counter": "A countdown on the screen", "ze_exit": "Zombie Escape: the way out",
    "ze_hotspot": "Zombie Escape: the place a ze_button names", "ze_message": "Shows one of the game's messages",
    "zbs_wave_trigger": "Zombie Scenario: controls the waves", "zs_supply": "Zombie Scenario: supplies",
    "zs_destination": "Scenarios: arrows on the screen to the next place", "zs_safezone": "Zombie Scenario: a safe zone",
    "playerspawn": "Scenarios: where a player starts. Its id is the PlayerSpawn of the round", "zombiespawn": "Scenarios: where enemies come from. Its id is the spawnPoint of the waves",
    "zbstrigger": "Scenarios: touching it starts and stops waves, or wins the round (the zbs_trg table says)",
    "zbsbreak": "Scenarios: breakable, with its own damage ratios for zombies and for humans", "zbsbreak_dontupgrade": "Scenarios: a zbsbreak, and nobody can strengthen the map's walls",
    "zbstarget": "Scenarios: what the players protect; the enemies go for it", "boss_action": "Scenarios: a place a boss uses in its attacks",
    "boss_room": "Scenarios: the boss' room", "func_escapezone": "Hide and Seek: the way out for those who hide",
    "ballspawn1": "Soccer: the ball at the start (its min and max: the pitch)", "ballspawn2": "Soccer: the ball after a goal", "ballspawn3": "Soccer: the ball after a goal",
    "ctgoal": "Soccer: the goal of the Counter-Terrorists", "trgoal": "Soccer: the goal of the Terrorists",
    "ctgoalpoint": "Soccer: middle of the goal", "trgoalpoint": "Soccer: middle of the goal",
    "func_button_noclip": "A button players walk through", "particle_emitter": "Particles (an .aur file of the game)",
    "cycler_mdl": "A model: an enemy, a person, furniture... It only stands there",
    "mount_weapon": "A gun fixed to the map", "monster_spawn_point": "Where monsters come from", "tdm_item": "Item Battle: a box of items", "cutscene_camera": "The camera of a scene",
    "trigger_clearpoint": "Scenarios: fires its target when the clearpoints reach 100, instead of the round being won",
    "zbs_nextmap_toggle": "Scenarios: which map comes next", "ze_status": "Zombie Escape: how far the players have got (ids in order)",
    "ze_item": "Zombie Escape: an item to pick up (id 1 to 3)", "zg_breakable": "Zombie Giant: breakable with a model", "zg_airstrike": "Zombie Giant: an air strike falls here",
    "zbstrigger_spawn": "Scenarios: touching it moves the place the dead come back to (its id: a playerspawn's)", "zs_bomb": "Zombie Scenario: a bomb to plant",
    "ctattackspawn": "Soccer: where the Counter-Terrorists start", "trattackspawn": "Soccer: where the Terrorists start",
    "ctkeeperzone": "Soccer: the area of the Counter-Terrorists' keeper", "trkeeperzone": "Soccer: the area of the Terrorists' keeper",
    "snowman_ct_core": "Beast: the Counter-Terrorists' core", "snowman_tr_core": "Beast: the Terrorists' core",
    "snowman_ct_controller": "Beast: the Counter-Terrorists' controller", "snowman_tr_controller": "Beast: the Terrorists' controller",
    "trigger_seethru": "Sees through something", "trigger_onroundstart": "Fires when a round starts",
}
# what the editor shows for the ones without a model of their own: only there, the game doesn't read it
CT, TR = "models/player/gign/gign.mdl", "models/player/terror/terror.mdl"
SHOW = {
    "zombiespawn": "models/player/zombi_host/zombi_host.mdl", "playerspawn": CT, "ballspawn1": "models/w_ball.mdl",
    "ballspawn2": "models/w_ball.mdl", "ballspawn3": "models/w_ball.mdl", "ctattackspawn": CT, "trattackspawn": TR,
    "chall_spawnct0": CT, "chall_spawnct1": CT, "chall_spawnct2": CT, "chall_spawntr0": TR, "chall_spawntr1": TR, "chall_spawntr2": TR,
    "br_spawn_player": CT, "bot_spawn_point": TR, "esc_generator": "models/zhe_heorgen/zhe_heorgen_generator01.mdl",
    "parts_generator": "models/parts_generator.mdl",
}
# ours, not the game's: the launcher reads them and the game leaves them out
EXTRA = """
@PointClass size(-16 -16 -36, 16 16 36) color(255 120 60) studio("models/monster/bot_light.mdl") = csnz_attackpoint : "Human Scenario: a place soldiers go to and shoot from (put several with the same id)"
[
	id(integer) : "Route" : 1
	stand(choices) : "Soldiers here" : 1 =
	[
		0 : "Crouch"
		1 : "Stand"
	]
]
"""
PATH = '\tpath(integer) : "Human Scenario: route of the soldiers (0: the nearest)" : 0'
KEYS = {
    "targetname": ("target_source", "Name"), "target": ("target_destination", "Target"), "angles": ("string", "Pitch Yaw Roll (Y Z X)"),
    "delay": ("string", "Delay (seconds)"), "wait": ("string", "Wait (seconds)"), "health": ("integer", "Health"),
    "holdtime": ("string", "Seconds to hold"), "label": ("string", "Text (a # token of the game, or your own)"),
    "filename": ("string", "MP3 file"), "speed": ("string", "Speed"), "damage": ("string", "Damage"), "dmg": ("string", "Damage"),
    "rendermode": ("integer", "Render mode"), "renderamt": ("integer", "FX amount (1 - 255)"), "rendercolor": ("color255", "FX colour"),
    "renderfx": ("integer", "Render FX"), "spawnflags": ("integer", "Flags"), "density": ("string", "Fog density"),
    "id": ("integer", "Id"), "zbdmgratio": ("string", "Damage from zombies, times"), "hmdmgratio": ("string", "Damage from humans, times"),
    "maxspawn": ("integer", "Most enemies alive from here"), "team2": ("integer", "Team (0: either)"),
    "playercount": ("integer", "Players needed"), "triggertarget": ("target_destination", "Target"),
}
SKIP = {"origin", "model", "style", "classname"}


def entities(folder):
    if folder.endswith(".json"):
        for ents in json.load(open(folder, encoding="utf-8")).values():
            yield from ents
        return
    for path in sorted(glob.glob(os.path.join(folder, "*.bsp"))):
        data = open(path, "rb").read()
        at, size = struct.unpack_from("<II", data, 4)
        for body in re.findall(rb"\{([^{}]*)\}", data[at:at + size]):
            yield {k.decode("latin1"): v.decode("latin1") for k, v in re.findall(rb'"([^"]*)"\s*"([^"]*)"', body)}


def scan(folder):
    found = {}
    for kv in entities(folder):
        name = kv.get("classname", "")
        if not OWN.match(name):
            continue
        c = found.setdefault(name, {"n": 0, "brush": 0, "keys": collections.defaultdict(collections.Counter), "model": collections.Counter()})
        c["n"] += 1
        c["brush"] += kv.get("model", "").startswith("*")
        if re.match(r"^/?(models|sprites)/", kv.get("model", "")):
            c["model"][kv["model"].lstrip("/")] += 1
        for k, v in kv.items():
            if k not in SKIP and k != "_box" and re.match(r"^[A-Za-z_][A-Za-z0-9_]*$", k):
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


# the game's files a mapper uses, by the folders the editor looks in (the rest: weapons in the hand, costumes, the shop, the Studio)
def files(names, wavs):
    seen = {}
    for n in names:
        n = n.strip().lower().lstrip("/").split("/", 1)[-1]
        if (n.startswith("models/") and n.endswith(".mdl") and not re.search(r"(^|/)(dedi-|[vp]_)|-dedi|/shop/|/costume/|/voxel/|/vxl_|/studio", n)) or \
                (n.startswith("sprites/") and n.endswith(".spr")) or (n.startswith("gfx/env/") and n.endswith((".tga", ".bmp"))) or \
                (n.startswith("maps/") and n.endswith(".bsp")) or (n.startswith("sound/") and (n[6:] in wavs or n.startswith("sound/ambience/")) and n.endswith(".wav")):
            seen[n] = 1
    return sorted(seen)


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    found = scan(sys.argv[1])
    wavs = {str(kv.get("message", "")).lower().replace("\\", "/").lstrip("/*!") for kv in entities(sys.argv[1]) if kv.get("classname") == "ambient_generic"}
    have = files(open(sys.argv[2], encoding="utf-8"), wavs)
    known = set(have)
    out = ["// Counter-Strike Nexon: Revived - the game's own map entities, for Hammer and J.A.C.K.",
           "// Load it after the editor's Counter-Strike 1.6 .fgd. Made by gen_fgd.py from the game's maps."]
    for name in sorted(found):
        c = found[name]
        brush = c["brush"] * 2 > c["n"]
        head = "@SolidClass" if brush else "@PointClass size(-16 -16 -36, 16 16 36) color(80 200 160)"
        own = None if brush else next((m for m, _ in c["model"].most_common() if m.lower() in known), None)
        shown = None if brush or own else SHOW.get(name)
        if own:
            head += " studio()" if own.endswith(".mdl") else " sprite()"
        if shown:
            assert shown in known, shown
            head += ' studio("%s")' % shown
        spawn = re.match(r"^chall_spawn(ct|tr)(\d)$", name) or re.match(r"^info_sudden_death_spawn_()(\d)$", name)
        about = ABOUT.get(name) or ("A place to spawn" if spawn else "Used by the game's maps; not worked out yet")
        out += ["", '%s = %s : "%s"' % (head, name, about), "["]
        if own:
            kind, title = ("studio", "Model") if own.endswith(".mdl") else ("sprite", "Sprite")
            out.append('\tmodel(%s) : "%s" : "%s"' % (kind, title, own))
        # (a key one map in fifty sets by accident is noise)
        out += [line(k, v) for k, v in sorted(c["keys"].items(), key=lambda kv: (kv[0] != "targetname", kv[0])) if sum(v.values()) * 50 >= c["n"]]
        if name == "zombiespawn":
            out.append(PATH)
        out.append("]")
    out += EXTRA.rstrip().split("\n")
    with open(os.path.join(HERE, "csnz.fgd"), "w", newline="\r\n") as f:
        f.write("\n".join(out) + "\n")
    names = sorted({l.strip().lower().split("/")[-1] for l in open(sys.argv[2], encoding="utf-8") if l.strip().lower().endswith(".wad")} - {"iga_static.wad"})  # (not a texture file, for all its name)
    with open(os.path.join(HERE, "wads.txt"), "w", newline="\n") as f:
        f.write("\n".join(names) + "\n")
    with open(os.path.join(HERE, "files.txt"), "w", newline="\n") as f:
        f.write("\n".join(have) + "\n")
    print(len(found), "entities,", len(names), "wads,", collections.Counter(n.split("/")[0] for n in have))


if __name__ == "__main__":
    main()
