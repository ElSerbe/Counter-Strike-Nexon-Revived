"""Reviews a plugin somebody sends (docs/plugins-tutorial.md, "Send us yours"), before reading it whole and trying it.

  python -X utf8 check_plugin.py <file.sma> [more .sma or .inc...]

It says whether it compiles with this version, what it does outside the match (files, the internet, the console, other people's
settings, who is an admin), what doesn't work in this game, and what it adds (commands, settings, models, sounds, texts). The plugin is
only read and compiled, never run. It's a help to read it, not a judge: a clean list doesn't mean that the plugin is harmless.
"""
import re
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
OUT = HERE.parent.parent / "otro" / "amxx" / "out"

# what to look at with care: (title, natives, why)
OUTSIDE = [
    ("The internet", r"socket_\w+|SQL_MakeDbTuple|SQL_Connect|curl_\w+|HTTP_\w+|EzHttp\w*", "talks to another computer: to which one, and what does it say?"),
    ("The host's console", r"server_cmd|server_exec|log_to_file\b", "runs orders in the host's game. With a text that comes from a player, anybody can run anything"),
    ("The settings of other people", r"client_cmd|engclient_cmd|amxclient_cmd|query_client_cvar|show_motd|engfunc\(\s*EngFunc_ClientCommand", "client_cmd writes in the console of whoever joins: only sounds (spk, mp3) are fair"),
    ("Files", r"write_file|delete_file|rename_file|unlink|rmdir|mkdir|fopen|SetFilePermissions|copy_file|LoadFileForMe|open_dir", "which ones? Its own go in addons/amxmodx/data or configs"),
    ("Who is an admin", r"set_user_flags|remove_user_flags|admins_push|admins_flush|get_user_password", "gives or takes rights"),
    ("Who the players are", r"get_user_authid|get_user_ip|find_player\w*\(\s*\"[cd]", "a comparison with a fixed one can be a back door"),
    ("Other plugins", r"callfunc_begin\w*|pause|register_native|set_native_filter|set_module_filter", ""),
    ("Machine code", r"#emit|#pragma\s+ctrlchar|emit\s*\{", "written so as not to be read?"),
]
# what this game does differently: (what is in the text, what to do)
CHANGES = [
    (r"[gs]et_pdata_\w+\s*\([^,]+,\s*(?:\d+|[mo]_\w+|OFFSET\w*|XO_\w+)", "a place in Counter-Strike 1.6's memory: get_ent_data / cs_... instead. set_pdata here can close the game"),
    (r"\bpev_weapons\b|1\s*<<\s*(?:_:)?CSW_", "a bit for each weapon: there are about 850 here. user_has_weapon, get_user_weapons"),
    (r"\b(?:CSW_P90|CSW_LAST_WEAPON|MAX_WEAPONS)\s*\+?\s*1?\s*\]|\[\s*31\s*\]", "an array with a place for each weapon of 1.6? The numbers go up to about 850 here"),
    (r"\bclient_death\b|\bclient_damage\b|\bcsx\b|\bxstats\b|bomb_planted|bomb_explode|bomb_defused|grenade_throw", "it's in csx, which isn't here: Ham_Killed, Ham_TakeDamage..."),
    (r"CS_OnBuy\w*|CS_InternalCommand|cs_create_entity|cs_find_ent_by_class|cs_\w*hostage\w*|cs_\w*shield\w*", "not done in this version"),
    (r"get_user_msgid\s*\(\s*\"(?:CurWeapon|DeathMsg|TextMsg|ScoreInfo|Health|Battery|Money|TeamInfo|WeaponList)\"", "this message carries other things here (README, \"Write a plugin\")"),
    (r"#include\s*[<\"](?:orpheu|reapi|okapi|cstrike_const2|csstats|csx|dhudmessage|curl|easy_http|engine_stocks2)", "needs something that isn't here"),
]
ADDS = [
    ("Commands", r"register_(?:cl|con|srv)cmd\s*\(\s*(\"[^\"]*\")"),
    ("Settings", r"(?:register|create)_cvar\s*\(\s*(\"[^\"]*\")"),
    ("Models, sounds and sprites", r"(?:precache_\w+|EngFunc_Precache\w+)\s*[\(,]\s*(\"[^\"]*\")"),
]


