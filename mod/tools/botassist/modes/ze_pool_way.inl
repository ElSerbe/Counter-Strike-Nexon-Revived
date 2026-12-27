// botassist: the way out of a pool whose water has risen (Zombie Escape). Included by zombie_escape.inl before ZeMove.
//
// Hitchhiking's players turn a valve, the sewer's water rises 104 units, and then they swim into a gap in the middle of the
// pool and up a short ladder: the rim around it is shut. For the mesh the way goes over the pool's floor, from which nothing
// leads out, so the eight AI players swam about till the zombies had won. One that's swimming without a way to its goal (or
// stuck on the rim, with the way on the other side of the water) looks over the surface as it is now, cell by cell: every
// place where a body gets out (a rim hardly above the water, or a ladder), and which of them is closest to the goal by the
// mesh. Then it swims there and climbs out.
static const float ZP_CELL = 16.0f, ZP_RIM = 12.0f, ZP_LOW = 10.0f; // a rim this much above or below the surface: a body gets out onto it
static const float ZP_LOST = 1.5f, ZP_WET = 8.0f;                   // s in the water without a way, and with one that doesn't work
static const float ZP_LINK = 300.0f;                                // a way from the rim that begins with another leap costs this more
static const float ZP_PUSH = 34.0f;                                 // from a cell to the floor beside it
static const float ZP_DEEP = 20.0f;                                 // s it looks for a way from the floor far below, after none at the surface
static const int ZP_CELLS = 700, ZP_STEP = 40, ZP_EXITS = 32;       // cells of one look, and how many of them each time

struct ZpExit
{
    int cell = 0, area = -1;
    V3 to{};            // on the floor (its feet)
    bool ladder = false;
};
struct ZpCell
{
    V3 at;
    int from;
    float dist;
};
// one look at a time, a bit in each of the bot's turns
struct ZpSearch
{
    void* bot = nullptr;
    V3 goal{};
    float surface = 0, limit = 0, best = 1e9f, seenAt = 0;
    std::vector<ZpCell> cells;
    std::set<std::pair<int, int>> seen;
    std::vector<ZpExit> exits;
    size_t head = 0, tried = 0;
    int bestExit = -1;
};
static ZpSearch g_zpSearch;

struct ZpWay
{
    std::vector<V3> path; // cells to swim through
    size_t at = 0;
    ZpExit out;
    float surface = 0, until = 0, nextLook = 0, wetSince = 0, wetSeen = 0, up = 0, upAt = 0, deepUntil = 0;
};
static std::map<void*, ZpWay> g_zpWays;
static std::vector<void*> g_zpWaters;
static float g_zpWatersAt = 0;

static void ZePoolReset()
{
    g_zpWays.clear();
    g_zpSearch = ZpSearch{};
    g_zpWaters.clear();
    g_zpWatersAt = 0;
}

// the surface of the water at this place (or at most `reach` below the feet); false: none
static bool ZpSurface(V3 me, float reach, float now, float& surface)
{
    if (now >= g_zpWatersAt || g_zpWatersAt > now + 20.0f)
    {
        g_zpWatersAt = now + 10.0f;
        g_zpWaters.clear();
        ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
            const char* cls = ClassName(e);
            if (cls && !strcmp(cls, "func_water"))
                g_zpWaters.push_back(e);
        });
    }
    bool found = false;
    for (void* e : g_zpWaters)
    {
        const char* cls = ClassName(e);
        if (!cls || strcmp(cls, "func_water"))
            continue;
        V3 lo = Vec((float*)(Vars(e) + EV_ABSMIN)), hi = Vec((float*)(Vars(e) + EV_ABSMAX));
        float top = hi.z - 1.0f; // (the engine's boxes are a unit wider all round)
        if (me.x < lo.x || me.x > hi.x || me.y < lo.y || me.y > hi.y || me.z < lo.z || me.z - 36.0f > top + reach || (found && top < surface))
            continue;
        surface = top;
        found = true;
    }
    return found;
}

