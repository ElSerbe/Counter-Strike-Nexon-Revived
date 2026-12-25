// Scenario TX (mode 53, CSOGameRulesScenarioTX): up to four players clear a Studio map of monsters, with levels, gold,
// loot and skills. The game has no bot for it: the room's AI players join here as players of the mode's own class and
// botassist plays them. Only runs in its mode. Untested in game (written 2026-12-19).
// The game (mp.dll, hw.dll):
// - a player is ScenarioTX::Player (vtable 0x11958fb0; a CCSBot isn't one, and the mode reads its fields anyway: the
//   game's bots are refused here). Only player slots 1-4 count;
// - who a player is goes by the user id at pev +0x2d8 (0x114b7f00). hw.dll's ScenarioTXMgr (the mgr at 0x121d3d94) keeps
//   a record per id: +0 class, +4 level, +0x10 specialist, +0x20 name; ClientPutInServer (0x107820a0) registers it;
// - "joinclass <number>" (0x108b0d50) asks the lobby server for the class (packet 178, request 8, by the record's name),
//   +0x370f says it was asked; the answer (0x108af150) sends "joinclass" again, which spawns the player. CSNZ_Server
//   answers for ids from 0x70000000 as for AI players: the best person's level, nothing kept (manager/scenariotx.cpp);
// - an empty inventory gets an M4A1, a P228, a knife and a grenade of level 1 (0x108dba40, request 4's answer);
// - the dead come back by themselves (0x108afc10, +0x3760);
// - the map: blocks of 40 units from the origin at 0x11e61724. The monsters' nests ("vxl_missionspot") open when somebody
//   comes near; they and the monsters ("voxel_monster...") have the monster flag and health.
// How the bots play: they go with the nearest person, shoot what they see (monsters before nests), keep their distance,
// use their class's skills, and carry weapons of their level (a person's loot gets better; theirs would stay at 1).
// There is no navigation mesh for a Studio map: they learn the ground themselves, block by block, from where the players
// are outwards, a bit every frame (TxGrid).
static const int MODE_TX = 53;
static const DWORD MP_TXPLAYER_VT = 0x11958fb0, MP_TX_MGR = 0x121d3d94, MP_TX_MATCH = 0x11e469d4, MP_TX_ORIGIN = 0x11e61724;
static const DWORD MP_TX_ROLL_ITEM = 0x108dee60, MP_TX_GIVE_SLOT = 0x108d8d80;
static const int TX_PEV_USER = 0x2d8, TX_CLASS_ASKED = 0x370f, TX_INVENTORY = 0x14;
static const int TX_VF_INVENTORY = 0xc4 / 4, TX_VF_RECORD = 0xd4 / 4;
static const int TX_REC_CLASS = 0, TX_REC_LEVEL = 4, TX_REC_NAME = 0x20, TX_REC_NAME_SIZE = 0x30, TX_REC_NAME_CAP = 0x34;
static const unsigned TX_FIRST_BOT_ID = 0x70000000; // CSNZ_Server's kFirstBotID
static const int TX_MAX_PLAYERS = 4, TX_MAX_LEVEL = 30, TX_AMMO_TYPES = 0x102;
static const float TX_BLOCK = 40.0f, TX_VIEW = 2200.0f, TX_NEST_LATER = 500.0f, TX_CLOSE = 220.0f, TX_FAR_LEADER = 900.0f;

// ---- the ground: one node per block column and height a player can stand on, and the ways to the four next to it
struct TxNode
{
    short x, y, z; // z: the floor's height in quarters of a block
    int to[4];
    bool jump[4];
    float blockedUntil[4];
};
struct TxGrid
{
    int level = -1;
    V3 origin{};
    std::vector<TxNode> nodes;
    std::unordered_map<unsigned long long, int> at;
    size_t next = 0;         // nodes before it have been looked at
    std::vector<float> cost; // the search's, stamped so they needn't be cleared
    std::vector<int> from, stamp;
    int search = 0;
    bool reported = false;
};
static TxGrid g_txGrid;
static const int TX_DX[4] = { 1, 0, -1, 0 }, TX_DY[4] = { 0, 1, 0, -1 };
static const size_t TX_MAX_NODES = 60000;
static const float TX_QUARTER = TX_BLOCK / 4.0f;

static unsigned long long TxKey(int x, int y, int z)
{
    return (unsigned long long)(x & 0xfff) << 32 | (unsigned long long)(y & 0xfff) << 16 | (z & 0xffff);
}

// where a player standing on it has its feet
static V3 TxFeet(const TxNode& n)
{
    return { g_txGrid.origin.x + (n.x + 0.5f) * TX_BLOCK, g_txGrid.origin.y + (n.y + 0.5f) * TX_BLOCK, g_txGrid.origin.z + n.z * TX_QUARTER };
}

static int TxNodeAdd(int x, int y, float floorZ)
{
    int z = (int)floorf((floorZ - g_txGrid.origin.z) / TX_QUARTER + 0.5f);
    for (int dz : { 0, 1, -1 })
    {
        auto it = g_txGrid.at.find(TxKey(x, y, z + dz));
        if (it != g_txGrid.at.end())
            return it->second;
    }
    if (g_txGrid.nodes.size() >= TX_MAX_NODES)
        return -1;
    TxNode n{};
    n.x = (short)x;
    n.y = (short)y;
    n.z = (short)z;
    for (int& t : n.to)
        t = -1;
    int i = (int)g_txGrid.nodes.size();
    g_txGrid.nodes.push_back(n);
    g_txGrid.at[TxKey(x, y, z)] = i;
    return i;
}

