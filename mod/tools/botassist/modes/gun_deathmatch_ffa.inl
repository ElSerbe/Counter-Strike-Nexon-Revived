// botassist: Gun Deathmatch without teams (asked for by the user, 2027-01-02). Included by botassist.cpp after view_options.inl (it hooks client.dll too).
// It's Gun Deathmatch (mode 22) with its levels, weapon sets, HUD and grenade at the end, where everybody is everybody's enemy.
//
// The whole game asks the same question to know whether a match has no teams: "is the mode 1, 4 or 34?" (Deathmatch, Bot
// Deathmatch, Sudden Death). mp.dll and client.dll each have one function for such lists (mode, ..., -2), and this list is always
// written the same way: who can be hurt, who the game's bots attack, the kills' points, the names, the radar, the scoreboard. So in such
// a match the answer to that list, and only to that one, is "yes".
//
// How each PC knows: the room's friendly fire. Gun Deathmatch doesn't let anybody choose it (always off), and CSNZ_Server turns it on
// for this mode alone ("ffa" in modes.txt, othermodes.cpp). The game sends it to everybody in the room, guests included.
//
// The end: a grenade kill, or the time, gave the match to a side (rules vfunc 0x20c). Here it's for the player, as Deathmatch does it
// (vfunc 0x208): whoever made that kill, or the one with the best score (vfunc 0x2e4) when the time is over.
static const DWORD CL_MODE_IN_LIST = 0x01e8d5d0, CL_MATCH = 0x03a83be8, MP_MATCH = 0x121d3cec;
static const DWORD MP_GDM_KILLED = 0x11427f80, MP_SIDE_WINS = 0x1141a700;
static const int FFA_ROOM_FRIENDLY = 0xbc / 4, FFA_SLOT_KILLED = 0x138, FFA_SLOT_SIDE_WINS = 0x20c, FFA_SLOT_PLAYER_WINS = 0x208, FFA_SLOT_BEST = 0x2e4;
static const unsigned char FFA_LIST_CODE[] = { 0x55, 0x8b, 0xec, 0x8b, 0x45, 0x0c, 0x83, 0xf8, 0xfe }; // push ebp; mov ebp, esp; mov eax, [ebp+0xc]; cmp eax, -2

typedef void* (*FfaMatchFn)();
static bool FfaFriendly(DWORD getter)
{
    FfaMatchFn get = *(FfaMatchFn*)getter;
    void* match = get ? get() : nullptr;
    return match && (*(bool(__fastcall***)(void*, void*))match)[FFA_ROOM_FRIENDLY](match, nullptr);
}

static bool FfaInList(DWORD getter, int mode, const int* list)
{
    if (mode == MODE_GDM && list[0] == 1 && list[1] == 4 && list[2] == 34 && list[3] == -2)
        return FfaFriendly(getter);
    for (; *list != -2; list++)
        if (*list == mode)
            return true;
    return false;
}
static bool __cdecl HookedFfaServerList(int mode, int first, ...) { return FfaInList(MP_MATCH + g_mpDelta, mode, &first); }
static bool __cdecl HookedFfaClientList(int mode, int first, ...) { return FfaInList(CL_MATCH + g_vcClient, mode, &first); }

// The score on top: Gun Deathmatch shows the two sides' levels and how many of each are alive. Without teams it's what the game's
// Deathmatch shows, "1st" and "my" with their kills, and your level stays in the middle. CHudGunDeathScoreBoard (Redraw here) writes the
// numbers into the pieces of ScoreBoard: 0 and 1 the big numbers, 3 and 4 the small ones, 10 and 11 the words over the big ones.
static const DWORD CL_OUTLINE = 0x03b46580, CL_SCORE_DRAW = 0x02a7d020, CL_SCORE_BOARD = 0x02823020, CL_SCORE_PIECE = 0x02af0360, CL_DIGITS_IMAGE = 0x02a90290;
static const DWORD CL_IMAGES = 0x02c7cdf0, CL_SCORE_ROWS = 0x03de9230, CL_LOCAL_PLAYER = 0x03b45a88;
static const int FFA_ROW = 0x298, FFA_PIECE_IMAGE = 0x2c, FFA_DIGITS_VALUE = 0x24;
typedef int(__fastcall* FfaScoreDrawFn)(unsigned char* self, void*, int time);
static FfaScoreDrawFn g_ffaScoreDraw;
static int g_ffaRank = 0;                                // the player's place in the match, for the result window
static void *g_ffaFirst = nullptr, *g_ffaMine = nullptr; // the two words' pictures

