// botassist: holes and ducts people cross crouched, with no room for three abreast. Included by botassist.cpp.
//
// lei864's Zombie Hero recordings (#200, 2026-12-24) have 31 AI players on dm_magictree, where two walls have a hole 80 units long and 81
// wide: 10 % of the bots' time went there. Alone, one took 5 to 6 s to cross (their keys are let go every other moment while the game's
// AI looks around); two face to face stayed 22 s on average and up to 162 s, pushing, with more behind each of them and some standing on
// their heads. A body is 32 wide: two do pass each other there, but both kept to the middle.
//
//   - whoever is in one and on their way goes on to the other end without stopping;
//   - with room for two, each keeps to their right, and lines up for it in front of the mouth while others come out;
//   - with room for one, or when that didn't do, everybody inside goes the same way: the one of a person, else that of the most, else of
//     who has less left. Who wants to go in while they come out waits beside the mouth, not in front of it.
// Bots that want to be in there (hiding, holding a place, nobody pressing a key) are left alone, and so is who meets an enemy.
static const float CR_BODY = 32.0f, CR_MAX = 512.0f, CR_STEP = 8.0f, CR_DROP = 40.0f;
static const float CR_FRONT = 72.0f; // the room in front of a mouth that has to stay free
static const float CR_TURN = 8.0f, CR_WAIT = 7.0f;      // the longest it's one-way; the longest somebody waits
static const float CR_STILL = 2.5f, CR_LET = 1.5f;      // no way on: what the bot's AI wants for a moment
static const float CR_LANES = 36.0f, CR_FACE = 2.0f;    // the room to the sides two need; how long they have to pass each other

struct CrawlWay
{
    bool y;                      // it runs along y (else x)
    float lo, hi, mid, feet;     // its ends (where somebody can stand again), its middle line, its floor
    float half;                  // how far from that line a body can be
    bool open[2];                // lo, hi: the way goes on there (else a bend or a wall)
    int dir = 0;                 // one way for now: 1 towards hi, -1 towards lo
    float dirUntil = 0, next = 0, faceSince = 0;
    bool out[2] = {};            // somebody inside is going to that end
};
struct CrawlBot
{
    int way = -1, where = 0, dir = 0;
    float next = 0, last = 0, wish = 0, keys = 0, againstSince = 0, waitSince = 0, letUntil = 0, stillSince = 0;
    V3 stillAt{};
};
static std::vector<CrawlWay> g_crawlWays;
static std::unordered_set<unsigned long long> g_crawlNone; // places looked at that aren't in one
static CrawlBot g_crawlBots[65];
static int g_crawlLevel = -1, g_crawlTold = 0;

static bool CrFits(void* bot, V3 feet, int hull)
{
    float h = hull == HULL_DUCK ? 18.0f : 36.0f, a[3] = { feet.x, feet.y, feet.z + h + 1 }, b[3] = { a[0], a[1], a[2] + 1 };
    TraceResult tr;
    memset(&tr, 0, sizeof(tr));
    g_TraceHull(a, b, 1, hull, bot, &tr);
    return !tr.fStartSolid && !tr.fAllSolid;
}
// how far a crouched body gets from there
static float CrRoom(void* bot, V3 feet, V3 dir, float d)
{
    TraceResult tr;
    V3 a = feet + V3{ 0, 0, 20 };
    HullLine(a, a + dir * d, 1, bot, tr);
    return tr.fStartSolid || tr.fAllSolid ? 0.0f : tr.flFraction * d;
}

