// botassist: Zombie (mode 24, the zombie mode with AI players: CSOGameRulesZombiBot, vtable 0x117ab5a8). Included by
// botassist.cpp at this point (one translation unit: it uses the shared helpers defined before it). Only touches this
// mode's rules class.
//
// Zombie skills (issue #175: "the zombies don't use skills"). The skill keys send "useitem zb_skill0" / "zb_skill1".
// Zombie 2's rules pass it on in their command handler (vfunc 0x2c, 0x1144dcc0: "useitem" -> unless pev +0x274,
// 0x1144f710 (cdecl player, argument) = the class skill); this mode's handler (0x11456a80) has no "useitem" at all, so
// no zombie of this mode could use a skill, people included, although the skill table serves the mode (its lookup maps
// mode 24 to 14) and the Bomb carrier's skill lists it (0x1093ac50). The slot gets a handler that does what Zombie 2's
// does for "useitem" and leaves every other command to the original.
static const DWORD MP_ZBOT_VTABLE = 0x117ab5a8, MP_ZBOT_COMMAND = 0x11456a80, MP_ZB_USE_SKILL = 0x1144f710,
                   MP_CMD_ARGV = 0x113f1e50;
typedef bool(__fastcall* ZbotCommandFn)(void* rules, void* edx, const char* cmd, void* player);
static ZbotCommandFn g_ZbotCommand;

static bool __fastcall HookedZbotCommand(void* rules, void* edx, const char* cmd, void* player)
{
    __try
    {
        if (cmd && !strcmp(cmd, "useitem") && player)
        {
            typedef const char*(__cdecl * ArgvFn)(int i);
            typedef void(__cdecl * UseSkillFn)(void* player, const char* arg);
            const char* arg = ((ArgvFn)(MP_CMD_ARGV + g_mpDelta))(1);
            unsigned char* p = (unsigned char*)player;
            unsigned char* pev = *(unsigned char**)(p + 8);
            if (arg && !strncmp(arg, "zb_skill", 8) && p[0x2166] && pev && *(int*)(pev + 0x274) == 0)
            {
                ((UseSkillFn)(MP_ZB_USE_SKILL + g_mpDelta))(player, arg);
                static int reports = 0;
                if (reports++ < 20)
                    Log("Zombie (24): '%s' uses a zombie skill (%s)", String(*(int*)(pev + EV_NETNAME)), arg);
                return true;
            }
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        static int faults = 0;
        if (faults++ < 5)
            Log("Zombie (24): exception 0x%08lX in the zombie skill command", GetExceptionCode());
        return true;
    }
    return g_ZbotCommand(rules, edx, cmd, player);
}

static void InstallZombieAiSkills(DWORD delta)
{
    void** slot = (void**)(MP_ZBOT_VTABLE + delta + 0x2c);
    if (Readable(slot, 4) && *slot == (void*)(MP_ZBOT_COMMAND + delta))
    {
        g_ZbotCommand = (ZbotCommandFn)*slot;
        PatchSlot(slot, (void*)HookedZbotCommand);
    }
    Log("Zombie (24): %s", g_ZbotCommand ? "zombie skills work (useitem zb_skill*)" : "zombie skills NOT hooked (unexpected code)");
}

// Players (issue #175: "whatever number you pick, it stays at 8"). This mode skips the bot manager's team balance
// (0x113076b0 returns for mode 24), so its bots come only from what the mode itself asks for, and botassist lets in no
// more than the room's AI players (RoomBotQuota). When the mode stops asking before the room's AI players are all in,
// the rest stayed out. A while into each map, the missing ones are added (the old bot manager's BotAddCommand, which
// handles this mode: its AI players use difficulty 7 profiles there), one every few seconds, through the same quota.
static const int MODE_ZOMBIE_AI = 24;
static int HookedBotAddCommand(int team, int fromConsole);
static void ZombieAiWatch()
{
    static std::string map;
    static float since = 0, next = 0;
    static int added = 0;
    if (!g_mpDelta || !g_pGlobals || !*g_pGlobals || g_edictToVars < 0 || GameMode() != MODE_ZOMBIE_AI ||
        !g_BotAddCommandTrampoline)
        return;
    float now = Now();
    std::string m = String(*(int*)((DWORD)*g_pGlobals + GV_MAPNAME));
    if (m != map || now < since)
    {
        map = m;
        since = now;
        added = 0;
        next = 0;
    }
    if (now - since < 12.0f || (now < next && now > next - 30.0f))
        return;
    next = now + 3.0f;
    if (g_matchFetch != 2 || !g_matchKnown)
        return;
    int want = 0;
    EnterCriticalSection(&g_matchLock);
    for (auto& b : g_matchBots)
        if (!b.fakePlayer && !b.gone)
            want++;
    LeaveCriticalSection(&g_matchLock);
    int bots = 0;
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        int f = F<int>(Vars(e), EV_FLAGS);
        if ((f & FL_CLIENT) && (f & FL_FAKECLIENT))
            bots++;
    });
    if (bots >= want || added >= want)
        return;
    added++;
    Log("Zombie (24): %d of the room's %d AI players are in: adding one more", bots, want);
    HookedBotAddCommand(1, 0);
}