static unsigned char* FfaPiece(int n)
{
    void* board = ((void*(__cdecl*)())(CL_SCORE_BOARD + g_vcClient))();
    return board ? ((unsigned char*(__fastcall*)(void*, void*, int))(CL_SCORE_PIECE + g_vcClient))(board, nullptr, n) : nullptr;
}

static void* FfaImage(const char* name)
{
    void* images = ((void*(__cdecl*)())(CL_IMAGES + g_vcClient))();
    return images ? (*(void*(__fastcall***)(void*, void*, const char*, int, int))images)[5](images, nullptr, name, 1, 0) : nullptr;
}

static int FfaKills(int player)
{
    return player >= 1 && player <= 64 ? *(int*)(CL_SCORE_ROWS + g_vcClient + player * FFA_ROW) : 0;
}

static void FfaScore()
{
    unsigned char *left = FfaPiece(10), *right = FfaPiece(11), *first = FfaPiece(0), *mine = FfaPiece(1);
    if (!left || !right || !first || !mine)
        return;
    if (!g_ffaFirst || *(void**)(left + FFA_PIECE_IMAGE) != g_ffaFirst) // (each map lays the score out again)
    {
        g_ffaFirst = FfaImage("resource/Hud/hud_text_icon_1st");
        g_ffaMine = FfaImage("resource/Hud/hud_text_icon_my");
        *(void**)(left + FFA_PIECE_IMAGE) = g_ffaFirst;
        *(void**)(right + FFA_PIECE_IMAGE) = g_ffaMine;
        if (unsigned char* back = FfaPiece(9)) // (Zombie Giant's: the same shape without the sides' colors)
            *(void**)(back + FFA_PIECE_IMAGE) = FfaImage("resource/Hud/hud_scoreboard_bg_zombie-gaint");
        for (unsigned char* digits : { first, mine })
            ((void(__fastcall*)(void*, void*, const char*))(CL_DIGITS_IMAGE + g_vcClient))(digits, nullptr, "resource/Hud/hud_sb_num_big_white");
        for (int n = 3; n <= 4; n++)
            if (unsigned char* alive = FfaPiece(n))
                (*(void(__fastcall***)(void*, void*, int))alive)[0x2c / 4](alive, nullptr, 0);
    }
    int best = 0, rank = 1, me = FfaKills(*(int*)(CL_LOCAL_PLAYER + g_vcClient));
    for (int i = 1; i <= 64; i++)
    {
        best = (std::max)(best, FfaKills(i));
        rank += FfaKills(i) > me;
    }
    g_ffaRank = rank;
    *(void**)(CL_OUTLINE + g_vcClient) = nullptr; // (the outline of one's mates through the walls: each map looks its cvar up again)
    *(int*)(first + FFA_DIGITS_VALUE) = best;
    *(int*)(mine + FFA_DIGITS_VALUE) = (std::max)(0, me);
}

static int __fastcall HookedFfaScoreDraw(unsigned char* self, void* edx, int time)
{
    int done = g_ffaScoreDraw(self, edx, time);
    void* match = (*(FfaMatchFn*)(CL_MATCH + g_vcClient)) ? (*(FfaMatchFn*)(CL_MATCH + g_vcClient))() : nullptr;
    int mode = match ? (*(int(__fastcall***)(void*, void*))match)[0x188 / 4](match, nullptr) : -1;
    if (mode == MODE_GDM && FfaFriendly(CL_MATCH + g_vcClient))
        FfaScore();
    return done;
}

