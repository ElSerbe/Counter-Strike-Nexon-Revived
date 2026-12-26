// ---------------------------------------------------------------- the bots' accessories (the room option botCostumes)
// What a player wears (head, back, arms, hips, face, pet...) is ten item ids in the player, +0x317c. 0x113f6f60 (cdecl,
// player) tells everyone about them when the player's character is set: a message that takes off all it had (0x87) and one
// for each accessory (0x86); who joins later gets them from the same ten (0x113f69e0). With the room's option off, a
// bot's ten are emptied before that. People keep theirs.
// An AI player with accessories of its own (the AI Players page: RoomBot.wear) gets those instead of the game's at random, option
// on or off: 0x113f7830 (cdecl, player, item) puts an item's accessory in its place among the ten.
static const DWORD MP_BC_SEND = 0x113f6f60;
static const int BC_SLOTS = 0x317c, BC_COUNT = 10;
typedef void(__cdecl* BcSendFn)(void* player);
static BcSendFn g_bcSend;
static const DWORD MP_BC_PUT = 0x113f7830; // 55 8b ec 8b 0d: push ebp; mov ebp, esp; mov ecx, [the shared data]
typedef void(__cdecl* BcPutFn)(void* player, int item);

// what the room's AI player this one plays wears, if it has any of its own
static int BcOwn(void* pev, int* items, int most)
{
    void* bot = *(void**)((unsigned char*)pev + 0x238); // (its edict)
    EnterCriticalSection(&g_matchLock);
    int n = 0;
    for (auto& m : g_matchBots)
        if (m.edict == bot && bot)
            for (int item : m.wear)
                if (n < most)
                    items[n++] = item;
    LeaveCriticalSection(&g_matchLock);
    return n;
}

static void BcClear(unsigned char* player)
{
    __try
    {
        if (!player)
            return;
        unsigned char* v = *(unsigned char**)(player + 8);
        if (!v || !(*(int*)(v + EV_FLAGS) & FL_FAKECLIENT))
            return;
        int own[BC_COUNT], mine = BcOwn(v, own, BC_COUNT);
        if (g_roomOpts.botCostumes && !mine)
            return;
        int* worn = (int*)(player + BC_SLOTS);
        int n = 0;
        for (int i = 0; i < BC_COUNT; i++)
        {
            n += worn[i] > 0;
            worn[i] = 0;
        }
        for (int i = 0; i < mine; i++)
            ((BcPutFn)(MP_BC_PUT + g_mpDelta))(player, own[i]);
        static int reports = 0;
        if (mine && reports++ < 40)
            Log("bots' accessories: '%s' wears its own %d", String(*(int*)(v + EV_NETNAME)), mine);
        else if (n && reports++ < 40)
            Log("bots' accessories: '%s' had %d: taken off (the room's option)", String(*(int*)(v + EV_NETNAME)), n);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

static void __cdecl HookedBcSend(void* player)
{
    BcClear((unsigned char*)player);
    g_bcSend(player);
}

// the hook goes in with the first room that turns them off, or with an AI player that has its own
static void BotCostumesFrame()
{
    static DWORD done = 0;
    if (done == g_mpDelta + 1 || (g_roomOpts.botCostumes && !g_matchWear))
        return;
    done = g_mpDelta + 1;
    unsigned char* fn = (unsigned char*)(MP_BC_SEND + g_mpDelta);
    static const unsigned char code[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x08 }; // push ebp; mov ebp, esp; sub esp, 8
    if (Readable(fn, sizeof(code)) && !memcmp(fn, code, sizeof(code)))
        g_bcSend = (BcSendFn)DetourCdecl(fn, sizeof(code), (void*)HookedBcSend);
    Log("bots' accessories: %s in this room (%s)", g_roomOpts.botCostumes ? "some of their own" : "off", g_bcSend ? "ok" : "NOT hooked");
}