// the crouching hull (32 x 32 x 36) from one place to another: both are its middle
static bool TxClear(V3 a, V3 b)
{
    TraceResult tr;
    HullLine(a, b, 1, nullptr, tr);
    return !tr.fStartSolid && !tr.fAllSolid && tr.flFraction >= 0.99f;
}

// the floor under a point within reach, for the hull; false: none
static bool TxFloor(V3 from, float reach, float& z)
{
    TraceResult tr;
    HullLine(from, from - V3{ 0, 0, reach }, 1, nullptr, tr);
    if (tr.fStartSolid || tr.fAllSolid || tr.flFraction >= 0.99f)
        return false;
    z = tr.vecEndPos[2] - 18.0f;
    return true;
}

static void TxExplore(int index)
{
    const V3 low{ 0, 0, 20 }, high{ 0, 0, 55 }, up{ 0, 0, TX_BLOCK }; // the two halves of somebody standing; a block higher
    for (int d = 0; d < 4; d++)
    {
        TxNode n = g_txGrid.nodes[index]; // (a copy: adding nodes moves them)
        V3 a = TxFeet(n), b = a + V3{ TX_DX[d] * TX_BLOCK, TX_DY[d] * TX_BLOCK, 0 };
        float z = 0;
        bool jump = false, way = TxClear(a + low, b + low) && TxClear(a + high, b + high) && TxFloor(b + low, 3 * TX_BLOCK + 10, z);
        if (!way) // onto a block: room above the head, then over it
            jump = way = TxClear(a + high, a + up + high) && TxClear(a + up + low, b + up + low) && TxClear(a + up + high, b + up + high) &&
                         TxFloor(b + up + low, TX_BLOCK, z) && z > a.z;
        if (!way)
            continue;
        int to = TxNodeAdd(n.x + TX_DX[d], n.y + TX_DY[d], z);
        g_txGrid.nodes[index].to[d] = to;
        g_txGrid.nodes[index].jump[d] = jump;
    }
}

static float TxFeetZ(void* e) { return Origin(e).z - (F<int>(Vars(e), EV_FLAGS) & 0x4000 /* ducking */ ? 18.0f : 36.0f); }
static V3 TxFeetOf(void* e) { return { Origin(e).x, Origin(e).y, TxFeetZ(e) }; }

// the node somebody stands on (or over); add: learn it when it isn't known
static int TxNodeAt(V3 feet, bool add)
{
    int x = (int)floorf((feet.x - g_txGrid.origin.x) / TX_BLOCK), y = (int)floorf((feet.y - g_txGrid.origin.y) / TX_BLOCK);
    int z = (int)floorf((feet.z - g_txGrid.origin.z) / TX_QUARTER + 0.5f);
    for (int dz : { 0, 1, -1, 2, -2, -3, -4, -5, -6, -7, -8 })
    {
        auto it = g_txGrid.at.find(TxKey(x, y, z + dz));
        if (it != g_txGrid.at.end())
            return it->second;
    }
    if (!add)
        return -1;
    V3 mid{ g_txGrid.origin.x + (x + 0.5f) * TX_BLOCK, g_txGrid.origin.y + (y + 0.5f) * TX_BLOCK, feet.z + 24.0f };
    float floorZ;
    return TxFloor(mid, 3 * TX_BLOCK, floorZ) ? TxNodeAdd(x, y, floorZ) : -1;
}

static void TxGridFrame(const std::vector<void*>& players)
{
    if (!g_TraceHull)
        return;
    if (g_txGrid.level != g_nav.level)
    {
        g_txGrid = TxGrid();
        g_txGrid.level = g_nav.level;
        float* o = (float*)(MP_TX_ORIGIN + g_mpDelta);
        if (Readable(o, 12))
            g_txGrid.origin = { o[0], o[1], o[2] };
    }
    for (void* e : players)
        if (Alive(e) && (F<int>(Vars(e), EV_FLAGS) & 0x200 /* on the ground */))
            TxNodeAt(TxFeetOf(e), true);
    // 1.5 ms of a frame at most
    LARGE_INTEGER freq, start, now;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&start);
    do
    {
        if (g_txGrid.next >= g_txGrid.nodes.size())
            break;
        TxExplore((int)g_txGrid.next++);
        QueryPerformanceCounter(&now);
    } while ((now.QuadPart - start.QuadPart) * 2000 < freq.QuadPart * 3);
    if (!g_txGrid.reported && g_txGrid.next >= g_txGrid.nodes.size() && g_txGrid.nodes.size() > 1)
    {
        g_txGrid.reported = true;
        Log("Scenario TX: the ground is known: %d places to stand on", (int)g_txGrid.nodes.size());
    }
}

// the way from one node to another, or to the known place nearest the goal when there's none (path: after the start)
static void TxFindPath(int start, int goalNode, V3 goal, std::vector<int>& path)
{
    path.clear();
    if (start < 0)
        return;
    TxGrid& g = g_txGrid;
    g.cost.resize(g.nodes.size());
    g.from.resize(g.nodes.size());
    g.stamp.resize(g.nodes.size(), 0);
    int s = ++g.search;
    float now = Now();
    typedef std::pair<float, int> Open;
    std::vector<Open> open;
    auto further = [](const Open& a, const Open& b) { return a.first > b.first; };
    auto left = [&](int i) { return Len(TxFeet(g.nodes[i]) - goal) / TX_BLOCK; };
    g.cost[start] = 0;
    g.from[start] = -1;
    g.stamp[start] = s;
    open.push_back({ left(start), start });
    int best = start;
    float bestLeft = left(start);
    while (!open.empty())
    {
        std::pop_heap(open.begin(), open.end(), further);
        Open top = open.back();
        open.pop_back();
        int i = top.second;
        float l = left(i);
        if (top.first > g.cost[i] + l + 0.01f)
            continue; // an older, longer way to it
        if (l < bestLeft)
        {
            bestLeft = l;
            best = i;
        }
        if (i == goalNode)
        {
            best = i;
            break;
        }
        const TxNode& n = g.nodes[i];
        for (int d = 0; d < 4; d++)
        {
            int t = n.to[d];
            if (t < 0 || n.blockedUntil[d] > now)
                continue;
            float c = g.cost[i] + (n.jump[d] ? 3.0f : 1.0f);
            if (g.stamp[t] == s && g.cost[t] <= c)
                continue;
            g.stamp[t] = s;
            g.cost[t] = c;
            g.from[t] = i;
            open.push_back({ c + left(t), t });
            std::push_heap(open.begin(), open.end(), further);
        }
    }
    for (int i = best; i >= 0 && i != start; i = g.from[i])
        path.push_back(i);
    std::reverse(path.begin(), path.end());
}

