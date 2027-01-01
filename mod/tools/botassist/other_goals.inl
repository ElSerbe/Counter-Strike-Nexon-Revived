// What the plugin of an "Other" mode (other_modes.inl) can tell the AI players, who don't know its rules, and ask about the
// map. All of it through variables of the console, which a plugin creates and any plugin can write (csnz_modes.inc has the
// functions):
//   csnz_places  the plugin leaves "?" there: botassist answers with up to 8 open places that are about as far from one side's
//                spawns as from the other's, the best first, "x y z;x y z;..." ("none": the map has no navigation mesh)
//   csnz_goal    where the match is, "x y z radius kind", or "" for nowhere. The bots who aren't fighting go there. Kind 0: and
//                then do as they like, 1: and stay in it, watching the ways in, 2: like 0, but outside it hurts: they
//                go in even while they fight
//   csnz_goal_t, csnz_goal_ct  the same for one side only, instead of csnz_goal
//   csnz_goals   the same for one bot each, instead of all those: "number x y z radius kind;number ...". Kind 3: it goes there and
//                stays, without fighting and without looking for a better place. Kind 4: it gets away from there, out of the radius
//   csnz_peace   "a b", two numbers with a bit for each player (1 for the first): a, those no AI player attacks; b, the AI players
//                who attack nobody
//   csnz_places  "?hide": up to 24 corners out of the way, far from both sides' spawns
//   csnz_places  "?spread": up to 40 places all over the map, apart from each other (what is found or falls from the sky)
//   csnz_places  "?near x y z from to": up to 16 places to stand at, apart from each other, that far from that point walking
//   csnz_places  "?way": the way from the Terrorists' start to the Counter-Terrorists', for something with wheels (other_way.inl)
//   csnz_aim     how a gun is fired in this mode, words with spaces between: "head 0.6" (at the head, that part of the times),
//                "lead 2200 0.35" (what it fires goes at that speed and falls with that part of the gravity: ahead of who runs, and
//                higher the farther) (other_aim.inl)
//   csnz_squads  a character for each player (the first is player 1): those with the same one aren't enemies for the AI players,
//                even in Deathmatch; "0" is nobody's
struct OmGoal
{
    V3 at{};
    float radius = 0;
    int kind = 0;
    int number = 0; // changes with the place
    std::string text;
};
static OmGoal g_omGoals[3]; // everybody's, the Terrorists', the Counter-Terrorists'
static OmGoal g_omOwn[33];  // one player's
static unsigned g_omZombies = 0; // who a plugin has made a zombie (csnz_zombie.inc)
static unsigned g_omPeace[2]; // nobody attacks them, they attack nobody
struct OmBot
{
    V3 spot{};
    float spotUntil = 0, lookAt = 0, lookYaw = 0, viewYaw = 0, frameAt = -1, drivenAt = -1;
    int number = -1;
    bool going = false, duck = false;
};
static std::map<void*, OmBot> g_omBots;
static char g_omSquad[33]; // by player number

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
static std::string OmPlaces(bool hide)
{
    LoadNav();
    UpdateHurtZones();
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
        float score, even; // (0: as far from one side as from the other; 1: at the door of one)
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
        if (t[i] > 1e29f || ct[i] > 1e29f || NavAreaHurts((int)i))
            continue;
        if (!hide && ((a.attr & NAV_CROUCH) || a.hi[0] - a.lo[0] < 48.0f || a.hi[1] - a.lo[1] < 48.0f))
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
        if (hide)
        {
            float gone = min(min(t[i], ct[i]) / 1500.0f, 1.0f); // (not the first thing whoever looks for them sees)
            all.push_back({ V3{ a.center.x, a.center.y, AreaZ(a, a.center.x, a.center.y) + 36.0f }, gone - room * 1.5f + Rnd() * 0.5f, 0.0f });
            continue;
        }
        if (room < 0.3f)
            continue;
        float sum = max(t[i] + ct[i], 1.0f), even = fabsf(t[i] - ct[i]) / sum;
        float door = max(0.0f, 1.0f - min(t[i], ct[i]) / 700.0f); // (next to where somebody comes in)
        all.push_back({ V3{ a.center.x, a.center.y, AreaZ(a, a.center.x, a.center.y) + 36.0f }, min(room, 0.9f) - even * 2.5f - sum / most * 0.5f - door * 1.5f, even });
    }
    std::sort(all.begin(), all.end(), [](const Place& a, const Place& b) { return a.score > b.score; });
    std::vector<V3> chosen;
    size_t want = hide ? 24 : 8;
    for (float apart : { hide ? 700.0f : 900.0f, hide ? 400.0f : 600.0f, hide ? 200.0f : 350.0f })
        for (auto& p : all)
        {
            bool near_ = false;
            for (V3 c : chosen)
                near_ = near_ || Len(c - p.at) < apart;
            // (one side's own ground only when there's hardly anything else)
            if (!near_ && chosen.size() < want && (chosen.empty() || p.score > all[0].score - 1.2f) && (p.even < 0.35f || chosen.size() < 3))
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

// "?spread"
static std::string OmPlacesSpread()
{
    LoadNav();
    UpdateHurtZones();
    if (!g_nav.ok || g_nav.areas.empty())
        return "none";
    // (from where somebody comes in, or from where somebody is)
    std::vector<V3> starts, live;
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        const char* cls = ClassName(e);
        if (cls && (!strcmp(cls, "info_player_deathmatch") || !strcmp(cls, "info_player_start")))
            starts.push_back(Origin(e));
        if ((F<int>(Vars(e), EV_FLAGS) & (FL_CLIENT | FL_FAKECLIENT)) && Alive(e))
            live.push_back(Origin(e));
    });
    auto reached = [](const std::vector<float>& w) { return std::count_if(w.begin(), w.end(), [](float c) { return c < 1e29f; }); };
    std::vector<float> walk = OmFar(starts);
    if (reached(walk) < 5)
    {
        if (live.empty() && Now() < 15.0f)
            return "?spread"; // (nobody yet: later)
        walk = OmFar(live);
    }
    std::vector<V3> all, chosen;
    size_t n = min(g_nav.areas.size(), g_navBaseAreas ? g_navBaseAreas : g_nav.areas.size());
    for (size_t i = 0; i < n; i++)
    {
        const NavArea& a = g_nav.areas[i];
        if (walk[i] > 1e29f || (a.attr & NAV_CROUCH) || NavAreaHurts((int)i) || a.hi[0] - a.lo[0] < 48.0f || a.hi[1] - a.lo[1] < 48.0f)
            continue;
        all.push_back(V3{ a.center.x, a.center.y, AreaZ(a, a.center.x, a.center.y) + 36.0f });
    }
    for (size_t i = all.size(); i > 1; i--)
        std::swap(all[i - 1], all[rand() % i]);
    for (float apart : { 700.0f, 500.0f, 350.0f, 250.0f })
        for (V3 at : all)
        {
            bool near_ = false;
            for (V3 c : chosen)
                near_ = near_ || Len(c - at) < apart;
            if (!near_ && chosen.size() < 40)
                chosen.push_back(at);
        }
    std::string out;
    for (V3 c : chosen)
    {
        char one[64];
        snprintf(one, sizeof(one), "%s%.0f %.0f %.0f", out.empty() ? "" : ";", c.x, c.y, c.z);
        out += one;
    }
    Log("Other modes: %d places all over %s", (int)chosen.size(), g_nav.map.c_str());
    return out.empty() ? "none" : out;
}

