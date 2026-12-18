// botassist: Zombie Touchdown (modes 46 and 47; rules CSOGameRulesZombieTouchDown, entities of the ZBTouchdown namespace).
// Included by botassist.cpp after modes/zombie_war.inl (it uses Zombie Conquest's movement). Only runs in its own modes.
//
// The mode (read in mp.dll, 2026-12-18; nothing of it was ever seen running): T are zombies and CT humans, and the sides
// swap every round. A flag is born at the map's "ztdspawn". A zombie standing by the flag on the ground takes it, carries
// it to a "ztdbreak" (the goal) and strikes the goal with its claws: touchdown, the zombies win the round. A carrier that
// dies drops the flag; humans standing within 135 u of a dropped flag fill a gauge (10 % a second each) and at 100 % the
// flag goes home. Time over: the humans win. "useitem zb_skill2" throws the flag ahead.
//
// What is left of it in the game: the rules and the entities' code in mp.dll, the HUD's code in client.dll, the mode's
// icon. Gone: every map of it, the flag's models, the sounds, the HUD's pictures. So botassist:
//   - Models: models/zombieflag.mdl, zombieflagef.mdl and zombieflagaura.mdl (precached by the rules: a missing model
//     stops the map from loading) are opened as models the game has (model_aliases.inl, ZtdModelAlias).
//   - Maps: ordinary maps (MapList column 70). ZtdSetup puts the two entities a round needs where the map's spawn points
//     say: the flag's home (one ztdspawn) half way along the nav mesh's path from the T spawns to the CT spawns, and the
//     goal (one ztdbreak) on that path a little before the CT spawns.
//   - The goal: CZTDBreak is a CBreakable, a brush entity (SOLID_BSP, MOVETYPE_PUSH, the map's "*N" model). Ours has no
//     brush: its Spawn and Restart (vtable 0x117bd834 slots +0xc and +0x14) are wrapped: the game's own run, then it is
//     made a box (SOLID_BBOX, MOVETYPE_NONE) with a model of the game, where ZtdSetup put it. It is created while the map
//     loads (the precache hook, grenade_fixes.inl), when CBreakable::Precache is allowed, hidden until ZtdSetup places it.
//   - Bots: the rules make a person who joins T a zombie (0x1087a3e0) and skip bots there: a living T bot that isn't a
//     zombie is made one the same way (ZtdWatch). The room's AI players are spread over both sides (RoomBotQuota).
//   - ZtdMove: Zombie Conquest's movement (ZConMoveAt) with the flag as the objective. Zombies: to the flag on the
//     ground (the nearest two straight onto it), then with the carrier to the goal; the carrier doesn't chase humans and
//     strikes the goal when it gets there. Humans: at the carrier, or onto a dropped flag to bring it home, or around
//     the flag's home.
//   - Zombie classes: the rules' HumanToZombie (0x108797a0) gives a bot RANDOM_LONG(0, 26) as its class. 22-26 are
//     Zombie 4's five, whose models this mode never precaches: the bot's next spawn sets one, the engine answers
//     "no precache: models/player/z4_humpback/z4_humpback.mdl" (Host_Error), and its jump out of CBasePlayer::Spawn ends
//     in "NUM_FOR_EDICT: bad pointer" (the first test, 2026-12-18). The call is wrapped (ZtdToZombie): a bot's class is
//     drawn again from the ones the rules' own picker takes (0x10877ae0) whose three models the engine has loaded.
static const int MODE_ZTD = 46, MODE_ZTD_SEASON = 47;
static const DWORD MP_ZTD_BREAK_VT = 0x117bd834; // CZTDBreak: +0xc Spawn, +0x14 Restart, +0x44 TakeDamage
static const int ZTD_FLAG_LOOSE = 0xd8, ZTD_FLAG_CARRIER = 0xdc, ZTD_AREA_PICKUP = 0xf4;
static const int ZTD_EV_MODEL = 0xc8, ZTD_EV_MOVETYPE = 0x118, ZTD_EV_EFFECTS = 0x128, ZTD_EV_DEADFLAG = 0x194;
static const int ZTD_EV_SEQUENCE = 0x138, ZTD_EV_FRAMERATE = 0x148;
static const float ZTD_PICKUP_RADIUS = 72.0f, ZTD_RECOVER_RADIUS = 135.0f, ZTD_GOAL_BACK = 320.0f, ZTD_STRIKE_RANGE = 76.0f;
static const char ZTD_GOAL_MODEL[] = "models/crystal.mdl";
static const char ZTD_CLASS_BREAK[] = "ztdbreak", ZTD_CLASS_SPAWN[] = "ztdspawn";

