// ---------------------------------------------------------------- Studio maps: more than 4 Hotspot Blocks
// A Hotspot Block (id 840 ZOMBIE_SAFETY_ZONE_3x3x3, entity class 0x33) "draws bots to the area where it's installed".
// In mp.dll it is one of the bot manager's zones: 0x11308b50 (the manager's map check, once a map) sets the scenario
// (+0x2f0) to 4 and copies the blocks into the classic m_zone[4] table (0x74 bytes each from +0x2f4, count +0x4c4;
// bomb sites and rescue zones use the same table), each with a nav area of its own made from the block's box:
//   zone +0x00 entity, +0x04 areas[16], +0x44 area count, +0x48 middle, +0x54 legacy, +0x58 index, +0x5c/+0x68 box
// Only 4 fit, so hw.dll (0x2130bd0, CVoxelAdapter vfunc 0x1b0) refuses a fifth block. Asked for by a map maker
// (2026-12-02): here the editor takes up to 16 (hw 0x2130c39 `mov [eax], 4` and 0x2130c49 `cmp [eax+4], 4`), and on
// a map with more than 4 the four slots are shared: at the map's start and at each round's end four of the blocks
// are drawn at random into them, so over a match the bots gather at all of them.
// The blocks: the adapter ([0x121d3d78]()) vfunc 0xe8(0x33) -> a std::map {head, count}; node {left, parent, right},
// +0xd nil, +0x14 the block {+8 x, y, z in blocks, +0x14 -> word with the turn in bits 12-13, +0x18 its kind}; vfunc
// 0x84(&xyz, kind, turn, lo, hi) gives the box in blocks. World = block * 40 + the map's origin (0x121829b8).
// The game's four keep their own areas; a block the game left out takes the game's nav area nearest to it (a map with
// no mesh around it leaves that block out of the draw).
static const DWORD MP_HS_ADAPTER = 0x121d3d78, MP_HS_ORIGIN = 0x121829b8, MP_HS_MANAGER = 0x12183000;
static const int HS_SCENARIO = 0x2f0, HS_ZONES = 0x2f4, HS_ZONE = 0x74, HS_COUNT = 0x4c4, HS_MAX = 16;
static const DWORD HW_HS_LIMIT_SHOWN = 0x2130c39, HW_HS_LIMIT_TEST = 0x2130c49;

static int GameNavAreas(unsigned* ids, unsigned char** areas, V3* mids, int cap);
static bool StudioRoom();

struct HsSpot
{
    V3 mid;
    unsigned char zone[0x74];
};
static std::vector<HsSpot> g_hsSpots;
static bool g_hsRoundEnded = false;

// the editor's limit: 4 -> 16 (once)
static void HsRaiseLimit()
{
    static bool done = false;
    if (done)
        return;
    done = true;
    HMODULE hw = GetModuleHandleA("hw.dll");
    if (!hw)
        return;
    unsigned char* shown = (unsigned char*)hw + (HW_HS_LIMIT_SHOWN - 0x1d00000);
    unsigned char* test = (unsigned char*)hw + (HW_HS_LIMIT_TEST - 0x1d00000);
    static const unsigned char wantShown[6] = { 0xC7, 0x00, 0x04, 0x00, 0x00, 0x00 }, wantTest[4] = { 0x83, 0x78, 0x04, 0x04 };
    DWORD old;
    if (!Readable(shown, 6) || !Readable(test, 4) || memcmp(shown, wantShown, 6) || memcmp(test, wantTest, 4))
    {
        Log("Studio hotspots: hw.dll isn't the one expected, the editor keeps its limit of 4 Hotspot Blocks");
        return;
    }
    if (VirtualProtect(shown, 6, PAGE_EXECUTE_READWRITE, &old))
    {
        shown[2] = (unsigned char)HS_MAX;
        VirtualProtect(shown, 6, old, &old);
    }
    if (VirtualProtect(test, 4, PAGE_EXECUTE_READWRITE, &old))
    {
        test[3] = (unsigned char)HS_MAX;
        VirtualProtect(test, 4, old, &old);
    }
    FlushInstructionCache(GetCurrentProcess(), shown, 32);
    Log("Studio hotspots: the editor takes up to %d Hotspot Blocks", HS_MAX);
}