// ---- the players
struct TxBot
{
    unsigned user = 0;
    int slot = 0, tries = 0, classNumber = 1, rolledLevel = 0;
    float joinAt = 0, rollAt = 0, spawnAt = 0;
    bool alive = false;
    void* target = nullptr;
    float lookAt = 0, seenAt = -100, burstUntil = 0, pauseUntil = 0, skillAt = 0, strafeUntil = 0, reloadAt = 0;
    int strafe = 1;
    std::vector<int> path;
    size_t wp = 0;
    float pathAt = 0, stuckAt = 0, jumpAt = 0, asideUntil = 0;
    int asideSide = 1, stuckCount = 0;
    V3 stuckFrom{};
    float yaw = 0, pitch = 0;
    std::unordered_map<int, int> ammo; // the most seen of each kind
    float ammoAt = 0;
};
static std::unordered_map<void*, TxBot> g_txBots;
static int g_txMarkLevel = -1;
static float g_txReadySince = -1, g_txLastFrame = -1;

static void* TxMgr()
{
    typedef void*(__cdecl * GetFn)();
    GetFn* get = (GetFn*)(MP_TX_MGR + g_mpDelta);
    void* mgr = Readable(get, 4) && *get ? (*get)() : nullptr;
    return mgr && Readable(mgr, 4) ? mgr : nullptr;
}

static unsigned char* TxMgrCall(int slot, unsigned arg)
{
    typedef unsigned char*(__thiscall * Fn)(void*, unsigned);
    void* mgr = TxMgr();
    return mgr ? (*(Fn**)mgr)[slot](mgr, arg) : nullptr;
}

static unsigned char* TxRecord(unsigned user)
{
    unsigned char* r = user ? TxMgrCall(TX_VF_RECORD, user) : nullptr;
    return r && Readable(r, 0x50) ? r : nullptr;
}

// the request for a class names the player by the record's name (a std::string: short ones are kept in place)
static bool TxNameRecord(unsigned char* r, const std::string& name)
{
    if (*(unsigned*)(r + TX_REC_NAME_CAP) != 15)
        return false;
    size_t n = (std::min)(name.size(), (size_t)15);
    while (n && n < name.size() && ((unsigned char)name[n] & 0xc0) == 0x80)
        n--; // not in the middle of a letter
    memcpy(r + TX_REC_NAME, name.c_str(), n);
    r[TX_REC_NAME + n] = 0;
    *(unsigned*)(r + TX_REC_NAME_SIZE) = (unsigned)n;
    return n > 0;
}

// RoomBotQuota: the game's own bots aren't players of this mode, the room's AI players join by TxCreate
static bool TxRefusesBot(const char* which)
{
    if (GameMode() != MODE_TX)
        return false;
    static int level = -1;
    if (level != g_nav.level)
    {
        level = g_nav.level;
        Log("Scenario TX: the game's bots (%s) are refused: the room's AI players join as players", which);
    }
    return true;
}

static void TxMark()
{
    if (g_txMarkLevel == g_nav.level || g_matchFetch != 2 || !g_matchKnown)
        return;
    g_txMarkLevel = g_nav.level;
    g_txBots.clear();
    g_txReadySince = -1;
    g_zgPlayers.clear(); // (their list: what protects fake players, see modes/zombie_giant.inl, goes by it)
    int n = 0;
    EnterCriticalSection(&g_matchLock);
    for (auto& m : g_matchBots)
        if (!m.edict && !m.gone && n < TX_MAX_PLAYERS - 1)
        {
            m.fakePlayer = true;
            ZgPlayer z;
            z.name = m.name;
            z.character = m.character;
            g_zgPlayers.push_back(z);
            n++;
        }
    LeaveCriticalSection(&g_matchLock);
    Log("Scenario TX: %d room AI players will join", n);
}

