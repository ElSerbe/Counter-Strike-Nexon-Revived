// ---------------------------------------------------------------- jumping again and again, on the server and on each player's screen
// How a player moves is worked out twice with the same code: by the server (mp.dll) and by each one's own game (client.dll), which shows
// it without waiting for the server. A rule that only the server knows makes the screen jump back at each landing. Three of the game's
// rules are in the way of a run of jumps (PM_Jump, mp 0x114f1a.. and client 0x2ab05..; PM_WalkMove, mp 0x114f5150 and client 0x2ab41..):
//  - the button has to be new (pmove +0xd8, the buttons of before);
//  - who is faster than 1.2 times their top speed is left at 0.8 of that (seen in the recordings: 345 in the air, 251 after the jump);
//  - a jump tires for 1.3 seconds (+0x224): the next one is lower, and landing slows down.
// Which of them count is said by the hundredths of sv_airaccelerate, that the engine already sends to everybody in the match: .01 the
// button held is enough and nobody tires, .02 there's no top either, .03 both. (10.01 is 10 for everything else.)
//
// Who asks for it: the room's "Jumps in a row" (movement.inl) and a plugin with csnz_hop: 1 the same, 2 without a top and with the air
// control of the servers of jumps, 100 (Deathrun).
static const DWORD JR_MP_PMOVE = 0x121d5f70, JR_CL_PMOVE = 0x03df5850;
static const int JR_MOVEVARS = 0x4f508, JR_AIR = 0x14; // pmove->movevars, and airaccelerate in it
static const int JR_HELD = 1, JR_FAST = 2, JR_UNTIRED = 4;
static int DebugJumpFlags();

struct JumpRules
{
    float top = 1.2f;    // mulss xmm0, [this]
    double tires = 19.0; // mulsd xmm2, [this], twice: jumping and walking
    unsigned char* button = nullptr; // test byte ptr [pmove + 0xd8], 2: the 2
    DWORD pmove = 0;
};
static JumpRules g_jrServer, g_jrClient;

static int JrFlags(float air)
{
    int hundredths = (int)floorf(air * 100.0f + 0.5f), flags = hundredths % 100;
    return air > 0 && air < 1000.0f && fabsf(air * 100.0f - hundredths) < 0.05f && flags >= 1 && flags <= 3 ? flags : 0;
}

// the code has to be the one it was read from, all four places, or nothing is touched
static bool JrInstall(JumpRules& r, DWORD delta, DWORD top, DWORD topConst, DWORD tiresJump, DWORD tiresWalk, DWORD tiresConst, DWORD button, DWORD pmove)
{
    unsigned char *t = (unsigned char*)(top + delta), *j = (unsigned char*)(tiresJump + delta), *w = (unsigned char*)(tiresWalk + delta), *b = (unsigned char*)(button + delta);
    static const unsigned char mulss[] = { 0xf3, 0x0f, 0x59, 0x05 }, mulsd[] = { 0xf2, 0x0f, 0x59, 0x15 }, test[] = { 0xf6, 0x81, 0xd8, 0, 0, 0, 2 };
    if (!Readable(t, 8) || !Readable(j, 8) || !Readable(w, 8) || !Readable(b, 7) || memcmp(t, mulss, 4) || memcmp(j, mulsd, 4) || memcmp(w, mulsd, 4) || memcmp(b, test, 7) ||
        *(DWORD*)(t + 4) != topConst + delta || *(DWORD*)(j + 4) != tiresConst + delta || *(DWORD*)(w + 4) != tiresConst + delta)
        return false;
    DWORD old;
    struct { unsigned char* at; void* to; } point[] = { { t + 4, &r.top }, { j + 4, &r.tires }, { w + 4, &r.tires } };
    for (auto& p : point)
    {
        if (!VirtualProtect(p.at, 4, PAGE_EXECUTE_READWRITE, &old))
            return false;
        *(void**)p.at = p.to;
        VirtualProtect(p.at, 4, old, &old);
        FlushInstructionCache(GetCurrentProcess(), p.at, 4);
    }
    if (VirtualProtect(b + 6, 1, PAGE_EXECUTE_READWRITE, &old)) // (it changes between matches: left writable)
        r.button = b + 6;
    r.pmove = pmove + delta;
    return r.button != nullptr;
}

static void FixJumpRules(DWORD delta)
{
    static bool done = false;
    if (done)
        return;
    done = true;
    Log("jumps in a row, the server's side: %s", JrInstall(g_jrServer, delta, 0x114f1c4b, 0x1176e310, 0x114f1e5b, 0x114f530b, 0x1197cf08, 0x114f1c27, JR_MP_PMOVE) ? "ok" : "NOT done");
}

