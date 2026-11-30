"""Hold vs push time, standoffs and how they break, shots standing: from an ai_record csv."""
import csv, math, sys

def load(fn):
    rows = list(csv.DictReader(open(fn, encoding='utf-8', errors='replace')))
    for r in rows:
        r['t'] = float(r['t']); r['x'] = float(r['x']); r['y'] = float(r['y'])
        r['plan'] = r.get('plan') or ''
    return rows

def analyze(fn):
    rows = load(fn)
    by = {}
    for r in rows:
        by.setdefault(r['name'], []).append(r)
    team = {n: rs[0]['team'] for n, rs in by.items()}
    # time per plan and movement in it
    time = {}; moving = {}
    st = mv = 0
    for n, rs in by.items():
        for a, b in zip(rs, rs[1:]):
            dt = b['t'] - a['t']
            if not (0 < dt < 0.6):
                continue
            v = math.dist((a['x'], a['y']), (b['x'], b['y'])) / dt
            if a['plan']:
                time[a['plan']] = time.get(a['plan'], 0) + dt
                moving.setdefault(a['plan'], []).append(v)
            if b['firing'] == '1':
                if v < 60: st += 1
                else: mv += 1
    # standoffs: at a time t, bots A and B (enemies) each remembering the other with a hold/wait plan
    slots = {}
    for r in rows:
        slots.setdefault(round(r['t'] * 4) / 4, {})[r['name']] = r
    times = sorted(slots)
    active = {}   # pair -> start time
    standoffs = []  # (start, end, broken_by_push_or_fight)
    for t in times:
        s = slots[t]
        now = set()
        for a, ra in s.items():
            b = ra.get('about') or ''
            rb = s.get(b)
            if not rb or team.get(a) == team.get(b) or a > b:
                continue
            if ra['plan'] in ('hold', 'wait', 'listen') and rb['plan'] in ('hold', 'wait', 'listen') and rb.get('about') == a:
                now.add((a, b))
        for pair in now:
            active.setdefault(pair, t)
        for pair in list(active):
            if pair not in now:
                a, b = pair
                ra, rb = s.get(a), s.get(b)
                broke = any(r and (r['plan'] in ('push', 'flank', 'follow', 'investigate', 'search') or r['state'] in ('2', '3'))
                            for r in (ra, rb))
                standoffs.append((active[pair], t, broke))
                del active[pair]
    for pair, t0 in active.items():
        standoffs.append((t0, times[-1], False))
    broke = [s for s in standoffs if s[2]]
    quick = [s for s in broke if s[1] - s[0] <= 5.0]
    out = []
    out.append('%s: %.0f s' % (fn, rows[-1]['t'] - rows[0]['t']))
    for p in ('hold', 'wait', 'listen', 'push', 'follow', 'flank', 'investigate', 'search', 'anchor', 'info', 'to site', 'let lead'):
        if p in time:
            v = sorted(moving[p]); out.append('  %-6s %5.1f s, moving %3.0f%% of it (median %3.0f u/s)' % (
                p, time[p], 100 * sum(1 for x in v if x > 60) / len(v), v[len(v) // 2]))
    held = time.get('hold', 0) + time.get('wait', 0) + time.get('listen', 0)
    pushed = time.get('push', 0) + time.get('flank', 0) + time.get('follow', 0) + time.get('investigate', 0) + time.get('search', 0)
    out.append('  holding/waiting %.1f s : pushing/flanking/following %.1f s (%.1f : 1)' % (held, pushed, held / max(pushed, 0.01)))
    out.append('  standoffs %d: broken by a push or a fight %d (%d within 5 s, %.1f s on average)' % (
        len(standoffs), len(broke), len(quick), sum(s[1] - s[0] for s in broke) / max(1, len(broke))))
    out.append('  shots standing %d of %d = %.0f%%' % (st, st + mv, 100 * st / max(1, st + mv)))
    starts = {}
    for n, rs in by.items():
        prev = ''
        for r in rs:
            if r['plan'] and r['plan'] != prev:
                starts[r['plan']] = starts.get(r['plan'], 0) + 1
            prev = r['plan']
    out.append('  plans started: ' + ', '.join('%s %d' % kv for kv in sorted(starts.items())))
    bots = [r for r in rows if r.get('player') == '0' and r.get('supp') not in (None, '')]
    if bots:
        def mean(k):
            return sum(float(r[k]) for r in bots) / len(bots)
        firing = [r for r in bots if r['firing'] == '1']
        out.append('  moods (bots): suppression %.2f (%.2f while firing), stress %.2f, confidence %.2f, tilt %.2f; suppressed >0.5 in %.0f%% of rows' % (
            mean('supp'), sum(float(r['supp']) for r in firing) / max(1, len(firing)), mean('stress'), mean('conf'), mean('tilt'),
            100 * sum(1 for r in bots if float(r['supp']) > 0.5) / len(bots)))
    return '\n'.join(out)

for fn in sys.argv[1:]:
    print(analyze(fn))
