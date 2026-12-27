// botassist: what the player says about the map's ladders (the navigation mesh editor's Ladders tool, or wp_ladder). Included by botassist.cpp
// before BuildLadders, which calls LadderRulesApply once the ladders and the drawn points have their areas.
//   - "ladder x y z both|up|down|never" lines in Bin\botassist_nav\<map>.links: the ladder whose middle is there is taken both ways, only
//     going up, only going down, or not at all. botassist before 2.0.5 leaves the line alone.
//   - a Ladder drawn over one of the map's own ladders (Discord, 2026-12-23, cs_assault: two of them on the ladder to the roof, and the bots
//     bunched at its foot). To FindPath it was another way up, cheaper than the ladder itself and without its line of waiting bots, its lining
//     up in front or its count of falls: so it was taken every time, by all of them at once. It is that ladder now: where the ladder had no
//     floor at its foot or its top the drawn ends are those, and otherwise it only says which way it goes.
enum { LADDER_BOTH, LADDER_UP, LADDER_DOWN, LADDER_NEVER, LADDER_WAYS };
static const char* const LADDER_WAY_NAMES[LADDER_WAYS] = { "both", "up", "down", "never" };
static const float LADDER_RULE_NEAR = 40.0f, LADDER_DRAWN_NEAR = 96.0f,
    LADDER_LEARNED_TOP = 128.0f; // a recorded climb ends where the player landed, a few steps past the top
struct LadderRule
{
    V3 at{}; // the ladder's middle
    int way = LADDER_BOTH;
};
static std::vector<LadderRule> g_ladderRules;

static V3 LadderMiddle(const NavLadder& l) { return (l.lo + l.hi) * 0.5f; }
// the ladder is still in the map. Some go: the one up Hitchhiking's gate when the gate opens, and whoever hadn't climbed it by
// then pushed at the bare wall till the end of the round. (Another entity in the same place: the map was put back.) Others stay and
// stop being a ladder: the one beside it, once its bars are shot away (their contents go from ladder to empty)
static bool LadderStands(const NavLadder& l)
{
    auto is = [&](void* e) {
        const char* cls = ClassName(e);
        return cls && !strcmp(cls, "func_ladder") && F<int>(Vars(e), 0x120 /* skin */) != -1 /* CONTENTS_EMPTY */ &&
               Len(Vec((float*)(Vars(e) + EV_ABSMIN)) - l.lo) < 2.0f;
    };
    if (!l.ent || is(l.ent))
        return true;
    float now = Now();
    if (now >= l.lookAt || l.lookAt > now + 5.0f)
    {
        l.lookAt = now + 1.0f;
        void* found = nullptr;
        ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
            if (is(e))
                found = e;
        });
        if (found)
            l.ent = found;
        else if (!l.told)
        {
            l.told = true;
            Log("ladder at (%.0f %.0f %.0f) isn't one any more: gone or broken", l.lo.x, l.lo.y, l.lo.z);
        }
        return found != nullptr;
    }
    return false;
}
static bool LadderGoes(const NavLadder& l, bool up)
{
    return (l.way == LADDER_BOTH || l.way == (up ? LADDER_UP : LADDER_DOWN)) && LadderStands(l);
}

static bool LadderRuleRead(const char* line)
{
    LadderRule r;
    char way[16];
    if (sscanf(line, "ladder %f %f %f %15s", &r.at.x, &r.at.y, &r.at.z, way) != 4)
        return false;
    for (int i = 0; i < LADDER_WAYS; i++)
        if (!_stricmp(way, LADDER_WAY_NAMES[i]))
        {
            r.way = i;
            g_ladderRules.push_back(r);
            return true;
        }
    return false;
}

