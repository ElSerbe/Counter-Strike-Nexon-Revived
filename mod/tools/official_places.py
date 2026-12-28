"""Puts what was adjusted by hand in the launcher (Mods > Official Expansion > Adjust its accessories..., official-places.json) in the
expansion's own mod.json: python official_places.py <official-places.json>. Everything else in it, comments too, stays."""
import json
import pathlib
import re
import sys

MOD = pathlib.Path(__file__).parent / "botassist" / "mods" / "revived_characters" / "mod.json"


def main():
    places = json.loads(pathlib.Path(sys.argv[1]).read_text(encoding="utf-8-sig"))
    text = MOD.read_bytes().decode("utf-8")
    nl = "\r\n" if "\r\n" in text else "\n"
    for who, where in places.items():
        at = re.search(r'\{ "id": "%s",' % re.escape(who), text)
        if not at:
            sys.exit("no character called " + who)
        end = text.find('{ "id": "', at.end())
        end = len(text) if end < 0 else end
        one = re.sub(r'\r?\n *"places": \{.*\},(?=\r?\n)', "", text[at.start():end])
        if where:
            line = one.index(nl)
            one = one[:line] + nl + '      "places": ' + json.dumps(where) + "," + one[line:]
        text = text[:at.start()] + one + text[end:]
    data = json.loads(re.sub(r'("(?:[^"\\\n]|\\.)*")|//[^\n]*', lambda m: m[1] or "", text))
    for c in data["characters"]:
        assert c.get("places", {}) == places.get(c["id"], c.get("places", {})), c["id"]
    MOD.write_bytes(text.encode("utf-8"))
    print("places of", sum(1 for w in places.values() if w), "characters in", MOD)


if __name__ == "__main__":
    main()