static bool ZtdMode()
{
    int m = GameMode();
    return m == MODE_ZTD || m == MODE_ZTD_SEASON;
}

// The zombies' health there unless the room sets one (Extra Settings > Zombie health), in percent of their class's: 10000
// was far too much (user, 2026-12-18). Measured in that match, weapon balance on: a human bot took about 100 health a second
// from them, so three needed over 30 s for one zombie, and a round is over in 30-60 s. (zombie_health.inl applies it.)
static const int ZTD_ZOMBIE_HEALTH = 40;
static int ZtdZombieHealth(int mode)
{
    return mode == MODE_ZTD || mode == MODE_ZTD_SEASON ? ZTD_ZOMBIE_HEALTH : 0;
}

// the three models the rules precache, as files the game still has ("" for any other name): the flag (also shown over
// its carrier), the ring on the ground around a dropped flag, the glow on the humans bringing it home
static const char* ZtdModelAlias(const char* name)
{
    if (!name || !strstr(name, "zombieflag"))
        return "";
    std::string n = name;
    for (auto& ch : n)
        ch = ch == '\\' ? '/' : (char)tolower((unsigned char)ch);
    size_t at = n.find("models/zombieflag");
    if (at == std::string::npos)
        return "";
    n = n.substr(at);
    if (n == "models/zombieflag.mdl")
        return "models/voxel/common/common_a_flagani01.mdl";
    if (n == "models/zombieflagef.mdl")
        return "models/ef_buffclassskill_heal.mdl";
    if (n == "models/zombieflagaura.mdl")
        return "models/zb5_ha_buff_effect.mdl";
    return "";
}

static struct
{
    std::string map;      // the map the goal was made for (at its precache)
    void* goal = nullptr; // the ztdbreak's edict and object
    void* goalObj = nullptr;
    void* spawn = nullptr;
    bool placed = false, failed = false;
    V3 home{}, goalAt{};
    int level = -1, tries = 0;
    float nextTry = 0;
    // the round as the bots see it (ZtdUpdate)
    float nextUpdate = 0, nextLog = 0;
    bool hasFlag = false, flagLoose = false;
    V3 flagAt{};
    void* carrier = nullptr;
    void* fetch[2] = { nullptr, nullptr }; // the zombie bots sent onto the flag, the human bots sent onto it
    void* recover[2] = { nullptr, nullptr };
    int objective = 0;
} g_ztd;

static ThisFn g_ztdBreakSpawn, g_ztdBreakRestart;

// ---- the bots' zombie classes ----
static const DWORD MP_ZTD_TOZOMBIE = 0x108797a0, MP_ZTD_TOZOMBIE_SLOT = 0x117abe68; // rules' HumanToZombie, its vtable slot
static const DWORD MP_ZOMBIE_MODELS = 0x11d3c6e8; // 22 classes x 3 model names (origin, host, the third)
static const DWORD HW_MODEL_LOADED = 0x025c22e0;  // cdecl (name): the precached model's index, -1 when it isn't
static const int ZTD_CLASS = 0x218e;
typedef int(__cdecl* ZtdModelIndexFn)(const char* name);
typedef void(__fastcall* ZtdToZombieFn)(void* rules, void* edx, void* player, DWORD other, DWORD cls);
static ZtdToZombieFn g_ztdToZombie;

