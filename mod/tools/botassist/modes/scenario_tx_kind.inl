// ---------------------------------------------------------------- Scenario TX: hunt, mission or tutorial
// The mode has three kinds of map, told apart by the map's "slot_category" (hw's GameOptionManager: vfunc 0x250, +0x84):
// - anything but 6 and 7, a hunt: the ground is filled with monsters by itself and killing enough of them clears it. The nests don't
//   work (#300: vats nothing breaks), neither do the boss's spawners, and the map's own end only says that it can't end the round;
// - 6, a mission: the monsters are the map's, the nests open and break, and the boss's death ends it;
// - 7, the tutorial: the map's own end ends it, with no reward.
// Nexon's servers said it with each map. Ours says 0 for all, so in Nexon's "[TX]Mission 01: Last Clue" the devices couldn't be
// destroyed and its tutorial had no end (#331, 2026-12-25). What a map has tells what it is: nests, a mission; an end and no nests,
// the tutorial. It isn't sent by the server: the lobby asks for Nexon's Mission Points to make a room of a mission. It's put in for
// the match only, before its first round, and the lobby gets its own back.
// A map with nests and neither a boss nor an end (the Studio's samples of ours) is cleared when its last nest breaks.
static const DWORD MP_TX_OPTIONS = 0x121d3cec, MP_TX_VOXELS = 0x121d3d78, MP_TX_CLEARED = 0x1089dbb0;
static const int TX_VF_SLOT = 0x250 / 4, TX_VF_DEVICES = 0xe8 / 4, TX_SLOT_KIND = 0x84;
static const int TX_DEV_SPAWN = 3, TX_DEV_NEST = 0x65; // the numbers of mp.dll's 0x10ab2cd0
static const int TX_MAP_BROKEN = 0x36032c, TX_MAP_NESTS = 0x360330;
static const int TX_HUNT = 0, TX_MISSION = 6, TX_TUTORIAL = 7;
static int* g_txKind = nullptr; // the match's, while it's ours
static int g_txKindWas = 0, g_txKindSet = 0;
static volatile DWORD g_txKindAt = 0;

static int TxDevices(void* voxels, int type)
{
    int* set = ((int*(__thiscall*)(void*, int))(*(void***)voxels)[TX_VF_DEVICES])(voxels, type);
    return set && Readable(set, 8) ? set[1] : 0;
}

// The bosses' spawners and the map's end aren't in those lists (the engine keeps them only for the kinds the game asks for): they're
// told by their class among all the devices of the server's world (hw 0x02f2a82c, +0x28 a std::list: next, previous, place, device)
static const DWORD HW_VOXEL_WORLD = 0x02f2a82c;
static const DWORD TX_BOSSES[] = { 0x117f15e0, 0x117f16c8, 0x117f17b0 }; // CVoxelMonsterBossSpawner_ProtoPhobos, _AmpSuit, _InfectedTitan
static const DWORD TX_ENDS[] = { 0x117f1980 };                           // CVoxelExit
template <int N> static int TxCount(const DWORD (&classes)[N])
{
    if (!g_hwLo)
        ModuleRange("hw.dll", g_hwLo, g_hwHi);
    unsigned char* world = g_hwLo ? *(unsigned char**)(g_hwLo + HW_VOXEL_WORLD - HW_BASE) : nullptr;
    DWORD* head = world && Readable(world + 0x28, 4) ? *(DWORD**)(world + 0x28) : nullptr;
    if (!head || !Readable(head, 16))
        return 0;
    int found = 0, n = 0;
    for (DWORD* at = (DWORD*)head[0]; at != head && n < 100000 && Readable(at, 16); at = (DWORD*)at[0], n++)
        if (at[3] && Readable((void*)at[3], 4))
            for (DWORD c : classes)
                found += *(DWORD*)at[3] == c + g_mpDelta;
    return found;
}

