// botassist: getting off a ladder halfway, the way people do (the user, 2026-12-14: "on a ladder you can move, and
// thanks to that you can get further or reach another place... the bots don't stay on the ladder or jump, they don't
// jump anywhere, they just fall"). Included by botassist.cpp after the ladders (NavLadder, g_ladders), before
// BuildLadders, which calls BuildLadderExits once the ladders are linked.
//
// Two ways off, found for every linked ladder when the map's ladders are linked, every LADDER_EXIT_STEP of its height:
//  - a jump: the jump key on a ladder throws a player off it straight back, LADDER_JUMP_SPEED away from its face and
//    nothing upwards (the engine's ladder move). The fall is followed in steps of the lower and upper half of a body;
//    one that ends on a floor of the mesh (not the ladder's own ends, no wall on the way, at most LADDER_EXIT_DROP down)
//    is a way there.
//  - a step to the side: on a ladder the side keys move along it; floor right beside it at the height of the feet, with
//    room for a body, is stepped onto.
// Each is a way in FindPath from the ladder's foot (climbing up to it) and from its top (climbing down to it), so a path
// takes it only when it is shorter than walking. One that doesn't end where it should (the bot lands elsewhere or grabs
// the ladder again) twice is left out for the rest of the map.
struct NavLadderExit
{
    int ladder = -1;
    bool jump = true;   // a jump back, else a step to the side
    V3 at{};            // the feet on the ladder where it gets off
    V3 land{};          // the feet where it lands
    V3 face{};          // the ladder's front (away from its wall)
    V3 dir{};           // a step: the way along the ladder
    int area = -1;      // the area it lands in
    float flight = 0;   // the length of the way through the air
    int fails = 0;
};
static std::vector<NavLadderExit> g_ladderExits;
static const int NAV_EXIT_FLAG = 40000; // path flag: NAV_EXIT_FLAG + 2 x exit (+ 1 from the ladder's top)
static const float LADDER_JUMP_SPEED = 270.0f, LADDER_EXIT_STEP = 16.0f, LADDER_EXIT_DROP = 200.0f;
static const int LADDER_EXITS_MAX = 8, LADDER_EXIT_FAILS = 2;

// the ladder's front: the side of the floor at its foot, or failing that the side away from where its top leads; false:
// can't tell (both floors under it)
static bool LadderFront(const NavLadder& l, V3& face, V3& along, float& halfThin, float& halfWide)
{
    V3 mid{ (l.lo.x + l.hi.x) * 0.5f, (l.lo.y + l.hi.y) * 0.5f, 0 };
    bool thinX = l.hi.x - l.lo.x < l.hi.y - l.lo.y;
    halfThin = thinX ? (l.hi.x - l.lo.x) * 0.5f : (l.hi.y - l.lo.y) * 0.5f;
    halfWide = thinX ? (l.hi.y - l.lo.y) * 0.5f : (l.hi.x - l.lo.x) * 0.5f;
    along = thinX ? V3{ 0, 1, 0 } : V3{ 1, 0, 0 };
    if (l.face) // (seen from the walls around it: LadderFace)
    {
        face = thinX ? V3{ (float)l.face, 0, 0 } : V3{ 0, (float)l.face, 0 };
        return true;
    }
    auto sideOf = [&](V3 p) { return thinX ? p.x - mid.x : p.y - mid.y; };
    float front = sideOf(l.bottomPoint);
    if (fabsf(front) < halfThin + 4.0f)
    {
        if (fabsf(sideOf(l.topPoint)) < halfThin + 4.0f)
            return false;
        front = -sideOf(l.topPoint);
    }
    face = thinX ? V3{ front >= 0 ? 1.0f : -1.0f, 0, 0 } : V3{ 0, front >= 0 ? 1.0f : -1.0f, 0 };
    return true;
}

// the fall after a jump off a ladder from the origin o: true with the feet where it lands on a floor
static bool LadderJumpFall(V3 o, V3 face, V3& land, float& flight)
{
    V3 vel = face * LADDER_JUMP_SPEED;
    float vz = 0, dt = 0.04f;
    flight = 0;
    TraceResult tr;
    for (int i = 0; i < 45; i++)
    {
        vz -= 800.0f * dt;
        V3 n = o + vel * dt + V3{ 0, 0, vz * dt };
        HullLine(o + V3{ 0, 0, BODY_LIFT }, n + V3{ 0, 0, BODY_LIFT }, 1, nullptr, tr); // the upper half
        if (tr.fStartSolid || tr.fAllSolid || tr.flFraction < 1.0f)
            return false; // a wall or a ceiling on the way
        HullLine(o - V3{ 0, 0, BODY_LIFT }, n - V3{ 0, 0, BODY_LIFT }, 1, nullptr, tr); // the lower half, feet down
        if (tr.fStartSolid || tr.fAllSolid)
            return false;
        if (tr.flFraction < 1.0f)
        {
            if (tr.vecPlaneNormal[2] < 0.7f)
                return false; // into a wall (it would slide along it: not followed)
            land = V3{ tr.vecEndPos[0], tr.vecEndPos[1], tr.vecEndPos[2] - BODY_LIFT };
            flight += Len(land - (o - V3{ 0, 0, 36 }));
            return true;
        }
        flight += Len(n - o);
        o = n;
    }
    return false;
}

