// ---------------------------------------------------------------- a way for the bots, drawn by walking it
// wp_record (Discord, 2027-01-01; as YaPB's): from there on, a point is left every WR_STEP units and where the way turns, joined to the
// one before: a walk, a crouch, a jump from where the feet left the floor to where they landed, a drop (one way) when that's far below.
// wp_record again saves them in the map's .links with the ones drawn by hand (wp_help); wp_record cancel throws them away.
// A point that's already there is used instead of leaving another beside it. The map's ladders are the bots' by themselves: the way is
// cut at one and goes on from its end.
static const float WR_STEP = 128, WR_TURN = 48, WR_SAME = 32;
static bool g_wrOn = false;
static int g_wrLevel = 0; // the map it's drawn on
static int g_wrPoints = 0, g_wrLast = -1; // how many there were; the last one of this way
static std::vector<NavLink> g_wrBefore;   // the links there were
static V3 g_wrDir, g_wrUp, g_wrSeen;      // the way's last direction; where the feet left the floor; the last place
static V3 g_wrClear;                      // the last place a body gets to straight from the last point
static bool g_wrAir = false, g_wrDuck = false;

static int WrPoint(V3 at)
{
    for (size_t i = 0; i < g_linkPoints.size(); i++)
        if (!g_linkPoints[i].made && Len(g_linkPoints[i].pos - at) < WR_SAME)
            return (int)i;
    NavLinkPoint p;
    p.pos = at;
    g_linkPoints.push_back(p);
    return (int)g_linkPoints.size() - 1;
}

// whether a body goes straight from the last point to here (a low one, a step above the floor: stairs are no wall)
static bool WrStraight(void* e, V3 at)
{
    V3 from = g_linkPoints[g_wrLast].pos;
    float a[3] = { from.x, from.y, from.z + 37 }, b[3] = { at.x, at.y, at.z + 37 };
    TraceResult tr;
    memset(&tr, 0, sizeof(tr));
    if (!g_TraceHull)
        return true;
    g_TraceHull(a, b, 1, 3 /* head_hull */, e, &tr);
    return tr.flFraction >= 1 || tr.fStartSolid;
}

static void WrGo(V3 at, int kind)
{
    const int from = g_wrLast, to = WrPoint(at);
    g_wrLast = to;
    g_wrClear = at;
    if (from < 0 || from == to || kind < 0)
        return;
    const V3 a = g_linkPoints[from].pos, b = g_linkPoints[to].pos;
    g_wrDir = b - a;
    for (auto& k : g_links)
        if ((k.a == from && k.b == to) || (k.a == to && k.b == from))
        {
            if (k.a == to && k.oneway) // (walked back: both ways then)
                k.oneway = false;
            return;
        }
    NavLink k;
    k.a = from, k.b = to, k.kind = kind, k.oneway = kind == LINK_DROP || (kind == LINK_JUMP && b.z < a.z - 45);
    g_links.push_back(k);
}

static void WrEnd(const char* why)
{
    g_wrOn = false;
    g_linkLast = g_wrLast, g_linkPrev = -1;
    if (LinksSave())
        Con("The way is drawn%s: %d new points, %d new links. wp_show shows them, wp_unlink and wp_del take one away.\n", why,
            (int)g_linkPoints.size() - g_wrPoints, (int)(g_links.size() - g_wrBefore.size()));
}

static void CmdWpRecord()
{
    void* e = NavToolsPlayer();
    if (!e)
        return;
    const char* k = g_CmdArgv(1);
    if (k && !_stricmp(k, "cancel"))
    {
        if (g_wrOn)
        {
            g_linkPoints.resize((std::min)((size_t)g_wrPoints, g_linkPoints.size()));
            g_links = g_wrBefore;
        }
        Con(g_wrOn ? "Nothing of this way was kept.\n" : "Nothing is being drawn.\n");
        g_wrOn = false;
        return;
    }
    if (g_wrOn)
    {
        WrEnd("");
        return;
    }
    g_wrLevel = g_nav.level;
    g_wrOn = true, g_wrAir = false, g_wrDuck = false;
    g_wrPoints = (int)g_linkPoints.size(), g_wrBefore = g_links, g_wrLast = -1;
    g_wrDir = V3{ 0, 0, 0 }, g_wrSeen = FeetOf(e);
    g_linksShow = true;
    Con("Walk the way the bots should know: it's drawn behind you. wp_record again keeps it, wp_record cancel doesn't.\n");
}