// a class a bot may be: one the rules' own picker takes, with its models loaded on this map
static bool ZtdClassOk(int cls)
{
    static const unsigned char never[] = { 9, 12, 13, 18, 19, 20 };
    if (cls < 0 || cls > 21)
        return false;
    for (unsigned char n : never)
        if (cls == n)
            return false;
    if (!g_hwLo)
        ModuleRange("hw.dll", g_hwLo, g_hwHi);
    unsigned char* fn = g_hwLo ? (unsigned char*)(g_hwLo + HW_MODEL_LOADED - HW_BASE) : nullptr;
    const unsigned char code[] = { 0x55, 0x8b, 0xec, 0x8b, 0x55, 0x08, 0x83, 0xec, 0x0c, 0x53, 0x85, 0xd2 };
    if (!fn || !Readable(fn, sizeof(code)) || memcmp(fn, code, sizeof(code)))
        return cls == 0; // (the engine can't be asked: the normal zombie, which every zombie mode loads)
    const char** names = (const char**)(MP_ZOMBIE_MODELS + g_mpDelta) + cls * 3;
    if (!Readable((unsigned char*)names, 12))
        return false;
    for (int i = 0; i < 3; i++)
        if (!names[i] || !Readable((unsigned char*)names[i], 16) || ((ZtdModelIndexFn)fn)(names[i]) < 0)
            return false;
    return true;
}

static void ZtdFixClass(void* player)
{
    __try
    {
        unsigned char* p = (unsigned char*)player;
        unsigned char* pev = p && Readable(p, 0x2190) ? *(unsigned char**)(p + 8) : nullptr;
        if (!pev || !Readable(pev, 0x240) || !(F<int>(pev, EV_FLAGS) & FL_FAKECLIENT))
            return;
        int was = (signed char)p[ZTD_CLASS];
        if (ZtdClassOk(was))
            return;
        int ok[32], count = 0;
        for (int c = 0; c <= 21; c++)
            if (ZtdClassOk(c))
                ok[count++] = c;
        int now = count ? ok[rand() % count] : 0;
        p[ZTD_CLASS] = (unsigned char)now;
        static int reports = 0;
        if (reports++ < 40)
            Log("Zombie Touchdown: bot '%s' drew zombie class %d, which this mode has no model for: class %d instead (%d "
                "classes loaded)",
                String(F<int>(pev, EV_NETNAME)), was, now, count);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        static int reports = 0;
        if (reports++ < 5)
            Log("Zombie Touchdown: exception 0x%08lX checking a bot's zombie class", GetExceptionCode());
    }
}

static void __fastcall ZtdToZombie(void* rules, void* edx, void* player, DWORD other, DWORD cls)
{
    g_ztdToZombie(rules, edx, player, other, cls);
    ZtdFixClass(player);
}

static void ZtdHookClass()
{
    static DWORD done = 0;
    if (done == g_mpDelta + 1)
        return;
    void** slot = (void**)(MP_ZTD_TOZOMBIE_SLOT + g_mpDelta);
    if (!Readable((unsigned char*)slot, 4) || *slot != (void*)(MP_ZTD_TOZOMBIE + g_mpDelta))
    {
        Log("Zombie Touchdown: the rules' HumanToZombie isn't where it was: the bots' zombie classes aren't checked");
        return;
    }
    DWORD old;
    if (!VirtualProtect(slot, 4, PAGE_READWRITE, &old))
        return;
    g_ztdToZombie = (ZtdToZombieFn)*slot;
    *slot = (void*)ZtdToZombie;
    VirtualProtect(slot, 4, old, &old);
    done = g_mpDelta + 1;
    Log("Zombie Touchdown: the bots' zombie classes are checked (no class whose model the mode doesn't load)");
}

static bool ZtdGoalThere()
{
    return g_ztd.goal && *(int*)g_ztd.goal == 0 && PrivateOf(g_ztd.goal) == g_ztd.goalObj;
}

