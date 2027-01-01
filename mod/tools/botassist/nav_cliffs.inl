// ---------------------------------------------------------------- climbs of the game's meshes nobody can make
// Some meshes join a low floor with a high one through a thin area that goes up as a wall does (Lost City's rocks: from 320 to 381 in
// one unit, and from 256 to 357 in twenty): a bot went there and jumped at the wall until the link was closed for 90 seconds, and then
// again (#441, zombies too: theirs is the same mesh). Out of such an area's high side nobody goes up: those links are closed when the map
// starts. A jump makes 58 u (the game's own mesh maker thinks so too, JumpCrouchHeight); over 130 it's a lift or a ladder, left alone,
// and so is what's in water (a swimmer does come out).
static const float NC_DEEP = 24.0f, NC_UP = 58.0f, NC_MOST = 130.0f, NC_STEEP = 1.2f;

static const float NC_LONG = 150.0f; // (a deeper area than NC_DEEP can be steep stairs: there the floor itself is looked at)

// whether the floor goes up as a wall does somewhere between two points of an area (Rendezvous 2's pit: 70 u in the middle of 48).
// What can be broken doesn't count: the way opens with it
static bool NavWallBetween(const float* from, const float* at, float low, float high)
{
    const float dx = at[0] - from[0], dy = at[1] - from[1], len = sqrtf(dx * dx + dy * dy);
    float last = low;
    for (float d = 1; d < len; d += 3)
    {
        V3 top = { from[0] + dx * d / len, from[1] + dy * d / len, high + 24 };
        TraceResult tr;
        Trace(top, { top.x, top.y, low - 20 }, nullptr, 1, tr);
        if (tr.fStartSolid || tr.flFraction >= 1)
            continue;
        if (tr.pHit && Vars(tr.pHit) && F<float>(Vars(tr.pHit), 0x190) != 0) // (takedamage)
            return false;
        if (tr.vecEndPos[2] - last > NC_UP)
            return true;
        last = tr.vecEndPos[2];
    }
    return false;
}

static int NavCliffScan()
{
    int closed = 0;
    const int count = (int)(std::min)(g_navBaseAreas, g_nav.areas.size());
    if (g_navFixedFrom.size() != g_nav.areas.size())
        g_navFixedFrom.resize(g_nav.areas.size(), 0);
    for (int i = 0; i < count; i++)
    {
        const NavArea& a = g_nav.areas[i];
        for (int dir = 0; dir < 4; dir++)
        {
            const int across = dir == 0 || dir == 2 ? 1 : 0, along = 1 - across;
            const float deep = a.hi[across] - a.lo[across];
            if (deep > NC_LONG || a.adj[dir].empty() || a.adj[(dir + 2) % 4].empty())
                continue;
            const bool toLow = dir == 0 || dir == 3; // north and west: the low end of its axis
            for (int j : a.adj[dir])
            {
                if (j < 0 || j >= count)
                    continue;
                const NavArea& b = g_nav.areas[j];
                float at[2], from[2];
                at[along] = from[along] = ((std::max)(a.lo[along], b.lo[along]) + (std::min)(a.hi[along], b.hi[along])) * 0.5f;
                at[across] = toLow ? a.lo[across] : a.hi[across];
                from[across] = toLow ? a.hi[across] : a.lo[across];
                float high = AreaZ(a, at[0], at[1]), low = AreaZ(a, from[0], from[1]), up = high - low;
                if (up <= NC_UP || up > NC_MOST || (deep <= NC_DEEP ? up <= deep * NC_STEEP : !NavWallBetween(from, at, low, high)))
                    continue;
                bool ladder = false;
                for (const NavLadder& l : g_ladders)
                    if (at[0] > l.lo.x - 48 && at[0] < l.hi.x + 48 && at[1] > l.lo.y - 48 && at[1] < l.hi.y + 48 && l.hi.z > low + 30 && l.lo.z < high)
                        ladder = true;
                TraceResult tr;
                V3 s = { from[0], from[1], low + 20 };
                Trace(s, s + V3{ 0, 0, 8 }, nullptr, 1, tr);
                if (ladder || tr.fInWater)
                    continue;
                if (g_navFixed.insert({ i, j }).second)
                    closed++;
                g_navFixedFrom[i] = 1;
            }
        }
    }
    if (closed)
        Log("navigation (%s): %d climbs of the mesh nobody can make closed for the map", g_nav.map.c_str(), closed);
    return closed;
}

// the areas of "wall x y z" lines: nobody is sent into them (out of them, yes: somebody could be there)
static int NavWallsClose()
{
    int closed = 0;
    const int count = (int)(std::min)(g_navBaseAreas, g_nav.areas.size());
    for (const V3& w : g_navWalls)
    {
        const int wall = AreaAt(w);
        if (wall < 0 || wall >= count)
            continue;
        for (int i = 0; i < count; i++)
            for (int dir = 0; dir < 4; dir++)
                for (int j : g_nav.areas[i].adj[dir])
                    if (j == wall && g_navFixed.insert({ i, j }).second)
                    {
                        g_navFixedFrom[i] = 1;
                        closed++;
                    }
    }
    if (!g_navWalls.empty())
        Log("navigation (%s): %d ways into what isn't floor (%d walls of the .links) closed for the map", g_nav.map.c_str(), closed, (int)g_navWalls.size());
    return closed;
}

static void BuildLadders();
static void NavCliffStart()
{
    static int level = -1;
    if (!g_nav.ok || g_nav.areas.empty() || level == g_nav.level || g_navFixedScanLevel != g_nav.level)
        return;
    BuildLadders(); // (where there's a ladder the climb is its own)
    level = g_nav.level;
    NavCliffScan();
    NavWallsClose();
}
