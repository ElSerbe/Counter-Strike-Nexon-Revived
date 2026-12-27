// botassist: Battle Rush (mode 25; rules CSOGameRulesBattleRush, vtable 0x1195efcc, made by the rules factory's case 0x19
// -> 0x1141ec90). Included by botassist.cpp after the other mode files (one translation unit).
//
// The mode (mp.dll, 2026-12-10): CT escort the transport (br_transport, CBR_Transport: brboss.mdl, 240x240x90) along br_spot
// points; it moves while a CT stands within EscortRadius of it (0x11423930). Barricades block it on the way: a br_c4zone
// turns active (+0x15a) when the transport reaches it, and stops it (+0xe2 = 0) until a CT plants C4 there (every CT spawns
// with weapon_c4, 0x114204a0) and the bomb goes off (C4ZoneUse: +0x15b, the br_breakable dies, the transport goes on).
// The last spot (20) is the CT's win. TR dismantle the restraint devices: two br_shackle on the transport (+0xd0 left/right);
// a TR holds Use on one (ShackleUse 0x11422830, team != CT) for its countdown (ShackleThink: on the ground, a Use at least
// every 0.3 s), and it comes off (+0xd1).
// The rules' own bots: every bot gets a br_bot_* model and the rules' weapons (0x11420670, 0x114204a0), now and then a super
// bot (+0x2c9/+0x2ca, m32brbot). The bot manager fills each side up to half the room (0x113090d0).
//
// What botassist changes (first tests 2026-12-10):
//   - Team check (slot 0xf0, 0x1141f260) counted only people: a side without people lost at once, the match ended and the
//     bots left with it. BR_TEAM_CHECK_SKIP_BOTS: everyone counts.
//   - The game's bots only fill: the escort count, the C4 zones, the bots' models and weapons all skip bots (IsBot, player
//     vfunc 0x21c), so a bot never moved the transport or planted. The room's AI players play as people: those IsBot calls
//     go to BrIsBot, which says "no" for them. The fillers stay the game's bots.
//   - Fillers: the room's AI players first, then up to BR_FILLERS per side (BrAddFiller, from RoomBotQuota), medium skill,
//     the free battle pass's weapons ("Standard Issue", Warbonds.json ID 12) and the classic ones. Super bots keep the
//     rules' weapons (BrOwnWeapons).
//   - DriveBattleRush: the room's AI players do the objectives when no enemy is in sight (the game's AI fights).
static const DWORD BR_TEAM_CHECK_SKIP_BOTS = 0x1141f2da;
// IsBot calls (call dword ptr [eax+0x21c], ff 90 1c 02 00 00; ecx = the player): C4 zone touch, the bots' models and their
// spawn weapons. The escort loop loads it first (mov eax, [eax+0x21c] / call eax).
static const DWORD BR_ISBOT_CALLS[] = { 0x1141f0c5, 0x114206b6, 0x11420518 };
static const DWORD BR_ISBOT_ESCORT = 0x11423b73;
static const DWORD MP_BR_ESCORT_RADIUS = 0x121ccb58; // float* (meters): the escort distance, squared x 1550 in the check
static const int BR_FILLERS = 3, BR_FILLER_SKILL = 3, BR_SUPERBOT_CLASSES[] = { 0x37, 0x39 };
static const int PLAYER_CLASS = 0xcd4, PLAYER_HAS_C4 = 0xde1, PLAYER_SIGNALS = 0xe84;
static const int BR_TRANSPORT_MOVING = 0xe2, BR_ZONE_ACTIVE = 0x15a, BR_ZONE_BOMBED = 0x15b;
static const int BR_SHACKLE_DONE = 0xd1, BR_SHACKLE_BUSY = 0xd2;
static const unsigned short BR_IN_USE = 0x20;
static const float BR_LOOK = 0.25f, BR_SIGHT = 1800.0f, BR_WORLD_EVERY = 0.3f;
static const float BR_REACH = 58.0f;         // to the restraint device's / the bomb's centre to hold Use (the game's use search: 64
                                             // from the player's origin to the entity's centre, not its box)
static const float BR_THREAT = 380.0f;       // an enemy this close that no team mate is shooting at: stop working and fight
static const float BR_PLANT_MAX = 9.0f;      // a plant (3 s in the game) that hasn't happened by then starts over
static const float BR_DEFUSE_MAX = 16.0f;    // the bomb's defuse (10 s without a kit)
static const float BR_SHACKLE_HOLD = 16.0f;  // Use held this long once a restraint device starts (15 s in the game)
static const float BR_SHACKLE_START = 2.5f; // in reach, holding Use, not started by then: another side of it
static const float BR_TURRET_NEAR = 1100.0f; // a turret this close to the transport is worth taking
static const float BR_TURRET_IDLE = 12.0f;   // on a turret with nobody in sight this long: off it
static const int MP_SELECTITEM_ADDR = 0x114cb440, PLAYER_MOUNT = 0x2fa0, MOUNT_USER = 0xd0;
static const DWORD MP_BR_FILL = 0x113090d0, MP_BOT_ADD = 0x11306ae0; // the bot manager's fill per side; bot_add(team 0 T / 1 CT, 0)
static const int PLAYER_SIGNAL_STATE = 0xe88; // m_signals: +0xe84 raised this frame (the zone's touch), +0xe88 the state

// the free battle pass (Standard Issue) and the classic guns; Battle Rush's fillers draw from these
static const int BR_FILLER_PRIMARIES[] = { 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24,
                                           36, 37, 38, 33, 34, 307, 35, 39, 322, 343, 447, 356, 563, 880, 32, 344, 431,
                                           384, 304, 157, 202, 148, 357, 443, 444, 372, 733, 271, 868, 400, 813, 721, 722,
                                           846, 509, 187, 873, 715, 169, 714, 723, 337, 382, 608, 770, 385, 448, 197, 449,
                                           781, 493 };
static const int BR_FILLER_PISTOLS[] = { 1, 2, 3, 4, 5, 6, 149, 469, 716, 724, 768, 824 };
static const char* BR_FILLER_NAMES[3][BR_FILLERS] = { {}, { "Raider", "Saboteur", "Breaker" }, { "Escort", "Convoy", "Outrider" } };

