// ---------------------------------------------------------------- zombie health (the room option zombieHealth)
// The game only ties the zombies' health to a difficulty in one mode, Zombie with AI players (24): its rules multiply
// the class's health by the bot profile of the room's AI difficulty (0x10877bf0; resource/BotZombieProfile.cso, last
// column: 0.55 0.65 0.85 0.9 1 1.1 1.2 1.3, read into the bot manager +0x68, 0x5c bytes a difficulty). The skill of
// each AI player (AI Players page) never counted, and the other zombie modes have nothing like it. The room's Extra
// Settings now has the health itself, in percent, for every zombie mode where a zombie's health is its class's:
//  - 0x11449330 (thiscall rules, player) sets a zombie's health from its class, when it turns, respawns or evolves.
//    Every rules class of the zombie modes goes through it, then applies its own factors to the result: scaled there.
//    In mode 24 the profile's factor is divided out first, so the room's percentage is the one that counts.
//  - Zombie Classic (58) sets its own when someone turns (0x1078ece0): the match's health for a first zombie, half the
//    infector's (1000 at least) for the others. Only the first zombie's and that floor are scaled: the half already
//    comes from a scaled zombie. What it adds when one evolves (0x10790cb0) is scaled too.
//  - Zombie 4 (29) does the same thing: modes/zombie4_darkness.inl uses ZombieHealthScale().
//  - Zombie Conquest's second setter (0x107b01b0, thiscall rules, player, heal).
// What a zombie's health is made of: the player's base health +0x2e8c, pev max_health 0x1dc and health 0x178, and the
// class's health the HUD and the bonuses start from, +0x3590 (+0x35a0: send it).
static const DWORD MP_ZH_CLASS = 0x11449330, MP_ZH_CONQUEST = 0x107b01b0, MP_ZH_CLASSIC_TURN = 0x1078ece0,
                   MP_ZH_CLASSIC_EVOLVE = 0x10790cb0, MP_ZH_DIFFICULTY = 0x10877920, MP_ZH_BOT_MANAGER = 0x12183000;
static const int ZH_BASE = 0x2e8c, ZH_SHOWN = 0x3590, ZH_SHOWN_DIRTY = 0x35a0, ZH_ZOMBIE = 0x2166,
                 ZH_WEAK_INFECTION = 0x216c, ZH_EV_HEALTH = 0x178, ZH_EV_MAX = 0x1dc;
static const float ZH_CLASSIC_FLOOR = 1000.0f;
typedef void(__fastcall* ZhSetFn)(void* rules, void* edx, void* player);
typedef void(__fastcall* ZhConquestFn)(void* rules, void* edx, void* player, int heal);
typedef void(__fastcall* ZhTurnFn)(void* rules, void* edx, void* player, void* infector, int cls);
static ZhSetFn g_zhClass, g_zhEvolve;
static ZhConquestFn g_zhConquest;
static ZhTurnFn g_zhTurn;

static void ZhScale(unsigned char* p, float k, const char* why, bool shown = true)
{
    unsigned char* v = *(unsigned char**)(p + 8);
    float before = *(float*)(v + ZH_EV_MAX);
    *(float*)(p + ZH_BASE) *= k;
    if (shown) // (just set from the class; Classic doesn't set it when someone turns)
    {
        *(float*)(p + ZH_SHOWN) *= k;
        p[ZH_SHOWN_DIRTY] = 1;
    }
    *(float*)(v + ZH_EV_MAX) *= k;
    *(float*)(v + ZH_EV_HEALTH) *= k;
    static int reports = 0, level = -1;
    if (level != g_nav.level)
        level = g_nav.level, reports = 0;
    if (reports++ < 12)
        Log("zombie health: '%s' %s: %.0f -> %.0f (the room's %d%%)", String(*(int*)(v + EV_NETNAME)), why, before,
            *(float*)(v + ZH_EV_MAX), g_roomOpts.zombieHealth);
}

// mode 24: the factor its rules are about to multiply by (the room's AI difficulty)
static float ZhProfileFactor()
{
    if (GameMode() != 24)
        return 1.0f;
    typedef char(__cdecl * DifficultyFn)();
    int difficulty = ((DifficultyFn)(MP_ZH_DIFFICULTY + g_mpDelta))();
    unsigned char* manager = *(unsigned char**)(MP_ZH_BOT_MANAGER + g_mpDelta);
    if (!manager || difficulty < 0 || difficulty > 7)
        return 1.0f;
    float f = *(float*)(manager + 0x68 + difficulty * 0x5c);
    return f > 0.1f && f < 10.0f ? f : 1.0f;
}

