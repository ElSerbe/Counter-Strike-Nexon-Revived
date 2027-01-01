// ---------------------------------------------------------------- the co-op modes: nobody stays behind for good
// The play data of 2026-12-29 (zs_evacuate1, zs_evacuate3): the whole team stayed for a minute and a half at one place
// while its person went on alone, 1000 to 4000 units ahead. They pushed each other about, so none was "stuck" (CoopUnstick:
// 20 s inside 64 units), and that one only looks for a place within 900 units, on the same side of the gap.
// Here a bot is left behind when, for LB_WAIT seconds in a row, it hasn't left a circle of LB_CIRCLE, the nearest living
// person is over LB_FAR away, and no monster is within LB_CALM of it (what it shoots at further away doesn't count: at
// zs_evacuate3's scud they fired over it at zombies 800 to 2000 units off, pressed against it). It's put next to that
// person, out of what they look at, when they stand on firm ground; one bot every LB_EACH seconds. Whoever was told to hold
// its position stays, and a person who hasn't gone anywhere for LB_IDLE seconds (away from the keyboard at the start, with
// the bots ahead of them) brings nobody back. (The orders menu's "Bring the bots to me" does it at once, for all of them.)
// botassist.ini ScenarioLeftBehind=0 turns it off.
static const float LB_WAIT = 25.0f, LB_CIRCLE = 260.0f, LB_FAR = 1000.0f, LB_CALM = 500.0f, LB_EACH = 0.7f, LB_IDLE = 40.0f;
// Nearer than LB_FAR too, from LB_NEAR on, when there's no way up to that person (Rendezvous 2's lift shaft: whoever fell in it stood
// under its ladder, 70 u over the floor, for the rest of the match: the worst place of the logs of 2026-12-31)
static const float LB_NEAR = 300.0f;

static bool LbNoWay(V3 from, V3 to)
{
    std::vector<V3> path;
    return !FindPath(from, to, path, false) || g_pathCost >= NAV_BLOCK_COST;
}

struct LbBot
{
    void* edict = nullptr;
    V3 at{};
    float since = 0;
};

// free places with a floor around a person, behind them first
static void LbSpots(void* person, std::vector<V3>& spots)
{
    V3 me = Origin(person), eye = Eye(person);
    float yaw = F<float>(Vars(person), EV_VANGLE + 4);
    for (float r : { 90.0f, 150.0f, 220.0f })
        for (int step : { 0, 1, -1, 2, -2, 3, -3 })
        {
            float a = (yaw + 180.0f + step * 30.0f) / RAD;
            V3 at = me + V3{ cosf(a) * r, sinf(a) * r, 2 };
            if (!SoFreeSpot(person, eye, at, spots))
                continue;
            TraceResult tr;
            memset(&tr, 0, sizeof(tr));
            float from[3] = { at.x, at.y, at.z }, to[3] = { at.x, at.y, at.z - 60.0f };
            g_TraceHull(from, to, 0, HULL_HUMAN_SO, person, &tr);
            if (tr.flFraction >= 1.0f)
                continue; // (a drop)
            int area = g_nav.ok ? AreaAt(at) : -1;
            if (area >= 0 && NavAreaHurts(area))
                continue;
            spots.push_back(at);
        }
}

