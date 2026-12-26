"""Where in the game's archives the files are that a match needs at the first sight of something: a character with its animations, the
model a weapon has in a player's hands, a bomb's explosion, what nearly every match shows ("match"). botassist (first_sight.inl) reads those bytes into Windows' memory before the
game asks for them, so a frame doesn't wait for the disk.

    python -X utf8 mod/tools/gen_disk_map.py [<the game's folder>]   ->   mod/tools/botassist/botassist_disk_map.txt

Only numbers: "a <archive> <its size>" (another size: another archive, its lines aren't used), then "<what> <archive's number> <offset>
<length> [<archive's number> <offset> <length>...]".
"""
import collections, os, re, sys

import nar_index

GAME = sys.argv[1] if len(sys.argv) > 1 else r'D:\SteamLibrary\steamapps\common\CSNZ'
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'botassist', 'botassist_disk_map.txt')
ARCHIVES = ['valve.nar', 'cstrike.nar', 'dstrike.nar', 'estrike.nar', 'fstrike.nar', 'newcso.nar']  # the later one wins, but for newcso
EXPLOSION = ['sprites/fexplo.spr', 'sprites/fexplo1.spr', 'sprites/eexplo.spr', 'sprites/zerogxplode.spr', 'sprites/wxplo1.spr', 'sprites/steam1.spr']
# what nearly every match shows sooner or later, in the middle of a frame: the kills' and rounds' notices, the weapons' pictures in the
# HUD, the weapons on the ground, shells and gibs, and what players appear with in their hands
MATCH = re.compile(r'resource/(pvp2nd|announceribbon|combatinfo|helperhud)/.*\.tga$|sprites/640hud\d*\.spr$|gfx/career/[^/]*\.tga$|resource/ui/tutortextwindow\.res$|sprites/(wall_puff|richo|blood|bloodspray)\d*\.spr$|'
                   r'models/(rshell|pshell|shotgunshell|hgibs|metalgibs|woodgibs|glassgibs|computergibs)\.mdl$|'
                   r'models/w_(thighpack|backpack|c4|hegrenade|flashbang|smokegrenade|usp|glock18|deagle|ak47|m4a1|awp|mp5|famas|galil|m3|xm1014|p90)\.mdl$|'
                   r'models/p_(usp|glock18|knife|c4|hegrenade)\d*\.(mdl|seq)$')
GAP = 64 * 1024  # two pieces nearer than this are read as one


def index(path):
    """name -> (offset, length) of an archive's files"""
    return {re.sub(r'^/?[^/]+/', '', name.lower(), count=1): (offset, packed) for name, _, offset, packed, _ in nar_index.read_dir(path)}


def group(name):
    m = re.match(r'models/player/([^/]+)/\1(t|\d+)?\.(mdl|seq)$', name)
    if m:
        return 'c:' + m[1]
    m = re.match(r'models/(p_[^/]+?)\.mdl$', name) or re.match(r'models/(p_[^/]+?)\d+\.seq$', name)
    if m:
        return m[1]
    return 'explosion' if name in EXPLOSION else ''


def main():
    lines, groups, seen = [], collections.defaultdict(list), {}
    for number, archive in enumerate(ARCHIVES):
        path = os.path.join(GAME, 'Data', archive)
        lines.append('a %s %d' % (archive, os.path.getsize(path)))
        for name, (offset, length) in index(path).items():
            if (group(name) or MATCH.match(name)) and length and not (archive == 'newcso.nar' and name in seen):
                seen[name] = (number, offset, length)
    names = {n[7:-4] for n in seen if n.startswith('models/p_') and n.endswith('.mdl')}
    for name, place in seen.items():
        what = group(name)
        m = re.match(r'models/(p_[^/]+)\.seq$', name)
        if m and what not in names:  # ("p_x1.seq" of "p_x"; and of "p_x1", when that's a model's name)
            what = next((m[1][:k] for k in range(len(m[1]) - 1, 2, -1) if m[1][:k] in names), '')
        if what:
            groups[what].append(place)
        if MATCH.match(name):
            groups['match'].append(place)
    total = 0
    for what in sorted(groups):
        pieces = []
        for number, offset, length in sorted(groups[what]):
            if pieces and pieces[-1][0] == number and offset <= pieces[-1][1] + pieces[-1][2] + GAP:
                pieces[-1][2] = max(pieces[-1][2], offset + length - pieces[-1][1])
            else:
                pieces.append([number, offset, length])
        total += sum(p[2] for p in pieces)
        lines.append(what + ''.join(' %d %d %d' % tuple(p) for p in pieces))
    with open(OUT, 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(lines) + '\n')
    c = [g for g in groups if g.startswith('c:')]
    print('match: %d files, %d pieces, %.1f MB' % (len(groups['match']), len(lines[1 + len(ARCHIVES) - 1 + sorted(groups).index('match')].split()) // 3, sum(x[2] for x in groups['match']) / 1e6))
    print('%d characters, %d weapons in hand, %.0f MB in all, %d bytes of table' % (len(c), len(groups) - len(c) - 2, total / 1e6, os.path.getsize(OUT)))


if __name__ == '__main__':
    main()