static bool BrRoomPlayer(void* edict);
static void HitchNote(const char* what); // botassist.cpp: what may have cost a frame

// thiscall, no stack arguments: ecx = the player
static int __fastcall BrIsBot(void* player, void*)
{
    typedef int(__thiscall * IsBotFn)(void*);
    int bot = ((IsBotFn)(*(void***)player)[0x21c / 4])(player);
    if (!bot)
        return 0;
    __try
    {
        unsigned char* pev = *(unsigned char**)((unsigned char*)player + 8);
        if (pev && BrRoomPlayer(pev - g_edictToVars))
            return 0;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
    return bot;
}

typedef void(__thiscall* BrSelectItemFn)(void* player, const char* name);
static BrSelectItemFn g_brSelectItem;
static bool BrKeepsWeapon(void* player, const char* name);
static void __fastcall BrSelectItem(void* player, void*, const char* name)
{
    if (BrKeepsWeapon(player, name))
        return;
    g_brSelectItem(player, name);
}

// The bot manager's fill (0x113090d0) tops each side up to the room's max players / 2 and kicks the bots past it: with a
// full room the 3 fillers a side took 3 room AI players' places. In Battle Rush the fillers come on top of the room:
// each side gets its BR_FILLERS once the room's AI players are in, and nobody is kicked.
// (the room's AI players are asked for first, the fillers after them in the same call: RoomBotOf binds by order)
typedef void(__cdecl* BrFillFn)();
static BrFillFn g_brFill;
// how many of them on each side: the match has 32 places, and those of the room's players come first
static int BrFillers()
{
    int most = *(int*)((DWORD)*g_pGlobals + GV_MAXCLIENTS), room = g_roomPlaces;
    if (most < 1 || most > 32 || room < 1)
        return BR_FILLERS;
    return (std::max)(0, (std::min)(BR_FILLERS, (most - room) / 2));
}

static void BrCountBots(int t, int& room, int& fillers)
{
    room = fillers = 0;
    EnterCriticalSection(&g_matchLock);
    for (auto& m : g_matchBots)
        if (!m.fakePlayer && !m.gone && (m.team == 1 ? 1 : 2) == t)
            (m.filler ? fillers : room)++;
    LeaveCriticalSection(&g_matchLock);
}
static void __cdecl BrFill()
{
    if (GameMode() != MODE_BR)
    {
        g_brFill();
        return;
    }
    static float lastAsk = -100;
    float now = Now();
    if (now - lastAsk < 1.0f && now >= lastAsk)
        return;
    lastAsk = now;
    // the room's list is fetched on the first bot asked for (RoomBotQuota): here, before any is
    LoadNav();
    UpdateMatchBots();
    static int reports = 0, reportLevel = -1;
    if (!g_matchKnown)
    {
        if (reportLevel != g_nav.level && reports++ < 10)
            reportLevel = g_nav.level, Log("Battle Rush: no room AI player list yet: no bots asked for");
        return;
    }
    auto add = (void(__cdecl*)(int, int))(MP_BOT_ADD + g_mpDelta);
    for (int t = 1; t <= 2; t++)
    {
        int room, fillers;
        BrCountBots(t, room, fillers);
        int extra = BrFillers();
        if (g_matchAdded[t] < room + extra && reports++ < 30)
            Log("Battle Rush: side %s has %d of %d room AI players and %d of %d fillers: asking for the rest", t == 1 ? "T" : "CT",
                g_matchAdded[t] - fillers, room, fillers, extra);
        for (int n = g_matchAdded[t] - fillers; n < room; n++)
            add(t == 1 ? 0 : 1, 0);
        BrCountBots(t, room, fillers);
        if (g_matchAdded[t] - fillers >= room)
            for (int n = fillers; n < extra; n++)
                add(t == 1 ? 0 : 1, 0);
    }
}

#include "battle_rush_places.inl" // where a player comes in when the map's points are taken

static void BrInstall(DWORD delta)
{
    int done = 0;
    auto patch = [](unsigned char* p, const unsigned char* bytes, int n) {
        DWORD old;
        VirtualProtect(p, n, PAGE_EXECUTE_READWRITE, &old);
        memcpy(p, bytes, n);
        VirtualProtect(p, n, old, &old);
        FlushInstructionCache(GetCurrentProcess(), p, n);
    };
    // the team check counts bots
    unsigned char* jnz = (unsigned char*)(BR_TEAM_CHECK_SKIP_BOTS + delta);
    if (Readable(jnz, 2) && jnz[0] == 0x75 && jnz[1] == 0x19)
    {
        const unsigned char nops[2] = { 0x90, 0x90 };
        patch(jnz, nops, 2);
        done++;
    }
    // IsBot -> BrIsBot
    static const unsigned char CALL_ISBOT[6] = { 0xff, 0x90, 0x1c, 0x02, 0x00, 0x00 };
    for (DWORD at : BR_ISBOT_CALLS)
    {
        unsigned char* p = (unsigned char*)(at + delta);
        if (!Readable(p, 6) || memcmp(p, CALL_ISBOT, 6))
            continue;
        unsigned char code[6] = { 0xe8, 0, 0, 0, 0, 0x90 };
        *(int*)(code + 1) = (int)((DWORD)&BrIsBot - (DWORD)(p + 5));
        patch(p, code, 6);
        done++;
    }
    static const unsigned char LOAD_ISBOT[6] = { 0x8b, 0x80, 0x1c, 0x02, 0x00, 0x00 };
    unsigned char* esc = (unsigned char*)(BR_ISBOT_ESCORT + delta);
    if (Readable(esc, 8) && !memcmp(esc, LOAD_ISBOT, 6) && esc[6] == 0xff && esc[7] == 0xd0)
    {
        unsigned char code[6] = { 0xb8, 0, 0, 0, 0, 0x90 }; // mov eax, BrIsBot
        *(DWORD*)(code + 1) = (DWORD)&BrIsBot;
        patch(esc, code, 6);
        done++;
    }
    // CBasePlayer::SelectItem (0x114cb440, the bots' weapon changes): a bot planting keeps the C4 (BrSelectItem)
    unsigned char* sel = (unsigned char*)(MP_SELECTITEM_ADDR + delta);
    static const unsigned char SEL_START[6] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x08 };
    if (Readable(sel, 6) && !memcmp(sel, SEL_START, 6))
    {
        g_brSelectItem = (BrSelectItemFn)DetourCdecl(sel, 6, (void*)&BrSelectItem);
        done += g_brSelectItem != nullptr;
    }
    unsigned char* fill = (unsigned char*)(MP_BR_FILL + delta);
    static const unsigned char FILL_START[5] = { 0x55, 0x8b, 0xec, 0x6a, 0xff };
    if (Readable(fill, 5) && !memcmp(fill, FILL_START, 5))
    {
        g_brFill = (BrFillFn)DetourCdecl(fill, 5, (void*)&BrFill);
        done += g_brFill != nullptr;
    }
    done += BrInstallPlaces(delta);
    Log("Battle Rush: %d of 8 patches in (everyone counts in the team check; the room's AI players escort, plant and "
        "dismantle like people, the fillers stay the game's bots)",
        done);
}