static void TxCreate(ZgPlayer& z, float now)
{
    z.tried = true;
    void* e = g_CreateFakeClient(z.name.c_str());
    if (!e)
    {
        Log("Scenario TX: couldn't add '%s' (server full?)", z.name.c_str());
        return;
    }
    int slot = g_IndexOfEdict(e);
    g_FreeEntPrivateData(e);
    ((EdictFn)(MP_CREATE_PLAYER + g_mpDelta))(e);
    unsigned char* pl = (unsigned char*)PrivateOf(e);
    if (!pl || *(DWORD*)pl != MP_TXPLAYER_VT + g_mpDelta || slot < 1 || slot > TX_MAX_PLAYERS)
    {
        Log("Scenario TX: '%s' can't play (class 0x%08lx, slot %d): removed", z.name.c_str(), pl ? *(DWORD*)pl - g_mpDelta : 0, slot);
        char cmd[96];
        snprintf(cmd, sizeof(cmd), "kick \"%s\"\n", z.name.c_str());
        g_zgKickNames.push_back(z.name);
        g_ServerCommand(cmd);
        return;
    }
    TxBot& b = g_txBots[e];
    b = TxBot();
    b.slot = slot;
    b.user = TX_FIRST_BOT_ID + slot;
    char* info = g_GetInfoKeyBuffer ? g_GetInfoKeyBuffer(e) : nullptr;
    if (info)
        g_SetClientKeyValue(slot, info, "*bot", "1");
    F<unsigned>(Vars(e), TX_PEV_USER) = b.user; // before the mode registers it
    ((EdictFn)(MP_PUT_IN_SERVER + g_mpDelta))(e);
    F<int>(Vars(e), EV_FLAGS) |= FL_FAKECLIENT;
    F<unsigned>(Vars(e), TX_PEV_USER) = b.user;
    unsigned char* r = TxRecord(b.user);
    bool named = r && TxNameRecord(r, z.name);
    *(int*)(pl + PLAYER_TEAM) = 2;
    *(int*)(pl + 0xe10) = 1; // see CreateZgPlayer: the menu's state, or the choice is refused
    *(int*)(pl + 0xcc0) = 4;
    int joined = ((ChooseTeamFn)(MP_CHOOSETEAM + g_mpDelta))(pl, 2);
    int id = z.character > 0 && CharacterFits(z.character, 2) ? z.character
             : !cfg.characters[2].empty()                     ? cfg.characters[2][rand() % cfg.characters[2].size()]
                                                              : 0;
    int number = id ? CharacterClassNumber(id) : 0;
    b.classNumber = number > 0 ? number : 1;
    b.joinAt = now + 0.5f;
    z.edict = e;
    EnterCriticalSection(&g_matchLock);
    for (size_t i = 0; i < g_matchBots.size(); i++)
        if (g_matchBots[i].fakePlayer && !g_matchBots[i].edict && g_matchBots[i].name == z.name)
        {
            g_matchBots[i].edict = e;
            StateFor(e).roomBot = (int)i;
            break;
        }
    LeaveCriticalSection(&g_matchLock);
    Log("Scenario TX: '%s' joined in slot %d (user 0x%x, record %s, team choice %s, class %d)", z.name.c_str(), slot, b.user,
        !r ? "MISSING" : named ? "named" : "NOT named", joined ? "accepted" : "REFUSED", b.classNumber);
}

// weapons of its own level: the two guns of the bag are made again, as the game makes a monster's loot
static void TxRollWeapons(void* e, TxBot& b, int level, float now)
{
    if (level <= b.rolledLevel || now < b.rollAt || now - b.spawnAt < 2.0f)
        return;
    b.rollAt = now + 5.0f;
    unsigned char* match = *(unsigned char**)(MP_TX_MATCH + g_mpDelta);
    void* bag = match && Readable(match + TX_INVENTORY, 4) ? *(void**)(match + TX_INVENTORY) : nullptr;
    unsigned char* items = bag ? TxMgrCall(TX_VF_INVENTORY, b.slot) : nullptr;
    if (!items || !Readable(items, 12))
        return;
    // an unordered_map: the list behind it, {next, previous, bag, slot, item}
    struct Item
    {
        Item *next, *prev;
        int bag, slot;
        void* item;
    };
    Item* head = *(Item**)(items + 4);
    void* guns[3] = { nullptr, nullptr, nullptr };
    if (Readable(head, 8))
    {
        int seen = 0;
        for (Item* n = head->next; n != head && Readable(n, sizeof(Item)) && seen < 200; n = n->next, seen++)
            if (n->bag == 1 && (n->slot == 1 || n->slot == 2))
                guns[n->slot] = n->item;
    }
    if (!guns[1] && !guns[2])
        return; // the lobby server's answer isn't here yet
    typedef void(__thiscall * RollFn)(void* bag, void* item, int level, int player, int grade, int exact);
    typedef void*(__thiscall * GiveFn)(void* bag, int player, int slot);
    int grade = (std::min)(3, 1 + level / 10);
    for (int s = 2; s >= 1; s--) // (the rifle last: it's the one held)
        if (guns[s])
        {
            ((RollFn)(MP_TX_ROLL_ITEM + g_mpDelta))(bag, guns[s], level, b.slot, grade, 1);
            ((GiveFn)(MP_TX_GIVE_SLOT + g_mpDelta))(bag, b.slot, s);
        }
    b.rolledLevel = level;
    Log("Scenario TX: '%s' carries weapons of level %d (grade %d)", String(F<int>(Vars(e), EV_NETNAME)), level, grade);
}

// endless reserve ammunition: they don't go shopping
static void TxAmmo(unsigned char* pl, TxBot& b, float now)
{
    if (now < b.ammoAt && b.ammoAt - now < 5.0f)
        return;
    b.ammoAt = now + 2.0f;
    int* ammo = (int*)(pl + PLAYER_AMMO);
    if (!Readable(ammo, TX_AMMO_TYPES * 4))
        return;
    for (int i = 1; i < TX_AMMO_TYPES; i++)
    {
        if (ammo[i] <= 0 && !b.ammo.count(i))
            continue;
        int& most = b.ammo[i];
        if (ammo[i] > most && ammo[i] < 10000)
            most = ammo[i];
        else if (ammo[i] >= 0 && ammo[i] * 3 < most)
            ammo[i] = most;
    }
}

static bool TxIsNest(void* e)
{
    const char* c = ClassName(e);
    return c && !strcmp(c, "vxl_missionspot");
}