// the goal as a box standing where ZtdSetup put it (hidden and out of the way before that)
static void ZtdFixGoal(void* obj)
{
    unsigned char* pev = obj && Readable((unsigned char*)obj, 12) ? *(unsigned char**)((unsigned char*)obj + 8) : nullptr;
    if (!pev || !Readable(pev, 0x240))
        return;
    F<int>(pev, ZTD_EV_MOVETYPE) = 0; // MOVETYPE_NONE
    if (!g_ztd.placed)
    {
        F<int>(pev, EV_SOLID_OFS) = 0;
        F<int>(pev, ZTD_EV_EFFECTS) |= 0x80; // EF_NODRAW
        F<float>(pev, EV_TAKEDAMAGE) = 0;
        return;
    }
    F<int>(pev, EV_SOLID_OFS) = 2; // SOLID_BBOX
    F<int>(pev, ZTD_EV_EFFECTS) &= ~0x80;
    F<int>(pev, ZTD_EV_DEADFLAG) = 0;
    F<float>(pev, EV_TAKEDAMAGE) = 1.0f;
    F<float>(pev, EV_HEALTH) = 100000.0f;
    F<int>(pev, ZTD_EV_SEQUENCE) = 0;
    F<float>(pev, ZTD_EV_FRAMERATE) = 1.0f;
    float* ang = (float*)(pev + EV_ANGLES);
    ang[0] = ang[1] = ang[2] = 0;
    float mins[3] = { -16, -16, 0 }, maxs[3] = { 16, 16, 94 }, o[3] = { g_ztd.goalAt.x, g_ztd.goalAt.y, g_ztd.goalAt.z };
    ((SgSetSizeFn)(SG_UTIL_SETSIZE + g_mpDelta))(pev, mins, maxs);
    ((SgSetOriginFn)(SG_UTIL_SETORIGIN + g_mpDelta))(pev, o);
}

static void __fastcall ZtdBreakSpawn(void* self, void* edx)
{
    // (CBreakable::Spawn sets pev->model as the entity's model: the map's brush for a real one, a model of ours here)
    unsigned char* pev = *(unsigned char**)((unsigned char*)self + 8);
    const char* base = *(const char**)((DWORD)*g_pGlobals + GV_STRINGBASE);
    if (pev && !F<int>(pev, ZTD_EV_MODEL))
        F<int>(pev, ZTD_EV_MODEL) = (int)(ZTD_GOAL_MODEL - base);
    g_ztdBreakSpawn(self, edx);
    ZtdFixGoal(self);
}

static void __fastcall ZtdBreakRestart(void* self, void* edx)
{
    g_ztdBreakRestart(self, edx);
    ZtdFixGoal(self);
}

static bool ZtdHookGoal()
{
    static DWORD done = 0;
    if (done == g_mpDelta + 1)
        return true;
    void** vt = (void**)(MP_ZTD_BREAK_VT + g_mpDelta);
    if (!Readable((unsigned char*)vt, 0x48) || vt[3] != (void*)(0x108ee5b0 + g_mpDelta) || vt[5] != (void*)(0x108ee150 + g_mpDelta))
    {
        Log("Zombie Touchdown: the goal's vtable isn't the expected one: no goal on this game version");
        return false;
    }
    DWORD old;
    if (!VirtualProtect(vt, 0x18, PAGE_READWRITE, &old))
        return false;
    g_ztdBreakSpawn = (ThisFn)vt[3];
    g_ztdBreakRestart = (ThisFn)vt[5];
    vt[3] = (void*)ZtdBreakSpawn;
    vt[5] = (void*)ZtdBreakRestart;
    VirtualProtect(vt, 0x18, old, &old);
    done = g_mpDelta + 1;
    return true;
}

// from the map precache hook (grenade_fixes.inl), every map: the goal's model, and the goal itself (hidden)
static void ZtdPrecache(PrecacheFn model)
{
    g_ztd.map.clear();
    g_ztd.goal = g_ztd.goalObj = g_ztd.spawn = nullptr;
    g_ztd.placed = g_ztd.failed = false;
    g_ztd.tries = 0;
    g_ztd.nextTry = 0;
    if (!ZtdMode())
        return;
    ZtdHookClass();
    if (!ZtdHookGoal())
        return;
    model(ZTD_GOAL_MODEL);
    float o[3] = { 0, 0, -4000.0f }, zero[3] = { 0, 0, 0 };
    void* obj = ((SfCreate5Fn)(MP_ENTITY_CREATE5 + g_mpDelta))(ZTD_CLASS_BREAK, o, zero, nullptr, 0);
    unsigned char* pev = obj && Readable((unsigned char*)obj, 12) ? *(unsigned char**)((unsigned char*)obj + 8) : nullptr;
    void* edict = pev && Readable(pev, 0x240) ? *(void**)(pev + EV_CONTAINING_ENTITY) : nullptr;
    // (PrivateOf can't be asked here: the edict's offsets are only learned once a player is in, after this)
    if (!edict || !Readable((unsigned char*)edict, 0x90) || *(int*)edict != 0)
    {
        Log("Zombie Touchdown: the game made no goal (ztdbreak): the zombies can't score on this map");
        return;
    }
    g_ztd.goal = edict;
    g_ztd.goalObj = obj;
    g_ztd.map = String(*(int*)((DWORD)*g_pGlobals + GV_MAPNAME));
    Log("Zombie Touchdown: map %s: the goal is made, hidden until the map's spawn points are known", g_ztd.map.c_str());
}