// the room's AI players (not Battle Rush's fillers): bound to their entry now if they weren't yet
static bool BrRoomPlayer(void* edict)
{
    if (GameMode() != MODE_BR || !edict)
        return false;
    BotState* st = FindBotState(edict);
    if (!st)
        st = &StateFor(edict);
    MatchBot* m = RoomBotOf(edict, *st);
    return m && !m->filler;
}

// RoomBotQuota: the game wants one more bot on side t (1 T, 2 CT) than the room has; a filler if the side has fewer than 3
static bool BrAddFiller(int t)
{
    if (GameMode() != MODE_BR || (t != 1 && t != 2))
        return false;
    EnterCriticalSection(&g_matchLock);
    int have = 0;
    for (auto& m : g_matchBots)
        if (m.filler && m.team == t)
            have++;
    int most = BrFillers();
    bool add = have < most;
    if (add)
    {
        MatchBot m;
        m.name = BR_FILLER_NAMES[t][have];
        m.team = t;
        m.skill = BR_FILLER_SKILL;
        m.filler = true;
        m.allowPrimary.assign(std::begin(BR_FILLER_PRIMARIES), std::end(BR_FILLER_PRIMARIES));
        m.allowSecondary.assign(std::begin(BR_FILLER_PISTOLS), std::end(BR_FILLER_PISTOLS));
        m.melee = 161; // the default knife
        g_matchBots.push_back(m);
    }
    LeaveCriticalSection(&g_matchLock);
    if (add)
        Log("Battle Rush: filler bot '%s' for %s (%d of %d): skill %d, the free battle pass's weapons", BR_FILLER_NAMES[t][have],
            t == 1 ? "T" : "CT", have + 1, most, BR_FILLER_SKILL);
    return add;
}

// a super bot keeps the rules' weapon (m32brbot): botassist buys nothing for it
static bool BrOwnWeapons(void* bot)
{
    if (GameMode() != MODE_BR)
        return false;
    unsigned char* p = (unsigned char*)PrivateOf(bot);
    if (!p || !Readable(p + PLAYER_CLASS, 4))
        return false;
    int cls = *(int*)(p + PLAYER_CLASS);
    for (int c : BR_SUPERBOT_CLASSES)
        if (cls == c)
            return true;
    return false;
}

static float BrEscortRadius()
{
    static float logged = -1;
    float r = 0;
    __try
    {
        float* m = *(float**)(MP_BR_ESCORT_RADIUS + g_mpDelta);
        if (m)
            r = *m * sqrtf(1550.0f);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
    if (r < 60.0f || r > 2000.0f)
        r = 200.0f;
    if (r != logged)
    {
        logged = r;
        Log("Battle Rush: escort radius %.0f units", r);
    }
    return r;
}

// ---- the objectives, looked up once every BR_WORLD_EVERY for all the bots (a full entity scan is thousands of entities
// on br_urban: once per bot and frame was the frame drops)
struct BrShackle
{
    void* e;
    V3 lo, hi;
    bool busy;
};
struct BrTurret
{
    void* e;
    V3 at;
    bool taken;
};
struct BrWorld
{
    float at = -100;
    int level = -1;
    void* truck = nullptr;
    V3 truckAt{};
    bool truckMoving = true;
    void* zone = nullptr; // the barricade in the way (active C4 zone not blown yet)
    V3 zoneAt{};
    void* bomb = nullptr; // a C4 ticking
    V3 bombAt{};
    std::vector<BrShackle> shackles; // still on the transport
    std::vector<BrTurret> turrets;
};
static BrWorld g_br;

static void BrLook(float now)
{
    if (g_br.level == g_nav.level && now - g_br.at < BR_WORLD_EVERY && now >= g_br.at)
        return;
    g_br = BrWorld();
    g_br.at = now;
    g_br.level = g_nav.level;
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        const char* cls = ClassName(e);
        if (cls[0] == 'b' && cls[1] == 'r' && cls[2] == '_')
        {
            unsigned char* q = (unsigned char*)PrivateOf(e);
            if (!strcmp(cls, "br_transport"))
            {
                g_br.truck = e;
                g_br.truckAt = Origin(e);
                g_br.truckMoving = !(q && Readable(q, 0xe4)) || q[BR_TRANSPORT_MOVING];
            }
            else if (!strcmp(cls, "br_c4zone") && q && Readable(q, 0x160) && q[BR_ZONE_ACTIVE] && !q[BR_ZONE_BOMBED])
            {
                g_br.zone = e;
                g_br.zoneAt = Center(e);
            }
            else if (!strcmp(cls, "br_shackle") && q && Readable(q, 0xe0) && !q[BR_SHACKLE_DONE])
            {
                unsigned char* v = Vars(e);
                g_br.shackles.push_back({ e, Vec((float*)(v + EV_ABSMIN)), Vec((float*)(v + EV_ABSMAX)), q[BR_SHACKLE_BUSY] != 0 });
            }
        }
        else if (!strcmp(cls, "grenade"))
        {
            const char* model = String(F<int>(Vars(e), 0xc8)); // pev->model
            if (model && strstr(model, "c4"))
            {
                g_br.bomb = e;
                g_br.bombAt = Origin(e);
            }
        }
        else if (!strcmp(cls, "mount_weapon"))
        {
            unsigned char* q = (unsigned char*)PrivateOf(e);
            bool taken = q && Readable(q, 0xd4) && *(void**)(q + MOUNT_USER) != nullptr;
            g_br.turrets.push_back({ e, Origin(e), taken });
        }
    });
}