static void InstallJumpRules(DWORD delta)
{
    Log("jumps in a row, the screen's side: %s", JrInstall(g_jrClient, delta, 0x02ab06db, 0x02fe2238, 0x02ab08eb, 0x02ab41db, 0x0314f030, 0x02ab06b7, JR_CL_PMOVE) ? "ok" : "NOT done");
}

static void JrApply(JumpRules& r)
{
    if (!r.pmove)
        return;
    unsigned char* pmove = *(unsigned char**)r.pmove;
    if (!pmove)
        return;
    unsigned char* vars = *(unsigned char**)(pmove + JR_MOVEVARS);
    int flags = vars ? JrFlags(*(float*)(vars + JR_AIR)) : 0;
    const int debug = DebugJumpFlags();
    r.top = (flags | debug) & JR_FAST ? 1.0e6f : 1.2f;
    r.tires = flags || (debug & JR_UNTIRED) ? 0.0 : 19.0;
    unsigned char button = (flags | debug) & JR_HELD ? 0 : 2;
    if (*r.button != button)
    {
        *r.button = button;
        FlushInstructionCache(GetCurrentProcess(), r.button, 1);
    }
}

// each frame: the server's (the host of a match) and the player's own
static void SafeJumpRules(JumpRules& r)
{
    __try
    {
        JrApply(r);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        r.pmove = 0;
        Log("jumps in a row: an error, off");
    }
}

// The gravity. hw.dll gathers what everybody's movement is worked out with each time one of its numbers changes (0x024874e0), and there it puts
// the gravity back to 800, whatever it was set to: the "Moon Bounce" of the Random Rules maps (the rule writes sv_gravity 120 as its round
// begins) was a round like any other, and so was any plugin's low gravity (#454). Now it takes the number that was asked for.
static void InstallGravity(HMODULE hw)
{
    static const DWORD AT = 0x024875a2, CVAR = 0x02e18754, MOVE = 0x045683e0;
    DWORD delta = (DWORD)hw - HW_IMAGE_BASE, cvar = CVAR + delta, move = MOVE + delta, old;
    unsigned char* at = (unsigned char*)(AT + delta);
    unsigned char was[20] = { 0xc7, 0x05, 0, 0, 0, 0, 0, 0, 0x48, 0x44, 0xc7, 0x05, 0, 0, 0, 0, 0, 0, 0x48, 0x44 };
    unsigned char now[20] = { 0xd9, 0x05, 0, 0, 0, 0, 0xd9, 0x1d, 0, 0, 0, 0, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90 }; // fld, fstp
    memcpy(was + 2, &cvar, 4), memcpy(was + 12, &move, 4), memcpy(now + 2, &cvar, 4), memcpy(now + 8, &move, 4);
    bool ok = hw && Readable(at, sizeof(was)) && !memcmp(at, was, sizeof(was)) && VirtualProtect(at, sizeof(now), PAGE_EXECUTE_READWRITE, &old);
    if (ok)
    {
        memcpy(at, now, sizeof(now));
        VirtualProtect(at, sizeof(now), old, &old);
        FlushInstructionCache(GetCurrentProcess(), at, sizeof(now));
    }
    Log("low gravity: %s", ok ? "the movement follows sv_gravity" : "hw.dll isn't the one known, NOT done");
}

// a match that ended in a round of low gravity doesn't leave it to the next
static void GravityAgain()
{
    static int level = -1;
    if (level == g_nav.level || !g_CVarGetFloat)
        return;
    bool first = level < 0;
    level = g_nav.level;
    if (!first && g_CVarGetFloat("sv_gravity") != 800.0f && !g_omPlaying)
        SetCvar("sv_gravity", "800");
}

// the host: what the room or its plugin asks for goes in the number everybody gets. (The room's settings write it again at each map)
static void JrAsk()
{
    static float own = 10.0f;
    if (!g_CVarGetFloat)
        return;
    GravityAgain();
    int plugin = g_omPlaying ? (int)g_CVarGetFloat("csnz_hop") : 0;
    int want = plugin >= 2 ? JR_HELD | JR_FAST : plugin == 1 || g_roomOpts.autoJump ? JR_HELD : 0;
    float air = g_CVarGetFloat("sv_airaccelerate");
    int flags = JrFlags(air);
    if (!flags)
        own = air;
    float asked = !want ? own : (want & JR_FAST ? (std::max)(own, 100.0f) : own) + want / 100.0f;
    if (!want ? flags != 0 : fabsf(air - asked) > 0.004f)
    {
        char v[24];
        snprintf(v, sizeof(v), "%.2f", asked);
        SetCvar("sv_airaccelerate", v);
        static int reports = 0;
        if (reports++ < 40)
            Log("jumps in a row: %s (sv_airaccelerate %s)", !want ? "off" : want & JR_FAST ? "on, with no top speed" : "on", v);
    }
}
