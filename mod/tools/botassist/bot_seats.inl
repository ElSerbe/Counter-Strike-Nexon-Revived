// botassist: the room's AI players keep their places. Included by botassist.cpp (one translation unit).
//
// In the modes where nobody has a side of their own (the zombie ones: everybody starts as a human), the game's bot manager
// (mp 0x113090d0) still keeps half of the room's places for each team and kicks the bots of a team that has more. With
// everybody on one side that is half of the room: in one for 32 with 31 AI players, 16 left as the match started (#348).
// How many there are is what the room's list says (RoomBotQuota), so there the manager kicks nobody.

static const DWORD MP_KEEP_HALVES = 0x113090d0, MP_KEEP_HALVES_SIZE = 412; // the manager's check, and how long it is
static const DWORD MP_KICK_ONE = 0x1131b360;                               // kick a bot of that team
using KickOneFn = int(__cdecl*)(int team);
static KickOneFn g_kickOne;

static int __cdecl HookedKickOne(int team)
{
    DWORD from = (DWORD)_ReturnAddress() - g_mpDelta;
    if (cfg.enabled && g_matchFetch == 2 && g_matchKnown && from >= MP_KEEP_HALVES && from < MP_KEEP_HALVES + MP_KEEP_HALVES_SIZE)
    {
        static std::string told;
        std::string map = String(*(int*)((DWORD)*g_pGlobals + GV_MAPNAME));
        if (told != map)
        {
            told = map;
            Log("the game wanted to kick AI players of %s: more than half of the room's places are on that side. They stay",
                team == 2 ? "CT" : "T");
        }
        return 0;
    }
    return g_kickOne(team);
}

static void BotSeatsFrame()
{
    static bool tried = false;
    if (tried)
        return;
    tried = true;
    static const unsigned char code[] = { 0x55, 0x8b, 0xec, 0xff, 0x75, 0x08 };
    g_kickOne = (KickOneFn)DetourChecked(MP_KICK_ONE, code, sizeof(code), (void*)HookedKickOne, "the AI players' places");
}
