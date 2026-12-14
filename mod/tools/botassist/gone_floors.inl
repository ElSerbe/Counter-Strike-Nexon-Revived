// ---- floors that go: a bridge that breaks under the first player, a floor that falls, a trapdoor (included by botassist.cpp)
// ze_skyline (the user, 2026-12-14): the bridge at about (-900 -450 385) breaks when the first player crosses it. Those
// behind it jump the gap with a run-up or drop to the floor 513 u below and walk round. The mesh was made with the bridge,
// so every path still led over it: the bots stood at the edge (Zombie Escape's walk won't step off a ledge the path doesn't
// drop from) until the zombies came.
// At the map's first path every mesh area whose floor (under its middle) is a brush entity, not the world, is noted. Every
// GONE_CHECK s their floors are traced again; an area with nothing under it now is gone: FindPath takes no way into it.
// For each thing that went (one entity's areas), at once, botassist's own links from the floor beside it:
//  - a jump across, where floor at about the same height begins again within a running jump (GONE_JUMP_SPEED, a crouch
//    jump): from the edge to just past the far one
//  - a drop to the floor under it, when the fall isn't more than the mode lets a bot take (GoneDropMax) or into a hurt zone
// FindPath weighs them like any other way (the drop costs the fall: DROP_COST a unit past SAFE_DROP), so a bot jumps when the
// way on is that short and drops when the jump is long or failed: a jump that fell short twice (NavLink::fails) is taken
// last. They're switched off again when the floor comes back (a new round) and on when it goes again.
static const float GONE_CHECK = 0.5f, GONE_JUMP_SPEED = 230.0f, GONE_JUMP_UP = 40.0f, GONE_JUMP_DOWN = 120.0f,
                   GONE_SAME = 64.0f;
static const int GONE_WAYS_MAX = 6; // jumps and drops made for one thing, each
struct GoneFloor
{
    int area = -1;
    int thing = -1; // g_goneThings
    bool gone = false;
};
struct GoneThing
{
    void* ent = nullptr;
    std::string cls;
    V3 at{};
    bool gone = false, made = false;
    std::vector<int> links; // into g_links
};
static std::vector<GoneFloor> g_goneFloors;
static std::vector<GoneThing> g_goneThings;
static std::vector<char> g_areaGone; // per area
static int g_goneLevel = -1;
static size_t g_goneLinksAt = 0;     // g_links' size when they were made (the file loaded again: made again)
static float g_goneNext = 0;

// areas a mode keeps the bots off as well (Zombie Escape: the raised things the recorded bots got stuck on, a police
// car's bonnet: modes/zombie_escape.inl ZeLoadAvoid), for the level they were made for
static std::vector<char> g_areaAvoid;
static int g_areaAvoidLevel = -1;
static bool GoneArea(int i)
{
    return i >= 0 && ((i < (int)g_areaGone.size() && g_areaGone[i]) ||
                      (g_areaAvoidLevel == g_nav.level && i < (int)g_areaAvoid.size() && g_areaAvoid[i]));
}

static float GoneDropMax(); // modes/zombie_escape.inl: more on Zombie Escape (1000 health), else HURT_DROP_MAX

// the floor under an area's middle: what is it (nullptr: the world, or nothing within reach)
static bool GoneFloorTrace(int i, void** hit)
{
    const NavArea& a = g_nav.areas[i];
    TraceResult tr;
    if (Trace(a.center + V3{ 0, 0, 8 }, a.center - V3{ 0, 0, 24 }, nullptr, 1, tr) || tr.fStartSolid || tr.fAllSolid)
    {
        if (hit)
            *hit = nullptr;
        return false;
    }
    if (hit)
        *hit = tr.pHit && g_IndexOfEdict && g_IndexOfEdict(tr.pHit) > 0 ? tr.pHit : nullptr;
    return true;
}