static bool CrawlFind(void* bot, V3 feet, CrawlWay& w)
{
    if (CrFits(bot, feet, 1) || !CrFits(bot, feet, HULL_DUCK))
        return false;
    float room[4];
    static const V3 dirs[4] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 } };
    for (int k = 0; k < 4; k++)
        room[k] = CrRoom(bot, feet, dirs[k], 2 * CR_BODY);
    bool tightX = room[0] + room[1] < 2 * CR_BODY, tightY = room[2] + room[3] < 2 * CR_BODY; // (no three abreast)
    if (tightX == tightY)
        return false;
    w.y = tightX;
    w.feet = feet.z;
    w.half = (tightX ? room[0] + room[1] : room[2] + room[3]) * 0.5f;
    w.mid = tightX ? feet.x + (room[0] - room[1]) * 0.5f : feet.y + (room[2] - room[3]) * 0.5f;
    (tightX ? feet.x : feet.y) = w.mid;
    for (int e = 0; e < 2; e++)
    {
        V3 step = dirs[(w.y ? 2 : 0) + (e ? 0 : 1)] * CR_STEP, at = feet;
        w.open[e] = false;
        for (float d = 0; d < CR_MAX; d += CR_STEP)
        {
            TraceResult tr;
            V3 a = at + V3{ 0, 0, CrFits(bot, at + V3{ 0, 0, 10 }, HULL_DUCK) ? 28.0f : 19.0f };
            HullLine(a, a + step, 1, bot, tr);
            if (tr.fStartSolid || tr.fAllSolid || tr.flFraction < 0.99f)
                break;
            V3 b = a + step;
            HullLine(b, b - V3{ 0, 0, CR_DROP + 10 }, 1, bot, tr);
            at = at + step;
            if (tr.flFraction >= 1.0f)
            {
                w.open[e] = true; // a hole in a wall: down from there
                break;
            }
            at.z = tr.vecEndPos[2] - 18;
            if (CrFits(bot, at, 1))
            {
                w.open[e] = true;
                break;
            }
        }
        (e ? w.hi : w.lo) = w.y ? at.y : at.x;
    }
    return w.hi - w.lo >= 2 * CR_STEP;
}

// 2 inside, -1 and 1 in front of its lo and hi ends, 0 somewhere else
static int CrawlWhere(const CrawlWay& w, V3 feet)
{
    float a = w.y ? feet.y : feet.x, c = fabsf((w.y ? feet.x : feet.y) - w.mid), dz = feet.z - w.feet;
    if (a > w.lo - 6 && a < w.hi + 6)
        return c < w.half + 6 && fabsf(dz) < 40 ? 2 : 0;
    if (c > w.half + CR_BODY || dz < -CR_DROP || dz > 130) // (somebody on others' heads there is in the way too)
        return 0;
    return a <= w.lo - 6 && a > w.lo - CR_FRONT ? -1 : a >= w.hi + 6 && a < w.hi + CR_FRONT ? 1 : 0;
}

static V3 CrFeet(void* e, V3 at) { return at - V3{ 0, 0, (F<int>(Vars(e), EV_FLAGS) & FL_DUCKING) ? 18.0f : 36.0f }; }
static bool CrFoes(void* a, void* b) { return a != b && (GameMode() == 1 || TeamOf(a) != TeamOf(b)); }

// who is inside and where they go; ten times a second
static void CrawlTurns(CrawlWay& w, float now)
{
    if (now < w.next && w.next - now < 1.0f)
        return;
    w.next = now + 0.1f;
    int n = 0, up = 0, down = 0, person = 0;
    float firstUp = 1e9f, lastDown = -1e9f;
    void* some = nullptr;
    bool foes = false;
    w.out[0] = w.out[1] = false;
    for (const ZfPlayer& p : ZfPlayers())
    {
        if (CrawlWhere(w, CrFeet(p.e, p.at)) != 2)
            continue;
        n++;
        foes |= some && CrFoes(some, p.e);
        some = p.e;
        float a = w.y ? p.at.y : p.at.x;
        int d = 0, i = CwIndex(p.e);
        if (IsHuman(p.e))
        {
            float v = F<float>(Vars(p.e), EV_VELOCITY + (w.y ? 4 : 0));
            d = v > 20 ? 1 : v < -20 ? -1 : 0;
            person = d ? d : person;
        }
        else if (i && now - g_crawlBots[i].last < 0.5f)
            d = w.dir && !foes ? w.dir : g_crawlBots[i].dir;
        if (d > 0)
            up++, w.out[1] = true, firstUp = min(firstUp, a);
        if (d < 0)
            down++, w.out[0] = true, lastDown = max(lastDown, a);
    }
    if (!n || foes || now >= w.dirUntil || w.dirUntil - now > CR_TURN)
        w.dir = 0;
    if (w.dir || foes || !up || !down || firstUp > lastDown)
    {
        w.faceSince = 0;
        return;
    }
    if (!w.faceSince || now < w.faceSince)
        w.faceSince = now;
    if (2 * w.half >= CR_LANES && now - w.faceSince < CR_FACE)
        return; // each by their side
    w.dir = person ? person : w.open[0] != w.open[1] ? (w.open[1] ? 1 : -1) : up != down ? (up > down ? 1 : -1)
                            : w.hi - firstUp < lastDown - w.lo ? 1 : -1;
    w.dirUntil = now + CR_TURN;
    if (g_crawlTold++ < 40)
        Log("crawl way at (%.0f %.0f %.0f): %d and %d face to face, everybody goes to its %s end%s", w.y ? w.mid : (w.lo + w.hi) / 2,
            w.y ? (w.lo + w.hi) / 2 : w.mid, w.feet, up, down, w.dir > 0 ? "upper" : "lower", person ? " (a person's way)" : "");
}

