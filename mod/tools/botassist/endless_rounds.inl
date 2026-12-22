// ---------------------------------------------------------------- endless rounds (the room's Extra Settings, issue #212)
// The room option "Endless rounds": the match never ends by itself; it goes on round after round until the players
// leave. Every mode ends its match through its rules' GoToIntermission: vfunc +0xa0 of the mode's rules object
// (g_pGameRules [0x121cac30], thiscall, no arguments; the same slot in all 66 rules vtables, read from mp.dll): the base
// one 0x11414aa0 sets g_fGameOver (0x121d3a34) and reports the match, the modes' own (Zombie Touchdown 0x108796c0...)
// do their part and end the same way. CHalfLifeMultiplay ([0x121d3ec4], vtable 0x11977724) forwards to it from its
// vfunc +0x128 (0x1149a0d0). Who calls it is each mode's own check, against CHalfLifeMultiplay's counters: rounds played
// (+0x4cc) against mp_maxrounds (+0x4c8, 0x1141c100), rounds won (+0x278/+0x27a, Soccer's goals +0x280/+0x282)
// against mp_winlimit (+0x4d0, or the cvar read live: Soccer 0x1143cda0), mp_timelimit, and the kills to win
// (mp_endfrags, +0x4fc).
//
// With the option on, botassist puts its own function in that vtable slot (each rules class's vtable, once): instead
// of ending, it moves every limit the match has out of reach (so the check that called it passes next frame and the
// next round starts as usual) and returns. Off, or in a mode it doesn't cover, the game's own runs. Only the hosting
// game runs the rules. The co-op and scenario modes end on their story (a boss, the last wave), not on a limit, and
// are left out, like the modes that end on an objective (Metal Arena's Hector).
static const DWORD ER_GOTO_INTERMISSION_SLOT = 0xa0, MP_BASE_GOTO_INTERMISSION = 0x11414aa0;
static const int ER_MAX_ROUNDS = 0x4c8, ER_ROUNDS_PLAYED = 0x4cc, ER_MAX_WINS = 0x4d0, ER_END_FRAGS = 0x4fc;
static const int ER_SCORE_OFFSETS[] = { 0x278, 0x27a, 0x280, 0x282 }; // the sides' rounds won (shorts); Soccer's goals
static const int ER_FAR = 1000;              // how far past the current count a limit goes
static const int ER_ENDLESS_FRAGS = 1000000; // (what the game itself uses for "no kill limit", 0x10808c40's mode)

typedef void(__fastcall* ErIntermissionFn)(void* rules, void* edx);
static std::map<DWORD, ErIntermissionFn> g_erOriginal; // vtable -> the game's GoToIntermission in it

static bool EndlessMode(int m)
{
    // round or kill limited player-against-player modes (zombie PvP included)
    static const int modes[] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 14, 16, 19, 20, 21, 22, 23, 24, 25, 29, 30, 31,
        32, 34, 35, 36, 37, 44, 45, 54, 56, 57, 58 };
    for (int x : modes)
        if (x == m)
            return true;
    return false;
}

static bool EndlessOn()
{
    return g_roomOpts.endless && EndlessMode(GameMode());
}

static void ErSetCvarInt(const char* name, int value)
{
    if (!g_CVarSetString)
        return;
    char v[16];
    snprintf(v, sizeof(v), "%d", value);
    SetCvar(name, v);
}