// a floor or a ladder beside this cell, that way
static bool ZpExitAt(void* bot, V3 c, V3 dir, float surface, ZpExit& out)
{
    V3 up{ c.x, c.y, surface + ZP_RIM + 19.0f };
    V3 over = up + dir * ZP_PUSH;
    TraceResult tr;
    if (ZeSwimClear(bot, c, up, HULL_DUCK) && ZeSwimClear(bot, up, over, HULL_DUCK))
    {
        memset(&tr, 0, sizeof(tr));
        float a[3] = { over.x, over.y, over.z }, b[3] = { over.x, over.y, surface - ZP_LOW + 18.0f };
        g_TraceHull(a, b, 1, HULL_DUCK, bot, &tr);
        if (!tr.fStartSolid && tr.flFraction < 1.0f && tr.vecPlaneNormal[2] > 0.7f)
        {
            out.to = V3{ over.x, over.y, tr.vecEndPos[2] - 18.0f };
            out.ladder = false;
            return true;
        }
    }
    V3 touch = c + dir * 20.0f;
    for (auto& l : g_ladders)
    {
        if (touch.x < l.lo.x - 17.0f || touch.x > l.hi.x + 17.0f || touch.y < l.lo.y - 4.0f || touch.y > l.hi.y + 4.0f ||
            l.lo.z > surface + 30.0f || l.hi.z < surface || !LadderStands(l))
            continue;
        up.z = l.hi.z + 20.0f;
        over = up + dir * (ZP_PUSH + 8.0f);
        if (!ZeSwimClear(bot, c, up, HULL_DUCK) || !ZeSwimClear(bot, up, over, HULL_DUCK))
            continue;
        memset(&tr, 0, sizeof(tr));
        float a[3] = { over.x, over.y, over.z }, b[3] = { over.x, over.y, l.hi.z - 24.0f + 18.0f };
        g_TraceHull(a, b, 1, HULL_DUCK, bot, &tr);
        if (tr.fStartSolid || tr.flFraction >= 1.0f || tr.vecPlaneNormal[2] < 0.7f)
            continue;
        out.to = V3{ over.x, over.y, tr.vecEndPos[2] - 18.0f };
        out.ladder = true;
        return true;
    }
    return false;
}

static bool ZpBegin(void* bot, V3 me, V3 goal, float surface, float limit)
{
    ZpSearch& s = g_zpSearch;
    s = ZpSearch{};
    s.bot = bot;
    s.goal = goal;
    s.surface = surface;
    s.limit = limit;
    float z = surface - 4.0f;
    V3 start{ me.x, me.y, z };
    bool ok = ZeSwimClear(bot, start, start, HULL_DUCK);
    for (float r = ZP_CELL; r <= 80.0f && !ok; r += ZP_CELL)
        for (int k = 0; k < 16 && !ok; k++)
        {
            V3 p = me + YawDir(k * 22.5f) * r, side{ p.x, p.y, me.z };
            start = V3{ p.x, p.y, z };
            // (from where it is, not through a wall: three stood in a niche by Hitchhiking's sewer and "swam" at the ladder behind its side)
            ok = ZeSwimClear(bot, start, start, HULL_DUCK) && ZeSwimClear(bot, me, side, HULL_DUCK) && ZeSwimClear(bot, side, start, HULL_DUCK);
        }
    if (!ok)
        return false;
    s.cells.push_back({ start, -1, Len2D(start - me) });
    s.seen.insert({ 0, 0 });
    return true;
}

// a bit more of the look; true: done (bestExit: -1 when there's no better way than the one it has)
static bool ZpLook(void* bot)
{
    ZpSearch& s = g_zpSearch;
    static const V3 DIRS4[4] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 } };
    V3 first = s.cells[0].at;
    for (int n = 0; n < ZP_STEP && s.head < s.cells.size() && s.cells.size() < (size_t)ZP_CELLS; n++, s.head++)
    {
        ZpCell c = s.cells[s.head];
        for (auto& dir : DIRS4)
        {
            V3 to = c.at + dir * ZP_CELL;
            std::pair<int, int> key{ (int)lroundf((to.x - first.x) / ZP_CELL), (int)lroundf((to.y - first.y) / ZP_CELL) };
            if (s.seen.count(key))
                continue;
            float surface = 0;
            if (ZeSwimClear(bot, c.at, to, HULL_DUCK) && ZpSurface(to, 0, Now(), surface))
            {
                s.seen.insert(key);
                s.cells.push_back({ to, (int)s.head, c.dist + ZP_CELL });
                continue;
            }
            ZpExit x;
            if (s.exits.size() >= (size_t)ZP_EXITS || !ZpExitAt(bot, c.at, dir, s.surface, x))
                continue;
            x.cell = (int)s.head;
            x.area = AreaAt(x.to + V3{ 0, 0, 36.0f });
            if (x.area < 0 || fabsf(AreaZ(g_nav.areas[x.area], x.to.x, x.to.y) - x.to.z) > 20.0f ||
                std::any_of(s.exits.begin(), s.exits.end(), [&](const ZpExit& o) { return o.area == x.area; }))
                continue;
            s.exits.push_back(x);
        }
    }
    if (s.head < s.cells.size() && s.cells.size() < (size_t)ZP_CELLS)
        return false;
    if (s.tried < s.exits.size())
    {
        const ZpExit& x = s.exits[s.tried];
        std::vector<V3> path;
        V3 from = x.to + V3{ 0, 0, 36.0f };
        if (FindPath(from, s.goal, path, false))
        {
            float len = s.cells[x.cell].dist;
            for (size_t i = 0; i < path.size(); i++)
            {
                len += Len(path[i] - (i ? path[i - 1] : x.to));
                if (i < g_pathFlagsOut.size() && i < 8 && g_pathFlagsOut[i] >= NAV_LINK_FLAG && g_pathFlagsOut[i] < NAV_LINK_FLAG + 2 * (int)g_links.size())
                    len += ZP_LINK;
            }
            if (len < s.best && len < s.limit)
            {
                s.best = len;
                s.bestExit = (int)s.tried;
            }
        }
        s.tried++;
        return false;
    }
    return true;
}