// the ground under a point of the nav mesh
static V3 ZtdGround(V3 at)
{
    TraceResult tr;
    V3 from = at + V3{ 0, 0, 40 };
    Trace(from, from - V3{ 0, 0, 200 }, nullptr, 1, tr);
    return tr.flFraction < 1.0f && !tr.fStartSolid ? Vec(tr.vecEndPos) : at;
}

// the flag's home and the goal on the way from the T spawns to the CT spawns; the ztdspawn made, the goal shown
static void ZtdSetup()
{
    float now = Now();
    if (g_ztd.placed || g_ztd.failed || !g_nav.ok || g_nav.areas.empty() || now < 3.0f || now < g_ztd.nextTry)
        return;
    if (g_ztd.map != String(*(int*)((DWORD)*g_pGlobals + GV_MAPNAME)) || !ZtdGoalThere())
    {
        g_ztd.failed = true;
        Log("Zombie Touchdown: this map has no goal of ours (the mode wasn't known while it loaded): nothing placed");
        return;
    }
    g_ztd.nextTry = now + 2.0f;
    V3 sum[3]{};
    int count[3]{};
    std::vector<V3> spots[3];
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        const char* c = ClassName(e);
        int t = !c ? 0 : !strcmp(c, "info_player_start") ? 2 : !strcmp(c, "info_player_deathmatch") ? 1 : 0;
        if (!t)
            return;
        sum[t] = sum[t] + Origin(e);
        count[t]++;
        spots[t].push_back(Origin(e));
    });
    std::vector<V3> path;
    bool ok = count[1] && count[2];
    V3 from{}, to{};
    if (ok)
    {
        // the spawn point closest to the middle of its side's (the middle itself may be in a wall)
        for (int t = 1; t <= 2; t++)
        {
            V3 middle = sum[t] * (1.0f / count[t]), best = spots[t][0];
            for (V3 s : spots[t])
                if (Len(s - middle) < Len(best - middle))
                    best = s;
            (t == 1 ? from : to) = best;
        }
        ok = FindPath(from, to, path) && path.size() >= 2;
    }
    float length = 0;
    for (size_t i = 1; ok && i < path.size(); i++)
        length += Len(path[i] - path[i - 1]);
    if (!ok || length < 900.0f)
    {
        if (++g_ztd.tries >= 5)
        {
            g_ztd.failed = true;
            Log("Zombie Touchdown: no place for the flag on this map (%d T and %d CT spawn points, a path of %.0f u between "
                "them): the round has no flag",
                count[1], count[2], length);
        }
        return;
    }
    auto along = [&](float want) {
        float run = 0;
        for (size_t i = 1; i < path.size(); i++)
        {
            float step = Len(path[i] - path[i - 1]);
            if (run + step >= want && step > 1.0f)
                return path[i - 1] + (path[i] - path[i - 1]) * ((want - run) / step);
            run += step;
        }
        return path.back();
    };
    // (the goal a little before the humans' spawns: they come back to life there a second after dying)
    g_ztd.home = ZtdGround(along(length * 0.5f));
    g_ztd.goalAt = ZtdGround(along(max(length * 0.7f, length - ZTD_GOAL_BACK)));
    float o[3] = { g_ztd.home.x, g_ztd.home.y, g_ztd.home.z + 24.0f }, zero[3] = { 0, 0, 0 };
    void* obj = ((SfCreate5Fn)(MP_ENTITY_CREATE5 + g_mpDelta))(ZTD_CLASS_SPAWN, o, zero, nullptr, 0);
    unsigned char* pev = obj && Readable((unsigned char*)obj, 12) ? *(unsigned char**)((unsigned char*)obj + 8) : nullptr;
    g_ztd.spawn = pev && Readable(pev, 0x240) ? *(void**)(pev + EV_CONTAINING_ENTITY) : nullptr;
    if (!g_ztd.spawn)
    {
        g_ztd.failed = true;
        Log("Zombie Touchdown: the game made no flag spawn (ztdspawn): the round has no flag");
        return;
    }
    g_ztd.placed = true;
    ZtdFixGoal(g_ztd.goalObj);
    Log("Zombie Touchdown: map %s: the flag's home at (%.0f %.0f %.0f), the goal at (%.0f %.0f %.0f); the way from the T "
        "spawns to the CT spawns is %.0f u (%d T and %d CT spawn points)",
        g_ztd.map.c_str(), g_ztd.home.x, g_ztd.home.y, g_ztd.home.z, g_ztd.goalAt.x, g_ztd.goalAt.y, g_ztd.goalAt.z, length,
        count[1], count[2]);
}

