// botassist: a player who comes in where somebody stands is put beside. Included by botassist.cpp (one translation unit).
//
// The game's choice of a spawn point (mp 0x114b5e70, every mode) goes round the points of the side and takes the first without anybody;
// when there's none it takes one anyway and kills whoever is on it (200 damage from the world). Many maps have fewer points than half a
// full room: 12 a side in dm_warehouse, dm_suzhou, dm_darksnow and fy_iceworld, 10 in dm_trainfactory and in most of the scenario maps,
// whose modes put the whole party on one place, one body inside another (2026-12-27: rooms of 32).
//
// Here nobody dies for it: the point given back is moved for a moment to the nearest place around it with a floor, room for a standing
// body, a clear way from the point itself and nobody there. It goes back home before the next search, and at the next frame. Without such a place it's used as it
// is, and wall_free.inl takes the bodies out of each other.
static const DWORD MP_SPAWN_SPOT = 0x114b5e70;
static const DWORD SPAWN_KILL_CALLS[] = { 0x114b6150, 0x114b65da, 0x114b67ba, 0x114b6a8c, 0x114b6c8a }; // who stands there (FindEntityInSphere)
static const DWORD MP_FIND_IN_SPHERE = 0x11516710;
static const float SPAWN_BESIDE[] = { 40.0f, 72.0f, 104.0f, 136.0f, 168.0f }, SPAWN_FLOOR = 90.0f;

typedef void*(__cdecl* SpawnSpotFn)(void* player);
static SpawnSpotFn g_spawnSpot;
struct SpawnMoved
{
    void* spot;
    V3 home, moved;
};
static std::vector<SpawnMoved> g_spawnMoved;

static float FloorUnder(void* bot, V3 at, float depth, bool& hurts); // botassist.cpp

static void SpawnPut(void* spot, V3 at)
{
    float* o = (float*)(Vars(spot) + EV_ORIGIN);
    o[0] = at.x, o[1] = at.y, o[2] = at.z;
}

// nobody's body where one would stand
static bool SpawnFree(V3 at, void* me)
{
    int most = *(int*)((DWORD)*g_pGlobals + GV_MAXCLIENTS);
    for (int i = 1; i <= most && i <= 32; i++)
    {
        void* e = SfPlayerAt(i);
        if (!e || e == me || !(F<int>(Vars(e), EV_FLAGS) & FL_CLIENT) || !Alive(e) || !F<int>(Vars(e), EV_SOLID))
            continue;
        V3 d = Origin(e) - at;
        if (fabsf(d.x) < 34.0f && fabsf(d.y) < 34.0f && fabsf(d.z) < 74.0f)
            return false;
    }
    return true;
}

static bool SpawnBeside(V3 home, void* me, V3& out)
{
    if (!g_TraceHull)
        return false;
    for (float r : SPAWN_BESIDE)
        for (int k = 0; k < 12; k++)
        {
            V3 to = home + YawDir(k * 30.0f) * r;
            if (!SpawnFree(to, me))
                continue;
            float a[3] = { home.x, home.y, home.z + 1.0f }, b[3] = { to.x, to.y, to.z + 1.0f };
            TraceResult tr;
            memset(&tr, 0, sizeof(tr));
            g_TraceHull(a, b, 1 /* no monsters */, 1 /* a standing body */, me, &tr);
            if (tr.fStartSolid || tr.fAllSolid || tr.flFraction < 1.0f)
                continue;
            bool hurts = false;
            if (FloorUnder(me, to, SPAWN_FLOOR, hurts) < -1e8f || hurts)
                continue;
            out = to;
            return true;
        }
    return false;
}

static void SpawnRoomFor(void* player, void* spot)
{
    if (!cfg.enabled || !spot || spot == SfEdictOf(0) || g_edictToVars < 0)
        return;
    void* me = *(unsigned char**)((unsigned char*)player + 8) - g_edictToVars;
    V3 home = Origin(spot), at;
    if (SpawnFree(home, me))
        return;
    static int beside = 0, none = 0, level = -1;
    if (level != g_nav.level)
        level = g_nav.level, beside = none = 0;
    if (SpawnBeside(home, me, at))
    {
        g_spawnMoved.push_back({ spot, home, at });
        SpawnPut(spot, at);
        if (++beside == 1 || beside == 10 || beside == 100)
            Log("somebody stands on the spawn point (%.0f %.0f %.0f): a player comes in beside it, at (%.0f %.0f %.0f) (%d so far on this map)",
                home.x, home.y, home.z, at.x, at.y, at.z, beside);
    }
    else if (++none == 1 || none == 10 || none == 100)
        Log("somebody stands on the spawn point (%.0f %.0f %.0f), and there's no room around it (%d so far on this map)", home.x, home.y, home.z, none);
}

static void SpawnHome()
{
    for (auto& m : g_spawnMoved)
        if (Len(Origin(m.spot) - m.moved) < 0.01f) // (still that point: not another map's entity)
            SpawnPut(m.spot, m.home);
    g_spawnMoved.clear();
}