// floor beside the ladder at about the feet's height, with room for a body: true with the feet there
static bool LadderSideFloor(V3 p, float feetZ, V3& land)
{
    TraceResult tr;
    V3 a{ p.x, p.y, feetZ + 30.0f };
    if (Trace(a, V3{ p.x, p.y, feetZ - 24.0f }, nullptr, 1, tr) || tr.fStartSolid)
        return false;
    float fz = tr.vecEndPos[2];
    if (tr.vecPlaneNormal[2] < 0.7f || fz < feetZ - 20.0f || fz > feetZ + 18.0f)
        return false;
    V3 o{ p.x, p.y, fz + 37.0f };
    HullLine(o + V3{ 0, 0, BODY_LIFT }, o + V3{ 0, 0, BODY_LIFT }, 1, nullptr, tr);
    if (tr.fStartSolid || tr.fAllSolid)
        return false;
    HullLine(o - V3{ 0, 0, BODY_LIFT - 1.0f }, o - V3{ 0, 0, BODY_LIFT - 1.0f }, 1, nullptr, tr);
    if (tr.fStartSolid || tr.fAllSolid)
        return false;
    land = V3{ p.x, p.y, fz };
    return true;
}

static void BuildLadderExits()
{
    g_ladderExits.clear();
    if (!g_TraceHull)
        return;
    double t0 = PerfNow();
    int jumps = 0, steps = 0;
    for (size_t li = 0; li < g_ladders.size(); li++)
    {
        const NavLadder& l = g_ladders[li];
        if (l.bottom < 0)
            continue;
        V3 face, along;
        float halfThin, halfWide;
        if (!LadderFront(l, face, along, halfThin, halfWide))
            continue;
        V3 mid{ (l.lo.x + l.hi.x) * 0.5f, (l.lo.y + l.hi.y) * 0.5f, 0 };
        std::vector<NavLadderExit> mine;
        auto keep = [&](NavLadderExit x) {
            if (x.area < 0 || x.area == l.bottom || x.area == l.top || NavAreaHurts(x.area))
                return;
            for (NavLadderExit& m : mine)
                if (m.area == x.area)
                {
                    // the same floor: the step (sure footing) over a jump, then the lower one (less to climb)
                    if ((!x.jump && m.jump) || (x.jump == m.jump && x.at.z < m.at.z))
                        m = x;
                    return;
                }
            mine.push_back(x);
        };
        for (float feetZ = l.bottomPoint.z + 32.0f; feetZ <= l.hi.z - 40.0f; feetZ += LADDER_EXIT_STEP)
        {
            V3 o = mid + face * (halfThin + 17.0f);
            o.z = feetZ + 36.0f;
            NavLadderExit x;
            x.ladder = (int)li;
            x.face = face;
            x.at = V3{ o.x, o.y, feetZ };
            V3 land;
            float flight;
            if (LadderJumpFall(o, face, land, flight) && feetZ - land.z <= LADDER_EXIT_DROP)
            {
                x.jump = true;
                x.land = land;
                x.flight = flight;
                x.area = AreaAt(land);
                keep(x);
            }
            for (int s = -1; s <= 1; s += 2)
            {
                V3 p = o + along * ((halfWide + 24.0f) * (float)s);
                TraceResult tr;
                HullLine(o + V3{ 0, 0, BODY_LIFT }, p + V3{ 0, 0, BODY_LIFT }, 1, nullptr, tr);
                if (tr.fStartSolid || tr.fAllSolid || tr.flFraction < 1.0f || !LadderSideFloor(p, feetZ, land))
                    continue;
                x.jump = false;
                x.land = land;
                x.dir = along * (float)s;
                x.flight = halfWide + 24.0f;
                x.area = AreaAt(land);
                keep(x);
            }
        }
        std::sort(mine.begin(), mine.end(), [](const NavLadderExit& a, const NavLadderExit& b) {
            return a.jump != b.jump ? !a.jump : a.at.z < b.at.z;
        });
        if (mine.size() > (size_t)LADDER_EXITS_MAX)
            mine.resize(LADDER_EXITS_MAX);
        for (const NavLadderExit& x : mine)
        {
            (x.jump ? jumps : steps)++;
            g_ladderExits.push_back(x);
        }
    }
    static int reports = 0;
    if (!g_ladders.empty() && reports++ < 40)
        Log("ladders (%s): %d ways off halfway (%d jumps back, %d steps to the side), found in %.0f ms", g_nav.map.c_str(),
            jumps + steps, jumps, steps, (PerfNow() - t0) * 1000.0);
}

// FindPath: the ways off the ladders from area cur (parentDir 3000 + 2 x exit, + 1 from the top). relax(nb, cost, dir)
template <class Relax>
static void LadderExitEdges(int cur, const std::vector<float>& cost, Relax relax)
{
    for (size_t ei = 0; ei < g_ladderExits.size(); ei++)
    {
        const NavLadderExit& x = g_ladderExits[ei];
        if (x.fails >= LADDER_EXIT_FAILS)
            continue;
        const NavLadder& l = g_ladders[x.ladder];
        int fromTop = l.top == cur ? 1 : l.bottom == cur ? 0 : -1;
        if (fromTop < 0 || !LadderGoes(l, !fromTop) || (fromTop && x.at.z > l.topPoint.z - 24.0f))
            continue;
        V3 on = fromTop ? l.topPoint : l.bottomPoint;
        float c = cost[cur] + fabsf(x.at.z - on.z) * 1.5f + 64.0f + x.flight + (x.jump ? 48.0f : 16.0f) +
                  (g_navRouteCost && x.area < (int)g_navRouteCost->size() ? (*g_navRouteCost)[x.area] : 0.0f) + NavShutStep(cur, x.area);
        relax(x.area, c, 3000 + (int)ei * 2 + fromTop);
    }
}
