// What the plugin of an "Other" mode (other_modes.inl) can tell the AI players, who don't know its rules, and ask about the
// map. All of it through variables of the console, which a plugin creates and any plugin can write (csnz_modes.inc has the
// functions):
//   csnz_places  the plugin leaves "?" there: botassist answers with up to 8 open places that are about as far from one side's
//                spawns as from the other's, the best first, "x y z;x y z;..." ("none": the map has no navigation mesh)
//   csnz_goal    where the match is, "x y z radius kind", or "" for nowhere. The bots who aren't fighting go there. Kind 0: and
//                then do as they like, 1: and stay in it, watching the ways in, 2: like 0, but outside it hurts: they
//                go in even while they fight
//   csnz_goal_t, csnz_goal_ct  the same for one side only, instead of csnz_goal
struct OmGoal
{
    V3 at{};
    float radius = 0;
    int kind = 0;
    int number = 0; // changes with the place
    std::string text;
};
static OmGoal g_omGoals[3]; // everybody's, the Terrorists', the Counter-Terrorists'
struct OmBot
{
    V3 spot{};
    float spotUntil = 0, lookAt = 0, lookYaw = 0, viewYaw = 0, frameAt = -1, drivenAt = -1;
    int number = -1;
    bool going = false, duck = false;
};
static std::map<void*, OmBot> g_omBots;

static bool OmDriven(void* bot)
{
    auto it = g_omBots.find(bot);
    return it != g_omBots.end() && it->second.drivenAt == Now();
}

// ---- the places of the map

// how far everything is from some places, walking
static std::vector<float> OmFar(const std::vector<V3>& from)
{
    size_t n = g_nav.areas.size();
    std::vector<float> walk(n, 1e30f);
    typedef std::pair<float, int> Node;
    std::priority_queue<Node, std::vector<Node>, std::greater<Node>> open;
    for (V3 p : from)
    {
        int a = AreaAt(p);
        if (a >= 0 && walk[a] > 0)
            walk[a] = 0, open.push({ 0.0f, a });
    }
    while (!open.empty())
    {
        Node cur = open.top();
        open.pop();
        if (cur.first > walk[cur.second])
            continue;
        const NavArea& a = g_nav.areas[cur.second];
        for (int d = 0; d < 4; d++)
            for (int nb : a.adj[d])
            {
                float c = cur.first + Len(g_nav.areas[nb].center - a.center);
                if (c < walk[nb] && !NavAreaHurts(nb) && a.center.z - g_nav.areas[nb].center.z < 200.0f)
                    walk[nb] = c, open.push({ c, nb });
            }
    }
    return walk;
}

