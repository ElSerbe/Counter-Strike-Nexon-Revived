"""Makes mod/translation/texts.txt: every English text this mod adds, for whoever translates it (launcher/Translations.cs).

Usage: python mod/tools/gen_translation_texts.py [--show <section>]     (at each release: build_release.py runs it)

The texts are read from the sources: strings of the server, of botassist and of the AMX Mod X plugins, the web pages' texts and those of
their scripts, the names and descriptions in the server's Data files, and the launcher's lang/en.json. Pieces put together
("You won " + name + "!") come out as one text with %s where something changes, which is how they're looked for later. What's written for
the logs, the console or the programs themselves stays out. A line too many does no harm: it's never seen in the game.
"""
import html
import itertools
import json
import re
import sys
from pathlib import Path

MOD = Path(__file__).resolve().parents[1]
ROOT = MOD.parent
OUT = MOD / "translation" / "texts.txt"
SERVER = MOD / "server" / "src-repo" / "src"
DATA = MOD / "server" / "CSNZ_Server" / "bin" / "Data"

TOKEN = re.compile(r'''//[^\n]*|/\*.*?\*/|(?P<raw>R"(?P<tag>[^(\s]*)\(.*?\)(?P=tag)")|(?P<str>"(?:[^"\\\n]|\\.)*"|'(?:[^'\\\n]|\\.)*')|(?P<tpl>`)|(?P<id>[A-Za-z_$][\w$]*)|(?P<num>\d[\w.]*)|(?P<op>\S)''', re.S)
ESC = {"n": "\n", "t": "\t", "r": "", "0": "", "a": "", "b": "", "'": "'", '"': '"', "\\": "\\", "`": "`", "$": "$", "/": "/", "?": "?"}


def unescape(s, pawn=False):
    if pawn:
        s = s.replace("^n", "\n").replace("^t", "\t").replace('^"', '"')
        s = re.sub(r"\^[1-4x]\d*", "", s)
        return s
    s = re.sub(r"\\u(?:\{([0-9a-fA-F]{1,6})\}|([0-9a-fA-F]{4}))", lambda m: chr(int(m[1] or m[2], 16)), s)
    s = re.sub(r"\\x([0-9a-fA-F]{2})", lambda m: chr(int(m[1], 16)) if int(m[1], 16) > 31 else "", s)
    return re.sub(r"\\(.)", lambda m: ESC.get(m[1], m[1]), s, flags=re.S)


def template(src, i):
    """the `...` that begins at src[i]: its text with %s for each ${}, the code inside them, where it ends"""
    out, codes, i = [], [], i + 1
    while i < len(src) and src[i] != "`":
        if src[i] == "\\":
            out.append(src[i:i + 2])
            i += 2
        elif src.startswith("${", i):
            depth, k = 1, i + 2
            while k < len(src) and depth:
                if src[k] == "`":
                    k = template(src, k)[2]
                    continue
                if src[k] in "'\"":
                    q = src[k]
                    k += 1
                    while k < len(src) and src[k] not in (q, "\n"):
                        k += 2 if src[k] == "\\" else 1
                depth += src[k:k + 1] == "{"
                depth -= src[k:k + 1] == "}"
                k += 1
            codes.append(src[i + 2:k - 1])
            out.append("%s")
            i = k
        else:
            out.append(src[i])
            i += 1
    return unescape("".join(out)), codes, i + 1


REGEX = re.compile(r"/(?![/*])(?:[^/\\\[\n]|\\.|\[(?:[^\]\\\n]|\\.)*\])+/[a-z]*")


def tokens(src, pawn=False, js=False):
    i, inner = 0, []
    out = []
    if pawn: # "^" is what "\\" is in other languages
        src = re.sub(r'"(?:[^"\n^]|\^.)*"', lambda m: '"' + m[0][1:-1].replace("\\", "\\\\").replace('^"', '\\"') + '"', src)
    while True:
        m = TOKEN.search(src, i)
        if not m:
            break
        if js and m["op"] == "/" and (not out or out[-1][0] == "o" and out[-1][1] not in ")]}" or out[-1] == ("i", "return")): # /a pattern/
            r = REGEX.match(src, m.start())
            if r:
                i = r.end()
                out.append(("n", "0"))
                continue
        i = m.end()
        if m["tpl"]:
            text, codes, i = template(src, m.start())
            out.append(("s", text))
            inner += codes
        elif m["raw"]:
            body = m["raw"]
            out.append(("s", body[body.index("(") + 1:body.rindex(")")]))
        elif m["str"]:
            text = m["str"][1:-1]
            if m["str"][0] == "'" and len(text) < 3: # a letter
                out.append(("n", "0"))
            else:
                out.append(("s", unescape(unescape(text), True) if pawn else unescape(text)))
        elif m["id"]:
            out.append(("i", m["id"]))
        elif m["num"]:
            out.append(("n", m["num"]))
        elif m["op"]:
            out.append(("o", m["op"]))
    for code in inner:
        out.append(("o", ";"))
        out += tokens(code, js=js)
    return out