// The nests (the huge green vats; CVoxelScenarioTXMissionSpot, the entity's +0xd0) are a chain: each one's +0x18c is the
// next, and only the next of the chain waits for somebody to come near (state 1), opens (2: it can be hurt, three at
// most at a time) and makes the one after it wait. Any other can't be hurt at all, whoever stands at it, so whoever
// took another way through the map found vats nothing breaks (#300). The one somebody comes to changes places in the
// chain with the one that waits: the game's own rules go on from there.
static const DWORD MP_TX_NEST_VT = 0x117ea7d4, MP_TX_NEST_WAIT = 0x10a7f5a0, MP_TX_NEST_MARK = 0x108ac5a0, MP_TX_NESTS_OPEN = 0x11ec3480,
                   MP_TX_NEST_RANGE = 0x11e458d0;
static const int TX_NEST_OF = 0xd0, TX_NEST_STATE = 0x15c, TX_NEST_NEXT = 0x18c, TX_NEST_THINK = 0x98, TX_MATCH_MAP = 0x10,
                 TX_MAP_FIRST = 0x360324, TX_MAP_LAST = 0x360328;

static unsigned char* TxNestOf(void* e)
{
    unsigned char* p = (unsigned char*)PrivateOf(e);
    unsigned char* n = p && Readable(p, 0xd8) ? *(unsigned char**)(p + TX_NEST_OF) : nullptr;
    return n && Readable(n, 0x190) && *(DWORD*)n == MP_TX_NEST_VT + g_mpDelta ? n : nullptr;
}

static bool TxNestOpen(void* e)
{
    unsigned char* n = TxNestOf(e);
    return !n || *(int*)(n + TX_NEST_STATE) == 2;
}

static void TxNests(const std::vector<void*>& players, float now)
{
    static float next = 0;
    if (now < next && next - now < 5.0f)
        return;
    next = now + 0.5f;
    unsigned char* match = *(unsigned char**)(MP_TX_MATCH + g_mpDelta);
    unsigned char* map = match && Readable(match + TX_MATCH_MAP, 4) ? *(unsigned char**)(match + TX_MATCH_MAP) : nullptr;
    if (!map || !Readable(map + TX_MAP_FIRST, 8))
        return;
    std::map<unsigned char*, void*> nests;
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        if (TxIsNest(e))
            if (unsigned char* n = TxNestOf(e))
                nests[n] = e;
    });
    std::vector<unsigned char*> chain;
    for (unsigned char* n = *(unsigned char**)(map + TX_MAP_FIRST); n && nests.count(n) && chain.size() < nests.size();
         n = *(unsigned char**)(n + TX_NEST_NEXT))
        chain.push_back(n);
    auto state = [](unsigned char* n) -> int& { return *(int*)(n + TX_NEST_STATE); };
    int waits = -1, waiting = 0, open = 0;
    for (size_t i = 0; i < chain.size(); i++)
    {
        if (state(chain[i]) == 1)
            waits = (int)i, waiting++;
        open += state(chain[i]) == 2;
    }
    static int told = -1;
    if (!chain.empty() && told != g_nav.level)
    {
        told = g_nav.level;
        Log("Scenario TX: %d nests, %d of them in the game's chain", (int)nests.size(), (int)chain.size());
    }
    if (waiting != 1 || open >= 3 || *(int*)(MP_TX_NESTS_OPEN + g_mpDelta) >= 3)
        return;
    float** setting = (float**)(MP_TX_NEST_RANGE + g_mpDelta);
    float range = Readable(setting, 4) && Readable(*setting, 4) ? **setting : 0;
    if (!(range >= 100.0f && range <= 3000.0f))
        range = 600.0f;
    auto nearest = [&](unsigned char* n) {
        float best = 1e9f;
        for (void* e : players)
            if (Alive(e) && fabsf(Origin(e).z - Origin(nests[n]).z) < 200.0f)
                best = (std::min)(best, Len2D(Origin(e) - Origin(nests[n])));
        return best;
    };
    int come = -1;
    float best = (std::min)(range, nearest(chain[waits])); // (closer to the one that waits: it opens by itself)
    for (size_t i = waits + 1; i < chain.size(); i++)
        if (state(chain[i]) == 0)
        {
            float d = nearest(chain[i]);
            if (d < best)
                best = d, come = (int)i;
        }
    if (come < 0)
        return;
    unsigned char *was = chain[waits], *now_ = chain[come];
    std::swap(chain[waits], chain[come]);
    for (size_t i = 0; i < chain.size(); i++)
        *(unsigned char**)(chain[i] + TX_NEST_NEXT) = i + 1 < chain.size() ? chain[i + 1] : nullptr;
    *(unsigned char**)(map + TX_MAP_FIRST) = chain.front();
    *(unsigned char**)(map + TX_MAP_LAST) = chain.back();
    state(was) = 0;
    *(float*)(was + TX_NEST_THINK) = 0;
    ((void(__fastcall*)(void*, void*))(MP_TX_NEST_WAIT + g_mpDelta))(now_, nullptr);
    ((void(__cdecl*)())(MP_TX_NEST_MARK + g_mpDelta))(); // the players' mark
    static int reports = 0;
    if (reports++ < 60)
        Log("Scenario TX: somebody is at nest %d (%.0f u) and the game waited at %d: that one now", come + 1, best, waits + 1);
}

#include "scenario_tx_kind.inl" // hunt, mission or tutorial: whether the nests, the bosses and the map's end work