// "?near x y z from to"
static std::string OmPlacesNear(const char* ask)
{
    V3 p{};
    float from = 0, to = 0;
    LoadNav();
    UpdateHurtZones();
    if (!g_nav.ok || g_nav.areas.empty() || sscanf_s(ask, "%f %f %f %f %f", &p.x, &p.y, &p.z, &from, &to) != 5)
        return "none";
    std::vector<float> walk = OmFar({ p });
    std::vector<V3> all, chosen;
    size_t n = min(g_nav.areas.size(), g_navBaseAreas ? g_navBaseAreas : g_nav.areas.size());
    for (size_t i = 0; i < n; i++)
    {
        const NavArea& a = g_nav.areas[i];
        if (walk[i] < from || walk[i] > to || (a.attr & NAV_CROUCH) || NavAreaHurts((int)i) || a.hi[0] - a.lo[0] < 40.0f || a.hi[1] - a.lo[1] < 40.0f)
            continue;
        // (a big area has more than one place)
        int nx = min(3, 1 + (int)((a.hi[0] - a.lo[0]) / 160.0f)), ny = min(3, 1 + (int)((a.hi[1] - a.lo[1]) / 160.0f));
        for (int x = 0; x < nx; x++)
            for (int y = 0; y < ny; y++)
            {
                V3 at{ a.lo[0] + (a.hi[0] - a.lo[0]) * (x + 0.5f) / nx, a.lo[1] + (a.hi[1] - a.lo[1]) * (y + 0.5f) / ny, 0 };
                at.z = AreaZ(a, at.x, at.y) + 37.0f;
                all.push_back(at);
            }
    }
    for (size_t i = all.size(); i > 1; i--)
        std::swap(all[i - 1], all[rand() % i]);
    for (float apart : { to * 0.4f, to * 0.25f, to * 0.12f, 60.0f })
        for (V3 at : all)
        {
            bool near_ = false;
            for (V3 c : chosen)
                near_ = near_ || Len(c - at) < (std::max)(apart, 60.0f);
            if (!near_ && chosen.size() < 16)
                chosen.push_back(at);
        }
    std::string out;
    for (V3 c : chosen)
    {
        char one[64];
        snprintf(one, sizeof(one), "%s%.0f %.0f %.0f", out.empty() ? "" : ";", c.x, c.y, c.z);
        out += one;
    }
    Log("Other modes: %d places from %.0f to %.0f units of (%.0f %.0f %.0f)", (int)chosen.size(), from, to, p.x, p.y, p.z);
    return out.empty() ? "none" : out;
}

