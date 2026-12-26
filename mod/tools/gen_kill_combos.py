"""The pictures of the example mod "Kill Combos" (tools/botassist/mods/_Kill Combos): two Half-Life sprites drawn as light, so the plugin
gives them any colour, and the mod's picture for the launcher. Needs Pillow and the font Impact, that Windows brings.

python mod/tools/gen_kill_combos.py
"""
import os, struct
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
MOD = os.path.join(HERE, "botassist", "mods", "_Kill Combos")
W, H, BIG = 256, 64, 4


def font(size):
    return ImageFont.truetype(os.path.join(os.environ["WINDIR"], "Fonts", "impact.ttf"), size)


def slanted(im, by=0.18):
    return im.transform(im.size, Image.AFFINE, (1, by, -by * im.size[1] / 2, 0, 1, 0), Image.BICUBIC)


def line(big, small, side=0):
    """white on black: a big number and a smaller word next to it"""
    im = Image.new("L", (W * BIG, H * BIG))
    d = ImageDraw.Draw(im)
    a, b = font(58 * BIG), font(40 * BIG)
    wa = d.textlength(big, font=a) if big else 0
    wb = d.textlength(small, font=b)
    gap = 8 * BIG if big else 0
    x = (W * BIG - wa - gap - wb - side) / 2 + side
    base = H * BIG * 0.86
    if big:
        d.text((x, base), big, font=a, fill=255, anchor="ls")
    d.text((x + wa + gap, base - 2 * BIG), small, font=b, fill=225, anchor="ls")
    return im, x


def finished(im):
    """brighter above, with a soft light around"""
    im = slanted(im).resize((W, H), Image.LANCZOS)
    shade = Image.linear_gradient("L").resize((W, H)).point(lambda v: 255 - v // 3)
    ink = ImageChops.multiply(im, shade)
    glow = im.filter(ImageFilter.GaussianBlur(5)).point(lambda v: min(255, v * 6 // 10))
    return ImageChops.lighter(ink, glow)


def symbol(d, what, x, y, s):
    if what == "head":  # a sight
        d.ellipse((x - s, y - s, x + s, y + s), outline=255, width=s // 6)
        for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            d.line((x + dx * s * 0.45, y + dy * s * 0.45, x + dx * s * 1.3, y + dy * s * 1.3), fill=255, width=s // 6)
        d.ellipse((x - s // 7, y - s // 7, x + s // 7, y + s // 7), fill=255)
    elif what == "knife":
        d.polygon([(x - s * 1.2, y + s * 0.5), (x + s * 0.3, y - s * 1.0), (x + s * 0.75, y - s * 0.55), (x - s * 0.55, y + s * 0.75)], fill=255)
        d.line((x + s * 0.2, y - s * 1.25, x + s * 1.0, y - s * 0.45), fill=255, width=s // 6)
        d.line((x + s * 0.6, y - s * 0.8, x + s * 1.2, y - s * 1.4), fill=255, width=s // 3)
    else:  # a grenade
        d.ellipse((x - s * 0.8, y - s * 0.6, x + s * 0.8, y + s * 1.1), fill=255)
        d.rectangle((x - s * 0.3, y - s * 1.05, x + s * 0.3, y - s * 0.5), fill=255)
        d.line((x + s * 0.2, y - s * 1.0, x + s * 1.0, y - s * 0.3), fill=255, width=s // 5)


def sprite(path, frames):
    out = [b"IDSP", struct.pack("<iiifiiifi", 2, 2, 1, (W * W + H * H) ** 0.5 / 2, W, H, len(frames), 0.0, 0), struct.pack("<h", 256)]
    out.append(bytes(v for i in range(256) for v in (i, i, i)))
    for f in frames:
        out.append(struct.pack("<iiiii", 0, -W // 2, H // 2, W, H) + f.tobytes())
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(b"".join(out))
    print(os.path.relpath(path, HERE), os.path.getsize(path))


# (the first one, a kill on its own, says KILL!)
combos = [finished(line(str(n) + ("+" if n == 20 else "") if n > 1 else "", "COMBO!" if n > 1 else "KILL!")[0]) for n in range(1, 21)]
kinds = []
for what, word in (("head", "HEADSHOT"), ("knife", "KNIFE"), ("grenade", "GRENADE")):
    im, x = line("", word, 52 * BIG)
    symbol(ImageDraw.Draw(im), what, x - 30 * BIG, H * BIG // 2, 17 * BIG)
    kinds.append(finished(im))
folder = os.path.join(MOD, "sprites", "mods", "killcombos")
sprite(os.path.join(folder, "combo.spr"), combos)
sprite(os.path.join(folder, "kind.spr"), kinds)

# the mod's picture
icon = Image.new("RGB", (256, 256), (24, 18, 26))
for y, im, colour in ((58, combos[2], (255, 200, 60)), (134, kinds[0], (255, 255, 255))):
    layer = Image.new("L", (256, 256))
    layer.paste(im, (0, y))
    icon = ImageChops.add(icon, Image.merge("RGB", [layer.point(lambda v, c=c: v * c // 255) for c in colour]))
icon.save(os.path.join(MOD, "icon.png"), optimize=True)
