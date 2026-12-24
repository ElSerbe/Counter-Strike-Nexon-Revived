// Glass and panels too tough for bots to break on their way (break_way.inl, over 400 health: the cockpit of dm_airport's plane,
// 1500, a window there, 2500). The meshes go through them as if they were open, and each link through one was learnt by itself,
// for 90 s: a bot danced in front of the plane's for a minute and a half. The first bot stopped by one closes every link
// through it, until somebody breaks it.
static const float NAV_TOUGH_HEALTH = 400.0f; // = BREAK_WAY_HEALTH

struct NavTough
{
    void* ent;
    int cls;
    std::vector<std::pair<int, int>> links;
};
static std::vector<NavTough> g_navTough;
static std::set<std::pair<int, int>> g_navToughLinks;
static int g_navToughLevel = -1;
static bool BreakWayMode(); // break_way.inl: the modes without code of their own for what's in the way

static bool NavToughThing(void* ent)
{
    const char* cls = ent ? ClassName(ent) : nullptr;
    if (!cls || strcmp(cls, "func_breakable") || !BreakWayMode())
        return false;
    unsigned char* v = Vars(ent);
    return F<int>(v, EV_SOLID) && F<float>(v, EV_TAKEDAMAGE) != 0.0f && F<float>(v, EV_HEALTH) > NAV_TOUGH_HEALTH;
}

static void NavToughRebuild()
{
    g_navToughLinks.clear();
    for (const NavTough& t : g_navTough)
        g_navToughLinks.insert(t.links.begin(), t.links.end());
}

// NavBlockNote: a bot's body ran into ent
static void NavToughNote(void* ent)
{
    if (g_navToughLevel != g_nav.level)
        g_navToughLevel = g_nav.level, g_navTough.clear(), g_navToughLinks.clear();
    if (!NavToughThing(ent))
        return;
    for (const NavTough& t : g_navTough)
        if (t.ent == ent)
            return;
    NavTough t{ ent, F<int>(Vars(ent), EV_CLASSNAME) };
    NavLinksThrough(ent, [&](int from, int, int to) { t.links.push_back({ from, to }); });
    const char* model = String(F<int>(Vars(ent), 0xc8));
    if (!t.links.empty() && g_navBlockReports++ < 100)
        Log("blocked: func_breakable %s, %.0f health, is too tough to break on the way: %d links through it closed until it's broken", model ? model : "",
            F<float>(Vars(ent), EV_HEALTH), (int)t.links.size());
    g_navTough.push_back(t);
    NavToughRebuild();
}

// before a path: the broken ones open their links
static void NavToughPrune()
{
    if (g_navToughLevel != g_nav.level || g_navTough.empty())
        return;
    size_t was = g_navTough.size();
    for (size_t i = g_navTough.size(); i-- > 0;)
    {
        unsigned char* v = Vars(g_navTough[i].ent);
        if (!v || F<int>(v, EV_CLASSNAME) != g_navTough[i].cls || !F<int>(v, EV_SOLID))
            g_navTough.erase(g_navTough.begin() + i);
    }
    if (g_navTough.size() != was)
        NavToughRebuild();
}

static bool NavToughBlocks(int from, int to)
{
    return !g_navToughLinks.empty() && g_navToughLevel == g_nav.level && g_navToughLinks.count({ from, to });
}
