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

// Players (issue #175: "whatever number you pick, it stays at 8"). Tests: 11 room AI players joined and 3 s later
// only 5 were left, always the first 6 to join, again each time they were added back. This mode skips the bot
// manager's team balance (0x113076b0 returns for mode 24) and keeps its own (0x114441b0, from the rules' player check
// 0x114443f0: 12 players up to 5 people, 18 on two maps, 22 past 5, 32 past 8; asks for bots up to that and kicks past
// it), but refusing that one's kicks changed nothing: the kicks come from elsewhere (a "kick" player command was seen
// as they went). In this mode every kick of a room AI player that has a team is refused, whether mp.dll asks the
// server for it or a player's client sends it, and each one is logged with where it came from. (A bot that never got a
// team, kicked because joining failed, is let go; the room's own kicks for people joining go through, botassist's.)
static const int MODE_ZOMBIE_AI = 24;
static void StackTrace(char* out, size_t size);

static std::string KickTarget(const char* args)
{
    const char* p = args;
    while (*p == ' ' || *p == '\t')
        p++;
    std::string name;
    if (*p == '"')
    {
        const char* end = strchr(++p, '"');
        name = end ? std::string(p, end - p) : std::string(p);
    }
    else
    {
        const char* end = p;
        while (*end && *end != '\r' && *end != '\n' && *end != ';')
            end++;
        name.assign(p, end - p);
        while (!name.empty() && (name.back() == ' ' || name.back() == '\t'))
            name.pop_back();
    }
    return name;
}

// the room AI player of that name, in game with a team (1 or 2)
static bool ZombieAiRoomBotWithTeam(const std::string& name)
{
    if (name.empty() || !g_matchKnown)
        return false;
    bool roomBot = false;
    EnterCriticalSection(&g_matchLock);
    for (auto& m : g_matchBots)
        roomBot |= !m.fakePlayer && !m.gone && m.name == name;
    LeaveCriticalSection(&g_matchLock);
    if (!roomBot)
        return false;
    bool team = false;
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        int f = F<int>(Vars(e), EV_FLAGS);
        if ((f & FL_CLIENT) && (f & FL_FAKECLIENT) && name == String(F<int>(Vars(e), EV_NETNAME)))
        {
            int t = TeamOf(e);
            team |= t == 1 || t == 2;
        }
    });
    return team;
}

static void ZombieAiLogKick(const char* how, const std::string& name, bool refused)
{
    static int reports = 0, level = -1;
    if (level != g_nav.level)
        level = g_nav.level, reports = 0;
    if (reports++ >= 25)
        return;
    char trace[512];
    StackTrace(trace, sizeof(trace));
    Log("Zombie (24): %s kicks '%s'%s; stack:%s", how, name.c_str(), refused ? " (a room AI player): refused" : "", trace);
}

// ServerCommand("kick ...") from mp.dll (botassist's own kicks come from botassist and go through)
static bool ZombieAiKickRefused(const char* cmd, DWORD ret)
{
    if (!cfg.enabled || !cmd || g_consoleBotKick || _strnicmp(cmd, "kick ", 5) || GameMode() != MODE_ZOMBIE_AI)
        return false;
    std::string name = KickTarget(cmd + 5);
    bool fromMp = ret >= g_mpLo && ret < g_mpHi;
    bool refuse = fromMp && ZombieAiRoomBotWithTeam(name);
    char how[64];
    snprintf(how, sizeof(how), "the server command from %s:%08lx", fromMp ? "mp" : "", fromMp ? ret - g_mpDelta : ret);
    ZombieAiLogKick(how, name, refuse);
    return refuse;
}

// a player's "kick" command (seen while the bots went)
static bool ZombieAiPlayerCommand(void* player, const std::string& c)
{
    if (!cfg.enabled || c != "kick" || GameMode() != MODE_ZOMBIE_AI)
        return false;
    std::string args;
    for (int i = 1; i < 4; i++)
    {
        const char* a = g_CmdArgv(i);
        if (!a || !*a)
            break;
        args += (i > 1 ? " " : "") + std::string(a);
    }
    const char* who = player ? String(F<int>(Vars(player), EV_NETNAME)) : "?";
    char how[96];
    snprintf(how, sizeof(how), "'%s' (%s) with a kick command", who ? who : "?",
             player && (F<int>(Vars(player), EV_FLAGS) & FL_FAKECLIENT) ? "a bot" : "a person");
    bool refuse = ZombieAiRoomBotWithTeam(args);
    ZombieAiLogKick(how, args, refuse);
    return refuse;
}

// Should a room AI player still be missing a while into the map (left the match), it is added again: the old bot
// manager's BotAddCommand (which handles this mode: its AI players use difficulty 7 profiles there), one every few
// seconds, through the room's quota (told how many are really in, and which room AI players are free again).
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
    std::vector<void*> in;
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        int f = F<int>(Vars(e), EV_FLAGS);
        if ((f & FL_CLIENT) && (f & FL_FAKECLIENT))
            in.push_back(e);
    });
    int bots = (int)in.size();
    if (bots >= want || added >= want)
        return;
    added++;
    // the quota counts every bot added this map: it is told how many are in, and the room AI players whose bot left
    // are free for the next one
    EnterCriticalSection(&g_matchLock);
    for (auto& b : g_matchBots)
        if (b.edict && std::find(in.begin(), in.end(), b.edict) == in.end())
            b.edict = nullptr;
    LeaveCriticalSection(&g_matchLock);
    g_matchAdded[1] = 0;
    g_matchAdded[2] = bots;
    Log("Zombie (24): %d of the room's %d AI players are in: adding one more", bots, want);
    HookedBotAddCommand(1, 0);
}