// where the flag is and who has it; the dropped flag's ring takes a zombie within ZTD_PICKUP_RADIUS (the game reads the
// radius from the ring's model, and ours isn't the game's)
static void ZtdUpdate()
{
    float now = Now();
    if (now >= g_ztd.nextUpdate - 10.0f && now < g_ztd.nextUpdate)
        return;
    g_ztd.nextUpdate = now + 0.2f;
    bool hadFlag = g_ztd.hasFlag, wasLoose = g_ztd.flagLoose;
    void* was = g_ztd.carrier;
    g_ztd.hasFlag = false;
    g_ztd.carrier = nullptr;
    auto entOf = (EntityOfIndexFn)((void**)(MP_ENGFUNCS + g_mpDelta))[ENG_PENTITYOFENTINDEX];
    int maxClients = *(int*)((DWORD)*g_pGlobals + GV_MAXCLIENTS);
    struct Who
    {
        void* e;
        float d;
    };
    std::vector<Who> zombies, humans;
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        const char* c = ClassName(e);
        unsigned char* q = (unsigned char*)PrivateOf(e);
        if (!c || !q)
            return;
        if (!strcmp(c, "ztdflag") && Readable(q, 0x108))
        {
            g_ztd.hasFlag = true;
            g_ztd.flagAt = Origin(e);
            int idx = *(int*)(q + ZTD_FLAG_CARRIER);
            g_ztd.flagLoose = idx <= 0;
            void* who = idx > 0 && idx <= maxClients ? entOf(idx) : nullptr;
            if (who && PrivateOf(who) && Alive(who))
            {
                g_ztd.carrier = who;
                g_ztd.flagAt = Origin(who);
            }
        }
        else if (!strcmp(c, "ztdflagarea") && Readable(q, 0x118) && *(int*)(q + ZTD_AREA_PICKUP) != (int)ZTD_PICKUP_RADIUS)
            *(int*)(q + ZTD_AREA_PICKUP) = (int)ZTD_PICKUP_RADIUS;
    });
    if (!g_ztd.hasFlag)
        return;
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        unsigned char* q = (unsigned char*)PrivateOf(e);
        if ((F<int>(Vars(e), EV_FLAGS) & (FL_CLIENT | FL_FAKECLIENT)) != (FL_CLIENT | FL_FAKECLIENT) || !Alive(e) || !q ||
            !Readable(q, 0x2170))
            return;
        (q[0x2166] ? zombies : humans).push_back(Who{ e, Len(Origin(e) - g_ztd.flagAt) });
    });
    auto byDistance = [](const Who& a, const Who& b) { return a.d < b.d; };
    std::sort(zombies.begin(), zombies.end(), byDistance);
    std::sort(humans.begin(), humans.end(), byDistance);
    for (int i = 0; i < 2; i++)
    {
        g_ztd.fetch[i] = i < (int)zombies.size() ? zombies[i].e : nullptr;
        g_ztd.recover[i] = i < (int)humans.size() ? humans[i].e : nullptr;
    }
    if (hadFlag != g_ztd.hasFlag || wasLoose != g_ztd.flagLoose || was != g_ztd.carrier)
    {
        g_ztd.objective++;
        static int reports = 0;
        if (reports++ < 80)
            Log("Zombie Touchdown: the flag is %s%s at (%.0f %.0f %.0f), %.0f u from its home and %.0f u from the goal",
                g_ztd.carrier ? "carried by " : "on the ground",
                g_ztd.carrier ? String(F<int>(Vars(g_ztd.carrier), EV_NETNAME)) : "", g_ztd.flagAt.x, g_ztd.flagAt.y,
                g_ztd.flagAt.z, Len(g_ztd.flagAt - g_ztd.home), Len(g_ztd.flagAt - g_ztd.goalAt));
    }
}