// once a frame (NavToolsFrame)
static void WrFrame(void* e)
{
    if (!g_wrOn)
        return;
    if ((int)g_linkPoints.size() < g_wrPoints || (int)g_linkPoints.size() > g_wrPoints + 600) // (another map, wp_clear; or far too long)
    {
        if ((int)g_linkPoints.size() < g_wrPoints)
            g_wrOn = false;
        else
            WrEnd(" as far as it can go");
        return;
    }
    if (g_wrLevel != g_nav.level)
    {
        g_wrOn = false;
        return;
    }
    if (g_wrLast >= (int)g_linkPoints.size()) // (wp_del meanwhile)
        g_wrLast = -1;
    const V3 at = FeetOf(e);
    const int flags = F<int>(Vars(e), EV_FLAGS);
    if (!Alive(e) || Len(at - g_wrSeen) > 200) // (dead, or taken somewhere else)
    {
        g_wrLast = -1, g_wrAir = true, g_wrUp = at, g_wrSeen = at;
        return;
    }
    const V3 before = g_wrSeen;
    g_wrSeen = at;
    if (F<int>(Vars(e), 0x118 /* movetype */) == 5 /* on a ladder */)
    {
        if (g_wrLast >= 0 && !g_wrAir)
            WrGo(before, g_wrDuck ? LINK_CROUCH : LINK_WALK);
        g_wrLast = -1, g_wrAir = true, g_wrUp = at;
        return;
    }
    const bool ground = (flags & 0x200) != 0, duck = (flags & 0x4000) != 0;
    if (!ground)
    {
        if (!g_wrAir)
            g_wrAir = true, g_wrUp = before;
        return;
    }
    if (g_wrAir)
    {
        g_wrAir = false;
        V3 d = at - g_wrUp;
        const float flat = sqrtf(d.x * d.x + d.y * d.y);
        if (g_wrLast >= 0 && fabsf(d.z) <= 18 && flat < 40) // (a hop on the spot, a step)
            return;
        if (g_wrLast >= 0 && Len(g_linkPoints[g_wrLast].pos - g_wrUp) > WR_SAME)
            WrGo(g_wrUp, g_wrDuck ? LINK_CROUCH : LINK_WALK);
        // (stairs walked down and a short fall off a kerb leave the floor too: nobody has to jump there)
        WrGo(at, d.z < -64 ? LINK_DROP : d.z < 0 && flat < 64 ? LINK_WALK : LINK_JUMP);
        g_wrDuck = duck;
        return;
    }
    if (g_wrLast < 0)
    {
        WrGo(at, -1);
        g_wrDuck = duck;
        return;
    }
    if (!WrStraight(e, at) && Len(g_wrClear - g_linkPoints[g_wrLast].pos) > WR_SAME) // (round a corner: a point at it)
        WrGo(g_wrClear, g_wrDuck ? LINK_CROUCH : LINK_WALK);
    g_wrClear = at;
    V3 d = at - g_linkPoints[g_wrLast].pos;
    const float len = Len(d), was = Len(g_wrDir);
    const bool turned = len > WR_TURN && was > 1 && (d.x * g_wrDir.x + d.y * g_wrDir.y + d.z * g_wrDir.z) < 0.82f * len * was;
    if (len >= WR_STEP || turned || (duck != g_wrDuck && len > WR_SAME))
        WrGo(at, g_wrDuck || duck ? LINK_CROUCH : LINK_WALK);
    if (duck != g_wrDuck)
        g_wrDuck = duck;
}