// every limit of the match out of reach (rules: CHalfLifeMultiplay)
static void ErPushLimits(unsigned char* rules)
{
    int played = *(int*)(rules + ER_ROUNDS_PLAYED);
    int best = 0;
    for (int off : ER_SCORE_OFFSETS)
        best = (std::max)(best, (int)*(short*)(rules + off));

    int& maxRounds = *(int*)(rules + ER_MAX_ROUNDS);
    if (maxRounds > 0 && maxRounds < played + ER_FAR)
        maxRounds = played + ER_FAR;
    int& maxWins = *(int*)(rules + ER_MAX_WINS);
    if (maxWins > 0 && maxWins < best + ER_FAR)
        maxWins = best + ER_FAR;
    int& endFrags = *(int*)(rules + ER_END_FRAGS);
    if (endFrags > 0 && endFrags < ER_ENDLESS_FRAGS)
        endFrags = ER_ENDLESS_FRAGS;

    // the cvars too: some checks read them, not the fields (Soccer's mp_winlimit, the time limit)
    if (g_CVarGetFloat)
    {
        float rounds = g_CVarGetFloat("mp_maxrounds"), wins = g_CVarGetFloat("mp_winlimit");
        if (rounds > 0 && rounds < played + ER_FAR)
            ErSetCvarInt("mp_maxrounds", played + ER_FAR);
        if (wins > 0 && wins < best + ER_FAR)
            ErSetCvarInt("mp_winlimit", best + ER_FAR);
        if (g_CVarGetFloat("mp_timelimit") != 0.0f)
            SetCvar("mp_timelimit", "0");
        float frags = g_CVarGetFloat("mp_endfrags");
        if (frags > 0 && frags < ER_ENDLESS_FRAGS)
            ErSetCvarInt("mp_endfrags", ER_ENDLESS_FRAGS);
    }
}

// The match's end already shown when GoToIntermission comes: the win check (0x1141c8e0: Zombie Z, the Zombie Hero modes...)
// ends the round with "game commencing" (TerminateRound 0x11491680, reason 4), sets the round's restart time and marks
// the match as over (+0x27d); once that time passes, the rules' Think (0x1141c100) calls GoToIntermission every frame.
// Returning alone left the win on screen for good (#247: Zombie Z at its 13th win). Without the mark, the same Think
// goes on to its round restart.
static const int ER_MATCH_OVER = 0x27d;
static void ErMatchGoesOn(unsigned char* match)
{
    if (!match[ER_MATCH_OVER])
        return;
    match[ER_MATCH_OVER] = 0;
    Log("endless rounds: the win was already on screen (%d - %d): the next round starts", *(short*)(match + 0x278),
        *(short*)(match + 0x27a));
}

static void __fastcall ErGoToIntermission(void* rules, void* edx)
{
    DWORD vt = rules && Readable(rules, 4) ? *(DWORD*)rules : 0;
    auto it = g_erOriginal.find(vt);
    unsigned char* match = g_mpDelta ? *(unsigned char**)(MP_CSO_RULES + g_mpDelta) : nullptr;
    if (EndlessOn() && match && Readable(match, ER_END_FRAGS + 4))
    {
        static DWORD lastLog;
        DWORD now = GetTickCount();
        if (now - lastLog > 30000)
        {
            lastLog = now;
            Log("endless rounds: the match would have ended (round %d, limit %d rounds / %d wins / %d kills): it goes on",
                *(int*)(match + ER_ROUNDS_PLAYED), *(int*)(match + ER_MAX_ROUNDS), *(int*)(match + ER_MAX_WINS),
                *(int*)(match + ER_END_FRAGS));
        }
        __try
        {
            ErPushLimits(match);
            ErMatchGoesOn(match);
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            Log("endless rounds: the limits couldn't be moved (exception)");
        }
        return;
    }
    if (it != g_erOriginal.end() && it->second)
        it->second(rules, edx);
    else
        ((ErIntermissionFn)(MP_BASE_GOTO_INTERMISSION + g_mpDelta))(rules, edx); // (not ours: the base one)
}

