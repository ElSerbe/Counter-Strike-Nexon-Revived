"""The project's music kits (Data/MusicKits.json): their rows in Item.csv, names and texts, and their pictures.

A kit is an item with its own number, turned on and off with its Use button (src/manager/musickits.cpp); its songs are the
game's own, by the name they have in the game's Bin (botassist's music_kit.inl plays them). Run it after changing MusicKits.json:
    python mod/tools/gen_music_kits.py [<the game's Bin, to check that the songs are there>]
"""
import json
import math
import os
import re
import sys

from PIL import Image, ImageDraw, ImageFilter

MOD = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DATA = os.path.join(MOD, "server", "CSNZ_Server", "bin", "Data")
PICTURES = os.path.join(MOD, "web", "shop", "kits")
MOMENTS = ("start", "win", "lose", "draw", "mvp", "bomb", "defused", "death", "lobby")


def kits():
    text = open(os.path.join(DATA, "MusicKits.json"), encoding="utf-8").read()
    return json.loads(re.sub(r'("(?:[^"\\\n]|\\.)*")|//[^\n]*', lambda m: m[1] or "", text))["kits"]


def rows(all_kits):
    path = os.path.join(DATA, "Item.csv")
    table = open(path, encoding="latin1", newline="").read()
    ours = {str(k["item"]) for k in all_kits}
    lines = [l for l in table.split("\r\n") if l and not (l.split(",")[0] in ours or ",MusicKit," in l)]
    like = next(l for l in lines if l.startswith("8435,")).split(",")  # an item with a Use button that turns it on and off
    for k in all_kits:
        row = list(like)
        row[0], row[1], row[2], row[3] = str(k["item"]), res(k), res(k), "MusicKit"
        row[38] = row[39] = row[40] = row[41] = "0"  # nothing for taking it apart
        lines.append(",".join(row))
    open(path, "w", encoding="latin1", newline="").write("\r\n".join(lines) + "\r\n")


def res(k):
    return "musickit%d" % k["item"]


def texts(all_kits):
    path = os.path.join(DATA, "ItemNames.json")
    names = json.load(open(path, encoding="utf-8"))
    names = {i: n for i, n in names.items() if i not in {str(k["item"]) for k in all_kits}}
    names.update({str(k["item"]): "Music Kit | " + k["name"] for k in all_kits})
    body = ",\r\n".join(" %s: %s" % (json.dumps(i), json.dumps(names[i], ensure_ascii=False)) for i in sorted(names))
    open(path, "w", encoding="utf-8", newline="").write("{\r\n" + body + "\r\n}")


def picture(name, one, two):
    """A record coming out of its sleeve, in the kit's two colours, and a few bars of sound."""
    s = 4
    im = Image.new("RGBA", (235 * s, 81 * s), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    a, b = (tuple(int(c[i:i + 2], 16) for i in (1, 3, 5)) for c in (one, two))
    cx, cy, r = 128 * s, 40 * s, 35 * s
    d.ellipse((cx - r, cy - r, cx + r, cy + r), fill=(18, 19, 23, 255), outline=(70, 73, 82, 255), width=s)
    for k in range(14, 34, 3):
        d.ellipse((cx - k * s, cy - k * s, cx + k * s, cy + k * s), outline=(44, 46, 54, 255), width=s // 2)
    for at in (-35, 145):  # the light on it
        d.pieslice((cx - r + s, cy - r + s, cx + r - s, cy + r - s), at - 9, at + 9, fill=(92, 96, 108, 70))
    d.ellipse((cx - 11 * s, cy - 11 * s, cx + 11 * s, cy + 11 * s), fill=a + (255,))
    d.ellipse((cx - 2 * s, cy - 2 * s, cx + 2 * s, cy + 2 * s), fill=(12, 12, 14, 255))
    x0, y0, side = 52 * s, 4 * s, 73 * s  # the sleeve
    sleeve = Image.new("RGBA", (side, side))
    px = sleeve.load()
    for y in range(side):
        for x in range(side):
            t = (x + y) / (2 * side)
            px[x, y] = tuple(int(a[i] * (1 - t) * 0.85 + b[i] * t * 0.55) for i in range(3)) + (255,)
    q = ImageDraw.Draw(sleeve)
    seed = sum(ord(c) * (i + 3) for i, c in enumerate(name))
    for i in range(9):  # its own bars
        h = (0.18 + 0.5 * abs(math.sin(seed * 0.37 + i * 1.7)) * (1 - abs(i - 4) / 7)) * side
        x = side * (0.14 + 0.083 * i)
        q.rounded_rectangle((x, side * 0.5 - h / 2, x + side * 0.045, side * 0.5 + h / 2), radius=s, fill=(255, 255, 255, 225))
    q.rectangle((0, 0, side - 1, side - 1), outline=tuple(min(255, c + 70) for c in a) + (255,), width=s)
    shadow = Image.new("RGBA", im.size)
    ImageDraw.Draw(shadow).rectangle((x0 + 2 * s, y0 + 2 * s, x0 + side + 3 * s, y0 + side + s), fill=(0, 0, 0, 150))
    im = Image.alpha_composite(im, shadow.filter(ImageFilter.GaussianBlur(2 * s)))
    im.paste(sleeve, (x0, y0))
    return im.resize((235, 81), Image.LANCZOS)


def main():
    all_kits = kits()
    for k in all_kits:
        assert set(k["music"]) <= set(MOMENTS), k["name"]
    if len(sys.argv) > 1:
        there = {f.lower() for f in os.listdir(sys.argv[1])}
        for k in all_kits:
            for songs in k["music"].values():
                for song in songs:
                    if song.lower() + ".mp3" not in there:
                        print("%s: the game has no %s.mp3" % (k["name"], song))
    rows(all_kits)
    texts(all_kits)
    os.makedirs(PICTURES, exist_ok=True)
    for k in all_kits:
        picture(k["name"], *k["colors"]).save(os.path.join(PICTURES, "%d.png" % k["item"]))
    picture("mod", "#4fd1a5", "#1d4d7a").save(os.path.join(PICTURES, "mod.png"))  # a mod's without a picture
    print(len(all_kits), "kits")


if __name__ == "__main__":
    main()
