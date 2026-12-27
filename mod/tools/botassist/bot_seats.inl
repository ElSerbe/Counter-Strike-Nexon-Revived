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

// A side has as many places as its spawn points in some modes (mp 0x1149d050), for people and AI players alike. Zombie Files' maps have
// none, so none of the room's AI players ever came in there ("Could not add bot to the game: Team is full", seen in the hidden game
// 2026-12-27), and a co-op map with ten points would leave out the eleventh of a big party. Where everybody plays on one side it has room
// for all of the match's players. The same where each side has its own points and they are fewer than half of the match's players (12 in
// dm_warehouse): spawn_room.inl finds a place for the rest.
static const DWORD MP_TEAM_RULES = 0x121d343c;
static const int TEAM_PLACES[3] = { 0, 0x264, 0x268 }; // T, CT

static void OpenTeamPlaces()
{
    static float next = 0;
    float now = Now();
    if (now < next && next - now < 2.0f)
        return;
    next = now + 0.5f;
    if (!cfg.enabled || !g_mpDelta)
        return;
    unsigned char** rules = (unsigned char**)(MP_TEAM_RULES + g_mpDelta);
    if (!Readable(rules, 4) || !*rules || !Readable(*rules + TEAM_PLACES[1], 8))
        return;
    int most = *(int*)((DWORD)*g_pGlobals + GV_MAXCLIENTS), *t = (int*)(*rules + TEAM_PLACES[1]), *ct = (int*)(*rules + TEAM_PLACES[2]);
    if (most < 1 || most > 32 || *ct < 0 || *t < 0)
        return;
    static int reports = 0;
    if (!CoopOneTeam())
    {
        if (!*t || !*ct || (*t * 2 >= most && *ct * 2 >= most)) // (none: that side isn't anybody's to join)
            return;
        if (reports++ < 20)
            Log("the sides had places for %d T and %d CT, as many as spawn points: now for the match's %d", *t, *ct, most);
        *t = *ct = most;
        return;
    }
    if (*ct >= most)
        return;
    if (reports++ < 20)
        Log("the CTs' side had places for %d, as many as spawn points: now for the match's %d", *ct, most);
    *ct = most;
}

// The game was let in one more of the room's AI players (RoomBotQuota) and couldn't make it: its place in the list is given back, so that
// it's tried again (the bot manager asks about once a second)
static void BotNotMade(const int before[3])
{
    static std::string map;
    static int failed = 0;
    std::string at = String(*(int*)((DWORD)*g_pGlobals + GV_MAPNAME));
    if (at != map)
    {
        map = at;
        failed = 0;
    }
    if (++failed > 200)
        return;
    memcpy(g_matchAdded, before, sizeof(g_matchAdded));
    if (failed <= 3 || failed == 200)
        Log("the game couldn't make that AI player (%d times on this map)", failed);
}

static void BotSeatsFrame()
{
    OpenTeamPlaces();
    static bool tried = false;
    if (tried)
        return;
    tried = true;
    static const unsigned char code[] = { 0x55, 0x8b, 0xec, 0xff, 0x75, 0x08 };
    g_kickOne = (KickOneFn)DetourChecked(MP_KICK_ONE, code, sizeof(code), (void*)HookedKickOne, "the AI players' places");
}