// The result window said "Draw!" or which side won. It has another heading, "RANK" and a number, that the game uses in Zombie Hero: here
// it's the player's place. GameUI 0x105825c0 (the packet's values, rounds of each side) writes the heading; +0xe0 its picture, +0xf8 the
// number, +0xe4 and +0xe8 the lines beside it.
static const DWORD GU_RESULT_HEAD = 0x105825c0, GU_ENGINE = 0x10b844c8, GU_IMAGES = 0x106f1240, GU_SET_BOUNDS = 0x106f84e0;
typedef void(__fastcall* FfaHeadFn)(unsigned char* self, void*, void* values, int t, int ct);
static FfaHeadFn g_ffaHead;
static DWORD g_ffaGameUi = 0;

static void FfaShowRank(unsigned char* self)
{
    void* match = (*(FfaMatchFn*)(*(DWORD*)(GU_ENGINE + g_ffaGameUi) + 0x250))();
    if (g_ffaRank < 1 || !match || (*(int(__fastcall***)(void*, void*))match)[0x188 / 4](match, nullptr) != MODE_GDM ||
        !(*(bool(__fastcall***)(void*, void*))match)[FFA_ROOM_FRIENDLY](match, nullptr))
        return;
    void** part[4];
    static const int at[4] = { 0xe0, 0xf8, 0xe4, 0xe8 };
    for (int i = 0; i < 4; i++)
        if (!(part[i] = *(void***)(self + at[i])))
            return;
    auto call = [](void** panel, int slot, void* value) { (*(void(__fastcall***)(void*, void*, void*))panel)[slot / 4](panel, nullptr, value); };
    auto bounds = (void(__fastcall*)(void*, void*, int, int, int, int))(GU_SET_BOUNDS + g_ffaGameUi);
    void* images = ((void*(__cdecl*)())(GU_IMAGES + g_ffaGameUi))();
    call(part[0], 0x284, (*(void*(__fastcall***)(void*, void*, const char*, int, int))images)[5](images, nullptr, "resource/zmstate/rank_title", 1, 0));
    bounds(part[0], nullptr, 0x181, 0x26, 0x101, 0x26);
    call(part[1], 0x27c, (void*)g_ffaRank);
    bounds(part[1], nullptr, g_ffaRank < 10 ? 0x1ed : 0x1df, 0x45, g_ffaRank < 10 ? 0x27 : 0x4e, 0x34);
    for (int i = 1; i < 4; i++)
        call(part[i], 0xac, (void*)1);
}

