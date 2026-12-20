"""guide.html from MAPPING.md, the map making guide the launcher opens (Map Editor > Guide). It reads only the Markdown that guide uses.
Usage: python gen_guide.py
"""
import html
import os
import re

HERE = os.path.dirname(os.path.abspath(__file__))
STYLE = """
:root{color-scheme:dark}*{box-sizing:border-box}
body{margin:0;background:#0f1517;color:#d5dedd;font:16px/1.6 "Segoe UI",system-ui,sans-serif}
.page{display:grid;grid-template-columns:270px minmax(0,820px);gap:48px;max-width:1200px;margin:0 auto;padding:32px 24px 96px}
nav{position:sticky;top:24px;align-self:start;max-height:calc(100vh - 48px);overflow:auto;font-size:14px}
nav a{display:block;color:#9fb0ae;text-decoration:none;padding:3px 0}nav a:hover{color:#5fd3c4}nav .h3{padding-left:16px;font-size:13px}
h1{font-size:32px;line-height:1.2;margin:0 0 16px;color:#fff}h2{margin:48px 0 12px;font-size:23px;color:#5fd3c4}h3{margin:32px 0 8px;font-size:18px;color:#fff}
a{color:#5fd3c4}code{font:14px/1.5 Consolas,monospace;background:#1b2528;padding:1px 5px;border-radius:3px;overflow-wrap:anywhere}
pre{background:#1b2528;padding:14px 16px;overflow:auto;border-radius:4px}pre code{background:none;padding:0;overflow-wrap:normal}
.wide{overflow-x:auto;margin:16px 0}table{border-collapse:collapse;width:100%;font-size:15px}th,td{text-align:left;vertical-align:top;padding:8px 12px 8px 0;border-bottom:1px solid #26343a}th{color:#9fb0ae;font-weight:600}
li{margin:6px 0}
@media(max-width:900px){.page{display:block}nav{position:static;max-height:none;margin-bottom:32px}}
"""


def inline(t):
    t = html.escape(html.unescape(t), quote=False)
    kept = []
    t = re.sub(r"`([^`]+)`", lambda m: kept.append("<code>%s</code>" % m.group(1)) or "\0%d\0" % (len(kept) - 1), t)
    t = re.sub(r"\*\*(.+?)\*\*", r"<strong>\1</strong>", t)
    return re.sub("\0(\\d+)\0", lambda m: kept[int(m.group(1))], t)


def convert(text):
    out, toc, lines, i = [], [], text.split("\n"), 0
    while i < len(lines):
        l = lines[i]
        if l.startswith("```"):
            j = next(k for k in range(i + 1, len(lines)) if lines[k].startswith("```"))
            out.append("<pre><code>%s</code></pre>" % html.escape("\n".join(lines[i + 1:j]), quote=False))
            i = j + 1
        elif re.match(r"#{1,3} ", l):
            n, title = len(l) - len(l.lstrip("#")), inline(l.lstrip("# "))
            mark = "s%d" % len(toc)
            if n > 1:
                toc.append('<a class="h%d" href="#%s">%s</a>' % (n, mark, title))
            out.append('<h%d id="%s">%s</h%d>' % (n, mark if n > 1 else "top", title, n))
            i += 1
        elif l.startswith("|"):
            rows = []
            while i < len(lines) and lines[i].startswith("|"):
                rows.append([inline(c.strip()) for c in lines[i].strip("|").split("|")])
                i += 1
            assert len({len(r) for r in rows}) == 1, rows[0]
            out.append('<div class="wide"><table><tr>%s</tr>%s</table></div>' % ("".join("<th>%s</th>" % c for c in rows[0]),
                       "".join("<tr>%s</tr>" % "".join("<td>%s</td>" % c for c in r) for r in rows[2:])))
        elif re.match(r"(- |\d+\. )", l):
            tag, start = ("ul", "") if l[0] == "-" else ("ol", ' start="%d"' % int(l.split(".")[0]))
            items = []
            while i < len(lines) and re.match(r"(- |\d+\. )", lines[i]):
                items.append("<li>%s</li>" % inline(re.sub(r"^(- |\d+\. )", "", lines[i])))
                i += 1
            out.append("<%s%s>%s</%s>" % (tag, start, "".join(items), tag))
        elif l.strip():
            out.append("<p>%s</p>" % inline(l))
            i += 1
        else:
            i += 1
    return "\n".join(out), "\n".join(toc)


if __name__ == "__main__":
    body, toc = convert(open(os.path.join(HERE, "MAPPING.md"), encoding="utf-8").read())
    page = '<!DOCTYPE html>\n<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">\n<title>Making maps - Counter-Strike Nexon: Revived</title>\n<style>%s</style></head>\n<body><div class="page"><nav>%s</nav><main>%s</main></div></body></html>\n' % (STYLE, toc, body)
    with open(os.path.join(HERE, "guide.html"), "w", encoding="utf-8", newline="\n") as f:
        f.write(page)
    print(len(page), "bytes")