static void LeftBehindFrame()
{
    static const bool on = GetPrivateProfileIntA("BotAssist", "ScenarioLeftBehind", 1, (std::string(g_dir) + "botassist.ini").c_str()) != 0;
    static float next = 0;
    static int level = -1;
    static std::map<int, LbBot> all;
    static std::map<void*, std::pair<V3, float>> walks; // a person -> where they were, and since when
    if (!on || !SoMenuMode() || !g_TraceHull)
        return;
    float now = Now();
    if (level != g_nav.level || now < next - 5.0f)
        level = g_nav.level, next = 0, all.clear(), walks.clear();
    if (now < next)
        return;
    next = now + LB_EACH;
    std::vector<void*> people;
    for (int i = 1; i <= 32; i++)
    {
        void* e = SfPlayerAt(i);
        if (!e || !IsHuman(e) || !Alive(e))
            continue;
        auto w = walks.find(e);
        if (w == walks.end() || Len(Origin(e) - w->second.first) > 200.0f)
            walks[e] = { Origin(e), now };
        if (now - walks[e].second < LB_IDLE)
            people.push_back(e);
    }
    if (people.empty())
    {
        all.clear();
        return;
    }
    bool moved = false;
    for (auto& b : g_bots)
    {
        if (!b.edict || !(F<int>(Vars(b.edict), EV_FLAGS) & FL_FAKECLIENT))
            continue;
        LbBot& l = all[b.slot];
        V3 pos = Origin(b.edict);
        void* person = nullptr;
        float d = 1e9f;
        for (void* p : people)
            if (TeamOf(p) == TeamOf(b.edict) && Len(Origin(p) - pos) < d)
                d = Len(Origin(p) - pos), person = p;
        if (l.edict != b.edict || !Alive(b.edict) || !person || d < LB_NEAR || b.order == ORDER_HOLD || Len(pos - l.at) > LB_CIRCLE ||
            now < l.since)
        {
            l.edict = b.edict, l.at = pos, l.since = now;
            continue;
        }
        if (moved || now - l.since < LB_WAIT)
            continue;
        if (d < LB_FAR && !LbNoWay(pos, Origin(person)))
        {
            l.since = now;
            continue;
        }
        unsigned char* v = Vars(person);
        if (!(F<int>(v, EV_FLAGS) & 0x200) || F<int>(v, 0x1f0) > 1 || fabsf(F<float>(v, EV_VELOCITY + 8)) > 10.0f)
            continue; // (in the air, on a ladder, swimming)
        bool calm = true;
        ForEntitiesNear(pos, LB_CALM, [&](void* e) {
            const char* cls = ClassName(e);
            if (calm && IsLivingMonster(e) && !(cls && IsIgnored(cls)))
                calm = false;
        });
        if (!calm)
            continue;
        std::vector<V3> spots;
        LbSpots(person, spots);
        if (spots.empty() || !SoSetOrigin(b.edict, spots[0]))
            continue;
        F<float>(Vars(b.edict), EV_VELOCITY) = F<float>(Vars(b.edict), EV_VELOCITY + 4) = F<float>(Vars(b.edict), EV_VELOCITY + 8) = 0;
        b.path.clear();
        b.lastPos = b.navAnchor = b.buyingOrigin = spots[0]; // (buyingOrigin: not a respawn)
        b.lastProgress = now;
        b.navStuck = 0;
        b.navCrumbs.clear();
        b.hasRoam = false;
        moved = true;
        static int reports = 0;
        if (reports++ < 60)
            Log("left behind: bot %d '%s' was %.0f s at (%.0f %.0f %.0f), %.0f units from '%s': put next to them, at (%.0f %.0f %.0f)", b.slot,
                String(F<int>(Vars(b.edict), EV_NETNAME)), now - l.since, pos.x, pos.y, pos.z, d, String(F<int>(v, EV_NETNAME)), spots[0].x, spots[0].y, spots[0].z);
        l.at = spots[0], l.since = now;
    }
}

static void SafeLeftBehindFrame()
{
    __try
    {
        LeftBehindFrame();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        static int faults = 0;
        if (faults++ < 5)
            Log("left behind: exception 0x%08lX", GetExceptionCode());
    }
}

// Until the first monster comes the co-op bots walk with the game's own AI, which doesn't know that a red door is for shooting at: zs_crack1 begins
// with one, and all of them stood pushing at it, one inside another, for as long as the person took (4 min in a recording). They
// break it themselves: when somebody has begun, or FIRST_DOOR_WAIT seconds after it can be broken (the people may still be buying)
static bool FirstDoor(BotState& st)
{
    static const float FIRST_DOOR_WAIT = 15.0f;
    static int level = -1;
    static float since = 0;
    static void* door = nullptr;
    void* e = st.target;
    if (!e || IsLivingMonster(e) || !IsObjective(e))
        return false;
    float now = Now();
    if (level != g_nav.level || door != e || now < since)
    {
        level = g_nav.level;
        door = e;
        since = now;
        Log("scenario: '%s' is shut and no monster has come yet: the bots break it in %.0f s", ClassName(e), FIRST_DOOR_WAIT);
    }
    float whole = F<float>(Vars(e), 0x1dc /* max_health */);
    return now - since > FIRST_DOOR_WAIT || (whole > 0 && F<float>(Vars(e), EV_HEALTH) < whole);
}