static void LadderRulesApply()
{
    for (NavLadder& l : g_ladders)
        for (const LadderRule& r : g_ladderRules)
            if (Len(LadderMiddle(l) - r.at) < LADDER_RULE_NEAR)
                l.way = r.way;
    auto joined = [](int a, int b) {
        for (int d = 0; d < 4; d++)
            for (int n : g_nav.areas[a].adj[d])
                if (n == b)
                    return true;
        return false;
    };
    // (the same floor, the one beside it, or a point in the strip by the wall the mesh leaves out)
    auto same = [&](const NavLinkPoint& p, int b) {
        if (p.area == b || (joined(p.area, b) && joined(b, p.area)))
            return true;
        const NavArea& a = g_nav.areas[b];
        float dx = max(max(a.lo[0] - p.pos.x, p.pos.x - a.hi[0]), 0.0f), dy = max(max(a.lo[1] - p.pos.y, p.pos.y - a.hi[1]), 0.0f);
        return (g_nav.areas[p.area].id >> 28) == 0xE && dx * dx + dy * dy < 48.0f * 48.0f && fabsf(AreaZ(a, p.pos.x, p.pos.y) - p.pos.z) < 24.0f;
    };
    auto gap = [](const NavLadder& l, V3 p) {
        float dx = max(max(l.lo.x - p.x, p.x - l.hi.x), 0.0f), dy = max(max(l.lo.y - p.y, p.y - l.hi.y), 0.0f);
        return sqrtf(dx * dx + dy * dy);
    };
    for (NavLink& k : g_links)
    {
        k.over = k.climbs = -1;
        if (k.kind != LINK_LADDER || k.made || g_linkPoints[k.a].area < 0 || g_linkPoints[k.b].area < 0)
            continue;
        bool aLow = g_linkPoints[k.a].pos.z <= g_linkPoints[k.b].pos.z;
        const NavLinkPoint& low = g_linkPoints[aLow ? k.a : k.b];
        const NavLinkPoint& high = g_linkPoints[aLow ? k.b : k.a];
        for (size_t i = 0; i < g_ladders.size() && k.climbs < 0; i++) // the map's ladder it goes up by, for when that one is gone
        {
            const NavLadder& l = g_ladders[i];
            if (gap(l, low.pos) <= 48.0f && gap(l, high.pos) <= 48.0f && low.pos.z < l.hi.z && high.pos.z > l.lo.z)
                k.climbs = (int)i;
        }
        // a climb from the players' recordings can begin or end halfway up, in the air: it's the ladder all the same. Left as a way
        // of its own it was the cheap one, with no turns and aimed past the ladder's side: ze_bloodcastle's first ladder
        // (#361), eight bots at its foot at once pushing each other off
        for (size_t i = 0; i < g_ladders.size() && k.over < 0 && k.learned; i++)
        {
            const NavLadder& l = g_ladders[i];
            if (l.bottom < 0 || l.top < 0 || l.hi.z - l.lo.z < 48.0f || gap(l, low.pos) > 48.0f || gap(l, high.pos) > LADDER_LEARNED_TOP ||
                low.pos.z < l.lo.z - 64.0f || low.pos.z > l.hi.z || high.pos.z > l.hi.z + 48.0f)
                continue;
            const NavArea& foot = g_nav.areas[l.bottom];
            bool inAir = (g_nav.areas[low.area].id >> 28) == 0xE && low.pos.z > AreaZ(foot, low.pos.x, low.pos.y) + 24.0f;
            if (inAir)
                k.over = (int)i; // (which way it was climbed says nothing about the other)
        }
        for (size_t i = 0; i < g_ladders.size() && k.over < 0; i++)
        {
            NavLadder& l = g_ladders[i];
            if (l.hi.z - l.lo.z < 48.0f || gap(l, low.pos) > LADDER_DRAWN_NEAR || gap(l, high.pos) > LADDER_DRAWN_NEAR ||
                fabsf(low.pos.z - l.lo.z) > 64.0f || high.pos.z < l.hi.z - 96.0f || high.pos.z > l.hi.z + 48.0f)
                continue;
            if (l.bottom < 0)
            {
                if (low.area == high.area || high.pos.z - low.pos.z < 40.0f)
                    continue;
                l.bottom = low.area, l.top = high.area;
                l.bottomPoint = low.pos, l.topPoint = high.pos;
                l.face = LadderFace(l);
            }
            else if (!same(low, l.bottom) || !same(high, l.top))
                continue; // it leads to other floors than the ladder's own: another way, as drawn
            k.over = (int)i;
            if (k.oneway && !k.learned && l.way == LADDER_BOTH)
                l.way = aLow ? LADDER_UP : LADDER_DOWN;
        }
    }
    static int reports = 0;
    if (reports < 40)
    {
        int ruled = 0, drawn = 0;
        for (const NavLadder& l : g_ladders)
            ruled += l.way != LADDER_BOTH;
        for (const NavLink& k : g_links)
            drawn += k.over >= 0;
        if (ruled || drawn)
        {
            reports++;
            Log("ladders (%s): %d with a direction of the player's, %d drawn over one of the map's (used as it)", g_nav.map.c_str(), ruled, drawn);
        }
    }
}