static void __fastcall HookedFfaHead(unsigned char* self, void* edx, void* values, int t, int ct)
{
    g_ffaHead(self, edx, values, t, ct);
    __try
    {
        FfaShowRank(self);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

// GameUI.dll (botassist.cpp, beside gameui_guards.inl's)
static void FfaResultWindow(HMODULE gameUi)
{
    static const unsigned char code[] = { 0x55, 0x8b, 0xec, 0xa1 };
    unsigned char* fn = (unsigned char*)gameUi + (GU_RESULT_HEAD - 0x10000000);
    if (!Readable(fn, 8) || memcmp(fn, code, sizeof(code)))
        return;
    g_ffaGameUi = (DWORD)gameUi - 0x10000000;
    g_ffaHead = (FfaHeadFn)DetourCdecl(fn, 8, (void*)HookedFfaHead);
}

// client.dll, hosting or not (view_options.inl)
static void InstallNoTeams()
{
    static void* was;
    static const unsigned char draw[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x2c, 0xa1 };
    if (!VcHook(CL_SCORE_DRAW + g_vcClient, draw, sizeof(draw), 6, (void*)HookedFfaScoreDraw, (void**)&g_ffaScoreDraw))
        Log("Gun Deathmatch without teams: the score on top keeps the two sides");
    if (!VcHook(CL_MODE_IN_LIST + g_vcClient, FFA_LIST_CODE, sizeof(FFA_LIST_CODE), 6, (void*)HookedFfaClientList, &was))
        Log("Gun Deathmatch without teams: the game's window code isn't the expected one: teams are still shown");
}

typedef void(__fastcall* FfaKilledFn)(void* rules, void*, void* victim, unsigned char* killer, void* inflictor);
typedef void(__fastcall* FfaSideWinsFn)(void* rules, void*, int team, int restart, int other);
static FfaKilledFn g_ffaKilled;
static FfaSideWinsFn g_ffaSideWins;
static void* g_ffaKiller = nullptr; // whose kill the rules are counting

static void __fastcall HookedFfaKilled(void* rules, void* edx, void* victim, unsigned char* killer, void* inflictor)
{
    void* edict = killer && Readable(killer + EV_CONTAINING_ENTITY, 4) ? F<void*>(killer, EV_CONTAINING_ENTITY) : nullptr;
    g_ffaKiller = edict && (F<int>(killer, EV_FLAGS) & FL_CLIENT) ? PrivateOf(edict) : nullptr;
    g_ffaKilled(rules, edx, victim, killer, inflictor);
    g_ffaKiller = nullptr;
}

static void __fastcall HookedFfaSideWins(void* rules, void* edx, int team, int restart, int other)
{
    if (GameMode() != MODE_GDM || !NoTeams())
    {
        g_ffaSideWins(rules, edx, team, restart, other);
        return;
    }
    char* vt = *(char**)rules;
    void* who = g_ffaKiller ? g_ffaKiller : (*(void*(__fastcall**)(void*, void*))(vt + FFA_SLOT_BEST))(rules, nullptr);
    unsigned char* vars = who ? *(unsigned char**)((unsigned char*)who + 8) : nullptr;
    const char* name = vars ? String(F<int>(vars, EV_NETNAME)) : "nobody";
    g_ffaWinner = vars ? F<void*>(vars, EV_CONTAINING_ENTITY) : nullptr;
    Log("GDM without teams: the match is for '%s' (%s)", name,
        g_ffaKiller ? "the grenade" : "the time is over");
    (*(void(__fastcall**)(void*, void*, void*, int))(vt + FFA_SLOT_PLAYER_WINS))(rules, nullptr, who, 1);
}

static bool FfaSlot(int slot, DWORD expected, void* hook, void** original)
{
    DWORD* at = (DWORD*)(MP_GDM_RULES_VT + g_mpDelta + slot);
    if (!Readable(at, 4) || *at != expected + g_mpDelta)
        return false;
    *original = (void*)*at;
    DWORD old;
    VirtualProtect(at, 4, PAGE_READWRITE, &old);
    *at = (DWORD)hook;
    VirtualProtect(at, 4, old, &old);
    return true;
}

// mp.dll, from GdmWatch: once
static void FfaHookServer()
{
    static DWORD done = 0;
    if (done == g_mpDelta + 1)
        return;
    done = g_mpDelta + 1;
    bool list = DetourChecked(0x1065e7f0, FFA_LIST_CODE, 6, (void*)HookedFfaServerList, "Gun Deathmatch without teams") != nullptr;
    bool end = FfaSlot(FFA_SLOT_KILLED, MP_GDM_KILLED, (void*)HookedFfaKilled, (void**)&g_ffaKilled) &&
               FfaSlot(FFA_SLOT_SIDE_WINS, MP_SIDE_WINS, (void*)HookedFfaSideWins, (void**)&g_ffaSideWins);
    Log("GDM without teams: %s%s", list ? "ready" : "the rules keep the teams", end ? "" : ", the match ends for a side");
}