// every frame: the map's entities placed, and the T bots made zombies (the rules only do it for people, 0x1087a3e0)
static void ZtdWatch()
{
    if (!g_mpDelta || !g_pGlobals || !*g_pGlobals || g_edictToVars < 0 || !ZtdMode())
        return;
    if (g_ztd.level != g_nav.level)
    {
        g_ztd.level = g_nav.level;
        g_ztd.hasFlag = false;
        g_ztd.carrier = nullptr;
        g_ztd.nextUpdate = 0;
    }
    __try
    {
        ZtdSetup();
        static float next = 0;
        float now = Now();
        if (now >= next - 10.0f && now < next)
            return;
        next = now + 0.5f;
        ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
            unsigned char* p = (unsigned char*)PrivateOf(e);
            if ((F<int>(Vars(e), EV_FLAGS) & (FL_CLIENT | FL_FAKECLIENT)) != (FL_CLIENT | FL_FAKECLIENT) || !Alive(e) || !p ||
                !Readable(p, 0x2190) || *(int*)(p + 0x6c) != 1 || p[0x2166] || p[0x2167])
                return;
            p[0x218e] = 0;
            p[0x2166] = 1;
            void** vt = *(void***)p;
            ((ThisFn)vt[0x220 / 4])(p, nullptr);
            static int reports = 0;
            if (reports++ < 40)
                Log("Zombie Touchdown: T bot '%s' wasn't a zombie: made one, as the game does for a person joining T",
                    String(F<int>(Vars(e), EV_NETNAME)));
        });
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        static int reports = 0;
        if (reports++ < 5)
            Log("Zombie Touchdown: exception 0x%08lX in the mode's watch", GetExceptionCode());
    }
}

struct ZtdBot
{
    float nearSince = 0, nextStrike = 0;
};
static std::map<void*, ZtdBot> g_ztdBots;

// the carrier at the goal: it faces it and strikes; a strike that didn't count (the claws missing the box) is given to
// the goal as the game gives it one: TakeDamage with the zombies' claw bit (0x108ee9a0 wants 0x30000000 from a carrier)
static void ZtdStrike(void* bot, ZtdBot& b, V3 me, float now, float& viewYaw, bool& setView, unsigned short& buttons)
{
    viewYaw = YawOf(g_ztd.goalAt - me);
    setView = true;
    buttons |= IN_ATTACK;
    buttons &= ~(IN_ATTACK2 | IN_JUMP);
    if (!b.nearSince)
        b.nearSince = now;
    if (now - b.nearSince < 1.2f || now < b.nextStrike || !ZtdGoalThere())
        return;
    b.nextStrike = now + 1.0f;
    __try
    {
        void** vt = *(void***)g_ztd.goalObj;
        typedef int(__fastcall* TakeDamageFn)(void* self, void* edx, void* inflictor, void* attacker, float damage, int bits, int x);
        unsigned char* pev = Vars(bot);
        ((TakeDamageFn)vt[0x44 / 4])(g_ztd.goalObj, nullptr, pev, pev, 0.0f, 0x10000000, 0);
        static int reports = 0;
        if (reports++ < 20)
            Log("Zombie Touchdown: carrier '%s' stood at the goal for %.1f s: its strike given to the goal directly",
                String(F<int>(Vars(bot), EV_NETNAME)), now - b.nearSince);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        Log("Zombie Touchdown: exception 0x%08lX striking the goal", GetExceptionCode());
    }
}