def pieces(toks):
    """each text of the code, whole: (text, the calls it's inside of, what comes right before it)"""
    calls, i, n = [], 0, len(toks)
    while i < n:
        kind, v = toks[i]
        if kind == "o" and v in "([{":
            calls.append(toks[i - 1][1] if v == "(" and i and toks[i - 1][0] == "i" else "")
        elif kind == "o" and v in ")]}":
            if calls:
                calls.pop()
        if kind != "s":
            i += 1
            continue
        before = toks[i - 1] if i else ("", "")
        text, j, start = v, i + 1, i
        if before == ("o", "+") and i > 1 and toks[i - 2][0] != "s":
            text = "%s" + text
        while j < n:
            if toks[j][0] == "s":
                text += toks[j][1]
                j += 1
            elif toks[j] == ("o", "+") and j + 1 < n and toks[j + 1] not in (("o", "+"), ("o", "=")):
                k, depth, operand = j + 1, 0, []
                while k < n:
                    t = toks[k]
                    if t[0] == "o":
                        if depth == 0 and t[1] in "+,;)]}:?":
                            break
                        depth += t[1] in "([{"
                        depth -= t[1] in ")]}"
                    operand.append(t)
                    k += 1
                if len(operand) == 1 and operand[0][0] == "s":
                    text += operand[0][1]
                else:
                    text += "%s"
                    for t in pieces(operand):
                        yield t[0], calls + t[1], t[2]
                j = k
            else:
                break
        yield text, list(calls), toks[start - 1][1] if start else ""
        i = j


LETTERS = re.compile(r"[^\W\d_]", re.U)
CODE = re.compile(r"[{}=]|;(?! )|;\s*$|MRAD_|0x%|%lx|%\.0f u\b|KAVO|TIBE|::|->|\\\\|^\W*[\w./\\-]+\.(?:mdl|wav|mp3|spr|txt|json|inl|dll|exe|bsp|nar|csv|cfg|res|tga|png|log|cpp|ini|vxl|nav|js|css|html)\W*$|^/|^#|^https?:|^[a-z0-9_]+$|^[\w-]+/[\w./-]+$|^[A-Z0-9_]{4,}$|^\s*(?:SELECT|INSERT|UPDATE|DELETE|CREATE|ALTER|PRAGMA|BEGIN|DROP|COMMIT|WHERE|ORDER) ")


def readable(t):
    words = re.sub(r"%\d*\$?[-+0-9.]*l*[a-z]|\{\d*(?::[^}]*)?\}", " ", t)
    return len(LETTERS.findall(words)) >= 3 and not CODE.search(words)


def sentence(t):
    words = re.sub(r"%\d*\$?[-+0-9.]*l*[a-z]|\{\d*\}", "x", t).strip()
    first = re.sub(r"^[^\w]*", "", words)[:1]
    return readable(t) and " " in words and (first.isupper() or first.isdigit() or t.lstrip()[:1] in "%{") and len(re.findall(r"[A-Za-z]{2,}", words)) > 1


def tidy(t):
    t = re.sub(r"\{\}", "%s", t)
    return re.sub(r"[ \t]+\n", "\n", t).strip(" \t\n")


def nodes(markup):
    """the texts of a piece of a page, and those of its attributes"""
    markup = re.sub(r"<(script|style)\b.*?</\1>", "<>", markup, flags=re.S | re.I)
    for a in re.finditer(r"""\b(?:title|placeholder|aria-label|alt|data-tip)=("[^"]*"|'[^']*')""", markup):
        yield html.unescape(a[1][1:-1])
    for t in re.split(r"<[^<>]*>?", re.sub(r"<!--.*?-->", "<>", markup, flags=re.S)):
        yield html.unescape(re.sub(r"^[^<]*>", "", t))


def web():
    for f in sorted((MOD / "web").rglob("*")):
        if f.suffix not in (".html", ".js"):
            continue
        src = f.read_text("utf-8-sig", errors="replace")
        codes = [src] if f.suffix == ".js" else re.findall(r"<script\b[^>]*>(.*?)</script>", src, re.S)
        if f.suffix == ".html":
            yield from ((t, True) for t in nodes(src))
        for code in codes:
            for text, calls, before in pieces(tokens(code, js=True)):
                if calls and calls[-1] in ("querySelector", "querySelectorAll", "getElementById", "addEventListener", "fetch", "RegExp", "createElement", "require", "log", "warn"):
                    continue
                if "<" in text:
                    yield from ((t, True) for t in nodes(text))
                else:
                    yield text, False


