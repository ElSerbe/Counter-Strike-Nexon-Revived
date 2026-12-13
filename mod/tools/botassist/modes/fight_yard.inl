// ---------------------------------------------------------------- Fight Yard (mode 31, CSOGameRulesIceWorld)
// Team rounds, won by killing the other side; the dead wait for the next round. Everyone starts with a knife.
// Guns: fy_iceworld and dm_gallery have a table of their own (maps/FY_WPNBOX_<map>.cso, 24 guns in two rows by each spawn,
// made again each round, 0x1082d160); the other maps of the list have none, there each player finds a random gun and a
// pistol at its feet (FyStartPlayer). Which guns: the game's twelve and those of the Standard Issue pass (user, 2026-12-12).
// Who survived the last round gets its ammo back, and the gun at its feet stays there to change.
// Bots (user, 2026-12-12: "calmer, more tactical, everyone is dead in the first 30 seconds"): nothing is shared with Gun
// Deathmatch or Metal Arena but the walking (GdmWalk). A bot takes a post out of the enemy's sight, waits there, leans out
// of its corner now and then, and moves up from cover to cover. It only knows the enemies its team sees or hears. In a
// fight it stops to shoot, steps back behind its corner, and goes for cover when hurt or reloading, its gun still on the
// enemy. Second test (2026-12-12: "too defensive, the timer ends every round", half dead after 100 s of 128): each post is now
// picked along the way to the enemy (FyAdvance), so that every move gains ground; short waits, none left after 80 s.
// Third test (2026-12-12): on every map after the session's first one the bots stood or moved in jerks (DM_industry2): the
// last map's players were still in the lists here and reading them failed each move (FyNewMap). And on dm_gallery teammates
// going opposite ways met in a narrow way and jumped at each other (57 stuck reports in one spot): FyMates.
// Fourth round (2026-12-12): the room's weapon type (the map's own one, "Knife match" on dm_moonlight, or the host's choice on the
// Extra Settings page) is kept to: FyAllowed. Nobody can buy unless the room turns it on (buyZones). The de_ and cs_ maps too:
// nobody gets the bomb and the hostages are taken away.
// Fifth round (2026-12-13: "they move very slowly, more movement, rounds that end sooner"): half of the players were dead after
// 55-95 s on de_fastline_cz, whose sides start 3100 u apart (12-25 s on the maps of 1250 u): the same short moves with a wait after
// each one all the way there. Now they run while nobody is near (FyBot::direct), the cover and the waits are for the last 1000 u,
// shorter, and gone after 45 s.
static const int MODE_FY = 31;
static const DWORD MP_FY_RULES_VT = 0x1179dfbc, MP_FY_RESTART = 0x1082d160, MP_BOX3_SET = 0x1152af70;
static const int FY_RULES_GUNS = 0x284, FY_RULES_ID = 0x298, FY_ROW = 0x10, FY_VT_RESTART = 0xe4, FY_VT_BOMB = 0x224;
static const DWORD MP_FY_BOMB = 0x1142e5a0, MP_FY_MATCH = 0x121d3ec4, MP_FY_FIND_CLASS = 0x11515cc0;
static const int FY_ZONE_ON = 0x158, FY_MATCH_HAS_ZONES = 0x2e0;

// the guns of the tables, and the Standard Issue pass's (Warbonds.json ID 12; in-game ids, Item.csv)
static const int FY_CLASSIC[] = { 5, 7, 8, 18, 19, 20, 21, 22, 23, 27, 28, 30 };
static const int FY_PASS[] = { 38, 36, 95, 332, 254, 261, 282,                                                        // SMGs
                               39, 90, 121, 58, 186,                                                                  // shotguns
                               31, 33, 40, 35, 102, 165, 107, 208, 103, 87, 47, 60, 108, 160, 161, 265, 333, 128, 256, // rifles
                               262, 189, 57, 53, 98, 119, 122, 166, 167, 287,
                               41, 147, 45, 115, 79, 308, 322, 330, 253, 230 }; // machine guns
static const int FY_PISTOLS[] = { 46, 173, 114, 251, 260, 283, 313, 26 };

static const int FY_SNIPERS[] = { 3, 13, 24, 18, 35, 40, 208, 103, 47, 57, 53, 98, 119, 122, 166, 167, 287 }; // (the first three: Sniper match only)
static const int FY_SHOTGUNS[] = { 5, 21, 39, 90, 121, 58, 186 };
static const int FY_OLD_PISTOLS[] = { 10, 11, 16, 17 }; // Counter-Strike's: Pistol match only

template <size_t N> static bool FyIn(const int (&list)[N], int id)
{
    for (int x : list)
        if (x == id)
            return true;
    return false;
}
static bool FyClassic(int id)
{
    return FyIn(FY_CLASSIC, id);
}
// the room's weapon type (CRoomSettings::weaponRestrict, the values of CSO_WeaponRestrictType_<n>)
static int FyType()
{
    return (int)g_roomWeaponType;
}
static bool FyKnives()
{
    return FyType() == 5 || FyType() == 8;
}
// only one kind of gun: no pistol next to it
static bool FyOneKind()
{
    int t = FyType();
    return t == 3 || t == 4 || t == 7 || t == 13;
}
static bool FyAllowed(int id)
{
    if (g_filterBanned.count(id))
        return false; // the room's weapon filter (weapon_filter.inl)
    switch (FyType())
    {
    case 1: case 10: return id != 18; // no AWP
    case 3: return FyIn(FY_SNIPERS, id);
    case 4: return GgPistol(id);
    case 5: case 8: return false;
    case 7: return id == 18;
    case 13: return FyIn(FY_SHOTGUNS, id);
    }
    return true;
}
// a random gun the game knows and the room allows, none of `had` while there are others; 0: none
static int FyDraw(bool pistol, std::set<int>& had)
{
    std::vector<int> pool, fresh;
    auto add = [&](const int* list, size_t n) {
        for (size_t i = 0; i < n; i++)
            if (FyAllowed(list[i]) && MaWeaponClass(list[i]))
                pool.push_back(list[i]);
    };
    const std::vector<int>& only = pistol || FyType() == 4 ? g_filterPistol : g_filterPrimary;
    if (!only.empty())
        add(only.data(), only.size()); // the room's "only these weapons", also those that aren't in the lists here
    if (!pool.empty())
        ;
    else if (pistol || FyType() == 4)
        add(FY_PISTOLS, sizeof(FY_PISTOLS) / sizeof(int));
    else
    {
        add(FY_CLASSIC, sizeof(FY_CLASSIC) / sizeof(int));
        add(FY_PASS, sizeof(FY_PASS) / sizeof(int));
    }
    if (FyType() == 4)
        add(FY_OLD_PISTOLS, sizeof(FY_OLD_PISTOLS) / sizeof(int));
    if (FyType() == 3)
        add(FY_SNIPERS, 3);
    for (int id : pool)
        if (!had.count(id))
            fresh.push_back(id);
    const std::vector<int>& from = fresh.empty() ? pool : fresh;
    int id = from.empty() ? 0 : from[rand() % from.size()];
    had.insert(id);
    return id;
}

struct FyPlayer
{
    float seenAlive = -100, dueAt = 0;
    int round = -1;
};
static std::map<void*, FyPlayer> g_fyPlayers;
static int g_fyRound = 0, g_fyTableGuns = 0, g_fyLevel = -1;
static float g_fyRoundAt = 0;
static V3 g_fyHome[3];
static bool g_fyHomeSet[3];
struct FyStats
{
    int posts = 0, fights = 0, backs = 0, start = 0, left[3] = { 0, 0, 0 };
    float halfAt = 0;
    float time = 0, still = 0, ran = 0, most = 0; // the bots' seconds, those standing, units run, units their guns allow
};
static FyStats g_fyStats;