// No way out at the surface: the way may begin at the floor, under the water. (Hitchhiking's sewer has two halves with a tunnel
// between them at the bottom: whoever was in the first one when the water rose swam there for the rest of the round.) The
// area far below a swimmer, for the search to begin at; -1: it doesn't need that
static int ZePoolFloor(void* bot, V3 me, float now)
{
    auto f = g_zpWays.find(bot);
    if (f == g_zpWays.end() || now >= f->second.deepUntil || f->second.deepUntil > now + ZP_DEEP + 1.0f || !(F<int>(Vars(bot), EV_FLAGS) & FL_INWATER))
        return -1;
    int best = -1;
    float bestDown = 512.0f;
    AreasNear(me, 0.0f, [&](int i) {
        const NavArea& a = g_nav.areas[i];
        if (me.x < a.lo[0] - 1 || me.x > a.hi[0] + 1 || me.y < a.lo[1] - 1 || me.y > a.hi[1] + 1)
            return;
        float down = me.z - AreaZ(a, me.x, me.y);
        if (down > -40.0f && down < bestDown && ZeSwimClear(bot, me, V3{ me.x, me.y, (std::min)(me.z, me.z - down + 20.0f) }, HULL_DUCK))
            best = i, bestDown = down;
    });
    return bestDown > 120.0f ? best : -1; // (nearer than that it's found as always)
}

// what the move's upward part has to be (0: the usual)
static float ZePoolUp(void* bot, float now)
{
    auto w = g_zpWays.find(bot);
    return w != g_zpWays.end() && fabsf(now - w->second.upAt) < 0.2f ? w->second.up : 0.0f;
}