#include "other_way.inl" // "?way": from one side's start to the other's, for something with wheels

// Whether a bot sees somebody (CCSBot::IsVisible, thiscall, the player, whether only ahead, 0, which parts): the game's AI asks it
// of everybody of the other side, and whoever it doesn't see it doesn't attack
static const DWORD MP_BOT_SEES = 0x11311ff0;
typedef bool(__fastcall* OmSeesFn)(unsigned char* me, void*, unsigned char* other, int ahead, int, unsigned char* parts);
static OmSeesFn g_omSees;

static bool OmIsZombie(int i) { return g_omPlaying && (g_omZombies >> (i & 31) & 1); }
static bool OmTruces() { return g_omPlaying && (g_omPeace[0] | g_omPeace[1] | (unsigned char)g_omSquad[0]); }

static int OmNumber(unsigned char* player)
{
    void* v = *(void**)(player + 8); // (its entvars: pContainingEntity)
    void* e = v ? *(void**)((unsigned char*)v + 0x238) : nullptr;
    int i = e ? g_IndexOfEdict(e) : 0;
    return i >= 1 && i <= 32 ? i : 0;
}

static bool OmPeaceBetween(int me, int it)
{
    return (me && (g_omPeace[1] >> (me - 1) & 1)) || (it && (g_omPeace[0] >> (it - 1) & 1)) ||
           (me && it && g_omSquad[0] && g_omSquad[me] != '0' && g_omSquad[me] == g_omSquad[it]);
}

// what the mode says of a bot and somebody else, for our own fights
static bool OmSpares(void* bot, void* other)
{
    if (!OmTruces())
        return false;
    int me = g_IndexOfEdict(bot), it = g_IndexOfEdict(other);
    return OmPeaceBetween(me >= 1 && me <= 32 ? me : 0, it >= 1 && it <= 32 ? it : 0);
}

