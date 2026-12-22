// botassist: zombie bots of the PvP zombie modes that stand under a human take the way up to him, when the mesh has one.
// Included by botassist.cpp after modes/zombie_pile.inl (one translation unit: it uses the helpers defined before it).
//
// The game's AI walks its zombies over its own mesh, which has no ladders: a human up one was safe from them (play data of
// 2026-12-20, zm_forbidden: up to 27 of 30 zombies stood for minutes under a human whose platform a ladder 200 u away
// leads to). A zombie bot that stays ROUTE_WAIT s in one place under a human out of its reach looks for a way with
// botassist's own search (ladders, drawn links, lifts) and, if it takes any of those, walks it till it's at his height
// beside him. No way: the human ladder (zombie_pile.inl) is what's left.
static const float ROUTE_WAIT = 4.0f, ROUTE_STILL = 110.0f, ROUTE_UNDER = 450.0f, ROUTE_UP = 60.0f, ROUTE_TIME = 40.0f, ROUTE_REST = 12.0f;

struct ZombieRoute
{
    V3 at{};              // where it stands, since
    float since = -1, seen = -100;
    float tryAt = 0;      // not looked for again before
    void* human = nullptr; // on its way to him, since
    float from = 0;
};
static std::map<void*, ZombieRoute> g_routes;
static int g_routeLevel = -1;

// the human it stands under: the nearest one over its head and out of reach; a human it can get at (about its own height,
// close by) is the game's AI's
static void* RouteHuman(V3 feet)
{
    void* best = nullptr;
    float bestD = ROUTE_UNDER;
    for (const ZfPlayer& h : ZfPlayers())
    {
        if (h.zombie)
            continue;
        V3 f = PileFeet(h.e);
        float flat = Len2D(f - feet), up = f.z - feet.z;
        if (fabsf(up) < ROUTE_UP && flat < 700.0f)
            return nullptr;
        if (up >= ROUTE_UP && flat < bestD)
        {
            bestD = flat;
            best = h.e;
        }
    }
    return best;
}

static bool ZombieRouteStep(void* bot, BotState& st, float viewYaw, float& fwd, float& side, unsigned short& buttons)
{
    if (!PileMode() || !g_nav.ok)
        return false;
    float now = Now();
    if (g_routeLevel != g_nav.level)
    {
        g_routeLevel = g_nav.level;
        g_routes.clear();
    }
    unsigned char* q = (unsigned char*)PrivateOf(bot);
    ZombieRoute& r = g_routes[bot];
    bool onLadder = F<int>(Vars(bot), NAV_EV_MOVETYPE) == NAV_MOVETYPE_FLY;
    if (!q || !Readable(q, 0x2200) || !q[ZS_ZOMBIE] || !Alive(bot) || HeldStill(bot) || PileTaken(bot) ||
        (st.ordered && st.order != ORDER_INDEPENDENT) || now < r.seen || now - r.seen > 3.0f)
    {
        r = ZombieRoute{};
        r.seen = now;
        return false;
    }
    r.seen = now;
    V3 me = Origin(bot), feet = PileFeet(bot);
    if (r.human)
    {
        unsigned char* hq = (unsigned char*)PrivateOf(r.human);
        bool gone = !hq || !Readable(hq, 0x2200) || !Alive(r.human) || hq[ZS_ZOMBIE];
        V3 to = gone ? feet : PileFeet(r.human);
        bool there = !gone && !onLadder && fabsf(to.z - feet.z) < ROUTE_UP && Len2D(to - feet) < 300.0f;
        if (!onLadder && (gone || there || now - r.from > ROUTE_TIME || to.z < feet.z - ROUTE_UP))
        {
            static int reports = 0;
            if (reports++ < 60)
                Log("zombie route: '%s' %s after %.0f s", String(F<int>(Vars(bot), EV_NETNAME)),
                    there ? "is up beside the human" : gone ? "stops, the human is gone," : "gives up", now - r.from);
            r = ZombieRoute{};
            r.seen = now;
            r.tryAt = now + (there ? 3.0f : ROUTE_REST);
            st.path.clear();
            return false;
        }
        if (!gone)
            st.routeGoal = to + V3{ 0, 0, 36.0f };
        return HoldWalk(bot, st, viewYaw, st.routeGoal, 250.0f, fwd, side, buttons);
    }
    if (r.since < 0 || Len(feet - r.at) > ROUTE_STILL)
    {
        r.at = feet;
        r.since = now;
        return false;
    }
    if (now - r.since < ROUTE_WAIT || now < r.tryAt)
        return false;
    r.tryAt = now + 3.0f + Rnd() * 2.0f; // (not all of them in the same frame)
    void* human = RouteHuman(feet);
    if (!human || !PileGrounded(human))
        return false;
    std::vector<V3> way;
    V3 to = PileFeet(human);
    if (!FindPath(me, Origin(human), way) || way.empty() || fabsf(way.back().z - to.z) > 80.0f)
        return false;
    bool special = false; // a plain walk is the game's AI's: it knows it, and something else keeps it there
    for (int f : g_pathFlagsOut)
        special |= f != 0;
    if (!special)
        return false;
    r.human = human;
    r.from = now;
    st.routeGoal = to + V3{ 0, 0, 36.0f };
    static int reports = 0;
    if (reports++ < 60)
        Log("zombie route: '%s' at (%.0f %.0f %.0f) goes up to '%s', %.0f u above, by a way of %d points", String(F<int>(Vars(bot), EV_NETNAME)),
            feet.x, feet.y, feet.z, String(F<int>(Vars(human), EV_NETNAME)), to.z - feet.z, (int)way.size());
    return HoldWalk(bot, st, viewYaw, st.routeGoal, 250.0f, fwd, side, buttons);
}