static void SafeSpawnHome() // every frame too
{
    if (g_spawnMoved.empty())
        return;
    __try { SpawnHome(); } __except (EXCEPTION_EXECUTE_HANDLER) { g_spawnMoved.clear(); }
}
static void SafeSpawnRoom(void* player, void* spot) { __try { SpawnRoomFor(player, spot); } __except (EXCEPTION_EXECUTE_HANDLER) {} }

// As a round begins the game puts everybody nowhere (-2147483648 on each axis, mp 0x1141de60) and then on a place of their side's. Zombie
// Conquest's first base has six on the human side of bzm_farero: from the seventh on they stayed nowhere for the whole round, alive and
// out of the game (14 of 32, and 3 of a normal 10 against 10; 2026-12-27). Whoever is still there goes beside one of their team.
static const float SPAWN_NOWHERE = -1e6f;
static void SpawnNowhere()
{
    static double next = 0;
    static int waits[33], level = -1, brought = 0;
    double now = PerfNow();
    if (now < next && next - now < 1)
        return;
    next = now + 0.2;
    if (level != g_nav.level)
        level = g_nav.level, brought = 0;
    int most = (std::min)(*(int*)((DWORD)*g_pGlobals + GV_MAXCLIENTS), 32);
    for (int i = 1; i <= most; i++)
    {
        void* e = SfPlayerAt(i);
        if (!e || !(F<int>(Vars(e), EV_FLAGS) & FL_CLIENT) || !Alive(e) || !(Origin(e).x < SPAWN_NOWHERE))
        {
            waits[i] = 0;
            continue;
        }
        if (++waits[i] < 3) // (on their way: the round's beginning moves them all at once)
            continue;
        waits[i] = 0;
        V3 at, by;
        bool found = false, any = false;
        for (int pass = 0; pass < 2 && !found; pass++) // their team's first, then anybody
            for (int k = 1; k <= most && !found; k++)
            {
                void* m = SfEdictOf(k);
                if (k == i || !m || !(F<int>(Vars(m), EV_FLAGS) & FL_CLIENT) || !Alive(m) || Origin(m).x < SPAWN_NOWHERE || (TeamOf(m) == TeamOf(e)) == (pass == 1))
                    continue;
                if (!any)
                    by = Origin(m), any = true;
                found = SpawnBeside(Origin(m), e, at);
            }
        if (!found && !any)
            continue;
        if (!found)
            at = by; // no room anywhere: with them, and wall_free.inl takes the bodies out of each other
        float to[3] = { at.x, at.y, at.z + 1.0f };
        ((SfUtilSetOriginFn)(MP_UTIL_SET_ORIGIN + g_mpDelta))(Vars(e), to);
        float* v = (float*)(Vars(e) + EV_VELOCITY);
        v[0] = v[1] = v[2] = 0;
        if (++brought <= 3 || brought % 50 == 0)
            Log("player %d was left nowhere as the round began (no place for them at their base): put at (%.0f %.0f %.0f)%s (%d so far on this map)", i, at.x, at.y, at.z,
                found ? "" : ", on somebody: there was no room", brought);
    }
}
static void SafeSpawnNowhere() { __try { SpawnNowhere(); } __except (EXCEPTION_EXECUTE_HANDLER) {} }

static void* __cdecl HookedSpawnSpot(void* player)
{
    SafeSpawnHome();
    void* spot = g_spawnSpot(player);
    SafeSpawnRoom(player, spot);
    return spot;
}

static void* __cdecl SpawnNobody(void*, const float*, float) { return nullptr; }

static void InstallSpawnRoom(DWORD delta)
{
    unsigned char* at = (unsigned char*)(MP_SPAWN_SPOT + delta);
    static const unsigned char START[5] = { 0x55, 0x8b, 0xec, 0x6a, 0xff };
    if (Readable(at, 5) && !memcmp(at, START, 5))
        g_spawnSpot = (SpawnSpotFn)DetourCdecl(at, 5, (void*)&HookedSpawnSpot);
    int spared = 0;
    for (DWORD call : SPAWN_KILL_CALLS)
    {
        unsigned char* p = (unsigned char*)(call + delta);
        DWORD old;
        if (!g_spawnSpot || !Readable(p, 5) || p[0] != 0xe8 || *(int*)(p + 1) != (int)(MP_FIND_IN_SPHERE - (call + 5)) || !VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &old))
            continue;
        *(int*)(p + 1) = (int)((DWORD)&SpawnNobody - (DWORD)(p + 5));
        VirtualProtect(p, 5, old, &old);
        FlushInstructionCache(GetCurrentProcess(), p, 5);
        spared++;
    }
    Log("spawn points: a player comes in beside whoever stands there %s, and nobody is killed for it (%d of 5)", g_spawnSpot ? "ok" : "NOT in", spared);
}