static void* TxPickTarget(void* e, TxBot& b, V3 eye, float now)
{
    if (b.target && (!IsLivingMonster(b.target) || now - b.seenAt > 1.5f))
        b.target = nullptr;
    if (now < b.lookAt && b.lookAt - now < 1.0f)
        return b.target;
    b.lookAt = now + 0.2f + Rnd() * 0.1f;
    static std::vector<std::pair<float, void*>> found;
    found.clear();
    ForEntitiesNear(eye, TX_VIEW, [&](void* o) {
        if (o == e || !IsLivingMonster(o) || (TxIsNest(o) && !TxNestOpen(o)))
            return;
        float d = Len(Center(o) - eye) + (TxIsNest(o) ? TX_NEST_LATER : 0.0f);
        found.push_back({ o == b.target ? d * 0.7f : d, o });
    });
    std::sort(found.begin(), found.end(), [](const std::pair<float, void*>& x, const std::pair<float, void*>& y) { return x.first < y.first; });
    for (size_t i = 0; i < found.size() && i < 8; i++)
        if (CanSee(e, eye, found[i].second))
        {
            b.target = found[i].second;
            b.seenAt = now;
            break;
        }
    return b.target;
}

static float TxTurn(float from, float to, float most)
{
    float d = AngleDiff(to, from);
    return from + (d > most ? most : d < -most ? -most : d);
}

// walks to a place: the yaw of the next step; false when it's there or knows no way
static bool TxWalk(void* e, TxBot& b, V3 goal, float arrive, float now, float& yaw, unsigned short& buttons)
{
    V3 me = Origin(e), feet = TxFeetOf(e);
    if (Len2D(goal - feet) < arrive && fabsf(goal.z - feet.z) < 60.0f)
    {
        b.path.clear();
        b.stuckAt = 0;
        return false;
    }
    TxGrid& g = g_txGrid;
    if (now >= b.pathAt || b.pathAt - now > 3.0f || b.wp >= b.path.size())
    {
        int start = TxNodeAt(feet, true), end = TxNodeAt(goal, false);
        TxFindPath(start, end, goal, b.path);
        b.wp = 0;
        b.pathAt = now + 0.8f + Rnd() * 0.4f;
    }
    while (b.wp < b.path.size())
    {
        V3 p = TxFeet(g.nodes[b.path[b.wp]]);
        if (Len2D(p - feet) > 22.0f || p.z - feet.z > 24.0f)
            break;
        b.wp++;
    }
    if (b.wp >= b.path.size())
        return false; // as near as it can get
    const TxNode& first = g.nodes[b.path[b.wp]];
    V3 to = TxFeet(first);
    // straight on while it's level, open, and all of it is ground it knows
    const V3 low{ 0, 0, 22 }, high{ 0, 0, 55 };
    for (size_t i = b.wp + 1, last = (std::min)(b.path.size(), b.wp + 8); i < last; i++)
    {
        const TxNode& n = g.nodes[b.path[i]];
        V3 p = TxFeet(n);
        if (abs(n.z - first.z) > 1 || fabsf(p.z - feet.z) > 12.0f || !TxClear(feet + low, p + low) || !TxClear(feet + high, p + high))
            break;
        bool ground = true;
        int steps = (int)(Len2D(p - feet) / (TX_BLOCK * 0.5f));
        for (int s = 1; s < steps && ground; s++)
        {
            int at = TxNodeAt(feet + (p - feet) * ((float)s / steps), false);
            ground = at >= 0 && abs(g.nodes[at].z - first.z) <= 1;
        }
        if (!ground)
            break;
        to = p;
        b.wp = i;
    }
    if (to.z - feet.z > 24.0f && Len2D(to - feet) < TX_BLOCK * 1.4f && now >= b.jumpAt)
    {
        buttons |= IN_JUMP;
        b.jumpAt = now + 0.5f;
    }
    yaw = YawOf(to - feet);
    // getting nowhere: a jump and a step aside, then another way
    if (b.stuckAt == 0 || b.stuckAt > now || Len2D(me - b.stuckFrom) > 30.0f)
    {
        if (Len2D(me - b.stuckFrom) > 30.0f)
            b.stuckCount = 0;
        b.stuckFrom = me;
        b.stuckAt = now;
    }
    else if (now - b.stuckAt > 0.9f)
    {
        b.stuckAt = now;
        b.stuckCount++;
        buttons |= IN_JUMP;
        b.asideUntil = now + 0.45f;
        b.asideSide = -b.asideSide;
        if (b.stuckCount >= 2)
        {
            int at = TxNodeAt(feet, false);
            for (int d = 0; at >= 0 && d < 4; d++)
                if (g.nodes[at].to[d] >= 0 && fabsf(AngleDiff(YawOf(V3{ (float)TX_DX[d], (float)TX_DY[d], 0 }), yaw)) < 46.0f)
                    g.nodes[at].blockedUntil[d] = now + 15.0f;
            b.path.clear();
            static int reports = 0;
            if (reports++ < 40)
                Log("Scenario TX: '%s' stuck at %.0f %.0f %.0f going to %.0f %.0f %.0f", String(F<int>(Vars(e), EV_NETNAME)), me.x, me.y, me.z,
                    goal.x, goal.y, goal.z);
        }
    }
    if (now < b.asideUntil)
        yaw += 70.0f * b.asideSide;
    return true;
}

