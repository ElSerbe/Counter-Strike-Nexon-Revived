"""The game's own Season Pass, all its 25 seasons -> mod/server/CSNZ_Server/bin/Data/SeasonPass.json

Nexon's server sent the running season's table with the login (Metadata_Unk20.bin, season 25: 100 ranks of 50 badges, a free reward and
one of the pass in each). The older seasons' tables are lost, but not what they gave: every season's weapons, characters, costumes, sprays,
paint, nameplate, font and medals are still among the game's items (y<year>s<n>...). So season 25 is the real one, and the other 24 are
its table with each season's own things in the places of season 25's.

What does nothing here is given as something that does: the Expedition's items and the one-day weapon passes as decoders.

usage: python -X utf8 mod/tools/gen_season_pass.py [--show N]
"""
import csv, json, os, re, struct, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DATA = os.path.join(ROOT, 'server', 'CSNZ_Server', 'bin', 'Data')
SEASONS = ['19s1', 'y19s2', 'y19s3', 'y19s4', 'y20s1', 'y20s2', 'y20s3', 'y21s1', 'y21s2', 'y21s3', 'y21s4', 'y22s1', 'y22s2', 'y22s3', 'y23s1',
           'y23s2', 'y23s3', 'y24s1', 'y24s2', 'y24s3', 'y25s1', 'y25s2', 'y25s3', 'y25s4', 'y26s1']
# (their names or their descriptions say the season they're of)
PAINTS = {6: ['weaponpaintiron', 'weaponpaintwood'], 7: ['weaponpaintneon', 'weaponpaintpsychedelic'], 8: ['weaponpaintflake', 'weaponpaintcracked'],
          9: ['weaponpaintdknight', 'weaponpainthighelf'], 10: ['weaponpaintclock', 'weaponpaintcopper'], 11: ['weaponpainttyranno', 'weaponpainttricera'],
          12: ['weaponpaintpark'], 13: ['weaponpaintlunar'], 14: ['weaponpaintlizard'], 15: ['weaponpaintcyborg'], 16: ['weaponpainttrump'],
          17: ['weaponpaintegypt1', 'weaponpaintegypt2'], 18: ['weaponpaintranger'], 19: ['weaponpaintviking'], 20: ['weaponpaintneo'],
          21: ['weaponpaintcookie'], 22: ['weaponpaintdark'], 23: ['weaponpaintbamboo'], 24: ['weaponpainttidal'], 25: ['weaponpaintkronos']}
PLATES = {12: 'lobbybg042', 13: 'lobbybg044', 14: 'lobbybg065', 15: 'lobbybg073', 16: 'lobbybg077', 17: 'lobbybg123', 18: 'lobbybg127', 19: 'lobbybg145', 20: 'lobbybg152', 21: 'lobbybg186', 22: 'lobbybg192',
          23: 'lobbybg209', 24: 'lobbybg215', 25: 'lobbybg222'}
FONTS = {12: 9, 13: 10, 14: 11, 15: 14, 16: 15, 17: 16, 18: 18, 19: 20, 20: 22, 21: 24, 22: 27, 23: 28, 24: 37, 25: 39}
DECODER, CODE_B, RARE, ADVANCED, UNIQUE, PAINT, SUPREME, TRANSCENDENCE = 165, 533, 8310, 173, 8308, 9084, 806, 8292
IN_PLACE = {2592: TRANSCENDENCE, 2595: SUPREME}  # the one-day passes (every transcendence / epic weapon for a day)
EXPEDITION = (8324, 8576, 8658)
FILL = [DECODER, CODE_B, RARE, DECODER, ADVANCED, CODE_B, UNIQUE, RARE]