enum BrJob
{
    BR_NONE,
    BR_ESCORT,  // CT: around the transport
    BR_PLANT,   // CT: C4 at the barricade
    BR_GUARD,   // around the bomb (CT: keep the TR off it; TR: cover the one defusing)
    BR_DEFUSE,  // TR: the bomb
    BR_SHACKLE, // TR: a restraint device
    BR_TURRET,  // either: a turret
};
static const char* BR_JOB_NAMES[] = { "nothing", "escort", "plant", "guard the bomb", "defuse", "restraint device", "turret" };

struct BrBot
{
    float lookAt = 0, seenAt = -100, aliveAt = 0;
    BrJob job = BR_NONE;
    void* target = nullptr;   // the restraint device / turret
    float jobSince = 0, workSince = 0, nextUse = 0, turretCheck = 0, turretAfter = 0;
    float angle = 0;
    bool angleSet = false, working = false;
    int sideTries = 0;
    float zoneSeenAt = 0, outSince = 0, reachSince = 0, bestDist = 1e9f, bestAt = 0, threatAt = 0, useOff = 0;
    float relocUntil = 0, heldSince = 0; // heldSince: dismantling since
    V3 stand{};                          // where to stand by the restraint device
    bool standSet = false;
    float standNext = 0;
    std::vector<V3> badSpots;            // spots by it where Use didn't start / the body didn't get
    bool threat = false, diagLogged = false;
};
static std::map<void*, BrBot> g_brBots;