static int g_omPlacesTold = -1;
static std::string OmPlaces()
{
    LoadNav();
    if (!g_nav.ok || g_nav.areas.empty())
        return "none";
    std::vector<V3> spawns[2];
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        const char* cls = ClassName(e);
        if (cls && !strcmp(cls, "info_player_deathmatch"))
            spawns[0].push_back(Origin(e));
        else if (cls && !strcmp(cls, "info_player_start"))
            spawns[1].push_back(Origin(e));
    });
    // (points nobody can walk from, or none: where the players are)
    std::vector<float> t = OmFar(spawns[0]), ct = OmFar(spawns[1]);
    auto reached = [](const std::vector<float>& w) { return std::count_if(w.begin(), w.end(), [](float c) { return c < 1e29f; }); };
    size_t from[2] = { (size_t)reached(t), (size_t)reached(ct) };
    if (from[0] < 5 || from[1] < 5)
    {
        std::vector<V3> live[3];
        ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
            if ((F<int>(Vars(e), EV_FLAGS) & (FL_CLIENT | FL_FAKECLIENT)) && Alive(e))
                live[TeamOf(e) == 1 ? 1 : 2].push_back(Origin(e)), live[0].push_back(Origin(e));
        });
        for (int i = 0; i < 2; i++)
            if (from[i] < 5)
                (i ? ct : t) = OmFar(live[i + 1].empty() ? live[0] : live[i + 1]);
        if (live[0].empty() && Now() < 15.0f)
            return "?"; // (nobody yet: later)
    }
    if (g_omPlacesTold != g_nav.level)
        Log("Other modes: %d and %d spawn points, %d and %d of the mesh's %d areas can be reached from them", (int)spawns[0].size(), (int)spawns[1].size(),
            (int)from[0], (int)from[1], (int)g_nav.areas.size());
    g_omPlacesTold = g_nav.level;
    struct Place
    {
        V3 at;
        float score;
    };
    std::vector<Place> all;
    size_t n = min(g_nav.areas.size(), g_navBaseAreas ? g_navBaseAreas : g_nav.areas.size());
    float most = 1;
    for (size_t i = 0; i < n; i++)
        if (t[i] < 1e29f && ct[i] < 1e29f)
            most = max(most, t[i] + ct[i]);
    for (size_t i = 0; i < n; i++)
    {
        const NavArea& a = g_nav.areas[i];
        if (t[i] > 1e29f || ct[i] > 1e29f || (a.attr & NAV_CROUCH) || NavAreaHurts((int)i) || a.hi[0] - a.lo[0] < 48.0f || a.hi[1] - a.lo[1] < 48.0f)
            continue;
        float room = 0; // the floor around it
        AreasNear(a.center, 220.0f, [&](int k) {
            const NavArea& o = g_nav.areas[k];
            float x = min(o.hi[0], a.center.x + 220.0f) - max(o.lo[0], a.center.x - 220.0f);
            float y = min(o.hi[1], a.center.y + 220.0f) - max(o.lo[1], a.center.y - 220.0f);
            if (x > 0 && y > 0 && fabsf(o.center.z - a.center.z) < 60.0f && !NavAreaHurts(k))
                room += x * y;
        });
        room /= 440.0f * 440.0f;
        if (room < 0.3f)
            continue;
        float sum = max(t[i] + ct[i], 1.0f), even = fabsf(t[i] - ct[i]) / sum;
        float door = max(0.0f, 1.0f - min(t[i], ct[i]) / 700.0f); // (next to where somebody comes in)
        all.push_back({ V3{ a.center.x, a.center.y, AreaZ(a, a.center.x, a.center.y) + 36.0f }, min(room, 0.9f) - even * 2.5f - sum / most * 0.5f - door * 1.5f });
    }
    std::sort(all.begin(), all.end(), [](const Place& a, const Place& b) { return a.score > b.score; });
    std::vector<V3> chosen;
    for (float apart : { 900.0f, 600.0f, 350.0f })
        for (auto& p : all)
        {
            bool near_ = false;
            for (V3 c : chosen)
                near_ = near_ || Len(c - p.at) < apart;
            if (!near_ && chosen.size() < 8 && (chosen.empty() || p.score > all[0].score - 1.2f))
                chosen.push_back(p.at);
        }
    std::string out;
    for (V3 c : chosen)
    {
        char one[64];
        snprintf(one, sizeof(one), "%s%.0f %.0f %.0f", out.empty() ? "" : ";", c.x, c.y, c.z);
        out += one;
    }
    Log("Other modes: %d places on %s: %s", (int)chosen.size(), g_nav.map.c_str(), out.c_str());
    return out.empty() ? "none" : out;
}

// the plugin's variables, some times a second (OmFrame)
static void OmReadGoals()
{
    static const char* const NAMES[3] = { "csnz_goal", "csnz_goal_t", "csnz_goal_ct" };
    static int number = 0;
    for (int i = 0; i < 3; i++)
    {
        const char* v = g_CVarGetString(NAMES[i]);
        std::string text = v ? v : "";
        OmGoal& g = g_omGoals[i];
        if (text == g.text)
            continue;
        g.text = text;
        V3 at{};
        float radius = 0;
        int kind = 0;
        if (sscanf_s(text.c_str(), "%f %f %f %f %d", &at.x, &at.y, &at.z, &radius, &kind) < 4 || radius < 1.0f)
            radius = 0;
        if (radius > 0 && (g.radius <= 0 || Len(at - g.at) > 32.0f)) // (a zone that shrinks is the same place)
            g.number = ++number;
        g.at = at, g.radius = radius, g.kind = kind;
    }
    const char* places = g_CVarGetString("csnz_places");
    if (places && !strcmp(places, "?"))
        SetCvar("csnz_places", OmPlaces().c_str());
}

static void OmForgetGoals()
{
    for (auto& g : g_omGoals)
        g = OmGoal();
    g_omBots.clear();
}

// ---- the bots