static void GoneFloorsScan()
{
    g_goneFloors.clear();
    g_goneThings.clear();
    g_areaGone.assign(g_nav.areas.size(), 0);
    g_goneLinksAt = g_links.size();
    // the decks of lifts and trains are the rides' business: they come and go as the mover does
    std::set<int> decks;
    for (const NavRide& r : g_navRides)
        decks.insert(r.from), decks.insert(r.to);
    for (const NavDeck& d : g_navDecks)
        decks.insert(d.area);
    std::map<void*, int> thingOf;
    for (size_t i = 0; i < g_nav.areas.size(); i++)
    {
        if (g_nav.areas[i].id >= 0xE0000000u || decks.count((int)i))
            continue; // (botassist's own small areas: a drawn point's, a ladder top's)
        void* e = nullptr;
        if (!GoneFloorTrace((int)i, &e) || !e)
            continue;
        const char* cls = ClassName(e);
        if (!cls || !strcmp(cls, "func_train") || !strcmp(cls, "func_tracktrain") || !strncmp(cls, "func_plat", 9) ||
            !strcmp(cls, "func_vehicle") || !strcmp(cls, "func_ladder") || (!strncmp(cls, "func_wall", 9) && strcmp(cls, "func_wall_toggle")))
            continue; // (a func_wall never goes)
        auto it = thingOf.find(e);
        if (it == thingOf.end())
        {
            GoneThing t;
            t.ent = e;
            t.cls = cls;
            t.at = g_nav.areas[i].center;
            g_goneThings.push_back(t);
            it = thingOf.emplace(e, (int)g_goneThings.size() - 1).first;
        }
        GoneFloor f;
        f.area = (int)i;
        f.thing = it->second;
        g_goneFloors.push_back(f);
    }
    std::map<std::string, int> kinds;
    for (const GoneThing& t : g_goneThings)
        kinds[t.cls]++;
    std::string list;
    for (auto& k : kinds)
        list += (list.empty() ? "" : ", ") + k.first + " x" + std::to_string(k.second);
    Log("floors that can go (%s): %d mesh areas stand on %d things (%s)", g_nav.map.c_str(), (int)g_goneFloors.size(),
        (int)g_goneThings.size(), list.empty() ? "none" : list.c_str());
}

// the mesh area whose floor is at p (within up/down of it), not gone
static int GoneFloorAreaAt(V3 p, float up, float down)
{
    int best = -1;
    float bestDz = 1e30f;
    AreasNear(p, 0.0f, [&](int i) {
        const NavArea& a = g_nav.areas[i];
        if (p.x < a.lo[0] - 1 || p.x > a.hi[0] + 1 || p.y < a.lo[1] - 1 || p.y > a.hi[1] + 1 || GoneArea(i))
            return;
        float dz = AreaZ(a, p.x, p.y) - p.z;
        if (dz <= up && dz >= -down && fabsf(dz) < bestDz)
        {
            bestDz = fabsf(dz);
            best = i;
        }
    });
    return best;
}

// how far a running crouch jump at `speed` carries the body, landing dz higher (negative: lower)
static float GoneJumpReach(float speed, float dz)
{
    const float vz = 268.0f, g = 800.0f; // sqrt(2 x 800 x 45): a jump's rise
    float disc = vz * vz - 2.0f * g * dz;
    if (disc < 0)
        return 0;
    return speed * (vz + sqrtf(disc)) / g;
}

static int GoneLinkAdd(GoneThing& t, V3 from, int fromArea, V3 to, int toArea, int kind, float cost)
{
    for (int li : t.links)
    {
        const NavLink& k = g_links[li];
        if (k.kind == kind && Len(g_linkPoints[k.a].pos - from) < GONE_SAME && Len(g_linkPoints[k.b].pos - to) < GONE_SAME)
            return -1;
    }
    NavLinkPoint p, q;
    p.pos = from, p.area = fromArea, p.made = true;
    q.pos = to, q.area = toArea, q.made = true;
    g_linkPoints.push_back(p);
    g_linkPoints.push_back(q);
    NavLink k;
    k.a = (int)g_linkPoints.size() - 2;
    k.b = (int)g_linkPoints.size() - 1;
    k.kind = kind;
    k.oneway = true;
    k.cost = cost;
    k.made = true;
    g_links.push_back(k);
    t.links.push_back((int)g_links.size() - 1);
    return (int)g_links.size() - 1;
}