// SelectItem: a bot planting keeps the C4 in hand; one on a turret keeps the turret
static bool BrKeepsWeapon(void* player, const char* name)
{
    if (GameMode() != MODE_BR || !name)
        return false;
    __try
    {
        unsigned char* pev = *(unsigned char**)((unsigned char*)player + 8);
        if (!pev)
            return false;
        auto it = g_brBots.find(pev - g_edictToVars);
        if (it == g_brBots.end() || !it->second.working)
            return false;
        if (it->second.job == BR_PLANT)
            return strcmp(name, "weapon_c4") != 0;
        if (it->second.job == BR_TURRET)
            return strcmp(name, "weapon_mountgun") != 0;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
    return false;
}

// an enemy in sight (the game's AI fights it); out: the nearest one seen
static bool BrEnemySeen(void* bot, BrBot& b, int team, float now, void** nearest = nullptr)
{
    if (!nearest && now < b.lookAt)
        return now - b.seenAt < BR_LOOK * 2;
    b.lookAt = now + BR_LOOK;
    V3 eye = Eye(bot), me = Origin(bot);
    float best = 1e9f;
    void* found = nullptr;
    auto entOf = (EntityOfIndexFn)((void**)(MP_ENGFUNCS + g_mpDelta))[ENG_PENTITYOFENTINDEX];
    int maxClients = *(int*)((DWORD)*g_pGlobals + GV_MAXCLIENTS);
    for (int i = 1; i <= maxClients && i < 65 && entOf; i++)
    {
        void* e = entOf(i);
        if (!e || e == bot || !(F<int>(Vars(e), EV_FLAGS) & FL_CLIENT) || !Alive(e))
            continue;
        int t = TeamOf(e);
        if ((t != 1 && t != 2) || t == team)
            continue;
        float d = Len(Origin(e) - me);
        if (d < BR_SIGHT && d < best && CanSee(bot, eye, e))
        {
            best = d;
            found = e;
        }
    }
    if (found)
        b.seenAt = now;
    if (nearest)
        *nearest = found;
    return found != nullptr;
}

static bool BrWalkTo(void* bot, BotState& st, GdmBot& z, V3 me, V3 goal, float now, float& yaw, float& pitch, float& fwd,
                     float& side, unsigned short& buttons)
{
    V3 wp;
    if (!NextWaypoint(bot, st, me, goal, 24.0f, wp))
        wp = goal;
    float wayYaw = YawOf(wp - me), maxDrop = ZCON_FREE_DROP;
    if (me.z - 36.0f - wp.z + 32.0f > maxDrop)
        maxDrop = min(me.z - 36.0f - wp.z + 32.0f, HURT_DROP_MAX);
    bool setView = false;
    float view = yaw;
    bool walked = GdmWalk(bot, st, z, me, now, wayYaw, wayYaw, maxDrop, view, setView, fwd, side, buttons);
    if (setView)
    {
        yaw = view;
        pitch = 0;
    }
    return walked;
}

// the point of a box nearest to p (2D), and where to stand for it: a little outside, on p's side
static V3 BrBoxStand(V3 lo, V3 hi, V3 p, V3 awayFrom, V3& nearest)
{
    nearest = V3{ max(lo.x, min(p.x, hi.x)), max(lo.y, min(p.y, hi.y)), (lo.z + hi.z) * 0.5f };
    V3 out = nearest - awayFrom;
    out.z = 0;
    float l = Len2D(out);
    out = l > 1.0f ? out * (1.0f / l) : V3{ 1, 0, 0 };
    return nearest + out * 20.0f;
}

// who of the room's AI players on that side has a job (other than escorting/guarding), for "one per job"
static void* BrWhoHas(BrJob job, void* target, void* except)
{
    for (auto& kv : g_brBots)
        if (kv.first != except && kv.second.job == job && kv.second.target == target && Now() - kv.second.aliveAt < 1.0f)
            return kv.first;
    return nullptr;
}

// the room AI player of this side nearest to a point that could take a job (alive, not busy working)
static bool BrNearestFor(void* bot, int team, V3 at)
{
    float mine = Len(Origin(bot) - at);
    for (auto& kv : g_brBots)
    {
        void* o = kv.first;
        if (o == bot || Now() - kv.second.aliveAt > 1.0f || kv.second.working || TeamOf(o) != team || !Alive(o))
            continue;
        if (Len(Origin(o) - at) + 1.0f < mine)
            return false;
    }
    return true;
}

static void BrSetJob(void* bot, BrBot& b, BrJob job, void* target, float now)
{
    if (b.job == job && b.target == target)
        return;
    static int reports = 0;
    if (job != BR_ESCORT && job != BR_GUARD && reports++ < 60)
        Log("Battle Rush: '%s' goes to %s", String(F<int>(Vars(bot), EV_NETNAME)), BR_JOB_NAMES[job]);
    b.job = job;
    b.target = target;
    b.jobSince = now;
    b.workSince = 0;
    b.working = false;
    b.sideTries = 0;
    b.standSet = false;
    b.standNext = 0;
    b.badSpots.clear();
}

static void BrPickJob(void* bot, BrBot& b, unsigned char* p, int team, float now)
{
    // a job being worked on is kept until done (BrWork ends it)
    if (b.working)
        return;
    if (team == 2)
    {
        if (g_br.zone && !g_br.truckMoving && !g_br.bomb && p[PLAYER_HAS_C4])
        {
            void* other = BrWhoHas(BR_PLANT, g_br.zone, bot);
            if ((!other || other == bot) && (b.job == BR_PLANT || BrNearestFor(bot, team, g_br.zoneAt)))
            {
                BrSetJob(bot, b, BR_PLANT, g_br.zone, now);
                return;
            }
        }
        if (g_br.bomb)
        {
            BrSetJob(bot, b, BR_GUARD, g_br.bomb, now);
            return;
        }
    }
    else
    {
        if (g_br.bomb)
        {
            void* other = BrWhoHas(BR_DEFUSE, g_br.bomb, bot);
            if (!other && (b.job == BR_DEFUSE || BrNearestFor(bot, team, g_br.bombAt)))
                BrSetJob(bot, b, BR_DEFUSE, g_br.bomb, now);
            else if (b.job != BR_DEFUSE)
                BrSetJob(bot, b, BR_GUARD, g_br.bomb, now);
            return;
        }
        // one per restraint device: the free one nearest to this bot
        if (b.job == BR_SHACKLE)
            for (auto& s : g_br.shackles)
                if (s.e == b.target)
                    return;
        float best = 1e9f;
        void* pick = nullptr;
        V3 me = Origin(bot);
        for (auto& s : g_br.shackles)
        {
            if (s.busy || BrWhoHas(BR_SHACKLE, s.e, bot))
                continue;
            float d = Len((s.lo + s.hi) * 0.5f - me);
            if (d < best)
                best = d, pick = s.e;
        }
        if (pick)
        {
            BrSetJob(bot, b, BR_SHACKLE, pick, now);
            return;
        }
    }
    // a free turret near the action, one per side at a time, for a few of them
    if (b.job == BR_TURRET)
        for (auto& t : g_br.turrets)
            if (t.e == b.target && !t.taken)
                return;
    if (now >= b.turretCheck && now >= b.turretAfter)
    {
        b.turretCheck = now + 6.0f + Rnd() * 6.0f; // a look every 6-12 s: about one in three goes when one's free
        bool go = rand() % 3 == 0;
        bool sideHas = false;
        for (auto& kv : g_brBots)
            if (kv.first != bot && kv.second.job == BR_TURRET && TeamOf(kv.first) == team && now - kv.second.aliveAt < 1.0f)
                sideHas = true;
        V3 me = Origin(bot);
        if (go && !sideHas)
            for (auto& t : g_br.turrets)
                if (!t.taken && !BrWhoHas(BR_TURRET, t.e, bot) && Len(t.at - g_br.truckAt) < BR_TURRET_NEAR && Len(t.at - me) < 900.0f)
                {
                    BrSetJob(bot, b, BR_TURRET, t.e, now);
                    return;
                }
    }
    if (b.job == BR_TURRET)
        return; // (walking to it, set above)
    BrSetJob(bot, b, BR_ESCORT, g_br.truck, now);
}

static void BrDone(void* bot, BrBot& b, const char* how)
{
    static int reports = 0;
    if (reports++ < 80)
        Log("Battle Rush: '%s' %s: %s", String(F<int>(Vars(bot), EV_NETNAME)), BR_JOB_NAMES[b.job], how);
    b.job = BR_NONE;
    b.target = nullptr;
    b.working = false;
    b.workSince = 0;
}

// the move keys that take the bot from me to goal while it looks along viewYaw (sidemove positive is right)
static void BrStep(float viewYaw, V3 me, V3 goal, float speed, float& yaw, float& fwd, float& side)
{
    yaw = viewYaw;
    float rel = AngleDiff(YawOf(goal - me), viewYaw) / RAD;
    fwd = cosf(rel) * speed;
    side = -sinf(rel) * speed;
}

// a spot to stand by a thing to use (its centre at mid): a standing body fits there on the floor, the centre within reach
// and in sight, not near a spot that didn't work; the nearest to me. false: none
static bool BrStandSpot(void* bot, V3 mid, V3 me, const std::vector<V3>& bad, V3& out)
{
    if (!g_TraceHull)
        return false;
    float best = 1e9f;
    bool found = false;
    static const float radii[] = { 26.0f, 36.0f, 46.0f, 54.0f };
    for (float r : radii)
        for (int k = 0; k < 16; k++)
        {
            float a = k * 22.5f;
            V3 c = mid + V3{ cosf(a / RAD), sinf(a / RAD), 0 } * r;
            // the floor under it: from a little over the device down
            TraceResult tr;
            Trace(V3{ c.x, c.y, mid.z + 24.0f }, V3{ c.x, c.y, mid.z - 110.0f }, bot, 1, tr);
            if (tr.fStartSolid || tr.fAllSolid || tr.flFraction >= 1.0f)
                continue;
            V3 o{ c.x, c.y, tr.vecEndPos[2] + 37.0f }; // a standing player's origin there
            if (Len(mid - o) > BR_REACH - 2.0f)
                continue;
            bool nearBad = false;
            for (const V3& q : bad)
                if (Len2D(q - o) < 20.0f && fabsf(q.z - o.z) < 40.0f)
                    nearBad = true;
            if (nearBad)
                continue;
            float pa[3] = { o.x, o.y, o.z }, pb[3] = { o.x, o.y, o.z + 1.0f };
            memset(&tr, 0, sizeof(tr));
            g_TraceHull(pa, pb, 1, 1, bot, &tr); // a standing body (hull 1), people ignored
            if (tr.fStartSolid || tr.fAllSolid)
                continue;
            // the device in sight from the eyes (not through the transport's other side)
            V3 eyeAt = o + V3{ 0, 0, 17.0f };
            Trace(eyeAt, mid, g_br.truck ? g_br.truck : bot, 1, tr); // (the transport's box holds the device)
            if (tr.flFraction < 1.0f && Len(Vec(tr.vecEndPos) - mid) > 10.0f)
                continue;
            float d = Len(o - me);
            if (d < best)
                best = d, out = o, found = true;
        }
    return found;
}

// Use held on something: walk to stand, then straight at it till its centre is within BR_REACH (the game looks for the
// thing to use around the player's origin, by its centre), aim at it and keep Use down without a break (a gap over
// 0.3 s stops a restraint device). false: not there yet (moving)
static bool BrHoldUse(void* bot, BrBot& b, BotState& st, GdmBot& z, V3 me, V3 eye, V3 thing, V3 stand, float, float now,
                      float& yaw, float& pitch, float& fwd, float& side, unsigned short& buttons)
{
    float d3 = Len(thing - me), d2 = Len2D(stand - me);
    bool onGround = (F<int>(Vars(bot), EV_FLAGS) & 0x200) != 0;
    float viewYaw = YawOf(thing - eye), viewPitch = PitchOf(thing - eye);
    if (d3 > BR_REACH || !onGround)
    {
        if (b.working)
            b.working = false;
        if (d2 > 140.0f && Len2D(thing - me) > 120.0f)
        {
            BrWalkTo(bot, st, z, me, stand, now, yaw, pitch, fwd, side, buttons);
            b.bestDist = 1e9f;
            return false;
        }
        // close: straight in, looking at it, Use already down; up against it (the transport's side) and still not in
        // reach after 3 s: another side
        if (d3 < b.bestDist - 4.0f)
            b.bestDist = d3, b.bestAt = now;
        else if (now - b.bestAt > 3.0f && b.job == BR_SHACKLE)
        {
            b.sideTries++;
            b.badSpots.push_back(b.stand);
            b.standNext = 0;
            b.bestDist = 1e9f;
            b.bestAt = now;
        }
        BrStep(viewYaw, me, d2 > 12.0f ? stand : thing, 150.0f, yaw, fwd, side);
        pitch = viewPitch;
        buttons &= ~(IN_JUMP | IN_DUCK | IN_ATTACK);
        buttons |= BR_IN_USE;
        return false;
    }
    if (!b.working)
    {
        b.working = true;
        b.workSince = b.reachSince = now;
        b.diagLogged = false;
    }
    fwd = side = 0;
    yaw = viewYaw;
    pitch = viewPitch;
    buttons &= ~(IN_JUMP | IN_DUCK | IN_ATTACK | IN_RELOAD);
    buttons |= BR_IN_USE;
    return true;
}

// an enemy close by that no team mate near this bot can see (one is shooting at it, or will): this one has to fight
static bool BrUncovered(void* bot, BrBot& b, int team, float now)
{
    if (now < b.threatAt && now >= b.threatAt - 1.0f)
        return b.threat;
    b.threatAt = now + 0.3f;
    void* enemy = nullptr;
    BrEnemySeen(bot, b, team, now, &enemy);
    b.threat = false;
    if (!enemy || Len(Origin(enemy) - Origin(bot)) > BR_THREAT)
        return false;
    auto entOf = (EntityOfIndexFn)((void**)(MP_ENGFUNCS + g_mpDelta))[ENG_PENTITYOFENTINDEX];
    int maxClients = *(int*)((DWORD)*g_pGlobals + GV_MAXCLIENTS);
    V3 me = Origin(bot);
    for (int i = 1; i <= maxClients && i < 65 && entOf; i++)
    {
        void* e = entOf(i);
        if (!e || e == bot || !(F<int>(Vars(e), EV_FLAGS) & FL_CLIENT) || !Alive(e) || TeamOf(e) != team)
            continue;
        if (Len(Origin(e) - me) < 900.0f && CanSee(e, Eye(e), enemy))
            return false; // covered
    }
    b.threat = true;
    return true;
}

static bool DriveBattleRush(void* bot, BotState& st, float& yaw, float& pitch, float& fwd, float& side, unsigned short& buttons)
{
    if (GameMode() != MODE_BR || (st.ordered && st.order != ORDER_INDEPENDENT))
        return false;
    unsigned char* p = (unsigned char*)PrivateOf(bot);
    if (!p || !Readable(p, 0x3000) || !g_nav.ok || !Alive(bot) || !BrRoomPlayer(bot))
        return false;
    float now = Now();
    BrBot& b = g_brBots[bot];
    GdmBot& z = g_gdmBots[bot];
    int team = *(int*)(p + PLAYER_TEAM);
    if (now - b.aliveAt > 1.0f)
    {
        b = BrBot(); // a new life
        b.angle = Rnd() * 360.0f;
        b.angleSet = true;
    }
    // held in place: the freeze time, or the game's own hold while planting, defusing or dismantling (ShackleUse and the
    // C4 set the max speed to 1). In the middle of one of those the bot keeps its buttons down to the end: handing it to the
    // game's AI there let go of Use / attack, and the plant or the restraint device stopped half way
    bool held = F<float>(Vars(bot), EV_MAXSPEED) <= 1.0f || (F<int>(Vars(bot), EV_FLAGS) & FL_FROZEN);
    bool busyJob = b.working && (b.job == BR_PLANT || b.job == BR_DEFUSE || b.job == BR_SHACKLE);
    if (held && !busyJob)
        return false;
    b.aliveAt = now;
    BrLook(now);
    if (!g_br.truck || (team != 1 && team != 2))
        return false;
    V3 me = Origin(bot), eye = Eye(bot);
    bool mounted = *(void**)(p + PLAYER_MOUNT) != nullptr;

    // on a turret: shoot from it; off it when nobody has come for a while
    if (mounted)
    {
        if (b.job != BR_TURRET || !b.working)
            HitchNote("a Battle Rush bot got on a turret");
        if (b.job != BR_TURRET)
        {
            b.job = BR_TURRET;
            b.jobSince = now;
        }
        if (!b.working)
        {
            b.working = true;
            b.workSince = now;
            b.seenAt = now;
        }
        void* enemy = nullptr;
        BrEnemySeen(bot, b, team, now, &enemy);
        fwd = side = 0;
        if (enemy)
        {
            V3 at = Center(enemy);
            yaw = YawOf(at - eye);
            pitch = PitchOf(at - eye);
            buttons |= IN_ATTACK;
            return true;
        }
        if (now - b.seenAt > BR_TURRET_IDLE || Len(me - g_br.truckAt) > BR_TURRET_NEAR + 300.0f)
        {
            FakeCommand(bot, "dismount");
            HitchNote("a Battle Rush bot got off a turret");
            BrDone(bot, b, "nobody in sight, off it");
            b.turretAfter = now + 30.0f; // not straight back on
        }
        return true;
    }
    if (b.job == BR_TURRET && b.working)
        BrDone(bot, b, "off it");

    if (b.job != BR_SHACKLE)
        b.heldSince = 0;
    if (!held || !busyJob)
        BrPickJob(bot, b, p, team, now);
    // working on an objective: no fighting, unless an enemy is right there and no team mate is shooting at it. Once the
    // game has started it (the bot held in place), never: it finishes
    bool objective = b.job == BR_PLANT || b.job == BR_DEFUSE || b.job == BR_SHACKLE;
    if (held && busyJob)
        ;
    else if (objective ? BrUncovered(bot, b, team, now) : BrEnemySeen(bot, b, team, now))
    {
        if (b.working && b.job != BR_TURRET)
            b.working = false; // (the plant / defuse / dismantling stops; started again after the fight)
        return false;      // the game's AI fights
    }
    bool onGround = (F<int>(Vars(bot), EV_FLAGS) & 0x200) != 0;

    switch (b.job)
    {
    case BR_PLANT:
    {
        if (!g_br.zone || g_br.bomb || !p[PLAYER_HAS_C4])
        {
            BrDone(bot, b, g_br.bomb ? "planted" : "no barricade or no C4 left");
            return false;
        }
        // the zone flag: the C4 zone's touch this frame or the state the plant checks (m_signals)
        bool inZone = ((*(unsigned*)(p + PLAYER_SIGNALS) | *(unsigned*)(p + PLAYER_SIGNAL_STATE)) & 2) != 0;
        V3 zc = g_br.zoneAt;
        float dz = Len2D(zc - me);
        if (!b.working)
        {
            // into the zone, well inside it (its middle, or a second in it): stepping out of it stops the plant
            if (inZone && !b.zoneSeenAt)
                b.zoneSeenAt = now;
            if (!inZone)
                b.zoneSeenAt = 0;
            if (!inZone || !onGround || (dz > 32.0f && now - b.zoneSeenAt < 1.0f))
            {
                if (dz > 160.0f)
                    BrWalkTo(bot, st, z, me, zc, now, yaw, pitch, fwd, side, buttons);
                else
                    BrStep(yaw, me, zc, 160.0f, yaw, fwd, side);
                return true;
            }
            b.working = true;
            b.workSince = now;
            b.outSince = 0;
            Log("Battle Rush: '%s' plants C4 at the barricade (%.0f %.0f %.0f, %.0f from its middle)",
                String(F<int>(Vars(bot), EV_NETNAME)), me.x, me.y, me.z, dz);
        }
        if (!inZone || !onGround)
        {
            if (!b.outSince)
                b.outSince = now;
            if (now - b.outSince > 0.5f)
            {
                b.working = false; // pushed out: back in and again
                b.zoneSeenAt = 0;
                return true;
            }
        }
        else
            b.outSince = 0;
        if (now - b.workSince > BR_PLANT_MAX)
        {
            BrDone(bot, b, "the plant didn't finish, again");
            return false;
        }
        const char* held = String(F<int>(Vars(bot), EV_WEAPONMODEL));
        if (!held || !strstr(held, "c4"))
        {
            FakeCommand(bot, "weapon_c4");
            b.workSince = now; // (the plant starts once it's in hand)
        }
        fwd = side = 0;
        pitch = 30.0f;
        buttons &= ~(IN_JUMP | IN_DUCK | IN_RELOAD | BR_IN_USE);
        buttons |= IN_ATTACK; // held the whole time: letting go stops it
        return true;
    }
    case BR_DEFUSE:
    {
        if (!g_br.bomb)
        {
            BrDone(bot, b, "the bomb is gone");
            return false;
        }
        V3 at = g_br.bombAt;
        if (!BrHoldUse(bot, b, st, z, me, eye, at, at, 0.0f, now, yaw, pitch, fwd, side, buttons))
            return true;
        if (now - b.workSince > BR_DEFUSE_MAX)
        {
            BrDone(bot, b, "the defuse didn't finish, again");
            return false;
        }
        return true;
    }
    case BR_SHACKLE:
    {
        BrShackle* s = nullptr;
        for (auto& x : g_br.shackles)
            if (x.e == b.target)
                s = &x;
        if (!s)
        {
            BrDone(bot, b, "it's off");
            return false;
        }
        V3 mid = (s->lo + s->hi) * 0.5f;
        // where to stand: a free spot for a standing body on the floor beside it, within reach of its centre, the nearest
        // to the bot (out from the transport through it, the old way, pushed the body into the transport's model where the
        // device sits on a side of it); one that didn't start goes on the bad list
        if (!b.standSet || now >= b.standNext)
        {
            b.standNext = now + 0.5f;
            V3 spot;
            if (BrStandSpot(bot, mid, me, b.badSpots, spot))
                b.stand = spot, b.standSet = true;
            else if (!b.standSet)
                b.stand = mid, b.standSet = true;
        }
        V3 stand = b.stand;
        if (now < b.relocUntil && Len2D(stand - me) > 12.0f)
        {
            // round to the other side, Use still down
            BrStep(YawOf(mid - eye), me, stand, 150.0f, yaw, fwd, side);
            pitch = PitchOf(mid - eye);
            buttons &= ~(IN_JUMP | IN_DUCK | IN_ATTACK);
            buttons |= BR_IN_USE;
            return true;
        }
        if (!BrHoldUse(bot, b, st, z, me, eye, mid, stand, 0.0f, now, yaw, pitch, fwd, side, buttons))
            return true;
        // dismantling (the game's flag, or this bot held in place by it): Use down without a break for BR_SHACKLE_HOLD,
        // whatever the flag says in between (it's read every 0.3 s)
        if (s->busy || held)
        {
            if (!b.heldSince)
                b.heldSince = now;
        }
        if (b.heldSince)
        {
            b.reachSince = now;
            if (now - b.heldSince > BR_SHACKLE_HOLD + 4.0f)
            {
                BrDone(bot, b, "didn't come off, again");
                return false;
            }
            if (!s->busy && !held && now - b.heldSince > BR_SHACKLE_HOLD)
                b.heldSince = 0; // over and still on: start it again
            return true;
        }
        if (now - b.reachSince > BR_SHACKLE_START)
        {
            if (!b.diagLogged)
            {
                b.diagLogged = true;
                V3 v = Vec((float*)(Vars(bot) + EV_VANGLE));
                Log("Battle Rush: '%s' holds Use by a restraint device that doesn't start: %.0f from its centre (%.0f up), box "
                    "%.0f %.0f %.0f .. %.0f %.0f %.0f, it at %.0f %.0f %.0f looking %.0f %.0f", String(F<int>(Vars(bot), EV_NETNAME)),
                    Len(mid - me), mid.z - me.z, s->lo.x, s->lo.y, s->lo.z, s->hi.x, s->hi.y, s->hi.z, me.x, me.y, me.z, v.x, v.y);
            }
            b.working = false; // another side
            b.reachSince = 0;
            b.badSpots.push_back(b.stand);
            b.standNext = 0;
            b.relocUntil = now + 1.5f;
            if (++b.sideTries > 6)
            {
                BrDone(bot, b, "no spot by it worked");
                return false;
            }
        }
        return true;
    }
    case BR_TURRET:
    {
        BrTurret* t = nullptr;
        for (auto& x : g_br.turrets)
            if (x.e == b.target)
                t = &x;
        if (!t || t->taken)
        {
            BrDone(bot, b, "taken");
            return false;
        }
        if (now - b.jobSince > 30.0f)
        {
            BrDone(bot, b, "couldn't get on");
            b.turretAfter = now + 30.0f;
            return false;
        }
        // in front of it at arm's length (pressing Use from inside its box or crouched does nothing), standing, the gun
        // in hand not firing (the game won't take it off then)
        V3 at = t->at;
        float d = Len2D(at - me);
        // on its floor? (one on a container: the path, up its ladder, till the bot stands up there; walking straight at it
        // from below only pushed into the container's side)
        float up = (at.z + 0.0f) - (me.z - 36.0f);
        bool sameFloor = up > -30.0f && up < 60.0f;
        if (d > 160.0f || !sameFloor)
        {
            BrWalkTo(bot, st, z, me, at, now, yaw, pitch, fwd, side, buttons);
            return true;
        }
        V3 aim = Center(t->e);
        float viewYaw = YawOf(aim - eye);
        if (d > 58.0f)
            BrStep(viewYaw, me, at, 140.0f, yaw, fwd, side);
        else if (d < 40.0f)
        {
            V3 back = me + (me - at) * (1.0f / max(d, 1.0f)) * 30.0f;
            BrStep(viewYaw, me, back, 120.0f, yaw, fwd, side);
        }
        else
            fwd = side = 0;
        yaw = viewYaw;
        pitch = PitchOf(aim - eye);
        buttons &= ~(IN_DUCK | IN_JUMP | IN_ATTACK | IN_RELOAD | BR_IN_USE);
        if (d >= 40.0f && d <= 64.0f && sameFloor && onGround && now >= b.useOff)
        {
            buttons |= BR_IN_USE; // a press, let go, again
            HitchNote("a Battle Rush bot pressed Use by a turret");
            if (now - b.useOff > 0.15f)
                b.useOff = now + 0.25f;
        }
        return true;
    }
    case BR_GUARD:
    case BR_ESCORT:
    default:
    {
        V3 center = b.job == BR_GUARD && g_br.bomb ? g_br.bombAt : g_br.truckAt;
        float r = b.job == BR_GUARD ? 260.0f : BrEscortRadius();
        float keep = b.job == BR_GUARD ? 180.0f : max(150.0f, min(r * 0.6f, 320.0f));
        V3 goal = center + V3{ cosf(b.angle / RAD), sinf(b.angle / RAD), 0 } * keep;
        if (Len2D(center - me) < r * 0.85f && Len2D(goal - me) < 140.0f)
        {
            if (rand() % 300 == 0)
                b.angle = Rnd() * 360.0f; // shift around now and then
            return false; // in place: the game's AI looks around
        }
        BrWalkTo(bot, st, z, me, goal, now, yaw, pitch, fwd, side, buttons);
        return true;
    }
    }
}
