// botassist: Battle Rush (mode 25), where a player comes in when the map's points are taken. Included by battle_rush.inl.
//
// The rules' search (mp 0x1141f820, asked by the game's own choice of a point) goes round the map's br_spawn_player of the player's
// side, of the stage the transport is at and of its kind (a person or a bot) until it finds one without anybody within 64 units, and it
// never gives up: with one player more than there are points the game stays in it for good. br_urban has 12 of each at the start, 9 for
// the counter-terrorists' people at the second stage and 17 for their bots: a room of 32 froze while its AI players came in (2026-12-27,
// the hidden game), and one with 13 people on a side would too.
//
// Here the points are gone through once. When none is free, the one whose nearest player is farthest away is used, and spawn_room.inl puts
// the player beside it.
static const DWORD MP_BR_SPAWN = 0x1141f820, MP_BR_GROUP = 0x1141f7d0, MP_BR_FIND_CLASS = 0x11515cc0, MP_BR_LAST_T = 0x121d4adc, MP_BR_LAST_CT = 0x121d4ad8;
static const int BR_POINT_TEAM = 0x6c, BR_POINT_STAGE = 0xb8, BR_POINT_BOT = 0xba, BR_RULES_SPOT = 0x54, BR_SPOT_NUMBER = 0xe0, BR_GROUP_STAGES = 0x15c;
static const float BR_POINT_FREE = 64.0f;

typedef void*(__thiscall* BrSpawnFn)(void* rules, int team, char bot);
static BrSpawnFn g_brSpawn;

static std::vector<void*> g_brPoints; // every br_spawn_player of the map (the game's objects)

static void BrReadPoints()
{
    auto find = (void*(__cdecl*)(void*, const char*))(MP_BR_FIND_CLASS + g_mpDelta);
    g_brPoints.clear();
    for (void* p = find(nullptr, "br_spawn_player"); p && g_brPoints.size() < 512; p = find(p, "br_spawn_player"))
        g_brPoints.push_back(p);
}

// how far the nearest player that is in the match stands from a place
static float BrNearest(V3 at)
{
    float best = 1e9f;
    int most = *(int*)((DWORD)*g_pGlobals + GV_MAXCLIENTS);
    for (int i = 1; i <= most && i <= 32; i++)
    {
        void* e = SfPlayerAt(i);
        if (!e || !(F<int>(Vars(e), EV_FLAGS) & FL_CLIENT) || !Alive(e))
            continue;
        best = (std::min)(best, Len(Origin(e) - at));
    }
    return best;
}

static void* BrPickPoint(void* rules, int team, char bot)
{
    BrReadPoints(); // (each time: they are entities of the map there is now)
    // the stage: the group of the point the transport is at (as the game does)
    short stage = 0;
    unsigned char* spot = *(unsigned char**)((unsigned char*)rules + BR_RULES_SPOT);
    if (spot && *(short*)(spot + BR_SPOT_NUMBER))
        if (unsigned char* group = ((unsigned char*(__stdcall*)(int))(MP_BR_GROUP + g_mpDelta))(*(short*)(spot + BR_SPOT_NUMBER)))
            stage = *(short*)(group + BR_GROUP_STAGES + (team != 2 ? 2 : 0));
    void** last = (void**)((team == 2 ? MP_BR_LAST_CT : MP_BR_LAST_T) + g_mpDelta);
    std::vector<void*> mine;
    for (int strict = 1; strict >= 0 && mine.empty(); strict--) // (a stage without points of that kind: any of the side's)
        for (void* p : g_brPoints)
        {
            unsigned char* e = (unsigned char*)p;
            if (*(int*)(e + BR_POINT_TEAM) == team && (!strict || (*(short*)(e + BR_POINT_STAGE) == stage && *(char*)(e + BR_POINT_BOT) == bot)))
                mine.push_back(p);
        }
    if (mine.empty())
        return nullptr;
    size_t first = 0;
    for (size_t i = 0; i < mine.size(); i++)
        if (mine[i] == *last)
            first = i + 1;
    void* best = nullptr;
    float bestFar = -1;
    for (size_t i = 0; i < mine.size() && bestFar < BR_POINT_FREE; i++)
    {
        void* p = mine[(first + i) % mine.size()];
        float d = BrNearest(Vec((float*)(*(unsigned char**)((unsigned char*)p + 8) + EV_ORIGIN)));
        if (d > bestFar)
            best = p, bestFar = d;
    }
    static int reports = 0, level = -1;
    if (level != g_nav.level)
        level = g_nav.level, reports = 0;
    if (bestFar < BR_POINT_FREE && reports++ < 4)
        Log("Battle Rush: the %d points of side %s (stage %d, %s) are taken", (int)mine.size(), team == 2 ? "CT" : "T", stage, bot ? "bots" : "people");
    *last = best;
    return best;
}

static void* __fastcall BrSpawn(void* rules, void*, int team, char bot)
{
    void* p = nullptr;
    if (team == 1 || team == 2)
        p = BrPickPoint(rules, team, bot);
    return p ? p : g_brSpawn(rules, team, bot);
}

static bool BrInstallPlaces(DWORD delta)
{
    unsigned char* at = (unsigned char*)(MP_BR_SPAWN + delta);
    static const unsigned char START[7] = { 0x55, 0x8b, 0xec, 0x51, 0x8b, 0x41, 0x54 };
    if (Readable(at, 7) && !memcmp(at, START, 7))
        g_brSpawn = (BrSpawnFn)DetourCdecl(at, 7, (void*)&BrSpawn);
    return g_brSpawn != nullptr;
}
