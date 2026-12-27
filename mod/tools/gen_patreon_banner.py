"""The lobby banner's Patreon page (botassist/patreon_banner.inl) from Yuri's picture: the pictures the game shows,
32-bit .tga of exactly the size they're drawn at.

    python gen_patreon_banner.py [picture.png/webp]     (default: botassist/banner/patreon.png)
"""
import struct
import sys
from pathlib import Path

from PIL import Image, ImageDraw

HERE = Path(__file__).resolve().parent / "botassist" / "banner"


def tga(im, path):
    im = im.convert("RGBA")
    r, g, b, a = im.split()
    raw = Image.merge("RGBA", (b, g, r, a)).transpose(Image.FLIP_TOP_BOTTOM).tobytes()
    path.write_bytes(struct.pack("<BBBHHBHHHHBB", 0, 0, 2, 0, 0, 0, 0, 0, im.width, im.height, 32, 8) + raw)


src = Image.open(sys.argv[1] if len(sys.argv) > 1 else HERE / "patreon.png").convert("RGBA")
src = src.crop(src.getbbox())
W, H = src.size
page = Image.new("RGBA", (188, 231))
page.alpha_composite(src.resize((188, round(188 * H / W)), Image.LANCZOS), (0, 4))
# its address again, large enough to read at this size
bar = src.crop((round(W * .0293), round(H * .7015), round(W * .5115), round(H * .8555)))
mask = Image.new("L", bar.size, 0)
ImageDraw.Draw(mask).rounded_rectangle((0, 0, bar.width - 1, bar.height - 1), 24, fill=255)
bar.putalpha(mask)
page.alpha_composite(bar.resize((188, round(188 * bar.height / bar.width)), Image.LANCZOS), (0, 176))
tga(page, HERE / "csnzr_patreon.tga")
# the strip that turns the page: < o o >
for n in (0, 1):
    k = 4
    im = Image.new("RGBA", (188 * k, 22 * k))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle((0, 0, 188 * k - 1, 22 * k - 1), 5 * k, fill=(0, 0, 0, 170))
    for x, s in ((14, -1), (174, 1)):
        d.line([((x - 3 * s) * k, 5 * k), ((x + 3 * s) * k, 11 * k), ((x - 3 * s) * k, 17 * k)], fill=(255, 255, 255, 255), width=3 * k, joint="curve")
    for i, x in enumerate((86, 102)):
        r = 4 if i == n else 3
        d.ellipse(((x - r) * k, (11 - r) * k, (x + r) * k, (11 + r) * k), fill=(255, 40, 20, 255) if i == n else (170, 170, 170, 255))
    tga(im.resize((188, 22), Image.LANCZOS), HERE / f"csnzr_page{n + 1}.tga")