def template():
    b, at = open(os.path.join(DATA, 'Metadata_Unk20.bin'), 'rb').read(), [1]

    def r(f):
        v = struct.unpack_from('<' + f, b, at[0])[0]
        at[0] += struct.calcsize('<' + f)
        return v

    def text():
        end = b.index(b'\0', at[0])
        v = b[at[0]:end].decode('latin1')
        at[0] = end + 1
        return v

    def reward():
        item, count, days, _, _ = r('H'), r('H'), r('H'), r('H'), r('I')
        for _ in range(2):
            for _ in range(r('B')):
                r('H')
        return [item, count, days]

    season, n = r('H'), r('H')
    text(), text()
    [r(f) for f in 'IIIIHII']
    ranks = []
    for _ in range(n):
        _, badges = r('H'), r('H')
        ranks.append((badges, [reward() for _ in range(r('H'))], [reward() for _ in range(r('H'))]))
    assert season == 25 and at[0] == len(b)
    return ranks


def items():
    by_name, names = {}, {}
    for row in csv.reader(open(os.path.join(DATA, 'Item.csv'), encoding='utf-8-sig', errors='replace')):
        if row and row[0].isdigit():
            by_name.setdefault(row[1].lower(), (int(row[0]), int(row[4] or 0), int(row[47] or 0), row[1]))
            names[int(row[0])] = row[1]
    return by_name, names


def own_items(by_name, season):
    """what the season had of its own: weapons (the lowest grade first), characters, zombies' costumes, costumes, sprays"""
    kinds = {k: [] for k in ('weapon', 'character', 'zombie', 'costume', 'spray')}
    for name, (item, category, grade, _) in sorted(by_name.items(), key=lambda q: q[1][0]):
        if not re.match(SEASONS[season - 1] + '[a-z0-9]', name) or name.endswith('partsbox'):
            continue
        rest = name[len(SEASONS[season - 1]):]
        if category in (1, 2, 3, 4, 5, 6, 11):
            kinds['weapon'].append((grade, item))
        elif category == 7:
            kinds['character'].append(item)
        elif category == 12 and rest != 'gift_pet':
            kinds['zombie' if grade else 'costume'].append(item)
        elif rest.startswith('spray'):
            kinds['spray'].append(item)
    kinds['weapon'] = [item for _, item in sorted(kinds['weapon'])]
    return kinds