static void HsWalk(unsigned char* node, unsigned char* head, std::vector<unsigned char*>& out, int depth)
{
    if (!node || node == head || depth > 40 || out.size() > 64 || !Readable(node, 0x18) || node[0xd])
        return;
    HsWalk(*(unsigned char**)node, head, out, depth + 1);
    out.push_back(*(unsigned char**)(node + 0x14));
    HsWalk(*(unsigned char**)(node + 8), head, out, depth + 1);
}

// every Hotspot Block of the map into g_hsSpots; false: not a map for it (or not ready yet)
static bool HsGather(unsigned char* mgr)
{
    g_hsSpots.clear();
    int count = *(int*)(mgr + HS_COUNT);
    if (*(int*)(mgr + HS_SCENARIO) != 4 || count != 4)
        return false; // fewer than 4 zones: the map has no more blocks than slots
    typedef void* (__cdecl* GetFn)();
    GetFn get = *(GetFn*)(MP_HS_ADAPTER + g_mpDelta);
    if (!get || !Readable((void*)get, 1))
        return false;
    void** adapter = (void**)get();
    if (!adapter || !Readable(adapter, 4) || !Readable(*adapter, 0xec))
        return false;
    typedef unsigned char* (__thiscall* ListFn)(void*, int);
    typedef void (__thiscall* BoxFn)(void*, int*, int, int, int*, int*);
    unsigned char* list = ((ListFn)(*(void***)adapter)[0xe8 / 4])(adapter, 0x33);
    if (!list || !Readable(list, 8))
        return false;
    int blocks = *(int*)(list + 4);
    unsigned char* head = *(unsigned char**)list;
    if (blocks <= 4 || blocks > 64 || !Readable(head, 0x18))
        return false;
    std::vector<unsigned char*> found;
    HsWalk(*(unsigned char**)(head + 4), head, found, 0);
    float* origin = (float*)(MP_HS_ORIGIN + g_mpDelta);
    if (!Readable(origin, 12))
        return false;

    static std::vector<unsigned> ids;
    static std::vector<unsigned char*> areas;
    static std::vector<V3> mids;
    const int cap = 40000;
    ids.resize(cap), areas.resize(cap), mids.resize(cap);
    int nAreas = GameNavAreas(ids.data(), areas.data(), mids.data(), cap);

    int own = 0, borrowed = 0, left = 0;
    for (unsigned char* b : found)
    {
        if (!Readable(b, 0x1c))
            continue;
        int* at = (int*)(b + 8);
        HsSpot s{};
        s.mid = V3{ at[0] * 40.0f + origin[0] + 20.0f, at[1] * 40.0f + origin[1] + 20.0f, at[2] * 40.0f + origin[2] + 20.0f };
        // one of the game's four?
        bool games = false;
        for (int z = 0; z < 4 && !games; z++)
        {
            unsigned char* zone = mgr + HS_ZONES + z * HS_ZONE;
            float* m = (float*)(zone + 0x48);
            if (fabsf(m[0] - s.mid.x) < 2 && fabsf(m[1] - s.mid.y) < 2 && fabsf(m[2] - s.mid.z) < 2)
            {
                memcpy(s.zone, zone, HS_ZONE);
                games = true;
            }
        }
        if (games)
        {
            own++;
            g_hsSpots.push_back(s);
            continue;
        }
        // the game left it out: its box from the adapter, its area the game's nearest
        unsigned short* word = *(unsigned short**)(b + 0x14);
        if (!Readable(word, 2))
            continue;
        int lo[3] = { at[0], at[1], at[2] }, hi[3] = { at[0], at[1], at[2] };
        ((BoxFn)(*(void***)adapter)[0x84 / 4])(adapter, at, *(int*)(b + 0x18), (*word >> 12) & 3, lo, hi);
        unsigned char* best = nullptr;
        float bestD = 240.0f * 240.0f;
        for (int i = 0; i < nAreas; i++)
        {
            float dx = mids[i].x - s.mid.x, dy = mids[i].y - s.mid.y, dz = mids[i].z - s.mid.z;
            float d = dx * dx + dy * dy + dz * dz * 4.0f;
            if (d < bestD && fabsf(dz) < 120.0f)
                bestD = d, best = areas[i];
        }
        if (!best)
        {
            left++;
            continue;
        }
        *(unsigned char**)(s.zone + 0x04) = best;
        *(int*)(s.zone + 0x44) = 1;
        float* f = (float*)(s.zone + 0x48);
        f[0] = s.mid.x, f[1] = s.mid.y, f[2] = s.mid.z;
        float* box = (float*)(s.zone + 0x5c);
        for (int k = 0; k < 3; k++)
        {
            box[k] = lo[k] * 40.0f + origin[k];
            box[3 + k] = (hi[k] + 1) * 40.0f + origin[k];
        }
        borrowed++;
        g_hsSpots.push_back(s);
    }
    Log("Studio hotspots: %d Hotspot Blocks on this map: the game's 4 slots hold %d of them, %d more can take a turn, %d have no "
        "nav area near them (%d areas in the game's mesh)", blocks, own, borrowed, left, nAreas);
    if (own != 4)
    {
        // the slots aren't what this code takes them for: nothing is written
        g_hsSpots.clear();
        return false;
    }
    return g_hsSpots.size() > 4;
}

