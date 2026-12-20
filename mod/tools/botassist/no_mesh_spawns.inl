// botassist: maps without a navigation mesh don't freeze the game in the zombie modes. Included by botassist.cpp.
//
// The zombie modes (8, 9, 14, 54, 58...) start each player in a random area of the bots' mesh, and put their supply boxes the
// same way: "do area = RandomArea(); while (!area);" (RandomArea 0x11326c90, a method of the mesh's grid: +4 its cells, null with
// no mesh, and then it always returns null). On a map without a .nav that loop never ended: the game froze for good when the player
// came in, with nothing in its logs (issue #258: zm_five_reborn, zm_chavo_lg).
// Here those callers get a place around the map's own starting points instead. The bots' callers, which want an area to walk to,
// still get null, as they expect.
static const DWORD MP_RANDOM_AREA = 0x11326c90;
// where the callers that want a place go on: the five that wait for it for ever, and the four that give up after 256 or 1000 tries
// and leave their box outside the map
static const DWORD MP_RANDOM_AREA_PLACES[] = { 0x1073ca4a, 0x1084fedf, 0x1085fada, 0x114456ff, 0x114b639a,
                                               0x1073ee6a, 0x1077905c, 0x114531ba, 0x1149acec };
static const int NO_AREA_TRIES = 20000; // a mesh with no area fit to start in: the same loop
static const int HULL_STANDING = 1;
typedef void*(__fastcall* RandomAreaFn)(void* grid, void* edx);
static RandomAreaFn g_randomArea;

struct FakeArea // a CNavArea as far as those callers read it: its box, its centre (on the floor) and its attributes
{
    int id;
    int pad4;
    float lo[3], hi[3], center[3];
    unsigned char attributes;
    unsigned char rest[0x400];
};
static_assert(offsetof(FakeArea, lo) == 0x8 && offsetof(FakeArea, hi) == 0x14 && offsetof(FakeArea, center) == 0x20 &&
                  offsetof(FakeArea, attributes) == 0x2c, "CNavArea's layout");

// the map's starting points as it has them (the game moves them to the places it draws)
static std::vector<V3> g_startPoints;
static std::string g_startPointsMap;

static void StartPoints()
{
    std::string map = GameMapName();
    if (map == g_startPointsMap && !g_startPoints.empty())
        return;
    g_startPointsMap = map;
    g_startPoints.clear();
    if (g_edictToVars < 0) // (the first player of the match comes in: nobody has measured it yet)
    {
        const float c[3] = { 0, 0, 0 };
        if (void* e = g_FindEntityInSphere(nullptr, c, 60000.0f))
            CalibrateEdict(e);
        if (g_edictToVars < 0)
            return;
    }
    ForEntitiesNear({ 0, 0, 0 }, 60000.0f, [&](void* e) {
        const char* cls = ClassName(e);
        if (cls && (!strcmp(cls, "info_player_start") || !strcmp(cls, "info_player_deathmatch")))
            g_startPoints.push_back(Origin(e));
    });
    Log("%s has no navigation mesh to draw places from: players and boxes start around its %d starting points (the bots need a mesh: "
        "launcher > More > Navigation mesh editor)", map.c_str(), (int)g_startPoints.size());
}

static bool StandingHull(V3 from, V3 to, TraceResult& tr)
{
    float a[3] = { from.x, from.y, from.z }, b[3] = { to.x, to.y, to.z };
    memset(&tr, 0, sizeof(tr));
    g_TraceHull(a, b, 1, HULL_STANDING, nullptr, &tr);
    return !tr.fStartSolid && !tr.fAllSolid;
}

static void* PlaceByStartPoint()
{
    static FakeArea areas[16]; // (a caller may look at one while it asks for the next)
    static int next = 0;
    StartPoints();
    if (g_startPoints.empty() || !g_TraceHull)
        return nullptr;
    auto rnd = [](float lo, float hi) { return lo + (hi - lo) * (float)(rand() & 0x7fff) / 32767.0f; };
    V3 floor = g_startPoints[rand() % g_startPoints.size()] - V3{ 0, 0, 36 };
    for (int i = 0; i < 24; i++)
    {
        V3 start = g_startPoints[rand() % g_startPoints.size()];
        TraceResult tr;
        float far_ = i < 16 ? 300.0f : 24.0f;
        V3 to = start + V3{ rnd(-far_, far_), rnd(-far_, far_), 0 };
        if (!StandingHull(start, to, tr))
            continue; // a starting point inside something
        V3 at = start + (to - start) * (tr.flFraction * 0.9f);
        if (!StandingHull(at, at - V3{ 0, 0, 160 }, tr) || tr.flFraction >= 1.0f)
            continue; // no floor near
        floor = V3{ tr.vecEndPos[0], tr.vecEndPos[1], tr.vecEndPos[2] - 36.0f + 1.0f };
        break;
    }
    // never the same place twice: a caller asks again while something stands exactly there
    floor = floor + V3{ rnd(-0.5f, 0.5f), rnd(-0.5f, 0.5f), 0 };
    FakeArea& a = areas[next++ % 16];
    memset(&a, 0, sizeof(a));
    const float c[3] = { floor.x, floor.y, floor.z };
    for (int k = 0; k < 3; k++)
    {
        a.center[k] = c[k];
        a.lo[k] = c[k] - (k < 2 ? 100.0f : 0.0f); // big enough for the callers that ask for room
        a.hi[k] = c[k] + (k < 2 ? 100.0f : 0.0f);
    }
    return &a;
}

static void* __fastcall HookedRandomArea(void* grid, void* edx)
{
    static int missed = 0;
    DWORD from = (DWORD)_ReturnAddress() - g_mpDelta;
    void* area = g_randomArea(grid, edx);
    if (area)
    {
        missed = 0;
        return area;
    }
    bool place = false;
    for (DWORD p : MP_RANDOM_AREA_PLACES)
        place |= p == from;
    if (!place || (*(void**)((unsigned char*)grid + 4) && ++missed < NO_AREA_TRIES))
        return nullptr;
    missed = 0;
    void* r = nullptr;
    __try { r = PlaceByStartPoint(); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return r;
}

static void HookRandomArea()
{
    const unsigned char code[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x48 }; // push ebp; mov ebp, esp; sub esp, 0x48
    void* was = DetourChecked(MP_RANDOM_AREA, code, sizeof(code), (void*)HookedRandomArea, "maps without a mesh");
    if (was)
    {
        g_randomArea = (RandomAreaFn)was;
        Log("maps without a navigation mesh: the zombie modes start players by the map's starting points (no freeze)");
    }
}