// Some modes show the match's end before they call GoToIntermission: Zombie Union's game-over check (vfunc +0x100,
// 0x11460410 -> 0x11498440) calls the rules' round end with a winner (vfunc +0x20c, 0x1141a700), which shows the win,
// starts the game's match-end sequence (0x114915f0) and only then ends. Stopping GoToIntermission there left the win
// on screen and no next round (#221). So, with the option on, the limits are moved out of reach from the start of the
// match too (once a second, since the game sets them when the match starts): no check ever finds the match over.
// GoToIntermission's hook stays for any other way to the end.
static void ErKeepLimitsAway()
{
    static DWORD lastAt;
    DWORD now = GetTickCount();
    if (now - lastAt < 1000)
        return;
    lastAt = now;
    unsigned char* match = *(unsigned char**)(MP_CSO_RULES + g_mpDelta);
    if (!match || !Readable(match, ER_END_FRAGS + 4))
        return;
    __try
    {
        ErPushLimits(match);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

// The zombie modes (8, 9, 14, 20, 29, 45, 54, 58) put the room's limits back at every round: 0x114980b0 (cdecl, the
// CHalfLifeMultiplay) asks the mode's settings which rounds and minutes it allows (vfunc +0x394) and writes those over
// ours, and the round restart (0x1141ab20) calls it right before it counts the round and compares. Our push once a
// second couldn't help: past the room's rounds each restart ended the match instead of starting a round, we took the
// mark off, it tried again... so the win stayed on screen while the round number went up (#247, #264; Zombie Union
// isn't in that list, so it worked there). With the option on, the limits go away again before that comparison.
static const DWORD MP_CLAMP_LIMITS = 0x114980b0;
static const unsigned char ER_CLAMP_CODE[] = { 0x55, 0x8b, 0xec, 0x56, 0x8b, 0x75, 0x08 };
typedef void(__cdecl* ErClampFn)(unsigned char* match);
static ErClampFn g_erClamp;

static void __cdecl ErClampLimits(unsigned char* match)
{
    g_erClamp(match);
    if (!EndlessOn() || !match || !Readable(match, ER_END_FRAGS + 4))
        return;
    __try
    {
        ErPushLimits(match);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

static void ErHookClamp()
{
    static DWORD doneFor; // (mp.dll's place: once per load)
    if (doneFor == g_mpDelta)
        return;
    doneFor = g_mpDelta;
    void* original = DetourChecked(MP_CLAMP_LIMITS, ER_CLAMP_CODE, sizeof(ER_CLAMP_CODE), (void*)&ErClampLimits,
        "endless rounds");
    if (original)
        g_erClamp = (ErClampFn)original;
    Log("endless rounds: the round restart's own limits %s", g_erClamp ? "are kept away" : "couldn't be hooked");
}

// each frame, with the option on: the limits kept out of reach, and the rules' class gets our GoToIntermission (once
// per vtable)
static void EndlessFrame()
{
    if (!g_mpDelta || !EndlessOn())
        return;
    ErHookClamp();
    ErKeepLimitsAway();
    unsigned char* rules = *(unsigned char**)(MP_GAMERULES + g_mpDelta);
    if (!rules || !Readable(rules, 4))
        return;
    DWORD vt = *(DWORD*)rules;
    if (g_erOriginal.count(vt))
        return;
    DWORD* slot = (DWORD*)(vt + ER_GOTO_INTERMISSION_SLOT);
    if (!Readable(slot, 4))
    {
        g_erOriginal[vt] = nullptr;
        return;
    }
    DWORD orig = *slot;
    // the game's function must be in mp.dll's code (else: someone else's hook, or not a rules vtable)
    if (orig == (DWORD)&ErGoToIntermission || !Readable((void*)orig, 1) || orig < 0x10001000 + g_mpDelta || orig > 0x11800000 + g_mpDelta)
    {
        Log("endless rounds: rules vtable 0x%08lX has an unexpected GoToIntermission 0x%08lX, not hooked", vt - g_mpDelta, orig - g_mpDelta);
        g_erOriginal[vt] = nullptr;
        return;
    }
    g_erOriginal[vt] = (ErIntermissionFn)orig;
    DWORD old;
    if (!VirtualProtect(slot, 4, PAGE_READWRITE, &old))
    {
        Log("endless rounds: rules vtable 0x%08lX can't be written", vt - g_mpDelta);
        return;
    }
    *slot = (DWORD)&ErGoToIntermission;
    VirtualProtect(slot, 4, old, &old);
    Log("endless rounds: on for mode %d (rules vtable 0x%08lX, its GoToIntermission 0x%08lX)", GameMode(), vt - g_mpDelta,
        orig - g_mpDelta);
}