static bool ZtdMove(void* bot, BotState& st, float& viewYaw, bool& setView, float& fwd, float& side, unsigned short& buttons)
{
    setView = false;
    unsigned char* p = (unsigned char*)PrivateOf(bot);
    unsigned char* cso = *(unsigned char**)(MP_CSO_RULES + g_mpDelta);
    if (!p || !Readable(p, 0x2170) || !g_nav.ok || !g_ztd.placed || !cso || !Readable(cso, 0x280) || cso[0x27c] != 1 ||
        cso[0x27d])
        return false;
    ZtdUpdate();
    V3 me = Origin(bot);
    float now = Now();
    bool zombie = p[0x2166] != 0;
    ZtdBot& b = g_ztdBots[bot];
    ZConBot& z = g_zconBots[bot];
    ZConBase objective;
    objective.level = g_ztd.objective;
    objective.state = 2;
    bool onSpot = false; // this bot goes onto the objective itself, not around it
    if (!g_ztd.hasFlag)
    {
        // between rounds, or before the flag is born: everybody towards its home
        objective.pos = g_ztd.home;
        objective.half = V3{ 260.0f, 260.0f, 120.0f };
    }
    else if (zombie)
    {
        if (g_ztd.carrier)
        {
            objective.pos = g_ztd.goalAt;
            objective.half = V3{ 200.0f, 200.0f, 120.0f };
            onSpot = g_ztd.carrier == bot;
        }
        else
        {
            objective.pos = g_ztd.flagAt;
            objective.half = V3{ 220.0f, 220.0f, 120.0f };
            onSpot = g_ztd.fetch[0] == bot || g_ztd.fetch[1] == bot;
        }
    }
    else if (g_ztd.carrier)
    {
        // the carrier: they stand in its way to the goal
        V3 to = g_ztd.goalAt - g_ztd.flagAt;
        float d = Len(to);
        objective.pos = d > 500.0f ? g_ztd.flagAt + to * (350.0f / d) : g_ztd.goalAt;
        objective.half = V3{ 220.0f, 220.0f, 120.0f };
    }
    else if (Len2D(g_ztd.flagAt - g_ztd.home) > ZTD_RECOVER_RADIUS + 20.0f)
    {
        // a dropped flag: standing by it brings it home
        objective.pos = g_ztd.flagAt;
        objective.half = V3{ 100.0f, 100.0f, 100.0f };
        onSpot = g_ztd.recover[0] == bot || g_ztd.recover[1] == bot;
    }
    else
    {
        objective.pos = g_ztd.home;
        objective.half = V3{ 300.0f, 300.0f, 140.0f };
    }
    objective.pos.z += 36.0f;
    // no rally point first: the flag doesn't wait
    z.attacking = true;
    if (onSpot)
    {
        z.spot = objective.pos;
        z.spotBase = objective.level;
        z.spotUntil = now + 2.0f;
        if (zombie)
            z.noChaseUntil = now + 1.0f; // the flag first, the humans after
    }
    if (zombie && g_ztd.carrier == bot && Len2D(g_ztd.goalAt - me) < ZTD_STRIKE_RANGE && fabsf(g_ztd.goalAt.z + 36.0f - me.z) < 70.0f)
    {
        fwd = side = 0;
        st.lastPos = me;
        st.lastProgress = now;
        ZtdStrike(bot, b, me, now, viewYaw, setView, buttons);
        return true;
    }
    b.nearSince = 0;
    if (now >= g_ztd.nextLog)
    {
        g_ztd.nextLog = now + 20.0f;
        static int reports = 0;
        if (reports++ < 40)
            Log("Zombie Touchdown: flag %s%s, objective of %s '%s': (%.0f %.0f %.0f)%s",
                !g_ztd.hasFlag ? "not there" : g_ztd.carrier ? "carried by " : "on the ground",
                g_ztd.carrier ? String(F<int>(Vars(g_ztd.carrier), EV_NETNAME)) : "", zombie ? "zombie" : "human",
                String(F<int>(Vars(bot), EV_NETNAME)), objective.pos.x, objective.pos.y, objective.pos.z,
                onSpot ? " (onto it)" : "");
    }
    return ZConMoveAt(bot, st, objective, 0.0f, 0.0f, viewYaw, setView, fwd, side, buttons);
}