// somewhere in it to stand
static V3 OmSpot(const OmGoal& g)
{
    V3 best = g.at;
    int seen = 0;
    float r = min(g.radius * 0.7f, 600.0f);
    AreasNear(g.at, r, [&](int i) {
        const NavArea& a = g_nav.areas[i];
        if (fabsf(a.center.z + 36.0f - g.at.z) > 90.0f || (a.attr & NAV_CROUCH) || NavAreaHurts(i))
            return;
        // a point of the area that is inside
        V3 p{ a.lo[0] + (a.hi[0] - a.lo[0]) * (0.2f + 0.6f * Rnd()), a.lo[1] + (a.hi[1] - a.lo[1]) * (0.2f + 0.6f * Rnd()), 0 };
        p.z = AreaZ(a, p.x, p.y) + 36.0f;
        if (Len2D(p - g.at) < r && rand() % ++seen == 0)
            best = p;
    });
    return best;
}

static bool OrderWalk(void* bot, BotState& st, V3 goal, float arrive, float viewYaw, float& fwd, float& side, unsigned short& buttons); // botassist.cpp
static bool DriveOmGoal(void* bot, BotState& st, float& yaw, float& pitch, float& fwd, float& side, unsigned short& buttons)
{
    int team = TeamOf(bot);
    const OmGoal& g = (team == 1 || team == 2) && g_omGoals[team].radius > 0 ? g_omGoals[team] : g_omGoals[0];
    if (g.radius <= 0 || !g_nav.ok || (st.ordered && st.order != ORDER_INDEPENDENT))
        return false;
    unsigned char* p = (unsigned char*)PrivateOf(bot);
    if (!p || !Readable(p, 0x5aa0) || F<float>(Vars(bot), EV_MAXSPEED) <= 1.0f || (F<int>(Vars(bot), EV_FLAGS) & FL_FROZEN))
        return false;
    OmBot& b = g_omBots[bot];
    float now = Now(), dt = now - b.frameAt;
    V3 me = Origin(bot), eye = Eye(bot);
    if (dt < 0 || dt > 0.5f || b.number != g.number)
    {
        if (dt < 0 || dt > 0.5f)
            b.viewYaw = yaw;
        dt = 0.016f;
        b.number = g.number;
        b.going = true;
        b.spot = OmSpot(g);
        b.spotUntil = now + 8.0f + Rnd() * 8.0f;
    }
    b.frameAt = now;
    float away = Len2D(me - g.at);
    bool inside = away < g.radius && (g.kind != 1 || fabsf(me.z - g.at.z) < 100.0f);
    bool ladder = F<int>(Vars(bot), EV_MOVETYPE) == MOVETYPE_FLY || st.climbing || now < st.ladderWaitUntil || now < st.exitHoldUntil ||
                  now < st.climbDismountUntil;
    if (!inside)
        b.going = true;
    else if (b.going && away < g.radius * 0.6f && g.kind != 1)
        b.going = false;
    bool fights = p[WT_ATTACKING] && p[WT_ENEMY_SEEN];
    if (fights && !ladder && (inside || g.kind != 2))
    {
        b.viewYaw = yaw;
        return false; // the game's AI fights
    }
    if (!b.going && !ladder && g.kind != 1)
        return false; // in it: as it likes
    if (now >= b.spotUntil && inside)
    {
        b.spotUntil = now + 6.0f + Rnd() * 8.0f;
        b.spot = OmSpot(g);
        b.duck = rand() % 4 == 0;
    }
    b.drivenAt = now;
    buttons &= ~(IN_JUMP | IN_DUCK); // (the game's AI's, on its own way)
    float view = fights || ladder ? yaw : b.viewYaw, f = 0, s = 0;
    bool moves = OrderWalk(bot, st, b.spot, 40.0f, view, f, s, buttons);
    fwd = f, side = s;
    if (fights || ladder)
    {
        b.viewYaw = yaw;
        return true; // (its own view)
    }
    float want, turn = 360.0f;
    if (moves)
        want = view + atan2f(-s, f) * RAD;
    else
    {
        // there: it watches the ways in
        if (now >= b.lookAt)
        {
            b.lookAt = now + 1.2f + Rnd() * 2.2f;
            b.lookYaw = OpenYaw(bot, eye, YawOf(me - g.at) + (Rnd() - 0.5f) * 200.0f);
        }
        want = b.lookYaw;
        turn = 200.0f;
        if (b.duck)
            buttons |= IN_DUCK;
    }
    float old = b.viewYaw;
    b.viewYaw = Approach(b.viewYaw, want, turn * dt);
    if (moves)
        GgTurnMoves(old, b.viewYaw, fwd, side);
    yaw = AngleDiff(b.viewYaw, 0.0f);
    pitch = 0;
    return true;
}