// The things a plugin makes that can't be seen through (Base Builder's boxes): the game's AI only looks for the map's own walls, and
// they saw and shot at whoever was behind. The plugin sets csnz_walls to 1, and pev_iuser4 of each to this
static const int OM_WALL = 5540;
static bool g_omWalls = false;
static bool OmBehindWall(int me, int other)
{
    void *a = me >= 1 && me <= 32 ? SfEdictOf(me) : nullptr, *b = other >= 1 && other <= 32 ? SfEdictOf(other) : nullptr;
    if (!a || !b || !g_TraceLine)
        return false;
    V3 from = F<V3>(Vars(a), EV_ORIGIN), to = F<V3>(Vars(b), EV_ORIGIN);
    from.z += 17;
    for (float up : { 0.0f, 20.0f }) // the body and the head
    {
        TraceResult tr;
        V3 end = to;
        end.z += up;
        g_TraceLine((float*)&from, (float*)&end, 0, a, &tr);
        if (!tr.pHit || F<int>(Vars(tr.pHit), 0x280) != OM_WALL)
            return false;
    }
    return true;
}

// Who a power, a race or the Predator makes see-through: people only see them near by, and the AI players saw them from one end of the map to the other.
// Whoever shoots gives themselves away
static bool OmFaint(void* eye, void* e)
{
    unsigned char* v = Vars(e);
    float amount = F<float>(v, 0x164 /* renderamt */);
    if (!g_omPlaying || !F<int>(v, 0x160 /* rendermode */) || amount >= 150.0f)
        return false;
    float reach = 170.0f + amount * 5.0f;
    if (F<int>(v, 0x1a4 /* button */) & (IN_ATTACK | 2048 /* IN_ATTACK2 */))
        reach *= 2.5f;
    return Len(Origin(e) - Origin(eye)) > reach;
}
static bool __fastcall HookedOmSees(unsigned char* me, void*, unsigned char* other, int ahead, int x, unsigned char* parts)
{
    if (OmTruces() && me && other && OmPeaceBetween(OmNumber(me), OmNumber(other)))
    {
        if (parts)
            *parts = 0;
        return false;
    }
    bool sees = g_omSees(me, nullptr, other, ahead, x, parts);
    if (sees && g_omPlaying)
    {
        int a = OmNumber(me), b = OmNumber(other);
        void *mine = a ? SfEdictOf(a) : nullptr, *his = b ? SfEdictOf(b) : nullptr;
        if (mine && his && OmFaint(mine, his))
        {
            if (parts)
                *parts = 0;
            return false;
        }
    }
    if (sees && g_omWalls && OmBehindWall(OmNumber(me), OmNumber(other)))
    {
        if (parts)
            *parts = 0;
        return false;
    }
    return sees;
}

static void OmHookSight()
{
    static bool tried = false;
    if (tried)
        return;
    tried = true;
    static const unsigned char code[] = { 0x55, 0x8b, 0xec };
    unsigned char* fn = (unsigned char*)(MP_BOT_SEES + g_mpDelta);
    int n = 0;
    for (DWORD vt : MP_BOT_VTABLES)
    {
        void** slot = (void**)(vt + g_mpDelta) + 0x2cc / 4;
        if (!Readable(slot, 4) || *slot != (void*)fn || !Readable(fn, 3) || memcmp(fn, code, 3))
            continue;
        g_omSees = (OmSeesFn)fn;
        PatchSlot(slot, (void*)HookedOmSees);
        n++;
    }
    Log("Other modes: who the AI players leave alone (%d bot classes hooked)", n);
}