static void TxThink(void* e, TxBot& b, float now, float dt, float& fwd, float& side, unsigned short& buttons)
{
    unsigned char* v = Vars(e);
    V3 me = Origin(e), eye = Eye(e);
    void* leader = FindLeader(me);
    void* target = TxPickTarget(e, b, eye, now);
    float wantYaw = b.yaw, wantPitch = 0, moveYaw = b.yaw, speed = F<float>(v, EV_MAXSPEED);
    bool move = false;
    float leaderFar = leader ? Len(Origin(leader) - me) : 0.0f;
    if (target)
    {
        V3 d = Center(target) - eye;
        float dist = Len(d);
        wantYaw = YawOf(d);
        wantPitch = PitchOf(d);
        bool sees = now - b.seenAt < 0.45f, nest = TxIsNest(target);
        float off = fabsf(AngleDiff(wantYaw, b.yaw)) + fabsf(wantPitch - b.pitch);
        float fits = atanf(24.0f / (std::max)(dist, 1.0f)) * RAD + 1.0f;
        if (sees && off < fits * 2.0f && now >= b.pauseUntil)
        {
            if (b.burstUntil <= now)
                b.burstUntil = now + (dist < 500.0f ? 1.4f : 0.6f) + Rnd() * 0.4f;
            buttons |= IN_ATTACK;
            if (b.burstUntil - now < dt * 1.5f)
                b.pauseUntil = now + 0.15f + Rnd() * 0.15f; // (letting go also lets an empty gun reload)
        }
        if (sees && dist < 800.0f && now >= b.skillAt)
        {
            char cmd[16];
            snprintf(cmd, sizeof(cmd), "txsk_%d", rand() % 8);
            FakeCommand(e, cmd);
            b.skillAt = now + 4.0f + Rnd() * 6.0f;
        }
        if (now >= b.strafeUntil || b.strafeUntil - now > 5.0f)
        {
            b.strafeUntil = now + 0.7f + Rnd() * 1.1f;
            b.strafe = rand() % 3 - 1;
        }
        if (leader && leaderFar > TX_FAR_LEADER)
            move = TxWalk(e, b, TxFeetOf(leader), 200.0f, now, moveYaw, buttons);
        else if (!nest && dist < TX_CLOSE)
        {
            // back off, to the side where there's room
            float lean = 50.0f * (b.strafe ? b.strafe : 1);
            for (float turn : { 180.0f, 180.0f + lean, 180.0f - lean, 90.0f, -90.0f })
                if (BodyStep(e, me, wantYaw + turn, 40.0f))
                {
                    moveYaw = wantYaw + turn;
                    move = true;
                    break;
                }
        }
        else if (dist > (nest ? 450.0f : 900.0f) || !sees)
        {
            V3 at = Center(target);
            at.z = F<float>(Vars(target), EV_ABSMIN + 8);
            move = TxWalk(e, b, at, 200.0f, now, moveYaw, buttons);
        }
        else if (b.strafe)
        {
            float yaw = wantYaw + 90.0f * b.strafe;
            if (BodyStep(e, me, yaw, 40.0f) && TxNodeAt(TxFeetOf(e) + YawDir(yaw) * 50.0f, false) >= 0) // (not over an edge)
            {
                moveYaw = yaw;
                move = true;
            }
        }
    }
    else if (leader)
    {
        V3 spot = FormationSpot(leader, b.slot, 130.0f);
        spot.z = TxFeetZ(leader);
        move = TxWalk(e, b, spot, 60.0f, now, moveYaw, buttons);
        // walking it looks ahead, standing each watches a side
        wantYaw = move ? moveYaw : F<float>(Vars(leader), EV_VANGLE + 4) + 60.0f * (b.slot - 3);
        if (now >= b.reloadAt)
        {
            b.reloadAt = now + 6.0f;
            if (now - b.seenAt > 2.0f)
                buttons |= IN_RELOAD;
        }
    }
    b.yaw = AngleDiff(TxTurn(b.yaw, wantYaw, (target ? 420.0f : 260.0f) * dt), 0.0f);
    float lift = 220.0f * dt, dp = wantPitch - b.pitch;
    b.pitch += dp > lift ? lift : dp < -lift ? -lift : dp;
    if (move)
    {
        float a = AngleDiff(moveYaw, b.yaw) / RAD;
        fwd = cosf(a) * speed;
        side = -sinf(a) * speed;
        if (fwd > 1.0f)
            buttons |= IN_FORWARD;
        if (side > 1.0f)
            buttons |= IN_MOVERIGHT;
        else if (side < -1.0f)
            buttons |= IN_MOVELEFT;
    }
}