QUIET = re.compile(r"^(?:Log\w*|DetourChecked|DLog|GunFixFault|GunStep|AiEvent|wnsprintfA|FindWindow\w*|WinHttp\w+|critical|ShowMessageBox|MessageBox\w*|TEST_CASE|SUBCASE|QString|Con|Printf|printf|fprintf|snprintf_s|AiLog\w*|Debug\w*|Info|Warn|Error|Fatal|strcmp|_stricmp|strstr|find|rfind|FindFirstFile\w*|fopen\w*|ifstream|ofstream|Exec\w*|ServerCommand|GetProcAddress|GetModuleHandle\w*|OutputDebugString\w*|Say(?:Log)|"
                   r"register_\w+|precache\w*|log_\w+|server_\w+|get_\w*cvar\w*|set_\w*cvar\w*|contain\w*|equal\w*|set_fail_state|find_ent\w*|get_user_info|set_user_info|engfunc|cs_set_\w+model|emit_sound|client_cmd|show_menu_flags|create_entity|is_plugin_loaded|get_\w*file\w*|fgets|str_to_\w+|ExecuteForward|CreateMultiForward|LibraryExists|AddCommand|assert|static_assert|include|Statement|exec|execAndGet|prepare)$")
SHOWN = re.compile(r"^(?:client_print\w*|show_hudmessage|show_dhudmessage|ShowSync\w*|menu_\w+|show_menu|rules|say\w*|hud\w*|announce\w*|tell\w*|notice\w*|title\w*|big\w*|center\w*|prize\w*|Send\w*|Notice\w*|Tell\w*|Say\w*|Hud\w*|Center\w*|Menu\w*|Order\w*)$", re.I)


WORDS = re.compile(r"[A-Z][\w'&.-]+(?: [\w'&$%().,-]+){0,5}")
LISTS = {"roomoptions.cpp", "roomsettings.cpp", "dice.inl", "other_modes.inl"} # every text in them is seen


def colours(found):
    """a menu's line has its colours inside (\\y, \\w, \\r, \\d): each part is a text of its own, as botassist looks for them"""
    for text, calls, before in found:
        parts = [p.strip() for p in re.split(r"\\[ywrdYWRD]", text)]
        for p in parts if len(parts) > 1 else [text]:
            if p:
                yield p, calls, before


def code(files, pawn=False):
    for f in files:
        found = list(colours(pieces(tokens(f.read_text("utf-8-sig", errors="replace"), pawn))))
        for n, (text, calls, before) in enumerate(found):
            if any(QUIET.match(c) for c in calls):
                continue
            if pawn and f.name != "csnz_course.inc" and re.fullmatch(r"[a-z][a-z']*(?: [\w'%.,!-]+)*", text) and len(text) > 3 and (not any(calls) or calls[-1] in ("copy", "rebel")):
                yield text, 2 # ("ahead", "the Terrorists": they go inside another)
            elif WORDS.fullmatch(text) and (f.name in LISTS or n + 1 < len(found) and found[n + 1][1] == calls and before in "{," and sentence(found[n + 1][0])): # a name, and what it is
                yield text, True
            elif sentence(text) or readable(text) and any(SHOWN.match(c) for c in calls) and (re.match(r"\W*[A-Z0-9%]", text) or len(text.split()) > 3):
                yield text, True


NAMES = {"name", "title", "description", "desc", "text", "label", "message", "note", "subtitle", "hint", "category", "group", "goal", "reward", "lore", "story", "display", "npc"}
GOALS = {"Medals.json", "Missions.json", "HardMissions.json", "SteamAchievements.json", "FamilyAchievements.json"} # "Win 50 matches", "Win 100 matches"...


ITEMS = {"BoxContents.json", "RiftExchange.json"} # names of the game's own items, for the most part


def data(items=False):
    if not items:
        yield json.loads((DATA.parent / "ServerConfig.json").read_text("utf-8-sig")).get("WelcomeMessage", ""), True
    def walk(v, key):
        if isinstance(v, dict):
            for k, x in v.items():
                yield from walk(x, k)
        elif isinstance(v, list):
            for x in v:
                yield from walk(x, key)
        elif isinstance(v, str) and (key.lower() in NAMES or key.startswith(("CSO_", "Cstrike_")) or key in ("Type", "Kind", "Tier") and WORDS.fullmatch(v)) and readable(v):
            yield v, True
    kept = {p.name for p in DATA.glob("*.json")} - {"BingoState.json", "BotPresets.json", "ZSRiftState.json", "CustomItems.json", "CustomMaps.json", "NewMaps.json", "RoomDefaults.json", "SavedBots.json", "RedeemCodes.json"}
    for name in sorted(kept):
        if "State" in name or "Identity" in name or (name in ITEMS) != items:
            continue
        try:
            raw = (DATA / name).read_text("utf-8-sig")
        except (ValueError, OSError): # (one of the game's tables)
            continue
        raw = re.sub(r'("(?:[^"\\\n]|\\.)*")|//[^\n]*|/\*.*?\*/', lambda m: m[1] or "", raw, flags=re.S)
        raw = re.sub(r",(\s*[}\]])", r"\1", raw)
        found = list(walk(json.loads(raw), ""))
        if "--files" in sys.argv:
            print("%6d %s" % (len(found), name), file=sys.stderr)
        for text, sure in found:
            yield re.sub(r"\b\d[\d,]*\b", "%s", text) if name in GOALS and re.match(r"[A-Z][a-z]+ (?:\w+ ){0,3}\d", text) else text, sure


