// ---------------------------------------------------------------- kicking a bot without leaving monsters aimed at it
// Zombie Scenario's monsters (CMonster, its AI CBaseZombieImprov at +0x1294) keep their target as a plain pointer
// (improv +0x1d2c). Each think they drop it when it's no longer a player that counts (vfunc 0xbc: not FL_SPECTATOR) and
// it's hidden (EF_NODRAW), or when its flags are just FL_DORMANT (mp.dll 0x1135c9df..0x1135ca82). A bot kicked while
// a monster aimed at it left the pointer to a freed player, and the monster's next think called through it: the game
// closed (issue #53: a person joining took bot 'Diego''s place, mp.dll+0x135c9fa calls a null vfunc, 2026-11-27).
// So a bot about to be kicked is first made a hidden spectator, and kicked a second later, when every monster has
// let it go.
static const int FL_SPECTATOR_BA = 1 << 26, EV_EFFECTS_KICK = 0x128, EF_NODRAW_KICK = 128;

struct PendingKick
{
    std::string name;
    float at;
};
static std::vector<PendingKick> g_pendingKicks;

// the bot's edict by its name, or null
static void* BotByName(const char* name)
{
    void* found = nullptr;
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        if (found || !(F<int>(Vars(e), EV_FLAGS) & FL_FAKECLIENT))
            return;
        const char* n = String(F<int>(Vars(e), EV_NETNAME));
        if (n && !strcmp(n, name))
            found = e;
    });
    return found;
}

// hides the bot from monsters now and kicks it in a second (by name: the "kick" command)
static void KickSoon(void* bot, const char* name)
{
    if (!name || !*name || strchr(name, '"'))
        return;
    for (auto& k : g_pendingKicks)
        if (k.name == name)
            return;
    if (!bot)
        bot = BotByName(name);
    if (bot)
    {
        unsigned char* v = Vars(bot);
        F<int>(v, EV_FLAGS) |= FL_SPECTATOR_BA;
        F<int>(v, EV_EFFECTS_KICK) |= EF_NODRAW_KICK;
        F<float>(v, EV_TAKEDAMAGE) = 0.0f;
    }
    g_pendingKicks.push_back({ name, Now() + 1.0f });
}

// on the game's thread, every frame: the kicks whose second is up (or whose clock went back: a new map)
static void PendingKicksFrame()
{
    if (g_pendingKicks.empty() || !g_ServerCommand)
        return;
    float now = Now();
    for (size_t i = 0; i < g_pendingKicks.size();)
    {
        auto& k = g_pendingKicks[i];
        if (now < k.at && now >= k.at - 5.0f)
        {
            i++;
            continue;
        }
        char cmd[96];
        snprintf(cmd, sizeof(cmd), "kick \"%s\"\n", k.name.c_str());
        g_ServerCommand(cmd);
        g_pendingKicks.erase(g_pendingKicks.begin() + i);
    }
}

// Clears any monster improv's target pointer (+0x1d2c) pointing to a disconnecting player/bot's private data.
// Called from HookedClientDisconnect before mp.dll frees the player, so bosses mid-animation (which may not
// run CMonster::IdleThink within KickSoon's 1 s grace window) and non-KickSoon disconnects cannot keep a
// dangling pointer (issues #53, #85).
static void ClearMonsterTargetsFor(void* leavingEdict)
{
    if (!leavingEdict || !g_FindEntityInSphere || g_edictToVars < 0 || g_edictToPrivate < 0)
        return;
    void* priv = PrivateOf(leavingEdict);
    if (!priv)
        return;
    int cleared = 0;
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        if (!e || e == leavingEdict)
            return;
        unsigned char* m = (unsigned char*)PrivateOf(e);
        if (!m || !Readable(m + 0x1294, 4))
            return;
        unsigned char* imp = *(unsigned char**)(m + 0x1294);
        if (!imp || !Readable(imp, 0x1d50))
            return;
        if (*(unsigned char**)(imp + 0x1d4c) != m)
            return;
        if (*(void**)(imp + 0x1d2c) == priv)
        {
            *(void**)(imp + 0x1d2c) = nullptr;
            cleared++;
        }
    });
    if (cleared > 0)
        Log("safe_kick: cleared %d monster target(s) pointing to disconnecting player", cleared);
}

// Safety net right before CMonster::IdleThink (mp.dll+0x135c9fa): verifies that improv->target (+0x1d2c)
// still points to a live entity with a valid vfunc 0xbc before mp.dll calls through it.
static bool MonsterTargetAlive(unsigned char* target)
{
    if (!Readable(target, 12))
        return false;
    unsigned char* vt = *(unsigned char**)target;
    if (!vt || !Readable(vt, 0xc0))
        return false;
    void* fn = *(void**)(vt + 0xbc);
    if (!fn || !Readable(fn, 1))
        return false;
    if (g_edictToVars >= 0 && g_edictToPrivate >= 0)
    {
        unsigned char* pev = *(unsigned char**)(target + 8);
        if (!pev)
            return false;
        unsigned char* ed = pev - g_edictToVars;
        if (!Readable(ed, g_edictToVars + 4) || *(int*)ed /* free */ || PrivateOf(ed) != target)
            return false;
    }
    return true;
}

static void GuardMonsterTarget(void* monster)
{
    __try
    {
        unsigned char* m = (unsigned char*)monster;
        if (!m || !Readable(m + 0x1294, 4))
            return;
        unsigned char* imp = *(unsigned char**)(m + 0x1294);
        if (!imp || !Readable(imp + 0x1d2c, 4))
            return;
        unsigned char* target = *(unsigned char**)(imp + 0x1d2c);
        if (target && !MonsterTargetAlive(target))
        {
            *(void**)(imp + 0x1d2c) = nullptr;
            static int logged = 0;
            if (logged++ < 10)
                Log("safe_kick: cleared dangling monster target %p before IdleThink", target);
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}
