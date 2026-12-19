// ---------------------------------------------------------------- the bots' accessories (the room option botCostumes)
// What a player wears (head, back, arms, hips, face, pet...) is ten item ids in the player, +0x317c. 0x113f6f60 (cdecl,
// player) tells everyone about them when the player's character is set: a message that takes off all it had (0x87) and one
// for each accessory (0x86); who joins later gets them from the same ten (0x113f69e0). With the room's option off, a
// bot's ten are emptied before that. People keep theirs.
static const DWORD MP_BC_SEND = 0x113f6f60;
static const int BC_SLOTS = 0x317c, BC_COUNT = 10;
typedef void(__cdecl* BcSendFn)(void* player);
static BcSendFn g_bcSend;

static void BcClear(unsigned char* player)
{
    __try
    {
        if (g_roomOpts.botCostumes || !player)
            return;
        unsigned char* v = *(unsigned char**)(player + 8);
        if (!v || !(*(int*)(v + EV_FLAGS) & FL_FAKECLIENT))
            return;
        int* worn = (int*)(player + BC_SLOTS);
        int n = 0;
        for (int i = 0; i < BC_COUNT; i++)
        {
            n += worn[i] > 0;
            worn[i] = 0;
        }
        static int reports = 0;
        if (n && reports++ < 40)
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

// the hook goes in with the first room that turns them off
static void BotCostumesFrame()
{
    static DWORD done = 0;
    if (done == g_mpDelta + 1 || g_roomOpts.botCostumes)
        return;
    done = g_mpDelta + 1;
    unsigned char* fn = (unsigned char*)(MP_BC_SEND + g_mpDelta);
    static const unsigned char code[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x08 }; // push ebp; mov ebp, esp; sub esp, 8
    if (Readable(fn, sizeof(code)) && !memcmp(fn, code, sizeof(code)))
        g_bcSend = (BcSendFn)DetourCdecl(fn, sizeof(code), (void*)HookedBcSend);
    Log("bots' accessories: off in this room (%s)", g_bcSend ? "ok" : "NOT hooked");
}