# the weapons and characters that come with the mod (botassist/mods): what a weapon's buttons do goes after its name in the chat
def shipped():
    for name in ("nexon_weapons", "revived_characters"):
        raw = (MOD / "tools" / "botassist" / "mods" / name / "mod.json").read_text("utf-8-sig")
        d = json.loads(re.sub(r'("(?:[^"\\\n]|\\.)*")|//[^\n]*', lambda m: m[1] or "", raw))
        for w in d.get("weapons", []):
            if w.get("help"):
                yield "%s: " + w["help"], True
        for c in d.get("characters", []):
            yield c["name"], True
            yield c["description"], True


def launcher():
    for t in json.loads((ROOT / "launcher" / "lang" / "en.json").read_text("utf-8")):
        yield t, True


SECTIONS = [
    ("the server's notices and answers", lambda: code(p for d in sorted(SERVER.iterdir()) if d.is_dir() and d.name not in ("build", "gui", "test", "common", "public", "thirdparty") for p in sorted(d.glob("*.cpp")))),
    ("in a match: orders, notices and the modes' own texts", lambda: code(sorted(p for p in (MOD / "tools" / "botassist").rglob("*.inl") if p.name not in ("ai_debug.inl", "crash_watch.inl", "weapon_test.inl", "missing_letters.inl")) + [MOD / "tools" / "botassist" / "botassist.cpp"])),
    ('the modes of the "Other" section', lambda: code(sorted((MOD / "amxx" / "plugins").glob("*.sma")) + sorted((MOD / "amxx" / "plugins").rglob("*.inc")), True)),
    ("names and descriptions", lambda: itertools.chain(data(), shipped())),
    ("the shop, the room's settings and the other pages", web),
    ("the launcher", launcher),
    ("names of the game's own items, as the shop's pages and the boxes show them", lambda: data(True)),
]


def main():
    show = sys.argv[sys.argv.index("--show") + 1] if "--show" in sys.argv else None
    seen, out = set(), []
    out.append("// What Counter-Strike Nexon: Revived adds to the game, in English. Write the translation of each line between the second quotes:")
    out.append('//     "Redeem a code"\t"Canjear un codigo"')
    out.append("// Leave empty what you don't translate: it stays in English. %s, %d and {0} are what changes (a name, a number): they go in yours too,")
    out.append("// and %1$s, %2$s... put them in another order. \\n is a new line. The names of the game's own texts (CSO_Item_Name_AK47) can be used too.")
    out.append("// The file goes in the Translations folder, beside the launcher; it's chosen with the launcher's language button.")
    for title, texts in SECTIONS:
        lines = []
        for text, sure in texts():
            text = text.replace("\r", "") # (a text's own line ends: botassist and the pages leave them out too)
            text = re.sub(r"\s+", " ", text) if title.startswith("the shop") else text
            text = tidy(text)
            if title.startswith("the shop"):
                text = text.strip("\u00b7\u2022\u2013\u2014|+*\u00d7\u2190\u2192\u25be\u2715 ")
            if sure != 2 and not readable(text) or len(text) > 900 or not (sure or sentence(text) or not title.startswith("the shop") or re.match(r"[A-Z][a-z]+(?: \w+)*[.!?:]?$", text)):
                continue
            key = text.lower()
            if key in seen or re.fullmatch(r"(?:%\w|\W)*", text):
                continue
            seen.add(key)
            lines.append(text)
        if show and show in title:
            print("\n".join(l.replace("\n", "\\n") for l in lines))
        print("%5d  %s" % (len(lines), title), file=sys.stderr)
        out += ["", "// ---- " + title]
        for t in lines:
            out.append('"%s"\t""' % t.replace("\\", "\\\\").replace('"', '\\"').replace("\n", "\\n").replace("\t", "\\t"))
    OUT.parent.mkdir(exist_ok=True)
    OUT.write_text("\r\n".join(out) + "\r\n", "utf-8-sig", newline="")
    print(len(seen), "texts,", OUT.stat().st_size, "bytes", file=sys.stderr)


if __name__ == "__main__":
    main()