static void TxDrive(ZgPlayer& z, float now, float dt)
{
    void* e = z.edict;
    unsigned char* v = Vars(e);
    unsigned char* pl = (unsigned char*)PrivateOf(e);
    if (!pl || !(F<int>(v, EV_FLAGS) & FL_CLIENT) || *(DWORD*)pl != MP_TXPLAYER_VT + g_mpDelta)
    {
        Log("Scenario TX: '%s' left the game", z.name.c_str());
        g_txBots.erase(e);
        z.edict = nullptr;
        return;
    }
    TxBot& b = g_txBots[e];
    if (F<unsigned>(v, TX_PEV_USER) != b.user)
    {
        static int reports = 0;
        if (reports++ < 10)
            Log("Scenario TX: '%s' had its user id changed to 0x%x: put back", z.name.c_str(), F<unsigned>(v, TX_PEV_USER));
        F<unsigned>(v, TX_PEV_USER) = b.user;
    }
    *(float*)(pl + PLAYER_LAST_MOVEMENT) = now; // never idle-kicked
    *(int*)(pl + 0x2f54) = 0;                   // see DriveZgPlayer
    float fwd = 0, side = 0;
    unsigned short buttons = 0;
    unsigned char* r = TxRecord(b.user);
    if (!Alive(e))
    {
        if (b.alive)
            Log("Scenario TX: '%s' died", z.name.c_str());
        b.alive = false;
        b.target = nullptr;
        b.path.clear();
        // its class: asked until the lobby server answers (then the game spawns it)
        if (r && !*(int*)(r + TX_REC_CLASS) && now >= b.joinAt && b.tries < 4)
        {
            b.joinAt = now + 8.0f;
            b.tries++;
            pl[TX_CLASS_ASKED] = 0;
            if (*(int*)(pl + 0xe10) != 3)
            {
                Log("Scenario TX: '%s' has the menu state %d: set to the class choice", z.name.c_str(), *(int*)(pl + 0xe10));
                *(int*)(pl + 0xe10) = 3;
            }
            char n[16];
            snprintf(n, sizeof(n), "%d", b.classNumber);
            FakeCommand(e, "joinclass", n);
            Log("Scenario TX: '%s' asks for class %s (%d)", z.name.c_str(), n, b.tries);
        }
    }
    else
    {
        if (!b.alive)
        {
            b.alive = true;
            b.spawnAt = now;
            b.rolledLevel = 0;
            b.yaw = F<float>(v, EV_VANGLE + 4);
            b.pitch = 0;
            b.skillAt = now + 5.0f;
            b.stuckAt = 0;
            Log("Scenario TX: '%s' spawns: class %d, level %d, health %.0f, speed %.0f", z.name.c_str(), r ? *(int*)(r + TX_REC_CLASS) : 0,
                r ? *(int*)(r + TX_REC_LEVEL) : 0, F<float>(v, EV_HEALTH), F<float>(v, EV_MAXSPEED));
        }
        // (joining players get speed 1 until the game gives them theirs: fake ones may never get it)
        if (F<float>(v, EV_MAXSPEED) <= 1.0f && now - b.spawnAt > 2.0f && g_SetClientMaxspeed)
        {
            void* leader = FindLeader(Origin(e));
            if (leader && F<float>(Vars(leader), EV_MAXSPEED) > 1.0f)
            {
                g_SetClientMaxspeed(e, 240.0f);
                F<float>(v, EV_MAXSPEED) = 240.0f;
            }
        }
        int level = r ? *(int*)(r + TX_REC_LEVEL) : 0;
        if (level > 1 && level <= TX_MAX_LEVEL)
            TxRollWeapons(e, b, level, now);
        TxAmmo(pl, b, now);
        TxThink(e, b, now, dt, fwd, side, buttons);
    }
    float ang[3] = { b.pitch, AngleDiff(b.yaw, 0.0f), 0 };
    float *va = (float*)(v + EV_VANGLE), *an = (float*)(v + EV_ANGLES);
    va[0] = ang[0];
    va[1] = ang[1];
    va[2] = 0;
    an[0] = ang[0] / -3.0f;
    an[1] = ang[1];
    an[2] = 0;
    int ms = (int)(dt * 1000.0f);
    g_RunPlayerMove(e, ang, fwd, side, 0, buttons, 0, (unsigned char)(ms < 1 ? 1 : ms > 100 ? 100 : ms));
}

// botassist.log, every 20 s: what a report of a match needs
static void TxCensus(float now)
{
    static float next = 0;
    static int reports = 0;
    if ((now < next && next - now < 60.0f) || reports >= 60 || g_txBots.empty())
        return;
    next = now + 20.0f;
    reports++;
    int monsters = 0, nests = 0;
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        if (IsLivingMonster(e))
            (TxIsNest(e) ? nests : monsters)++;
    });
    std::string line;
    for (auto& t : g_txBots)
    {
        char one[128];
        V3 o = Origin(t.first);
        const TxBot& b = t.second;
        snprintf(one, sizeof(one), " [slot %d %s %.0f %.0f %.0f hp %.0f%s, %d steps to go]", b.slot, b.alive ? "alive" : "dead", o.x, o.y, o.z,
                 F<float>(Vars(t.first), EV_HEALTH), b.target ? " fights" : "", (int)(b.path.size() - (std::min)(b.wp, b.path.size())));
        line += one;
    }
    Log("Scenario TX: %d monsters, %d nests, %d places known;%s", monsters, nests, (int)g_txGrid.nodes.size(), line.c_str());
}

static void TxRun()
{
    LoadNav();
    UpdateMatchBots();
    UpdateZgPlayers(); // (a new match: the last one's fake players leave)
    float now = Now();
    if (now == g_txLastFrame)
        return;
    float dt = g_txLastFrame < 0 || now < g_txLastFrame || now - g_txLastFrame > 0.25f ? 0.02f : now - g_txLastFrame;
    g_txLastFrame = now;
    TxKindFrame(now); // (before the first round, and with nobody in yet)
    if (!g_CreateFakeClient || !g_FreeEntPrivateData || !g_ClientCommandTrampoline || !g_IndexOfEdict)
        return;
    TxMark();
    if (g_txMarkLevel != g_nav.level)
        return;
    static std::vector<void*> players;
    players.clear();
    bool person = false;
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        if (!(F<int>(Vars(e), EV_FLAGS) & FL_CLIENT))
            return;
        players.push_back(e);
        person = person || (IsHuman(e) && Alive(e));
    });
    if (person)
    {
        if (g_txReadySince < 0 || g_txReadySince > now)
            g_txReadySince = now;
        TxGridFrame(players);
    }
    if (g_txReadySince >= 0 && now - g_txReadySince > 2.0f) // a person is in the match: they follow, one a second
        for (auto& z : g_zgPlayers)
            if (!z.tried)
            {
                TxCreate(z, now);
                g_txReadySince = now - 1.0f;
                break;
            }
    TxNests(players, now);
    for (auto& z : g_zgPlayers)
        if (z.edict)
            TxDrive(z, now, dt);
    TxCensus(now);
}

// every server frame
static void TxFrame()
{
    static int faults = 0;
    if (!cfg.enabled || g_edictToVars < 0 || !g_pGlobals || !*g_pGlobals || !g_mpDelta || faults >= 5 || GameMode() != MODE_TX)
        return;
    __try
    {
        TxRun();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        faults++;
        Log("Scenario TX: error in the bots' code%s", faults >= 5 ? ", the fifth: they're left alone from now on" : "");
    }
}