// the ways over (and off) thing ti's gone areas: from every floor beside them, straight on across them
static void GoneWaysMake(int ti)
{
    GoneThing& t = g_goneThings[ti];
    static const V3 dirs[4] = { { 0, -1, 0 }, { 1, 0, 0 }, { 0, 1, 0 }, { -1, 0, 0 } }; // NavDirType: north is -y
    int jumps = 0, drops = 0;
    float dropMax = GoneDropMax();
    for (const GoneFloor& f : g_goneFloors)
    {
        if (f.thing != ti || !f.gone)
            continue;
        // the areas that lead into this one
        for (size_t i = 0; i < g_nav.areas.size(); i++)
        {
            if (GoneArea((int)i))
                continue;
            for (int d = 0; d < 4; d++)
                for (int nb : g_nav.areas[i].adj[d])
                {
                    if (nb != f.area)
                        continue;
                    V3 dir = dirs[d];
                    V3 edge = Portal((int)i, d, nb) - dir * 8.0f; // on the shared edge
                    edge.z = AreaZ(g_nav.areas[i], edge.x, edge.y);
                    V3 from = AreaPointNear(g_nav.areas[i], edge - dir * 4.0f, 2.0f); // the take-off: on this side
                    // across: the first floor at about this height straight on
                    if (jumps < GONE_WAYS_MAX)
                        for (float s = 16.0f; s <= GoneJumpReach(GONE_JUMP_SPEED, -GONE_JUMP_DOWN); s += 8.0f)
                        {
                            V3 p = edge + dir * s;
                            int farArea = GoneFloorAreaAt(p, GONE_JUMP_UP, GONE_JUMP_DOWN);
                            if (farArea < 0 || farArea == (int)i)
                                continue;
                            V3 land = AreaPointNear(g_nav.areas[farArea], p + dir * 20.0f, 4.0f);
                            float dz = land.z - from.z;
                            TraceResult tr;
                            // the body's 16 on each side: the origin flies about the gap and 16 more
                            if (s + 16.0f <= GoneJumpReach(GONE_JUMP_SPEED, dz) &&
                                Trace(from + V3{ 0, 0, 40 }, land + V3{ 0, 0, 40 }, nullptr, 1, tr) &&
                                GoneLinkAdd(t, from, (int)i, land, farArea, LINK_JUMP, 16.0f + 64.0f) >= 0)
                                jumps++;
                            break;
                        }
                    // down: the floor under the hole just past the edge
                    if (drops < GONE_WAYS_MAX)
                    {
                        V3 over = edge + dir * 24.0f;
                        TraceResult tr;
                        if (!Trace(over + V3{ 0, 0, 8 }, over - V3{ 0, 0, dropMax + 8.0f }, nullptr, 1, tr) && !tr.fStartSolid)
                        {
                            V3 floor{ tr.vecEndPos[0], tr.vecEndPos[1], tr.vecEndPos[2] };
                            int below = GoneFloorAreaAt(floor, 24.0f, 24.0f);
                            float drop = from.z - floor.z;
                            if (below >= 0 && drop > SAFE_DROP && !InHurtZone(floor + V3{ 0, 0, 8 }, 0.0f) &&
                                GoneLinkAdd(t, from, (int)i, floor, below, LINK_DROP, 16.0f + (drop - SAFE_DROP) * 1.5f) >= 0)
                                drops++;
                        }
                    }
                }
        }
    }
    t.made = true;
    Log("floor gone (%s): the %s at (%.0f %.0f %.0f): no way over it; %d jumps across, %d drops off it", g_nav.map.c_str(),
        t.cls.c_str(), t.at.x, t.at.y, t.at.z, jumps, drops);
}

static void GoneFloorsUpdate(float now)
{
    if (!g_nav.ok)
        return;
    if (g_goneLevel != g_nav.level || g_areaGone.size() > g_nav.areas.size() + 4096 || g_links.size() < g_goneLinksAt)
    {
        g_goneLevel = g_nav.level;
        GoneFloorsScan();
        g_goneNext = now + GONE_CHECK;
        return;
    }
    if (g_areaGone.size() < g_nav.areas.size())
        g_areaGone.resize(g_nav.areas.size(), 0); // (areas botassist added since: never gone)
    if (now < g_goneNext && now >= g_goneNext - 2.0f * GONE_CHECK)
        return;
    g_goneNext = now + GONE_CHECK;
    if (g_goneFloors.empty())
        return;
    std::vector<int> wentNow, back;
    std::vector<int> goneCount(g_goneThings.size(), 0);
    for (GoneFloor& f : g_goneFloors)
    {
        bool gone = !GoneFloorTrace(f.area, nullptr);
        if (gone != f.gone)
        {
            f.gone = gone;
            g_areaGone[f.area] = gone;
        }
        goneCount[f.thing] += gone;
    }
    for (size_t ti = 0; ti < g_goneThings.size(); ti++)
    {
        GoneThing& t = g_goneThings[ti];
        bool gone = goneCount[ti] > 0;
        if (gone == t.gone)
            continue;
        t.gone = gone;
        if (gone && !t.made)
            GoneWaysMake((int)ti);
        else
        {
            for (int li : t.links)
                if (li < (int)g_links.size())
                    g_links[li].off = !gone;
            static int reports = 0;
            if (reports++ < 40)
                Log("floor %s (%s): the %s at (%.0f %.0f %.0f)%s", gone ? "gone again" : "back", g_nav.map.c_str(), t.cls.c_str(),
                    t.at.x, t.at.y, t.at.z, gone ? ": its jumps and drops again" : ": the way over it again");
        }
    }
}