// The game never says who won: the results were "Terrorists Win!" and a defeat for everybody, the map cleared or not. The match object's
// +0x1638 is when a cleared map ends (0x1089dbb0 sets it), and it's the match's end in a mission and the tutorial, and in a hunt from the
// last clear on (+0x1641). Everybody plays on the same side.
static const int TX_CLEAR_ENDS = 0x1638, TX_LAST_CLEAR = 0x1641;
static void TxWon(unsigned char* match, int kind, bool fresh)
{
    static bool told = false;
    if (fresh)
        told = false;
    if (told || !Readable(match + TX_CLEAR_ENDS, 12) || !(*(float*)(match + TX_CLEAR_ENDS) > 0) ||
        (kind != TX_MISSION && kind != TX_TUTORIAL && !match[TX_LAST_CLEAR]))
        return;
    told = true;
    std::string teams;
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        if (const char* name = MePersonName(e))
            teams += (teams.empty() ? "" : ",") + MeJsonString(name) + ":2";
    });
    Log("Scenario TX: the map is cleared: the match is won");
    MePostAsync(L"/api/teamscore", "{\"ct\":1,\"t\":0,\"teams\":{" + teams + "}}");
}

static void TxKindFrame(float now)
{
    static int level = -1;
    static float clearAt = -1, countAt = 0;
    static bool cleared = false;
    static int nests = 0, ends = 0, bosses = 0;
    auto options = *(void*(**)())(MP_TX_OPTIONS + g_mpDelta);
    auto world = *(void*(**)())(MP_TX_VOXELS + g_mpDelta);
    void *o = options ? options() : nullptr, *v = world ? world() : nullptr;
    if (!o || !v)
        return;
    unsigned char* slot = ((unsigned char*(__thiscall*)(void*))(*(void***)o)[TX_VF_SLOT])(o);
    if (!slot || !Readable(slot + TX_SLOT_KIND, 4))
        return;
    int* kind = (int*)(slot + TX_SLOT_KIND);
    unsigned char* match = *(unsigned char**)(MP_TX_MATCH + g_mpDelta);
    bool fresh = level != g_nav.level;
    if (fresh || now >= countAt || countAt - now > 5.0f)
    {
        if (!TxDevices(v, TX_DEV_SPAWN)) // (the map isn't there yet)
            return;
        countAt = now + 2.0f; // (again: a map may come in pieces)
        int n = TxDevices(v, TX_DEV_NEST), b = TxCount(TX_BOSSES), e = TxCount(TX_ENDS);
        if (fresh)
        {
            level = g_nav.level;
            clearAt = -1;
            cleared = false;
            nests = ends = bosses = -1;
        }
        if (n > nests || b > bosses || e > ends)
        {
            nests = max(n, nests), bosses = max(b, bosses), ends = max(e, ends);
            Log("Scenario TX: the map says it's of kind %d and has %d nests, %d bosses, %d ends: %s", *kind, nests, bosses, ends,
                nests ? "a mission" : ends ? "a tutorial" : "a hunt");
        }
    }
    if (match)
        TxWon(match, *kind, fresh);
    g_txKindAt = GetTickCount(); // (before the rest: the watcher's thread puts the lobby's back when it's old)
    int want = nests ? TX_MISSION : ends ? TX_TUTORIAL : TX_HUNT;
    if (want != TX_HUNT && *kind != want && (*kind != TX_MISSION && *kind != TX_TUTORIAL || g_txKind == kind))
    {
        if (g_txKind != kind)
            g_txKindWas = *kind;
        g_txKindSet = want;
        g_txKind = kind;
        *kind = want;
    }
    if (*kind != TX_MISSION || bosses || ends)
        return;
    unsigned char* map = match && Readable(match + TX_MATCH_MAP, 4) ? *(unsigned char**)(match + TX_MATCH_MAP) : nullptr;
    if (!map || !Readable(map + TX_MAP_BROKEN, 8))
        return;
    int all = *(int*)(map + TX_MAP_NESTS), broken = *(int*)(map + TX_MAP_BROKEN);
    if (all <= 0 || broken < all)
    {
        clearAt = -1;
        cleared = false; // (another round)
        return;
    }
    if (cleared)
        return;
    if (clearAt < 0 || clearAt - now > 10.0f)
        clearAt = now + 3.0f;
    if (now < clearAt)
        return;
    cleared = true;
    Log("Scenario TX: all %d nests are broken: the map is cleared", all);
    ((void(__fastcall*)(void*, void*))(MP_TX_CLEARED + g_mpDelta))(match, nullptr);
}

// a few times a second, in the lobby too (Watcher): the match is over, so the lobby's value goes back
static void TxKindAway()
{
    if (!g_txKind || (int)(GetTickCount() - g_txKindAt) < 4000)
        return;
    if (Readable(g_txKind, 4) && *g_txKind == g_txKindSet)
        *g_txKind = g_txKindWas;
    g_txKind = nullptr;
}