static void HsDraw(unsigned char* mgr)
{
    int n = (int)g_hsSpots.size();
    if (n <= 4 || *(int*)(mgr + HS_COUNT) != 4)
        return;
    int pick[4];
    char text[160] = "";
    for (int k = 0; k < 4; k++)
    {
        bool again;
        do
        {
            pick[k] = rand() % n;
            again = false;
            for (int j = 0; j < k; j++)
                again = again || pick[j] == pick[k];
        } while (again);
        unsigned char* zone = mgr + HS_ZONES + k * HS_ZONE;
        memcpy(zone, g_hsSpots[pick[k]].zone, HS_ZONE);
        *(int*)(zone + 0x58) = k;
        V3 m = g_hsSpots[pick[k]].mid;
        _snprintf_s(text + strlen(text), sizeof(text) - strlen(text), _TRUNCATE, " (%.0f %.0f %.0f)", m.x, m.y, m.z);
    }
    Log("Studio hotspots: this round the bots' 4 hotspots, of %d:%s", n, text);
}

static void StudioHotspotRoundEnd()
{
    g_hsRoundEnded = true;
}

static void StudioHotspotFrame()
{
    HsRaiseLimit();
    static int level = -1;
    static int state = 0; // 0: not looked yet, 1: more than 4 (drawn each round), 2: nothing to do
    static float lookAt = 0;
    float now = Now();
    if (level != g_nav.level)
        level = g_nav.level, state = 0, lookAt = now + 6.0f, g_hsSpots.clear(), g_hsRoundEnded = false;
    if (state == 2 || (state == 0 && (now < lookAt && lookAt - now < 10.0f)))
        return;
    if (state == 1 && !g_hsRoundEnded)
        return;
    __try
    {
        unsigned char* mgr = *(unsigned char**)(MP_HS_MANAGER + g_mpDelta);
        if (!StudioRoom() || !mgr || !Readable(mgr, HS_COUNT + 4))
        {
            state = 2;
            return;
        }
        if (state == 0)
            state = HsGather(mgr) ? 1 : 2;
        if (state == 1)
            HsDraw(mgr);
        g_hsRoundEnded = false;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        Log("Studio hotspots: exception 0x%08lX, left as the game has them", GetExceptionCode());
        state = 2;
    }
}