def build(season, ranks, by_name):
    if season == 25:
        own = None
    else:
        own = own_items(by_name, season)
    s25 = own_items(by_name, 25)
    find = lambda name: by_name[name.lower()][0]
    swap = {find('seasontitle25start'): find('seasontitle%dstart' % season), find('seasontitle25end'): find('seasontitle%dend' % season)}
    paint25 = find('weaponpaintkronos')
    paints = [find(p) for p in PAINTS.get(season, [])]
    extras_pass, extras = [], []
    if own:
        weapons = own['weapon'][-4:]  # the four best in the places of season 25's four, the best at rank 100
        for old, new in zip(s25['weapon'], [None] * (4 - len(weapons)) + weapons):
            swap[old] = new
        extras_pass += own['weapon'][:-4] + own['character']
        swap[s25['zombie'][0]] = own['zombie'][0] if own['zombie'] else None
        extras_pass += own['zombie'][1:]
        for kind in ('costume', 'spray'):
            for i, old in enumerate(s25[kind]):
                swap[old] = own[kind][i] if i < len(own[kind]) else None
            extras += own[kind][len(s25[kind]):]
        swap[find('lobbybg222')] = find(PLATES[season]) if season in PLATES else None
        swap[find('floatingdamageskin39')] = find('floatingdamageskin%02d' % FONTS[season]) if season in FONTS else None

    # the places left for the rest: the paint is there ten times, and the Expedition's items do nothing here
    free_places, pass_places, seen_paint = [], [], 0
    out = []
    for badges, free, paid in ranks:
        row = []
        for side, rewards in enumerate((free, paid)):
            new = []
            for item, count, days in rewards:
                if item == paint25:
                    if paints and (seen_paint < 3 or season == 25):
                        new.append([paints[seen_paint % len(paints)], count, days])
                    else:
                        new.append([None, PAINT, 0])
                        (pass_places if side else free_places).append(new[-1])
                    seen_paint += 1
                elif item in EXPEDITION:
                    new.append([None, 0, 0])
                    (pass_places if side else free_places).append(new[-1])
                elif item in IN_PLACE:
                    new.append([IN_PLACE[item], 1, 0])
                elif item in swap:
                    if swap[item]:
                        new.append([swap[item], count, days])
                    elif item != find('lobbybg222'):
                        new.append([None, 0, 0])  # (a weapon this season didn't have: a decoder)
                else:
                    new.append([item, count, days])
            row.append(new)
        out.append(row)
    for wanted, places in ((extras_pass, pass_places), (extras, free_places + pass_places)):
        left = [p for p in places if p[0] is None]
        assert len(left) >= len(wanted), 'season %d: %d places for %d' % (season, len(left), len(wanted))
        for i, item in enumerate(wanted):  # (spread over the ranks)
            left[(2 * i + 1) * len(left) // (2 * len(wanted))][:] = [item, 1, 0]
    n = 0
    for row in out:
        for side in row:
            for reward in side:
                if reward[0] is None:
                    if reward[1] == PAINT:
                        reward[:] = [PAINT, 1, 0]
                    else:
                        reward[:] = [FILL[n % len(FILL)], 1, 0]
                        n += 1
    return out


def main():
    ranks, (by_name, names) = template(), items()
    seasons = {n: build(n, ranks, by_name) for n in range(1, 26)}
    # the last rank's coupon was for the next pass, which everybody has now: five decoders instead
    coupon = by_name['seasonpasscoupon'][0]
    seasons = {n: [[[[165, 5, 0] if r[0] == coupon else r for r in side] for side in row] for row in rows] for n, rows in seasons.items()}
    for n, rows in seasons.items():
        for item in (r[0] for row in rows for side in row for r in side):
            assert item in names, (n, item)
        own = {i for k in own_items(by_name, n).values() for i in k}
        given = {r[0] for row in rows for side in row for r in side}
        assert own <= given, (n, own - given)
    if '--show' in sys.argv:
        n = int(sys.argv[sys.argv.index('--show') + 1])
        for i, row in enumerate(seasons[n]):
            print(i + 1, *[' + '.join('%s x%d%s' % (names[r[0]], r[1], ' %dd' % r[2] if r[2] else '') for r in side) or '-' for side in row], sep=' | ')
        return
    lines = ['{',
             '\t// The game\'s own Season Pass (the panel at the bottom right of the lobby, the first icon under it): manager/seasonpass.cpp.',
             '\t// Made by mod/tools/gen_season_pass.py: season 25 is the one Nexon\'s server sent, the others are its table with what each',
             '\t// season had of its own. A season each month, from "First" in the month "Start"; after the last one, the first again.',
             '\t// Badges: for each order done (Warbonds.json Orders). Prices in medals; the bundle is the pass and "BundleRanks" ranks.',
             '\t// BadgesPerRank: 99 ranks are some 27 days with all the daily and weekly orders done (it can be done in February too).',
             '\t// PassForAll: everybody has the season pass of every season; false: it\'s bought.',
             '\t// Ranks: what each rank gives, [the free pass\'s], [the season pass\'s], and each thing [item, how many, days (0: for good)].',
             '\t"Version": 1,', '\t"Enabled": true,', '\t"Start": "2027-01",', '\t"First": 1,', '\t"BadgesPerRank": 160,',
             '\t"PassForAll": true,',
             '\t"Badges": { "Daily": 20, "Weekly": 40, "Challenge": 25 },',
             '\t"Prices": { "Rank": 130, "Pass": 150, "Bundle": 1400, "BundleRanks": 15, "CouponDiscount": 20 },',
             '\t"Seasons": {']
    for n, rows in seasons.items():
        lines.append('\t\t"%d": [' % n)
        lines += ['\t\t\t' + json.dumps(row, separators=(',', ':')) + (',' if i + 1 < len(rows) else '') for i, row in enumerate(rows)]
        lines.append('\t\t]' + (',' if n < 25 else ''))
    lines += ['\t}', '}']
    path = os.path.join(DATA, 'SeasonPass.json')
    open(path, 'w', encoding='utf-8', newline='\n').write('\n'.join(lines) + '\n')
    print('%d seasons, %d bytes' % (len(seasons), os.path.getsize(path)))


if __name__ == '__main__':
    main()