// the tables' guns drawn again: one draw for each gun of the table, so that both sides find the same ones
static void FyDrawTable(unsigned char* rules)
{
    static std::vector<int> original, written;
    int n = *(int*)(rules + FY_RULES_GUNS);
    g_fyTableGuns = n;
    if (n <= 0 || n > 64)
        return;
    std::vector<int> now;
    for (int i = 0; i < n; i++)
        now.push_back(*(int*)(rules + FY_RULES_ID + FY_ROW * i));
    if (now != written)
        original = now; // a new map's table
    std::map<int, int> to;
    std::set<int> had;
    for (int id : original)
        if ((FyClassic(id) || !FyAllowed(id)) && !to.count(id))
        {
            int drawn = FyDraw(to.size() == 5 && !FyOneKind(), had); // (one of them a pistol)
            to[id] = drawn ? drawn : id;
        }
    written.clear();
    for (int i = 0; i < n; i++)
    {
        int id = to.count(original[i]) ? to[original[i]] : original[i];
        *(int*)(rules + FY_RULES_ID + FY_ROW * i) = id;
        written.push_back(id);
    }
}

static void SafeFyDrawTable(void* rules)
{
    __try
    {
        FyDrawTable((unsigned char*)rules);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

// A match of the mode without its maps' own business. Buying: the round's start turns every func_buyzone on (+0x158, BuyTouch asks
// for it) and a map without zones lets people buy near their spawns (the match's "has buy zones" byte). Hostages: they stand in the
// ways; CHostageManager keeps pointers to them, so they aren't removed but made dead, unseen and passable
static void FyMapThings()
{
    __try
    {
        typedef unsigned char*(__cdecl * FindFn)(void* after, const char* cls);
        FindFn find = (FindFn)(MP_FY_FIND_CLASS + g_mpDelta);
        unsigned char* match = *(unsigned char**)(MP_FY_MATCH + g_mpDelta);
        if (!g_roomOpts.buyZones)
        {
            for (unsigned char* e = find(nullptr, "func_buyzone"); e; e = find(e, "func_buyzone"))
                e[FY_ZONE_ON] = 0;
            if (match)
                match[FY_MATCH_HAS_ZONES] = 1;
        }
        for (unsigned char* e = find(nullptr, "hostage_entity"); e; e = find(e, "hostage_entity"))
        {
            unsigned char* v = *(unsigned char**)(e + 8);
            if (!v || *(int*)(v + 0x194) == 2)
                continue;
            *(int*)(v + 0x194) = 2;      // deadflag: DEAD_DEAD
            *(float*)(v + 0x190) = 0;    // takedamage
            *(int*)(v + 0x11c) = 0;      // solid: not
            *(int*)(v + 0x118) = 0;      // movetype: none
            *(float*)(v + 0x114) = 0;    // nextthink
            *(int*)(v + 0x128) |= 0x80;  // effects: EF_NODRAW
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}
static void __fastcall FyNoBomb(void*, void*)
{
}

typedef void(__fastcall* FyRestartFn)(void* rules, void* edx);
static FyRestartFn g_fyRestart = nullptr;
static void __fastcall HookedFyRestart(void* rules, void* edx)
{
    SafeFyDrawTable(rules);
    int* count = (int*)((unsigned char*)rules + FY_RULES_GUNS);
    int guns = *count;
    if (FyKnives())
        *count = 0; // (a Knife match: none on the floor)
    g_fyRestart(rules, edx);
    *count = guns;
    FyMapThings();
    float now = Now();
    if (g_fyRound && now > g_fyRoundAt)
        Log("Fight Yard: round %d took %.0f s (half of its %d players dead after %.0f s); bots took %d posts, %d fights, %d went back "
            "behind cover; left: %d against %d; the sides start %.0f u apart; on average the bots moved at %.0f u/s of the %.0f their guns allow, standing %.0f%% of the time", g_fyRound, now - g_fyRoundAt, g_fyStats.start, g_fyStats.halfAt, g_fyStats.posts, g_fyStats.fights,
            g_fyStats.backs, g_fyStats.left[1], g_fyStats.left[2], Len2D(g_fyHome[1] - g_fyHome[2]),
            g_fyStats.ran / max(g_fyStats.time, 0.1f), g_fyStats.most / max(g_fyStats.time, 0.1f), 100.0f * g_fyStats.still / max(g_fyStats.time, 0.1f));
    g_fyStats = FyStats();
    g_fyRound++;
    g_fyRoundAt = now;
    g_fyHomeSet[1] = g_fyHomeSet[2] = false;
}

static void FyHook()
{
    static DWORD done = 0;
    void** slot = (void**)(MP_FY_RULES_VT + FY_VT_RESTART + g_mpDelta);
    if (done == g_mpDelta + 1 || !Readable(slot, 4) || *slot == (void*)HookedFyRestart)
        return;
    done = g_mpDelta + 1;
    DWORD old;
    if (*slot != (void*)(MP_FY_RESTART + g_mpDelta) || !VirtualProtect(slot, 4, PAGE_READWRITE, &old))
    {
        Log("Fight Yard: the rules' table isn't the expected one: the game's own guns only");
        return;
    }
    g_fyRestart = (FyRestartFn)*slot;
    *slot = (void*)HookedFyRestart;
    VirtualProtect(slot, 4, old, &old);
    Log("Fight Yard: the rounds' start hooked (the guns on the floor)");
    void** bomb = (void**)(MP_FY_RULES_VT + FY_VT_BOMB + g_mpDelta); // gives the C4 to a terrorist on the de_ maps
    if (Readable(bomb, 4) && *bomb == (void*)(MP_FY_BOMB + g_mpDelta) && VirtualProtect(bomb, 4, PAGE_READWRITE, &old))
    {
        *bomb = (void*)FyNoBomb;
        VirtualProtect(bomb, 4, old, &old);
    }
    else
        Log("Fight Yard: the rules' bomb entry isn't the expected one: de_ maps keep their bomb");
}

// a gun on the floor where a player stands: an empty slot takes it at once (the box's touch)
static bool FyPutGun(void* e, int id)
{
    __try
    {
        V3 at = Origin(e);
        float o[3] = { at.x, at.y, at.z }, zero[3] = { 0, 0, 0 };
        void* box = ((SfCreate5Fn)(MP_ENTITY_CREATE5 + g_mpDelta))("weaponbox3", o, zero, nullptr, 0);
        if (!box)
            return false;
        typedef void(__fastcall * SetFn)(void* box, void* edx, int id);
        ((SetFn)(MP_BOX3_SET + g_mpDelta))(box, nullptr, id);
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}
// all its ammo back, like the game does it (0x1092bad0: the buy of "primammo" under the player's own-buy flag)
static void FyFillAmmo(void* e)
{
    unsigned char* pl = (unsigned char*)PrivateOf(e);
    if (!pl || !Readable(pl + 0x18b4, 1))
        return;
    __try
    {
        BuyItemFn buy = (BuyItemFn)(MP_BUY_ITEM + g_mpDelta);
        int* money = (int*)(pl + 0xca8);
        int had = *money;
        unsigned char was = pl[0x18b4];
        pl[0x18b4] = 1;
        *money = 16000;
        for (int k = 0; k < 2; k++)
        {
            buy(pl, "primammo");
            buy(pl, "secammo");
        }
        *money = had;
        pl[0x18b4] = was;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}
static void FyStartPlayer(void* e)
{
    if (FyKnives())
        return;
    std::string gun = SlotClass(e, 1), pistol = SlotClass(e, 2);
    if (!gun.empty() || !pistol.empty())
        FyFillAmmo(e);
    if (g_fyTableGuns > 0)
        return; // the map has its rows of guns
    std::set<int> had;
    int id = FyDraw(false, had), id2 = pistol.empty() && !FyOneKind() ? FyDraw(true, had) : 0;
    if (!id)
        std::swap(id, id2); // (a weapon filter without primaries: the pistol)
    if (!id)
        return;
    const char *c1 = MaWeaponClass(id), *c2 = id2 ? MaWeaponClass(id2) : nullptr;
    bool ok = FyPutGun(e, id);
    if (id2)
        FyPutGun(e, id2);
    static int reports = 0;
    if (reports++ < 60)
        Log("Fight Yard: '%s' (had %s) gets %s%s%s at its feet%s", String(F<int>(Vars(e), EV_NETNAME)),
            gun.empty() ? "no gun" : gun.c_str(), c1 ? c1 : "?", c2 ? " and " : "", c2 ? c2 : "", ok ? "" : " - FAILED");
}

static void FyNewMap();
// each frame of the mode: the rounds' guns, each side's home, how the round goes
static void FyFrame()
{
    if (GameMode() != MODE_FY)
        return;
    FyHook();
    FyNewMap();
    float now = Now();
    static float nextAt = 0, thingsAt = 0;
    if (now < nextAt && nextAt - now < 1.0f)
        return;
    nextAt = now + 0.1f;
    if (now >= thingsAt || thingsAt - now > 2.0f)
    {
        thingsAt = now + 1.0f;
        FyMapThings(); // (before the first round too)
    }
    V3 sum[3] = { { 0, 0, 0 }, { 0, 0, 0 }, { 0, 0, 0 } };
    int n[3] = { 0, 0, 0 };
    std::vector<void*> due;
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        if (!(F<int>(Vars(e), EV_FLAGS) & FL_CLIENT) || !Alive(e))
            return;
        int team = TeamOf(e);
        if (team != 1 && team != 2)
            return;
        n[team]++;
        sum[team] = sum[team] + Origin(e);
        FyPlayer& p = g_fyPlayers[e];
        if (p.round != g_fyRound || now - p.seenAlive > 1.0f || now < p.seenAlive)
        {
            p.round = g_fyRound;
            p.dueAt = now + 0.5f; // the game's own spawn first (knife, the survivors' guns kept)
        }
        p.seenAlive = now;
        // (until the first round's start the game clears the floor: not at once)
        if (p.dueAt && now >= p.dueAt && (g_fyRound || now - g_fyRoundAt > 3.0f))
        {
            p.dueAt = 0;
            due.push_back(e);
        }
    });
    for (void* e : due)
        FyStartPlayer(e);
    for (int t = 1; t <= 2; t++)
        if (!g_fyHomeSet[t] && n[t] && now - g_fyRoundAt > 0.4f)
        {
            g_fyHome[t] = sum[t] * (1.0f / n[t]);
            g_fyHomeSet[t] = true;
        }
    int alive = n[1] + n[2];
    g_fyStats.left[1] = n[1];
    g_fyStats.left[2] = n[2];
    if (now - g_fyRoundAt < 3.0f && alive > g_fyStats.start)
        g_fyStats.start = alive;
    if (!g_fyStats.halfAt && g_fyStats.start && alive * 2 <= g_fyStats.start)
        g_fyStats.halfAt = now - g_fyRoundAt;
}
static void SafeFyFrame()
{
    __try
    {
        FyFrame();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

// ---- what the bots know of the enemy
struct FyIntel
{
    V3 at = { 0, 0, 0 };
    float t = -100;
};
static std::map<void*, FyIntel> g_fyIntel[3]; // by the team that knows it

struct FyBot
{
    float lastAt = -100, seeAt = 0;
    void* enemy = nullptr;
    float enemySeenAt = -100, contactFor = 3;
    V3 enemyAt = { 0, 0, 0 };
    int round = -1, posts = 0;
    V3 post = { 0, 0, 0 }, peek = { 0, 0, 0 };
    bool hasPost = false, hasPeek = false, peeking = false, arrived = false, back = false, anchor = false, crouch = false,
         fighting = false, viewSet = false, direct = false; // direct: on the run, nobody near
    float fightAt = 0;
    float holdUntil = 0, postUntil = 0, peekAt = 0, backAt = 0, pickAt = 0;
    float strafeAt = 0, watchYaw = 0, viewYaw = 0, sweep = 0, sweepAt = 0, frameAt = 0, gunAt = 0, reloadAt = 0;
    int strafe = 0, clip = 0, reserve = 0, full = 0;
    float calm = 1;
    V3 via = { 0, 0, 0 }; // a place half way, its own: the team doesn't come down one lane
    int viaState = 0;     // 0 not chosen, 1 going there, 2 done
    V3 jamPos = { 0, 0, 0 }; // FyMates: where it is held up by a teammate, since when
    float jamAt = 0, jamSeen = -100, wantYaw = 0, wantAt = -100, giveYaw = 0, giveUntil = 0;
    int gives = 0;
};
static std::map<void*, FyBot> g_fyBots;

// another map (or match): nothing of the last one's players stays. They were freed with it, and the clock starts again, so
// that "seen in the last half second" was true for every one of them
static void FyNewMap()
{
    if (g_fyLevel == g_nav.level)
        return;
    g_fyLevel = g_nav.level;
    g_fyPlayers.clear();
    g_fyBots.clear();
    g_fyIntel[1].clear();
    g_fyIntel[2].clear();
    g_gdmBots.clear(); // (its targets are the last map's players too)
    g_fyRound = 0;
    g_fyRoundAt = Now();
    g_fyStats = FyStats();
    g_fyHomeSet[1] = g_fyHomeSet[2] = false;
    Log("Fight Yard: a new map; the room's weapon type %d (0 any, 3 sniper, 4 pistol, 5 knife, 7 AWP, 13 shotgun), buying %s", FyType(),
        g_roomOpts.buyZones ? "on" : "off");
}

// is the way from an area to the next one clear of `ent` (something that never moves)? The mesh closes every link through its
// box (NavBlockFixed), and dm_gallery has one func_wall with pieces all over the map: 284 links closed, nearly all of it, and
// the bots went the few ways left through the same doors. Here its real shape is asked, for a body 32 wide. Only in this
// mode: the others keep the mesh they were tuned on
static bool FyLinkFree(void* ent, int from, int dir, int to)
{
    if (GameMode() != MODE_FY || !g_TraceModel)
        return false;
    V3 p[3] = { g_nav.areas[from].center, Portal(from, dir, to), g_nav.areas[to].center };
    for (int k = 0; k < 2; k++)
    {
        float a[3] = { p[k].x, p[k].y, p[k].z + 38.0f }, b[3] = { p[k + 1].x, p[k + 1].y, p[k + 1].z + 38.0f };
        TraceResult tr;
        memset(&tr, 0, sizeof(tr));
        tr.flFraction = 1.0f;
        g_TraceModel(a, b, HULL_DUCK, ent, &tr);
        if (tr.fStartSolid || tr.fAllSolid || tr.flFraction < 0.99f)
            return false;
    }
    return true;
}

// how long the waits are: 1 the first 15 s of the round, none from 45 s on; shorter when the other side is half of theirs
static float FyPatience(int team, float now)
{
    float t = now - g_fyRoundAt;
    float p = t < 15.0f ? 1.0f : max(0.0f, 1.0f - (t - 15.0f) / 30.0f);
    int mine = 0, theirs = 0;
    for (auto& kv : g_fyPlayers)
        if (now - kv.second.seenAlive < 0.5f)
            (TeamOf(kv.first) == team ? mine : theirs)++;
    if (theirs && mine >= theirs * 2)
        p *= 0.55f;
    return p;
}

// its eyes: the nearest enemy in front of it (or very near), several times a second. Told to its team; shots are heard
static void FySee(void* bot, FyBot& b, V3 me, V3 eye, int team, float now)
{
    if (now < b.seeAt && b.seeAt - now < 1.0f)
        return;
    b.seeAt = now + 0.12f + Rnd() * 0.05f;
    float yaw = ((float*)(Vars(bot) + EV_VANGLE))[1], best = 1e9f;
    void* seen = nullptr;
    for (auto& kv : g_fyPlayers)
    {
        void* e = kv.first;
        if (e == bot || now - kv.second.seenAlive > 0.3f || !Alive(e) || TeamOf(e) == team)
            continue;
        V3 at = Origin(e);
        float d = Len(at - me);
        FyIntel& k = g_fyIntel[team][e];
        if ((fabsf(AngleDiff(YawOf(at - me), yaw)) < 65.0f || d < 220.0f) && CanSee(bot, eye, e))
        {
            k.at = at;
            k.t = now;
            if (d < best)
                best = d, seen = e;
        }
        else if (d < 1600.0f && now - k.t > 1.5f && (F<int>(Vars(e), GDM_EV_BUTTON) & IN_ATTACK) && GgGun(e))
        {
            k.at = at + V3{ (Rnd() - 0.5f) * 260.0f, (Rnd() - 0.5f) * 260.0f, 0 }; // where the shots come from, more or less
            k.t = now;
        }
        else if (now - k.t > 1.0f && Len(k.at - me) < 200.0f)
            k.t = -100; // nobody there any more
    }
    if (seen)
    {
        b.enemy = seen;
        b.enemyAt = Origin(seen);
        b.enemySeenAt = now;
    }
}

// where the danger is: the enemies known lately (nearest first, 3 at most), else where they should be by now
static std::vector<V3> FyThreats(int team, V3 me, float now, float& fresh)
{
    std::vector<std::pair<float, V3>> known;
    std::vector<V3> out;
    fresh = 1e9f;
    for (auto& kv : g_fyIntel[team])
        if (now - kv.second.t < 12.0f && now >= kv.second.t && Alive(kv.first))
        {
            known.push_back(std::make_pair(Len(kv.second.at - me), kv.second.at));
            fresh = min(fresh, now - kv.second.t);
        }
    std::sort(known.begin(), known.end(), [](const std::pair<float, V3>& x, const std::pair<float, V3>& y) { return x.first < y.first; });
    for (size_t i = 0; i < known.size() && i < 3; i++)
        out.push_back(known[i].second);
    if (!out.empty())
        return out;
    float t = now - g_fyRoundAt;
    if (t > 20.0f)
    {
        // nobody met anybody for long: they look for each other, or the round wouldn't end
        float best = 1e9f;
        V3 at = me;
        for (auto& kv : g_fyPlayers)
            if (now - kv.second.seenAlive < 0.5f && TeamOf(kv.first) != team && Len(Origin(kv.first) - me) < best)
                best = Len(Origin(kv.first) - me), at = Origin(kv.first);
        if (best < 1e9f)
        {
            out.push_back(at);
            return out;
        }
    }
    int other = team == 1 ? 2 : 1;
    if (g_fyHomeSet[other] && g_fyHomeSet[team])
    {
        V3 way = g_fyHome[team] - g_fyHome[other];
        out.push_back(g_fyHome[other] + way * min(0.45f, t * 150.0f / max(Len(way), 1.0f)));
    }
    else
        out.push_back(me + V3{ 500, 0, 0 });
    return out;
}

static float FySight(void* bot, V3 eye, float yaw, float range)
{
    TraceResult tr;
    Trace(eye, eye + V3{ cosf(yaw / RAD) * range, sinf(yaw / RAD) * range, 0 }, bot, 1, tr);
    return tr.flFraction * range;
}

// a post within `reach` of `around`: out of the enemies' sight, by a corner with a long view towards them
static bool FyPickPost(void* bot, FyBot& b, V3 me, int team, float now, V3 around, float reach)
{
    static const float kTurns[] = { 0.0f, 35.0f, -35.0f };
    float fresh;
    std::vector<V3> threats = FyThreats(team, me, now, fresh);
    V3 threat = threats[0];
    std::vector<int> close;
    for (size_t i = 0; i < g_nav.areas.size() && i < g_navBaseAreas; i++)
        if (!(g_nav.areas[i].attr & NAV_CROUCH) && Len(g_nav.areas[i].center - around) < reach)
            close.push_back((int)i);
    if (close.empty())
        return false;
    struct Pick
    {
        float score, watch;
        V3 at, peek;
        bool hasPeek;
    };
    std::vector<Pick> picks;
    for (int k = 0; k < 18; k++)
    {
        const NavArea& a = g_nav.areas[close[rand() % close.size()]];
        // a point of the area, not always its middle (the corners are at its edges)
        V3 c = a.center;
        float hx = (a.hi[0] - a.lo[0]) * 0.5f - 18.0f, hy = (a.hi[1] - a.lo[1]) * 0.5f - 18.0f;
        if (hx > 8.0f && hy > 8.0f && fabsf(a.neZ - a.lo[2]) < 4.0f && fabsf(a.swZ - a.lo[2]) < 4.0f)
        {
            c.x += (Rnd() * 2.0f - 1.0f) * hx;
            c.y += (Rnd() * 2.0f - 1.0f) * hy;
        }
        if (PoiAvoidAt(c) || InHurtZone(c))
            continue;
        V3 body = c + V3{ 0, 0, 36 }, eye = c + V3{ 0, 0, 53 };
        float d = Len(body - around);
        int hidden = 0;
        TraceResult tr;
        for (V3& t : threats)
            if (!Trace(t + V3{ 0, 0, 17 }, eye, bot, 1, tr))
                hidden++;
        float yaw = YawOf(threat - c), sight = 0, watch = yaw;
        for (float o : kTurns)
        {
            float s = FySight(bot, eye, yaw + o, 1600.0f);
            if (s > sight)
                sight = s, watch = yaw + o;
        }
        Pick p;
        p.watch = watch;
        p.at = p.peek = body;
        float lean = 0;
        for (int s = -1; s <= 1; s += 2)
        {
            V3 q = body + V3{ cosf((yaw + 90.0f * s) / RAD) * 58.0f, sinf((yaw + 90.0f * s) / RAD) * 58.0f, 0 };
            if (!Trace(body, q, bot, 1, tr) || Trace(q, q - V3{ 0, 0, 60 }, bot, 1, tr))
                continue; // a wall, or no floor
            for (float o : kTurns)
            {
                float v = FySight(bot, q + V3{ 0, 0, 17 }, yaw + o, 1600.0f);
                if (v - sight > lean)
                    lean = v - sight, p.peek = q, p.watch = yaw + o;
            }
        }
        p.hasPeek = lean >= 150.0f;
        p.score = 420.0f * hidden / (float)threats.size() + (p.hasPeek ? 100.0f + min(lean, 700.0f) * 0.35f : 0.0f) - d * 0.45f + Rnd() * 120.0f;
        if (!p.hasPeek && sight < 200.0f)
            p.score -= 150.0f; // a blind hole
        for (float o : { 0.0f, 90.0f })
            if (FySight(bot, body, o, 120.0f) + FySight(bot, body, o + 180.0f, 120.0f) < 120.0f)
            {
                p.score -= 350.0f; // a doorway or a narrow way: the others have to pass
                break;
            }
        bool mate = false;
        for (auto& kv : g_fyBots)
            if (kv.first != bot && kv.second.hasPost && now - kv.second.lastAt < 0.5f && TeamOf(kv.first) == team)
            {
                float m = Len(kv.second.post - body);
                if (m < 130.0f)
                    p.score -= 450.0f;
                else if (m < 520.0f)
                    mate = true;
            }
        if (mate)
            p.score += 90.0f; // somebody near to cover it
        picks.push_back(p);
    }
    std::sort(picks.begin(), picks.end(), [](const Pick& x, const Pick& y) { return x.score > y.score; });
    for (size_t i = 0; i < picks.size() && i < 4; i++)
    {
        std::vector<V3> path;
        if (!FindPath(me, picks[i].at, path))
            continue;
        float len = 0;
        V3 from = me;
        for (V3& q : path)
            len += Len(q - from), from = q;
        if (len > (Len(around - me) + reach) * 1.7f + 200.0f)
            continue; // next to it through a wall, far on foot
        b.post = picks[i].at;
        b.peek = picks[i].peek;
        b.hasPeek = picks[i].hasPeek;
        b.watchYaw = picks[i].watch;
        b.hasPost = true;
        b.arrived = b.peeking = b.direct = false;
        b.postUntil = now + len / 110.0f + 4.0f;
        b.posts++;
        g_fyStats.posts++;
        return true;
    }
    return false;
}

// where it's going: the enemy its team knows of, else its own way to the enemies' side, else whoever is left
static V3 FyGoal(FyBot& b, int team, V3 me, float now, const std::vector<V3>& threats, float fresh)
{
    int other = team == 1 ? 2 : 1;
    if (fresh < 12.0f || now - g_fyRoundAt > 20.0f || !g_fyHomeSet[1] || !g_fyHomeSet[2])
        return threats[0];
    V3 home = g_fyHome[team], axis = g_fyHome[other] - home;
    if (!b.viaState)
    {
        b.viaState = 2;
        float all = max(Len2D(axis), 1.0f);
        for (int k = 0; k < 24 && !g_nav.areas.empty(); k++)
        {
            V3 c = g_nav.areas[rand() % min(g_nav.areas.size(), (size_t)g_navBaseAreas)].center, d = c - home;
            float at = (d.x * axis.x + d.y * axis.y) / (all * all);
            std::vector<V3> path;
            if (at > 0.35f && at < 0.6f && !PoiAvoidAt(c) && !InHurtZone(c) && FindPath(me, c + V3{ 0, 0, 36 }, path))
            {
                b.via = c + V3{ 0, 0, 36 };
                b.viaState = 1;
                break;
            }
        }
    }
    if (b.viaState == 1 && Len2D(b.via - me) < 300.0f)
        b.viaState = 2;
    return b.viaState == 1 ? b.via : g_fyHome[other];
}

// the next post of its way: `step` units further on foot, behind whatever cover there is around there (direct: just there)
static bool FyAdvance(void* bot, FyBot& b, V3 me, int team, float now, V3 goal, float step, bool direct = false)
{
    std::vector<V3> path;
    if (!FindPath(me, goal, path) || path.empty())
        return false;
    V3 at = path.back(), from = me;
    float left = step;
    for (V3& q : path)
    {
        float d = Len(q - from);
        if (d >= left)
        {
            at = from + (q - from) * (left / d);
            break;
        }
        left -= d;
        from = q;
    }
    b.direct = direct;
    if (!direct && FyPickPost(bot, b, me, team, now, at, 260.0f))
        return true;
    b.post = b.peek = at; // nothing to hide behind: there all the same
    b.hasPost = true;
    b.hasPeek = b.arrived = b.peeking = false;
    b.watchYaw = YawOf(goal - at);
    b.postUntil = now + step / 110.0f + 4.0f;
    b.posts++;
    g_fyStats.posts++;
    return true;
}

// its view turned to a yaw, its walk staying the same
static void FyLook(FyBot& b, float want, float rate, float dt, float& viewYaw, bool& setView, float& fwd, float& side)
{
    if (!b.viewSet)
        b.viewYaw = viewYaw, b.viewSet = true;
    b.viewYaw = Approach(b.viewYaw, want, rate * dt);
    GgTurnMoves(viewYaw, b.viewYaw, fwd, side);
    viewYaw = AngleDiff(b.viewYaw, 0.0f);
    setView = true;
}
static void FyStand(BotState& st, V3 me, float now, float& fwd, float& side)
{
    fwd = side = 0;
    st.lastPos = me;
    st.lastProgress = now;
}
// a few steps straight to a place next to it
static void FyStep(BotState& st, V3 me, V3 to, float now, float speed, float viewYaw, float& fwd, float& side)
{
    float d = Len2D(to - me);
    FyStand(st, me, now, fwd, side);
    if (d < 9.0f)
        return;
    float rel = AngleDiff(YawOf(to - me), viewYaw) / RAD, v = min(speed, d * 6.0f + 30.0f);
    fwd = cosf(rel) * v;
    side = -sinf(rel) * v;
}

// with a gun: the game's AI aims and shoots at who it sees, this walks and looks around
// the room's "Fight by weapon" (weapon_tactics.inl), on top of what each bot drew for itself: shotguns and SMGs never hold their
// ground and make longer moves, snipers and machine guns hold it, make shorter ones and wait longer
static int FyKind(void* bot)
{
    switch (WtOn() ? WtKindOf(bot) : 0)
    {
    case 1: case 2: return 1;  // shotgun, SMG
    case 4: case 5: return -1; // sniper, machine gun
    }
    return 0;
}
static bool FyPlay(void* bot, BotState& st, float& viewYaw, bool& setView, float& fwd, float& side, unsigned short& buttons)
{
    setView = false;
    if (GgDriven(bot) || !g_nav.ok || (st.ordered && st.order != ORDER_INDEPENDENT))
        return false;
    float now = Now();
    V3 me = Origin(bot), eye = Eye(bot);
    if (F<float>(Vars(bot), EV_MAXSPEED) <= 1.0f || (F<int>(Vars(bot), EV_FLAGS) & FL_FROZEN))
    {
        st.lastPos = me;
        st.lastProgress = now;
        return false;
    }
    int team = TeamOf(bot);
    if (team != 1 && team != 2)
        return false;
    FyBot& b = g_fyBots[bot];
    if (b.round != g_fyRound || now - b.lastAt > 1.5f || now < b.lastAt)
    {
        b = FyBot();
        b.round = g_fyRound;
        b.anchor = rand() % 100 < 15; // some hold their ground, the others move up
        b.calm = 0.75f + Rnd() * 0.6f;
        if (now - g_fyRoundAt < 1.0f)
            g_fyIntel[team].clear();
    }
    b.lastAt = now;
    float dt = now > b.frameAt && now - b.frameAt < 0.1f ? now - b.frameAt : 0.016f;
    b.frameAt = now;
    float runs = Len2D(Vec((float*)(Vars(bot) + EV_VELOCITY)));
    g_fyStats.time += dt;
    g_fyStats.ran += runs * dt;
    g_fyStats.most += min(F<float>(Vars(bot), EV_MAXSPEED), 250.0f) * dt;
    if (runs < 30.0f)
        g_fyStats.still += dt;
    GdmBot& z = g_gdmBots[bot];
    z.team = team;
    z.lastSeen = now; // (GdmWalk leaves the view to this file)
    float hp = F<float>(Vars(bot), EV_HEALTH);
    int push = FyKind(bot); // 1 its gun wants to be near, -1 far, 0 neither (or the option off)
    if (push)
        b.anchor = push < 0;
    buttons &= ~(IN_JUMP | IN_DUCK);
    if (now >= b.gunAt || b.gunAt - now > 1.0f)
    {
        b.gunAt = now + 0.2f;
        int type = 0, slot = GgGun(bot);
        b.clip = b.reserve = 0;
        if (slot)
            MaGun(bot, slot, &b.clip, &b.reserve, &type);
        b.full = max(b.full, b.clip);
    }
    FySee(bot, b, me, eye, team, now);
    float since = now - b.enemySeenAt;
    bool visible = since < 0.35f && b.enemy && Alive(b.enemy);
    if (visible && !b.fighting)
    {
        b.fighting = true;
        b.fightAt = now;
        b.contactFor = b.anchor ? 0.8f + Rnd() * 1.0f : 0.4f + Rnd() * 0.5f;
        if (push > 0)
            b.contactFor = 0.35f; // (after him)
        b.strafeAt = 0;
        g_fyStats.fights++;
    }
    else if (!visible && since > 6.0f)
        b.fighting = false;

    // hurt, or an empty magazine with somebody in front: behind the nearest cover
    if (visible && (hp < 25.0f || (b.clip <= 0 && b.reserve > 0)) && !b.back && now >= b.backAt)
    {
        b.backAt = now + 12.0f;
        V3 away = me - b.enemyAt;
        away.z = 0;
        if (FyPickPost(bot, b, me, team, now, me + away * (200.0f / max(Len2D(away), 1.0f)), 380.0f))
        {
            b.back = true;
            g_fyStats.backs++;
        }
    }
    // its reload, out of sight
    if (!visible && since > 1.2f && b.clip * 2 < b.full && b.reserve > 0 && now >= b.reloadAt)
    {
        b.reloadAt = now + 4.0f;
        buttons |= IN_RELOAD;
    }

    float toPost = b.hasPost ? Len2D(b.post - me) : 1e9f;
    // its corner for some seconds, not for the whole round: then out at him (a sniper and those who hold their ground stay)
    bool corner = b.arrived && b.hasPeek && (b.anchor || !visible || now - b.fightAt < 3.5f) && toPost < 110.0f && fabsf(b.post.z - me.z) < 40.0f;

    if (visible && !b.back)
    {
        // the fight: at its corner, out to shoot and in again; in the open, short steps and stops (a shot standing still hits)
        b.viewSet = false;
        float d = Len(b.enemyAt - me), toYaw = YawOf(b.enemyAt - me);
        // a shotgun or an SMG goes to him; a sniper keeps him away
        WtMove wt;
        if ((push > 0 || (push < 0 && !corner && d < 500.0f)) && WtFootwork(bot, st, b.enemy, me, b.enemyAt, now, wt))
        {
            bool no = false;
            float aimYaw = viewYaw;
            b.arrived = false; // (its corner is behind it)
            if (push > 0)
                b.hasPost = false;
            if (wt.still)
                FyStand(st, me, now, fwd, side);
            else
                GdmWalk(bot, st, z, me, now, wt.yaw, wt.way, wt.drop, aimYaw, no, fwd, side, buttons);
            return true;
        }
        if (now >= b.strafeAt || b.strafeAt - now > 3.0f)
        {
            if (corner)
            {
                b.peeking = !b.peeking;
                b.strafeAt = now + (b.peeking ? 1.0f + Rnd() * 0.8f : 0.4f + Rnd() * 0.5f);
            }
            else
            {
                b.strafe = b.strafe && rand() % 100 < 40 ? 0 : rand() % 2 ? 1 : -1; // (never two stops in a row)
                b.crouch = !b.strafe && d > 450.0f && rand() % 100 < 25;
                b.strafeAt = now + (b.strafe ? 0.5f + Rnd() * 0.6f : 0.3f + Rnd() * 0.4f);
            }
        }
        bool no = false;
        float aimYaw = viewYaw; // (the game's AI aims)
        if (corner)
            FyStep(st, me, b.peeking ? b.peek : b.post, now, 220.0f, aimYaw, fwd, side);
        else if (d < 230.0f)
        {
            if (!b.strafe)
                b.strafe = rand() % 2 ? 1 : -1;
            GdmWalk(bot, st, z, me, now, toYaw + b.strafe * 110.0f, toYaw, ZCON_FREE_DROP, aimYaw, no, fwd, side, buttons);
        }
        else if (!b.strafe)
        {
            FyStand(st, me, now, fwd, side);
            if (b.crouch)
                buttons |= IN_DUCK;
        }
        else
        {
            // in good health, the side steps also close in
            float turn = hp > 40.0f && d > 450.0f && !b.anchor ? 45.0f : 90.0f;
            GdmWalk(bot, st, z, me, now, toYaw + b.strafe * turn, toYaw, ZCON_FREE_DROP, aimYaw, no, fwd, side, buttons);
        }
        return true;
    }

    float patience = FyPatience(team, now) * b.calm, fresh;
    std::vector<V3> threats = FyThreats(team, me, now, fresh);
    if (!b.back && !corner && since < b.contactFor)
    {
        // it just lost sight of somebody: it waits for him where it stands, low
        FyStand(st, me, now, fwd, side);
        if (since > 0.6f)
            buttons |= IN_DUCK;
        FyLook(b, YawOf(b.enemyAt - me), 260.0f, dt, viewYaw, setView, fwd, side);
        return true;
    }

    // Nobody near: it runs, post after post without a stop. Near them, from cover to cover. With no patience left, at them
    float danger = Len(threats[0] - me);
    bool hunt = patience <= 0.05f, run = hunt || danger > 1100.0f;
    if (b.hasPost && b.direct && !b.arrived && now >= b.pickAt && ((!hunt && danger < 1000.0f) || (toPost < 120.0f && fabsf(b.post.z - me.z) < 60.0f)))
        b.hasPost = false; // they are near, or it's there: the next one, on the run

    // the next post
    bool late = b.hasPost && !b.arrived && now >= b.postUntil;
    if ((!b.hasPost || late || (b.arrived && now >= b.holdUntil)) && now >= b.pickAt)
    {
        b.pickAt = now + 0.5f;
        b.back = false;
        float step = run ? 700.0f : b.anchor ? 350.0f + Rnd() * 150.0f : 500.0f + Rnd() * 250.0f;
        if (push > 0)
            step += 150.0f;
        if (!FyAdvance(bot, b, me, team, now, FyGoal(b, team, me, now, threats, fresh), step, run))
        {
            if (b.viaState == 1)
                b.viaState = 2;
            b.direct = false;
            if (!FyPickPost(bot, b, me, team, now, me, 900.0f))
                b.hasPost = false;
        }
        toPost = b.hasPost ? Len2D(b.post - me) : 1e9f;
    }
    if (!b.hasPost)
    {
        FyStand(st, me, now, fwd, side);
        FyLook(b, YawOf(threats[0] - me), 180.0f, dt, viewYaw, setView, fwd, side);
        return true;
    }
    if (!b.arrived)
    {
        if (toPost >= 26.0f || fabsf(b.post.z - me.z) >= 40.0f)
        {
            float moveYaw = viewYaw, aimYaw = viewYaw;
            GgWalk(bot, st, z, me, now, b.post, 0, aimYaw, fwd, side, buttons, moveYaw);
            if (visible)
            {
                b.viewSet = false; // going back while it shoots: the game's AI keeps its gun on the enemy
                return true;
            }
            // somebody it knows of: its gun towards him wherever it walks; else its eyes on the way
            bool face = since < 4.0f || (fresh < 8.0f && danger < 1500.0f);
            float to = since < 4.0f ? YawOf(b.enemyAt - me) : YawOf(threats[0] - me);
            FyLook(b, face ? to : moveYaw, 300.0f, dt, viewYaw, setView, fwd, side);
            return true;
        }
        b.arrived = true;
        float hold = (b.anchor ? 1.8f + Rnd() * 2.2f : 0.4f + Rnd() * 1.2f) * patience;
        if (push)
            hold *= push > 0 ? 0.6f : 1.3f;
        if (b.back)
            hold = max(hold, b.clip <= 0 ? 2.5f : 1.2f);
        b.holdUntil = now + hold;
        b.peekAt = now + 0.5f + Rnd() * 0.8f;
        b.crouch = rand() % 100 < 40;
        b.back = false;
    }
    // at its post: behind the corner, out of it for a look now and then
    if (b.hasPeek && (now >= b.peekAt || b.peekAt - now > 12.0f))
    {
        b.peeking = !b.peeking;
        b.peekAt = now + (b.peeking ? 0.9f + Rnd() * 1.0f : 1.0f + Rnd() * 1.5f);
    }
    if (b.hasPeek)
        FyStep(st, me, b.peeking ? b.peek : b.post, now, 110.0f, viewYaw, fwd, side);
    else
        FyStand(st, me, now, fwd, side);
    if (b.crouch && !b.peeking)
        buttons |= IN_DUCK;
    if (now >= b.sweepAt || b.sweepAt - now > 5.0f)
    {
        b.sweepAt = now + 0.9f + Rnd() * 1.4f;
        b.sweep = (Rnd() - 0.5f) * 50.0f;
    }
    FyLook(b, (fresh < 6.0f ? YawOf(threats[0] - me) : b.watchYaw) + b.sweep, 140.0f, dt, viewYaw, setView, fwd, side);
    return true;
}

// Teammates in its way. They are solid, and the shared walking jumps and turns back when it gets nowhere, which in a narrow
// way only made a heap. Here it goes round the one ahead (both on the same side), follows one that goes its way, and where
// there is no room for two, the one going the "lower" way (the same for everybody, so that two lines don't mix) backs out.
// Somebody at his post in the way is sent on
static const float FY_MATE_LOOK = 78.0f, FY_MATE_WIDE = 37.0f;
static void FyMates(void* bot, BotState& st, float viewYaw, float& fwd, float& side, unsigned short& buttons)
{
    float now = Now(), speed = sqrtf(fwd * fwd + side * side);
    FyBot& b = g_fyBots[bot];
    V3 me = Origin(bot);
    auto go = [&](float yaw, float v) {
        float rel = AngleDiff(yaw, viewYaw) / RAD;
        fwd = cosf(rel) * v;
        side = -sinf(rel) * v;
        b.wantYaw = yaw;
        b.wantAt = now;
        buttons &= ~(IN_JUMP | IN_DUCK);
        st.lastPos = st.navAnchor = me; // (it isn't the mesh's fault)
        st.lastProgress = st.navAnchorAt = now;
    };
    bool ground = (F<int>(Vars(bot), EV_FLAGS) & 0x200) != 0;
    if (now < b.giveUntil && b.giveUntil - now < 3.0f)
    {
        float safe;
        if (ZConSafeYaw(bot, me, WalkYaw(bot, me, b.giveYaw, 40.0f), ZCON_FREE_DROP, safe))
            go(safe, 230.0f);
        return;
    }
    if (speed < 30.0f || !ground)
        return;
    float move = AngleDiff(viewYaw + atan2f(-side, fwd) * RAD, 0.0f);
    V3 dir = YawDir(move);
    b.wantYaw = move;
    b.wantAt = now;
    int team = TeamOf(bot);
    void* mate = nullptr;
    float along = FY_MATE_LOOK, lat = 0;
    ForEntitiesNear(me, 110.0f, [&](void* e) {
        if (e == bot || !(F<int>(Vars(e), EV_FLAGS) & FL_CLIENT) || !Alive(e) || TeamOf(e) != team)
            return;
        V3 o = Origin(e) - me;
        float a = o.x * dir.x + o.y * dir.y, l = dir.x * o.y - dir.y * o.x;
        if (fabsf(o.z) < 70.0f && a > 4.0f && a < along && fabsf(l) < FY_MATE_WIDE)
            mate = e, along = a, lat = l;
    });
    if (!mate)
        return;
    if (now - b.jamSeen > 0.6f || now < b.jamSeen || Len2D(me - b.jamPos) > 40.0f)
        b.jamPos = me, b.jamAt = now;
    b.jamSeen = now;
    float jam = now - b.jamAt;
    if (along < 60.0f)
        buttons &= ~(IN_JUMP | IN_DUCK);
    auto it = g_fyBots.find(mate);
    FyBot* o = it != g_fyBots.end() && now - it->second.lastAt < 0.5f && now >= it->second.lastAt ? &it->second : nullptr;
    V3 vel = Vec((float*)(Vars(mate) + EV_VELOCITY));
    bool walks = o ? now - o->wantAt < 0.3f : Len2D(vel) > 40.0f;
    float his = o ? o->wantYaw : YawOf(vel), apart = walks ? fabsf(AngleDiff(his, move)) : 0.0f;
    if (walks && apart < 60.0f)
    {
        // the same way: behind him
        if (along < 52.0f)
            go(move, min(speed, max(Len2D(vel), 70.0f)));
        return;
    }
    // round him: on the side he leaves free, by the right when it's the middle (so does he, if he comes this way)
    float first = lat < -10.0f ? 1.0f : -1.0f;
    if (jam < 1.2f)
        for (float s : { first, -first })
        {
            V3 past = Origin(mate) + V3{ -dir.y, dir.x, 0 } * (s * 44.0f);
            float yaw = YawOf(past - me), safe;
            if (along < 40.0f)
                yaw = move + s * 80.0f; // (against him already: to the side first)
            if (BodyStep(bot, me, yaw, 40.0f) && ZConSafeYaw(bot, me, yaw, ZCON_FREE_DROP, safe) && fabsf(AngleDiff(safe, yaw)) < 25.0f)
            {
                go(safe, speed);
                return;
            }
        }
    if (!walks)
    {
        if (o && jam > 0.5f && !o->fighting)
            o->holdUntil = o->pickAt = 0, o->arrived = o->hasPost; // at his post, in the way: on to his next one
        if (jam < 1.6f)
        {
            go(move, 60.0f);
            return;
        }
    }
    else if (dir.x + dir.y * 0.37f >= cosf(his / RAD) + sinf(his / RAD) * 0.37f && jam < 2.5f)
    {
        go(move, speed); // the other one backs out
        return;
    }
    // out of the way: to a side with room for a body, else back
    float best = -1.0f;
    for (float t : { 90.0f, -90.0f, 135.0f, -135.0f, 180.0f })
    {
        float room = BodyRoom(bot, me, move + t, 130.0f) + (t == 180.0f ? 25.0f : 0.0f);
        ForEntitiesNear(me, 100.0f, [&](void* e) {
            if (e != bot && (F<int>(Vars(e), EV_FLAGS) & FL_CLIENT) && Alive(e) && fabsf(AngleDiff(YawOf(Origin(e) - me), move + t)) < 35.0f)
                room -= 70.0f;
        });
        if (room > best)
            best = room, b.giveYaw = AngleDiff(move + t, 0.0f);
    }
    b.giveUntil = now + 0.6f + Rnd() * 0.5f;
    b.jamAt = now;
    st.nextRepath = 0;
    st.navBackUntil = 0;
    static int reports = 0, level = -1;
    if (level != g_nav.level)
        level = g_nav.level, reports = 0;
    if (reports++ < 40)
        Log("Fight Yard: bot '%s' makes way for '%s' at (%.0f %.0f %.0f), %.1f s held up", String(F<int>(Vars(bot), EV_NETNAME)),
            String(F<int>(Vars(mate), EV_NETNAME)), me.x, me.y, me.z, jam);
    if (++b.gives % 2 == 0)
    {
        b.hasPost = false; // twice: somewhere else then
        b.viaState = 0;
        b.pickAt = b.giveUntil;
    }
}

static bool FyMove(void* bot, BotState& st, float& viewYaw, bool& setView, float& fwd, float& side, unsigned short& buttons)
{
    FyNewMap();
    if (!FyPlay(bot, st, viewYaw, setView, fwd, side, buttons))
        return false;
    FyMates(bot, st, viewYaw, fwd, side, buttons);
    return true;
}

// a Knife match: up from cover to cover with the team, and at whoever comes near enough. The whole command is botassist's
static bool FyKnifeMatch(void* bot, BotState& st, GgBot& b, V3 me, V3 eye, float now, float& yaw, float& pitch, float& fwd, float& side,
                         unsigned short& buttons)
{
    GdmBot& z = g_gdmBots[bot];
    int team = z.team;
    if (team != 1 && team != 2)
        return false;
    FyBot& f = g_fyBots[bot];
    if (f.round != g_fyRound || now - f.lastAt > 1.5f || now < f.lastAt)
    {
        f = FyBot();
        f.round = g_fyRound;
        f.anchor = rand() % 100 < 15;
        f.calm = 0.75f + Rnd() * 0.6f;
        if (now - g_fyRoundAt < 1.0f)
            g_fyIntel[team].clear();
    }
    f.lastAt = now;
    FySee(bot, f, me, eye, team, now);
    void* enemy = now - f.enemySeenAt < 1.5f && f.enemy && Alive(f.enemy) ? f.enemy : nullptr;
    bool seen = enemy && now - f.enemySeenAt < 0.35f;
    float d = enemy ? Len(Origin(enemy) - me) : 1e9f, fresh;
    if (seen && !f.fighting)
        g_fyStats.fights++;
    f.fighting = enemy != nullptr;
    if (enemy && d < (f.anchor ? 420.0f : 600.0f))
    {
        f.hasPost = false;
        GgKnifeRun(bot, st, b, me, now, Origin(enemy), enemy, seen, yaw, pitch, fwd, side, buttons);
        return true;
    }
    std::vector<V3> threats = FyThreats(team, me, now, fresh);
    bool hunt = FyPatience(team, now) <= 0.05f, run = hunt || Len(threats[0] - me) > 1100.0f; // (as with a gun, FyPlay)
    if (f.hasPost && f.direct && now >= f.pickAt && ((!hunt && Len(threats[0] - me) < 1000.0f) || (Len2D(f.post - me) < 120.0f && fabsf(f.post.z - me.z) < 60.0f)))
        f.hasPost = false;
    if ((!f.hasPost || (f.arrived ? now >= f.holdUntil : now >= f.postUntil)) && now >= f.pickAt)
    {
        f.pickAt = now + 0.5f;
        if (!FyAdvance(bot, f, me, team, now, FyGoal(f, team, me, now, threats, fresh), run ? 700.0f : 450.0f + Rnd() * 250.0f, run))
        {
            if (f.viaState == 1)
                f.viaState = 2;
            if (!FyPickPost(bot, f, me, team, now, me, 900.0f))
                f.hasPost = false;
        }
    }
    if (f.hasPost && (Len2D(f.post - me) >= 26.0f || fabsf(f.post.z - me.z) >= 40.0f))
    {
        f.arrived = false;
        GgKnifeRun(bot, st, b, me, now, f.post, enemy, seen, yaw, pitch, fwd, side, buttons);
        return true;
    }
    if (f.hasPost && !f.arrived)
    {
        f.arrived = true;
        f.holdUntil = now + (f.anchor ? 1.5f + Rnd() * 1.5f : 0.3f + Rnd() * 1.0f) * FyPatience(team, now) * f.calm;
    }
    // at its post, its eyes on where they come from
    float dt = GgFrame(b, now);
    buttons &= ~(IN_ATTACK | IN_JUMP | IN_DUCK);
    GgDraw(bot, b, "weapon_knife", now);
    if (!b.viewSet)
        b.viewYaw = yaw, b.viewSet = true;
    b.viewYaw = Approach(b.viewYaw, YawOf(threats[0] - me), 200.0f * dt);
    yaw = AngleDiff(b.viewYaw, 0.0f);
    pitch = 0;
    FyStand(st, me, now, fwd, side);
    b.driveAt = now;
    return true;
}

// no gun yet (or no round left): to one on the floor, or at an enemy near enough. false: it has a gun (FyMove)
static bool DriveFightYard(void* bot, BotState& st, float& yaw, float& pitch, float& fwd, float& side, unsigned short& buttons)
{
    FyNewMap();
    float now = Now();
    GgBot* bp = nullptr;
    if (!GgBegin(bot, st, bp, now))
        return false;
    GgBot& b = *bp;
    V3 me = Origin(bot), eye = Eye(bot);
    const char* name = String(F<int>(Vars(bot), EV_NETNAME));
    int slot = GgGun(bot);
    if (slot != b.gunSlot)
    {
        static int reports = 0;
        if (slot && reports++ < 80)
            Log("Fight Yard: bot '%s' has %s %.1f s after the start of its round", name, SlotClass(bot, slot).c_str(), now - b.bornAt);
        b.gunSlot = slot;
    }
    if (slot)
    {
        b.box = nullptr;
        b.viewSet = false;
        GgDraw(bot, b, SlotClass(bot, slot).c_str(), now);
        return false;
    }
    if (FyKnives())
    {
        if (!FyKnifeMatch(bot, st, b, me, eye, now, yaw, pitch, fwd, side, buttons))
            return false;
        FyMates(bot, st, yaw, fwd, side, buttons);
        return true;
    }
    if (g_fyTableGuns <= 0 && now - g_fyRoundAt < 1.5f)
        return false; // its gun is about to be at its feet
    GdmBot& z = g_gdmBots[bot];
    if (now >= z.retargetAt || !z.target || z.retargetAt - now > 5.0f)
    {
        z.retargetAt = now + 0.5f;
        GdmPickTarget(bot, z, me, eye, z.team);
    }
    if (z.target && (!(F<int>(Vars(z.target), EV_FLAGS) & FL_CLIENT) || !Alive(z.target)))
        z.target = nullptr;
    float d = z.target ? Len(Origin(z.target) - me) : 1e9f;
    bool seen = z.target && CanSee(bot, eye, z.target);
    GgPickBox(bot, b, me, now, 2500.0f, 1, [](void*, int) { return true; });
    GgBoxRefused(b, me, now);
    if (b.box && Len2D(Origin(b.box) - me) < 90.0f && !SlotClass(bot, GgPistol(b.boxId) ? 2 : 1).empty())
        FreeSlot(bot, GgPistol(b.boxId) ? 2 : 1); // an empty gun there: the box only goes to a free slot
    // an enemy at arm's length first, then the gun; with no gun left, it waits behind cover for somebody to come near
    bool knife = seen && d < (b.box ? 130.0f : 350.0f), wait = !b.box && !knife;
    FyBot& f = g_fyBots[bot];
    if (f.round != g_fyRound)
    {
        f = FyBot();
        f.round = g_fyRound;
    }
    f.lastAt = now;
    if (wait && (z.team == 1 || z.team == 2) && (!f.hasPost || now >= f.holdUntil || f.holdUntil - now > 30.0f) && now >= f.pickAt)
    {
        f.pickAt = now + 1.0f;
        f.holdUntil = now + 14.0f;
        FyPickPost(bot, f, me, z.team, now, me, 900.0f);
    }
    if (wait && !f.hasPost && !z.target)
        return false;
    V3 goal = knife ? Origin(z.target) : b.box ? Origin(b.box) + V3{ 0, 0, 36 } : f.hasPost ? f.post : Origin(z.target);
    if (now >= b.reportAt)
    {
        b.reportAt = now + 10.0f;
        static int reports = 0;
        if (reports++ < 60)
            Log("Fight Yard: bot '%s' (team %d) %s at %.0f u", name, z.team,
                knife ? "goes at an enemy with the knife" : b.box ? "goes for a gun" : "waits with its knife behind cover", Len(goal - me));
    }
    bool ok = GgKnifeRun(bot, st, b, me, now, goal, z.target, seen, yaw, pitch, fwd, side, buttons);
    if (wait && f.hasPost && Len2D(goal - me) < 24.0f)
    {
        FyStand(st, me, now, fwd, side);
        buttons |= IN_DUCK;
    }
    if (ok)
        FyMates(bot, st, yaw, fwd, side, buttons);
    return ok;
}