static void __fastcall HookedZhClass(void* rules, void* edx, void* player)
{
    g_zhClass(rules, edx, player);
    if (!g_roomOpts.zombieHealth)
        return;
    __try
    {
        if (player && ((unsigned char*)player)[ZH_ZOMBIE])
            ZhScale((unsigned char*)player, ZombieHealthScale() / ZhProfileFactor(), "class health");
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

static void __fastcall HookedZhConquest(void* rules, void* edx, void* player, int heal)
{
    float had = 0;
    __try
    {
        had = *(float*)(*(unsigned char**)((unsigned char*)player + 8) + ZH_EV_HEALTH);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
    g_zhConquest(rules, edx, player, heal);
    if (!g_roomOpts.zombieHealth)
        return;
    __try
    {
        unsigned char* p = (unsigned char*)player;
        if (!p[ZH_ZOMBIE])
            return;
        ZhScale(p, ZombieHealthScale(), "class health (Conquest)");
        // without healing it keeps what it had, up to the maximum: the scaled one
        unsigned char* v = *(unsigned char**)(p + 8);
        if (!(heal & 0xff))
            *(float*)(v + ZH_EV_HEALTH) = (std::min)(had, *(float*)(v + ZH_EV_MAX));
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

static void __fastcall HookedZhTurn(void* rules, void* edx, void* player, void* infector, int cls)
{
    float half = 0;
    __try
    {
        if (infector)
            half = *(float*)(*(unsigned char**)((unsigned char*)infector + 8) + ZH_EV_HEALTH) *
                   (((unsigned char*)player)[ZH_WEAK_INFECTION] ? 0.7f : 0.5f);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
    g_zhTurn(rules, edx, player, infector, cls);
    if (!g_roomOpts.zombieHealth)
        return;
    __try
    {
        if (!infector || half < ZH_CLASSIC_FLOOR)
            ZhScale((unsigned char*)player, ZombieHealthScale(), infector ? "infected (least health)" : "first zombie", false);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

static void __fastcall HookedZhEvolve(void* rules, void* edx, void* player)
{
    float before = 0;
    __try
    {
        before = *(float*)((unsigned char*)player + ZH_BASE);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
    g_zhEvolve(rules, edx, player);
    if (!g_roomOpts.zombieHealth)
        return;
    __try
    {
        unsigned char* p = (unsigned char*)player;
        float now = before + (*(float*)(p + ZH_BASE) - before) * ZombieHealthScale();
        *(float*)(p + ZH_BASE) = now;
        *(float*)(*(unsigned char**)(p + 8) + ZH_EV_HEALTH) = now;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

static bool ZhDetour(DWORD at, const unsigned char* code, int len, void* hook, void** original)
{
    unsigned char* fn = (unsigned char*)(at + g_mpDelta);
    if (!Readable(fn, len) || memcmp(fn, code, len))
        return false;
    *original = DetourCdecl(fn, len, hook);
    return *original != nullptr;
}

// the detours go in with the first room that sets a health (before its first zombie: the options come as the map starts)
static void ZombieHealthFrame()
{
    static DWORD done = 0;
    if (done == g_mpDelta + 1 || !g_roomOpts.zombieHealth)
        return;
    done = g_mpDelta + 1;
    static const unsigned char setter[] = { 0x55, 0x8b, 0xec, 0x51, 0x53 }, // push ebp; mov ebp, esp; push ecx; push ebx
        turn[] = { 0x55, 0x8b, 0xec, 0x53, 0x8b, 0x5d, 0x0c },               // ...; push ebx; mov ebx, [ebp+0xc]
        evolve[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x08 };                   // ...; sub esp, 8
    bool a = ZhDetour(MP_ZH_CLASS, setter, sizeof(setter), (void*)HookedZhClass, (void**)&g_zhClass);
    bool b = ZhDetour(MP_ZH_CONQUEST, setter, sizeof(setter), (void*)HookedZhConquest, (void**)&g_zhConquest);
    bool c = ZhDetour(MP_ZH_CLASSIC_TURN, turn, sizeof(turn), (void*)HookedZhTurn, (void**)&g_zhTurn);
    bool d = ZhDetour(MP_ZH_CLASSIC_EVOLVE, evolve, sizeof(evolve), (void*)HookedZhEvolve, (void**)&g_zhEvolve);
    Log("zombie health: the room's %d%% (class health %s, Conquest %s, Classic %s/%s)", g_roomOpts.zombieHealth,
        a ? "ok" : "NOT hooked", b ? "ok" : "NOT hooked", c ? "ok" : "NOT hooked", d ? "ok" : "NOT hooked");
}
