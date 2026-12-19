// nav_reach: the cost of the path searches (issue #256: frames of 250 ms with the bots' moves at 140-170 ms, bots going for
// somebody in a part of the map no way leads to). A search for a goal out of reach walks the whole part of the mesh the bot
// is in before it gives up, every second, for every bot. Now the areas it walked are kept for a while: anybody starting in
// them knows at once that a goal outside them is out of reach (and, when as close as possible is wanted, which area is the
// closest). And a frame that already spent NAV_REACH_BUDGET on searches leaves the rest, for the bots that still have a path
// to about the same place, to the next frames.
static const float NAV_REACH_TIME = 4.0f;      // doors open, floors break, ladders come: not for long
static const double NAV_REACH_BUDGET = 0.008;  // s
struct NavReach
{
    std::vector<char> in;
    int gen = -1, level = -1;
    float at = -100;
};
static NavReach g_navReach[4];
static float g_navReachFrame = -1;
static double g_navReachSpent = 0;

static const NavReach* NavReachFind(int start, int goal, float now)
{
    if (NavAreaHurts(goal))
        return nullptr; // (a search enters a hurting area only when it's the goal: never in the kept ones)
    for (auto& r : g_navReach)
        if (r.gen == g_navGen && r.level == g_nav.level && now >= r.at && now - r.at < NAV_REACH_TIME && r.in.size() == g_nav.areas.size() &&
            r.in[start] && !r.in[goal])
            return &r;
    return nullptr;
}

static int NavReachClosest(const NavReach& r, int start, V3 to)
{
    int closest = -1;
    float best = Len(g_nav.areas[start].center - to);
    for (size_t i = 0; i < r.in.size(); i++)
        if (r.in[i] && (int)i != start)
        {
            float d = Len(g_nav.areas[i].center - to);
            if (d < best)
                best = d, closest = (int)i;
        }
    return closest;
}

static void NavReachKeep(const std::vector<char>& closed, float now)
{
    NavReach* old = &g_navReach[0];
    for (auto& r : g_navReach)
        if (r.at > now || r.at < old->at)
            old = &r;
    old->in = closed;
    old->gen = g_navGen;
    old->level = g_nav.level;
    old->at = now;
}

static void NavReachSpent(double sec)
{
    float now = Now();
    if (now != g_navReachFrame)
        g_navReachFrame = now, g_navReachSpent = 0;
    g_navReachSpent += sec;
}
static bool NavReachBusy(float now) { return now == g_navReachFrame && g_navReachSpent > NAV_REACH_BUDGET; }