static void OmReadAim(const char* text); // other_aim.inl
static void OmForgetAim();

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
    if (places && (!strcmp(places, "?") || !strcmp(places, "?hide")))
        SetCvar("csnz_places", OmPlaces(places[1] != 0).c_str());
    else if (places && !strcmp(places, "?spread"))
        SetCvar("csnz_places", OmPlacesSpread().c_str());
    else if (places && !strncmp(places, "?near ", 6))
        SetCvar("csnz_places", OmPlacesNear(std::string(places + 6).c_str()).c_str());
    else if (places && !strcmp(places, "?way"))
        SetCvar("csnz_places", OmWay().c_str());

    static std::string last;
    const char* v = g_CVarGetString("csnz_goals");
    if (last != (v ? v : ""))
    {
        last = v ? v : "";
        bool has[33] = {};
        for (const char* s = last.c_str(); *s;)
        {
            V3 at{};
            float radius = 0;
            int id = 0, kind = 0;
            if (sscanf_s(s, "%d %f %f %f %f %d", &id, &at.x, &at.y, &at.z, &radius, &kind) == 6 && id >= 1 && id <= 32 && radius >= 1.0f)
            {
                OmGoal& g = g_omOwn[id];
                if (g.radius <= 0 || g.kind != kind || Len(at - g.at) > 32.0f)
                    g.number = ++number;
                g.at = at, g.radius = radius, g.kind = kind;
                has[id] = true;
            }
            s = strchr(s, ';');
            if (!s)
                break;
            s++;
        }
        for (int i = 1; i <= 32; i++)
            if (!has[i])
                g_omOwn[i].radius = 0;
    }
    g_omWalls = g_CVarGetFloat("csnz_walls") != 0;
    g_omZombies = (unsigned)atoi(g_CVarGetString("csnz_zombies") ? g_CVarGetString("csnz_zombies") : "");
    v = g_CVarGetString("csnz_peace");
    unsigned a = 0, b = 0;
    if (v && *v)
        sscanf_s(v, "%u %u", &a, &b);
    g_omPeace[0] = a, g_omPeace[1] = b;
    OmReadAim(g_CVarGetString("csnz_aim"));
    v = g_CVarGetString("csnz_squads");
    size_t most = v ? strlen(v) : 0;
    g_omSquad[0] = most > 0;
    for (size_t i = 1; i <= 32; i++)
        g_omSquad[i] = i <= most ? v[i - 1] : '0';
    OmHookSight();
}