// the place across it of who goes that way: their right, or the middle
static float CrLane(const CrawlWay& w, int dir)
{
    if (2 * w.half < CR_LANES)
        return 0;
    float lane = min(w.half - 1.5f, 26.0f);
    return (dir > 0) == w.y ? lane : -lane;
}

static void CrGo(const float* aim, V3 way, float& fwd, float& side, unsigned short& buttons)
{
    float c = cosf(aim[1] / RAD), s = sinf(aim[1] / RAD);
    fwd = c * way.x + s * way.y;
    side = s * way.x - c * way.y;
    buttons &= ~(IN_FORWARD | IN_BACK | IN_MOVELEFT | IN_MOVERIGHT | IN_JUMP);
    buttons |= (fwd > 1.0f ? IN_FORWARD : fwd < -1.0f ? IN_BACK : 0) | (side > 1.0f ? IN_MOVERIGHT : side < -1.0f ? IN_MOVELEFT : 0);
}

// HookedRunPlayerMove, over whatever moved the bot
static void CrawlWays(void* bot, const float* aim, float& fwd, float& side, unsigned short& buttons, float now)
{
    int i = CwIndex(bot);
    unsigned char* v = Vars(bot);
    if (!i || !g_TraceHull || !g_mpDelta || !Alive(bot) || HeldStill(bot) || F<int>(v, NAV_EV_MOVETYPE) != 3 /* MOVETYPE_WALK */)
        return;
    if (g_crawlLevel != g_nav.level)
    {
        g_crawlLevel = g_nav.level, g_crawlTold = 0;
        g_crawlWays.clear();
        g_crawlNone.clear();
        for (CrawlBot& b : g_crawlBots)
            b = CrawlBot();
    }
    CrawlBot& b = g_crawlBots[i];
    V3 pos = Origin(bot), feet = CrFeet(bot, pos);
    int flags = F<int>(v, EV_FLAGS);
    if (now >= b.next || b.next - now > 1.0f)
    {
        b.next = now + 0.12f;
        int was = b.way;
        b.way = -1;
        for (size_t k = 0; k < g_crawlWays.size(); k++)
        {
            int where = CrawlWhere(g_crawlWays[k], feet);
            if (where && (b.way < 0 || where == 2))
                b.way = (int)k;
        }
        if (b.way < 0 && (flags & FL_DUCKING) && (flags & FL_ONGROUND) && g_crawlWays.size() < 64)
        {
            unsigned long long cell = ((unsigned long long)(unsigned short)(int)floorf(feet.x / 16) << 32) |
                                      ((unsigned long long)(unsigned short)(int)floorf(feet.y / 16) << 16) |
                                      (unsigned short)(int)floorf(feet.z / 16);
            CrawlWay w;
            if (!g_crawlNone.count(cell))
            {
                if (CrawlFind(bot, feet, w))
                {
                    b.way = (int)g_crawlWays.size();
                    g_crawlWays.push_back(w);
                    Log("crawl way: %.0f u along %s, %.0f wide, at (%.0f %.0f %.0f)%s", w.hi - w.lo, w.y ? "y" : "x", 2 * w.half + CR_BODY,
                        w.y ? w.mid : (w.lo + w.hi) / 2, w.y ? (w.lo + w.hi) / 2 : w.mid, w.feet,
                        w.open[0] && w.open[1] ? "" : ", it goes on or ends");
                }
                else
                    g_crawlNone.insert(cell);
            }
        }
        if (b.way != was)
            b.where = b.dir = 0, b.wish = b.keys = 0, b.waitSince = b.letUntil = b.againstSince = 0;
    }
    if (b.way < 0)
        return;
    CrawlWay& w = g_crawlWays[b.way];
    int where = CrawlWhere(w, feet), came = b.where;
    b.where = where;
    float c = cosf(aim[1] / RAD), s = sinf(aim[1] / RAD), wx = c * fwd + s * side, wy = s * fwd - c * side;
    float len = sqrtf(wx * wx + wy * wy), dt = now - b.last;
    dt = dt < 0 || dt > 0.1f ? 0.1f : dt;
    b.last = now;
    b.wish += ((len > 1 ? (w.y ? wy : wx) / max(len, 100.0f) : 0) - b.wish) * min(1.0f, dt / 0.5f);
    b.keys += (min(1.0f, len / 100.0f) - b.keys) * min(1.0f, dt / 0.5f);
    CrawlTurns(w, now);
    float a = w.y ? pos.y : pos.x, off = (w.y ? pos.x : pos.y) - w.mid;
    if (where == 2)
    {
        b.waitSince = 0;
        if (came == 1 || came == -1)
            b.dir = -came;
        else if (!b.dir && fabsf(b.wish) > 0.2f)
            b.dir = b.wish > 0 ? 1 : -1;
        if (b.dir && b.wish * b.dir < -0.35f) // its AI has thought better of it
        {
            if (!b.againstSince)
                b.againstSince = now;
            else if (now - b.againstSince > 0.8f)
                b.dir = -b.dir, b.againstSince = 0;
        }
        else
            b.againstSince = 0;
        int dir = w.dir ? w.dir : b.dir;
        if (!dir || (!w.dir && b.keys < 0.15f) || now < b.letUntil)
            return;
        for (const ZfPlayer& p : ZfPlayers()) // an enemy in there: the zombie goes for him, anybody else does what his AI says
            if (CrFoes(bot, p.e) && CrawlWhere(w, CrFeet(p.e, p.at)) == 2)
            {
                if (!PwIsZombie(bot))
                    return;
                dir = (w.y ? p.at.y : p.at.x) > a ? 1 : -1;
            }
        int end = dir > 0;
        if (!w.open[end] && fabsf((end ? w.hi : w.lo) - a) < 24)
            return; // a bend: its AI knows the way
        V3 along = w.y ? V3{ 0, (float)dir, 0 } : V3{ (float)dir, 0, 0 };
        if (w.dir && dir != b.dir && DropAhead(bot, pos, YawOf(along), 64.0f, FLEE_FREE_DROP))
            return; // (sent out by the others, not down a shaft)
        if (Len2D(pos - b.stillAt) > 6 || now < b.stillSince)
            b.stillAt = pos, b.stillSince = now;
        else if (now - b.stillSince > CR_STILL)
        {
            b.stillSince = now, b.letUntil = now + CR_LET;
            b.dir = -b.dir; // somebody in there who doesn't move: the other way
            return;
        }
        float fix = max(-250.0f, min(250.0f, (CrLane(w, dir) - off) * 14.0f));
        CrGo(aim, along * 250.0f + (w.y ? V3{ fix, 0, 0 } : V3{ 0, fix, 0 }), fwd, side, buttons);
        buttons |= IN_DUCK;
        return;
    }
    b.dir = 0;
    b.againstSince = 0;
    b.stillAt = pos, b.stillSince = now;
    if (!where || !w.out[where > 0] || PwIsZombie(bot))
    {
        b.waitSince = 0;
        return;
    }
    bool goesIn = b.wish * where < -0.2f, before = fabsf(off) < w.half + CR_BODY / 2;
    if (!goesIn && !(before && b.keys < 0.2f))
        return;
    if (!b.waitSince)
        b.waitSince = now;
    if (now - b.waitSince > CR_WAIT) // (nor for ever)
        return;
    if (goesIn && !w.dir && 2 * w.half >= CR_LANES)
    {
        float err = CrLane(w, -where) - off;
        if (fabsf(err) > 6)
            CrGo(aim, (w.y ? V3{ err > 0 ? 1.0f : -1.0f, 0, 0 } : V3{ 0, err > 0 ? 1.0f : -1.0f, 0 }) * 200.0f, fwd, side, buttons);
        return;
    }
    if (!before)
    {
        fwd = side = 0;
        buttons &= ~(IN_FORWARD | IN_BACK | IN_MOVELEFT | IN_MOVERIGHT | IN_JUMP);
        return;
    }
    V3 across = w.y ? V3{ off < 0 ? -1.0f : 1.0f, 0, 0 } : V3{ 0, off < 0 ? -1.0f : 1.0f, 0 };
    V3 away = w.y ? V3{ 0, (float)where, 0 } : V3{ (float)where, 0, 0 };
    if (BodyStep(bot, pos, YawOf(across), 24.0f) && !DropAhead(bot, pos, YawOf(across), 40.0f, FLEE_FREE_DROP))
        away = across;
    else if (BodyStep(bot, pos, YawOf(across * -1.0f), 24.0f) && !DropAhead(bot, pos, YawOf(across * -1.0f), 40.0f, FLEE_FREE_DROP))
        away = across * -1.0f;
    else if (DropAhead(bot, pos, YawOf(away), 40.0f, FLEE_FREE_DROP))
        return;
    CrGo(aim, away * 200.0f, fwd, side, buttons);
}