// swims to the place found and climbs out; true: this turn's move is its (yaw to look and go, how fast, buttons)
static bool ZePoolMove(void* bot, BotState& st, V3 me, V3 goal, int stuck, float now, float& yaw, float& go, unsigned short& buttons)
{
    if (!g_TraceHull)
        return false;
    ZpWay& w = g_zpWays[bot];
    const int flags = F<int>(Vars(bot), EV_FLAGS);
    const bool wet = (flags & FL_INWATER) != 0, ground = (flags & 0x200 /* FL_ONGROUND */) != 0;
    const bool onLadder = F<int>(Vars(bot), 0x118 /* movetype */) == 5 /* MOVETYPE_FLY */;
    if (wet && (now - w.wetSeen > 1.0f || now < w.wetSeen))
        w.wetSince = now;
    if (wet)
        w.wetSeen = now;
    if (!w.path.empty())
    {
        float feet = me.z - ((flags & 0x4000 /* FL_DUCKING */) ? 18.0f : 36.0f);
        bool out = !wet && ground && !onLadder && w.at >= w.path.size() && feet > w.out.to.z - 8.0f;
        if (out || now >= w.until || w.until > now + 30.0f)
        {
            if (!out)
            {
                static int reports = 0;
                if (reports++ < 20)
                    Log("ZE: '%s' doesn't get out of the water at (%.0f %.0f %.0f), from (%.0f %.0f %.0f)", String(F<int>(Vars(bot), EV_NETNAME)),
                        w.out.to.x, w.out.to.y, w.out.to.z, me.x, me.y, me.z);
            }
            w.path.clear();
            w.nextLook = now + (out ? 1.0f : 3.0f);
            st.nextRepath = 0;
            return false;
        }
        const float depth = w.surface - 4.0f;
        // straight to the furthest of the next cells it sees
        while (w.at < w.path.size() && Len2D(w.path[w.at] - me) < 12.0f)
            w.at++;
        for (size_t k = (std::min)(w.at + 5, w.path.size() - 1); k > w.at && w.at < w.path.size(); k--)
            if (ZeSwimClear(bot, V3{ me.x, me.y, (std::min)(me.z, depth) }, w.path[k], HULL_DUCK))
            {
                w.at = k;
                break;
            }
        bool last = w.at >= w.path.size();
        V3 to = last ? w.out.to : w.path[w.at];
        yaw = YawOf(to - me);
        w.upAt = now;
        w.up = last ? 200.0f : (std::max)(-150.0f, (std::min)(150.0f, (depth - me.z) * 8.0f));
        // (up to the surface before the rim: from lower it went on under it, and there was no getting out from there)
        go = last && wet && !onLadder && me.z < depth - 8.0f ? 0.0f : 400.0f;
        // (a low ceiling over the water, and the legs up over the rim)
        V3 step = me + YawDir(yaw) * 24.0f;
        if (!last && wet && !ZeSwimClear(bot, me, step, 1) && ZeSwimClear(bot, me, step, HULL_DUCK))
            buttons |= IN_DUCK;
        if (last && !w.out.ladder && !ground && me.z > w.surface + 4.0f)
            buttons |= IN_DUCK;
        return true;
    }
    if (g_zpSearch.bot && now - g_zpSearch.seenAt > 1.0f)
        g_zpSearch.bot = nullptr; // (the one that was looking died or left)
    if (g_zpSearch.bot != bot)
    {
        bool lost = st.path.empty() || Len(st.path.back() - goal) > 130.0f;
        bool wants = wet ? now - w.wetSince > (lost ? ZP_LOST : ZP_WET) : stuck >= 3;
        float surface = 0;
        if (g_zpSearch.bot || !wants || (now < w.nextLook && w.nextLook < now + 30.0f) || !ZpSurface(me, 48.0f, now, surface) ||
            me.z < surface - 60.0f)
            return false;
        float limit = 1e8f;
        if (wet && !lost)
        {
            limit = 0;
            for (size_t i = st.pathIndex; i < st.path.size(); i++)
                limit += Len(st.path[i] - (i > st.pathIndex ? st.path[i - 1] : me));
        }
        w.nextLook = now + 4.0f;
        if (!ZpBegin(bot, me, goal, surface, limit))
        {
            g_zpSearch.bot = nullptr;
            return false;
        }
    }
    g_zpSearch.seenAt = now;
    if (!ZpLook(bot))
        return false; // (goes on as always meanwhile)
    ZpSearch& s = g_zpSearch;
    static int reports = 0;
    bool tell = reports++ < 60;
    if (s.bestExit >= 0)
    {
        w.out = s.exits[s.bestExit];
        w.surface = s.surface;
        w.at = 0;
        for (int c = w.out.cell; c >= 0; c = s.cells[c].from)
            w.path.insert(w.path.begin(), s.cells[c].at);
        w.until = now + 5.0f + s.cells[w.out.cell].dist / 60.0f;
        if (tell)
            Log("ZE: '%s' swims out at (%.0f %.0f %.0f)%s, from (%.0f %.0f %.0f): %.0f u of water, %d ways out, %d cells",
                String(F<int>(Vars(bot), EV_NETNAME)), w.out.to.x, w.out.to.y, w.out.to.z, w.out.ladder ? " by its ladder" : "", me.x, me.y, me.z,
                s.cells[w.out.cell].dist, (int)s.exits.size(), (int)s.cells.size());
    }
    else if (tell)
        Log("ZE: '%s' finds no way out of the water at (%.0f %.0f %.0f), surface %.0f: %d places, %d cells", String(F<int>(Vars(bot), EV_NETNAME)),
            me.x, me.y, me.z, s.surface, (int)s.exits.size(), (int)s.cells.size());
    if (s.bestExit < 0)
        w.deepUntil = now + ZP_DEEP, st.nextRepath = 0;
    s.bot = nullptr;
    return false;
}