static void OmForgetGoals()
{
    for (auto& g : g_omGoals)
        g = OmGoal();
    for (auto& g : g_omOwn)
        g = OmGoal();
    g_omPeace[0] = g_omPeace[1] = 0;
    g_omSquad[0] = 0;
    OmForgetAim();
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

// out of it: the nearest place outside, better behind than past whatever is there
static V3 OmOutside(const OmGoal& g, V3 me)
{
    V3 best = me;
    float cost = 1e30f;
    AreasNear(me, g.radius * 1.6f + 150.0f, [&](int i) {
        const NavArea& a = g_nav.areas[i];
        V3 p{ a.center.x, a.center.y, AreaZ(a, a.center.x, a.center.y) + 36.0f };
        if (Len2D(p - g.at) < g.radius + 20.0f || NavAreaHurts(i))
            return;
        V3 to = p - me, from = me - g.at;
        to.z = from.z = 0;
        float turn = fabsf(AngleDiff(YawOf(to), YawOf(from))), c = Len(to) + turn * 1.5f + fabsf(p.z - me.z) * 2.0f + Rnd() * 60.0f;
        if (c < cost)
            cost = c, best = p;
    });
    return best;
}

// a bot's goal now (radius 0: none)
static const OmGoal& OmGoalOf(void* bot)
{
    int team = TeamOf(bot), id = g_IndexOfEdict(bot);
    return id >= 1 && id <= 32 && g_omOwn[id].radius > 0 ? g_omOwn[id]
           : (team == 1 || team == 2) && g_omGoals[team].radius > 0 ? g_omGoals[team]
                                                                    : g_omGoals[0];
}

// For bot_mind.inl: whether a bot may go there on business of its own. Those of a zone don't leave it
static bool OmMayGo(void* bot, V3 at, bool roams)
{
    if (!g_omPlaying)
        return true;
    const OmGoal& g = OmGoalOf(bot);
    if (g.radius <= 0)
        return true;
    float away = Len2D(at - g.at);
    if (roams)
        return g.kind != 1 && g.kind < 3 && g.radius >= 400.0f && away < g.radius * 0.9f;
    return g.kind == 1 ? away < g.radius : g.kind == 2 ? away < g.radius * 0.95f : g.kind == 0;
}
static bool OmHolds(void* bot)
{
    if (!g_omPlaying)
        return false;
    const OmGoal& g = OmGoalOf(bot);
    return g.radius > 0 && g.kind == 1 && Len2D(Origin(bot) - g.at) < g.radius;
}

static bool OrderWalk(void* bot, BotState& st, V3 goal, float arrive, float viewYaw, float& fwd, float& side, unsigned short& buttons); // botassist.cpp
// bot_mind.inl
static bool MdBusy(void* bot, float now);
static bool MdWatchful(void* bot, BotState& st, int team, float view, float now, bool holds, unsigned short& buttons);
static bool MdGoalView(void* bot, BotState& st, float dt, float now, float& yaw, float& pitch);
static bool DriveOmGoal(void* bot, BotState& st, float& yaw, float& pitch, float& fwd, float& side, unsigned short& buttons)
{
    int team = TeamOf(bot);
    const OmGoal& g = OmGoalOf(bot);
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
        b.spot = g.kind == 3 ? g.at : g.kind == 4 ? OmOutside(g, me) : OmSpot(g);
        b.duck = false;
        b.spotUntil = now + 8.0f + Rnd() * 8.0f;
    }
    b.frameAt = now;
    float away = Len2D(me - g.at);
    bool stays = g.kind == 1 || g.kind == 3;
    bool inside = away < g.radius && (!stays || fabsf(me.z - g.at.z) < 100.0f);
    bool ladder = F<int>(Vars(bot), EV_MOVETYPE) == MOVETYPE_FLY || st.climbing || now < st.ladderWaitUntil || now < st.exitHoldUntil ||
                  now < st.climbDismountUntil;
    if (g.kind == 4)
    {
        if (!inside && !ladder)
            return false; // (far enough: as it likes)
        b.going = true;
    }
    else if (!inside)
        b.going = true;
    else if (b.going && away < g.radius * 0.6f && !stays)
        b.going = false;
    bool fights = p[WT_ATTACKING] && p[WT_ENEMY_SEEN] && g.kind != 3;
    // somebody shows up, or it has just lost sight of one: that first (bot_mind.inl)
    if (g.kind < 2 && !ladder && !fights && (MdBusy(bot, now) || MdWatchful(bot, st, team, b.viewYaw, now, stays && inside, buttons)))
    {
        b.viewYaw = yaw;
        return false;
    }
    if (fights && !ladder && g.kind != 4 && (inside || g.kind != 2))
    {
        b.viewYaw = yaw;
        return false; // the game's AI fights
    }
    if (!b.going && !ladder && !stays)
        return false; // in it: as it likes
    if (now >= b.spotUntil && inside && g.kind != 3)
    {
        b.spotUntil = now + 6.0f + Rnd() * 8.0f;
        b.spot = OmSpot(g);
        b.duck = rand() % 4 == 0;
    }
    b.drivenAt = now;
    buttons &= ~(IN_JUMP | IN_DUCK); // (the game's AI's, on its own way)
    float view = fights || ladder ? yaw : b.viewYaw, f = 0, s = 0;
    // (each by the way it likes; near it, or in a hurry, the shortest)
    if (g.kind != 3 && g.kind != 4 && Len(b.spot - me) > 700.0f)
        g_navTaste = ((unsigned)g.number * 31u + (unsigned)g_IndexOfEdict(bot)) | 1u;
    bool moves = OrderWalk(bot, st, b.spot, 40.0f, view, f, s, buttons);
    g_navTaste = 0;
    fwd = f, side = s;
    if (fights || ladder)
    {
        b.viewYaw = yaw;
        return true; // (its own view)
    }
    float want, turn = 360.0f;
    if (moves && g.kind != 4 && MdGoalView(bot, st, dt, now, b.viewYaw, pitch))
    {
        GgTurnMoves(view, b.viewYaw, fwd, side);
        yaw = AngleDiff(b.viewYaw, 0.0f);
        return true;
    }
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