def plain(text):
    """without comments, with every line in its place; what is inside quotes stays"""
    return re.sub(r'("(?:[^"^\n]|\^.)*")|//[^\n]*|/\*.*?\*/', lambda m: m[1] or re.sub(r"[^\n]", " ", m[0]), text, flags=re.S)


def lines(text, pattern):
    found = []
    for m in re.finditer(pattern, text):
        n = text.count("\n", 0, m.start())
        if n not in found:
            found.append(n)
    return found


def compiled(sma):
    exe = OUT / "compiler" / "amxxpc.exe"
    inc = OUT.parent / "amxmodx" / "plugins" / "include"
    if not exe.exists():
        return "not tried: run  python -X utf8 build.py fetch compiler  first"
    with tempfile.TemporaryDirectory() as t:
        made = Path(t) / "x.amxx"
        r = subprocess.run([str(exe), str(sma.resolve()), f"-i{inc}", f"-i{HERE / 'plugins' / 'include'}", f"-o{made}"], capture_output=True, text=True, errors="replace",
                           cwd=str(sma.resolve().parent), timeout=60)
        said = [x.strip().replace(str(sma.resolve()), sma.name).replace(sma.resolve().as_posix(), sma.name) for x in r.stdout.splitlines() if " error " in x or " warning " in x]
        return ("yes, %d bytes" % made.stat().st_size if made.exists() else "NO") + "".join("\n    " + x for x in said[:25])


def main():
    if len(sys.argv) < 2:
        return print(__doc__)
    for name in sys.argv[1:]:
        f = Path(name)
        raw = f.read_bytes()
        try:
            source = raw.decode("utf-8-sig")
        except UnicodeDecodeError:
            source = raw.decode("cp1252", errors="replace")
        text, shown = plain(source), source.splitlines()
        print(f"==== {f.name}: {len(shown)} lines, {len(raw)} bytes")
        if f.suffix.lower() == ".sma":
            print("  Compiles:", compiled(f))
        who = re.search(r"register_plugin\s*\(([^)]*)\)", text)
        print("  Says it is:", re.sub(r"\s+", " ", who[1]).strip() if who else "nothing (no register_plugin)")
        print("  Uses:", ", ".join(re.findall(r"#include\s*[<\"]([^>\"]+)", text)) or "-")
        print("  Licence:", next((l.strip()[:140] for l in shown if re.search(r"licen[cs]e|\bGPL\b|copyright|\(c\)", l, re.I)), "it says nothing: ask"))

        print("\n  LOOK AT THIS")
        any_ = False
        for title, natives, why in OUTSIDE:
            at = lines(text, r"(?<![\w])(?:" + natives + r")" + ("" if "#" in natives or "\\(" in natives else r"\s*\("))
            if at:
                any_ = True
                print(f"  {title}" + (f": {why}" if why else ""))
                for n in at[:12]:
                    print(f"    {n + 1:5}  {shown[n].strip()[:150]}")
                if len(at) > 12:
                    print(f"           and {len(at) - 12} more")
        for title, pattern in (("Addresses", r"\b(?:https?://|www\.)[^\s\"]+|\b\d{1,3}(?:\.\d{1,3}){3}\b"), ("People by their number", r"STEAM_\d:\d:\d+|VALVE_\d:\d:\d+"),
                               ("Long numbers or codes, one after another", r"(?:0x[0-9a-fA-F]{2,8}\s*,\s*){12}|(?:\b\d{1,3}\s*,\s*){24}")):
            at = lines(text, pattern)
            if at:
                any_ = True
                print(f"  {title}")
                for n in at[:6]:
                    print(f"    {n + 1:5}  {shown[n].strip()[:150]}")
        if not any_:
            print("    nothing outside the match")

        print("\n  DIFFERENT IN THIS GAME")
        any_ = False
        for pattern, what in CHANGES:
            at = lines(text, pattern)
            if at:
                any_ = True
                print(f"  {what}")
                for n in at[:6]:
                    print(f"    {n + 1:5}  {shown[n].strip()[:150]}")
        if not any_:
            print("    nothing known")

        print("\n  WHAT IT ADDS")
        for title, pattern in ADDS:
            got = list(dict.fromkeys(re.findall(pattern, text)))
            if got:
                print(f"  {title}: " + ", ".join(got[:40]))
        print()


if __name__ == "__main__":
    main()
