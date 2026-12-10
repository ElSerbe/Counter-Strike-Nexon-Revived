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
static const float BR_LOOK = 0.25f, BR_SIGHT = 1800.0f, BR_USE_REACH = 150.0f, BR_USE_TRY = 4.0f;

// the free battle pass (Standard Issue) and the classic guns; Battle Rush's fillers draw from these
static const int BR_FILLER_PRIMARIES[] = { 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24,
                                           36, 37, 38, 33, 34, 307, 35, 39, 322, 343, 447, 356, 563, 880, 32, 344, 431,
                                           384, 304, 157, 202, 148, 357, 443, 444, 372, 733, 271, 868, 400, 813, 721, 722,
                                           846, 509, 187, 873, 715, 169, 714, 723, 337, 382, 608, 770, 385, 448, 197, 449,
                                           781, 493 };
static const int BR_FILLER_PISTOLS[] = { 1, 2, 3, 4, 5, 6, 149, 469, 716, 724, 768, 824 };
static const char* BR_FILLER_NAMES[3][BR_FILLERS] = { {}, { "Raider", "Saboteur", "Breaker" }, { "Escort", "Convoy", "Outrider" } };

static bool BrRoomPlayer(void* edict);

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
    Log("Battle Rush: %d of 5 patches in (everyone counts in the team check; the room's AI players escort, plant and "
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
    bool add = have < BR_FILLERS;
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
            t == 1 ? "T" : "CT", have + 1, BR_FILLERS, BR_FILLER_SKILL);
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

static void* BrFind(const char* cls)
{
    void* found = nullptr;
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        if (!found && !strcmp(ClassName(e), cls))
            found = e;
    });
    return found;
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

struct BrBot
{
    float lookAt = 0, seenAt = -100, useSince = 0, usePlaced = 0, aliveAt = 0, plantSince = 0;
    float angle = 0;
    bool angleSet = false;
};
static std::map<void*, BrBot> g_brBots;

// an enemy in sight (the game's AI fights it)
static bool BrEnemySeen(void* bot, BrBot& b, int team, float now)
{
    if (now < b.lookAt)
        return now - b.seenAt < BR_LOOK * 2;
    b.lookAt = now + BR_LOOK;
    V3 eye = Eye(bot), me = Origin(bot);
    bool seen = false;
    ForEntitiesNear(me, BR_SIGHT, [&](void* e) {
        if (seen || e == bot || !(F<int>(Vars(e), EV_FLAGS) & FL_CLIENT) || !Alive(e))
            return;
        int t = TeamOf(e);
        if ((t != 1 && t != 2) || t == team)
            return;
        if (CanSee(bot, eye, e))
            seen = true;
    });
    if (seen)
        b.seenAt = now;
    return seen;
}

// the barricade in the transport's way: an active C4 zone not blown yet
static void* BrBlockingZone(V3& at)
{
    void* zone = nullptr;
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        if (zone || strcmp(ClassName(e), "br_c4zone"))
            return;
        unsigned char* z = (unsigned char*)PrivateOf(e);
        if (z && Readable(z, 0x160) && z[BR_ZONE_ACTIVE] && !z[BR_ZONE_BOMBED])
            zone = e;
    });
    if (zone)
        at = Center(zone);
    return zone;
}

// a C4 already ticking near there
static bool BrBombPlanted(V3 at)
{
    bool found = false;
    ForEntitiesNear(at, 600.0f, [&](void* e) {
        if (found || strcmp(ClassName(e), "grenade"))
            return;
        const char* model = String(F<int>(Vars(e), 0xc8)); // pev->model
        if (model && strstr(model, "c4"))
            found = true;
    });
    return found;
}

// a restraint device still on the transport; busy: someone is dismantling it
static void* BrShackleLeft(bool& busy)
{
    void* free = nullptr;
    busy = false;
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        if (strcmp(ClassName(e), "br_shackle"))
            return;
        unsigned char* s = (unsigned char*)PrivateOf(e);
        if (!s || !Readable(s, 0xe0) || s[BR_SHACKLE_DONE])
            return;
        if (s[BR_SHACKLE_BUSY])
            busy = true;
        else if (!free)
            free = e;
    });
    return free;
}

static bool BrWalkTo(void* bot, BotState& st, GdmBot& z, V3 me, V3 goal, float now, float& yaw, float& pitch, float& fwd,
                     float& side, unsigned short& buttons)
{
    V3 wp;
    if (!NextWaypoint(bot, st, me, goal, 32.0f, wp))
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

static bool DriveBattleRush(void* bot, BotState& st, float& yaw, float& pitch, float& fwd, float& side, unsigned short& buttons)
{
    if (GameMode() != MODE_BR || (st.ordered && st.order != ORDER_INDEPENDENT))
        return false;
    unsigned char* p = (unsigned char*)PrivateOf(bot);
    if (!p || !Readable(p, 0x2170) || !g_nav.ok || !Alive(bot) || !BrRoomPlayer(bot))
        return false;
    if (F<float>(Vars(bot), EV_MAXSPEED) <= 1.0f || (F<int>(Vars(bot), EV_FLAGS) & FL_FROZEN))
        return false;
    float now = Now();
    BrBot& b = g_brBots[bot];
    GdmBot& z = g_gdmBots[bot];
    int team = *(int*)(p + PLAYER_TEAM);
    if (now - b.aliveAt > 1.0f)
    {
        b.angleSet = false;
        b.useSince = b.plantSince = 0;
    }
    b.aliveAt = now;
    if (!b.angleSet)
    {
        b.angleSet = true;
        b.angle = Rnd() * 360.0f;
    }
    if (BrEnemySeen(bot, b, team, now))
        return false; // the game's AI fights
    void* truck = BrFind("br_transport");
    if (!truck)
        return false;
    V3 me = Origin(bot), truckAt = Origin(truck);
    unsigned char* tp = (unsigned char*)PrivateOf(truck);
    if (team == 2)
    {
        // a barricade in the way: plant C4 in its zone (one bomb at a time)
        V3 zoneAt;
        void* zone = BrBlockingZone(zoneAt);
        bool stopped = tp && Readable(tp, 0xe4) && !tp[BR_TRANSPORT_MOVING];
        if (zone && stopped && p[PLAYER_HAS_C4] && !BrBombPlanted(zoneAt))
        {
            bool inZone = (*(unsigned*)(p + PLAYER_SIGNALS) & 2) != 0;
            if (!inZone || Len2D(zoneAt - me) > 400.0f)
            {
                b.plantSince = 0;
                BrWalkTo(bot, st, z, me, zoneAt, now, yaw, pitch, fwd, side, buttons);
                return true;
            }
            const char* held = String(F<int>(Vars(bot), EV_WEAPONMODEL));
            if (!held || !strstr(held, "c4"))
                FakeCommand(bot, "weapon_c4");
            if (!b.plantSince)
            {
                b.plantSince = now;
                static int reports = 0;
                if (reports++ < 20)
                    Log("Battle Rush: '%s' plants C4 at the barricade (%.0f %.0f %.0f)", String(F<int>(Vars(bot), EV_NETNAME)),
                        zoneAt.x, zoneAt.y, zoneAt.z);
            }
            fwd = side = 0;
            buttons |= IN_ATTACK;
            return true;
        }
        // escort: stay around the transport, inside the escort distance, out of its way
        float r = BrEscortRadius();
        float keep = max(150.0f, min(r * 0.6f, 320.0f));
        V3 goal = truckAt + V3{ cosf(b.angle / RAD), sinf(b.angle / RAD), 0 } * keep;
        if (Len2D(truckAt - me) < r * 0.85f && Len2D(goal - me) < 120.0f)
        {
            if (rand() % 400 == 0)
                b.angleSet = false; // shift around now and then
            return false; // in place: the game's AI looks around
        }
        BrWalkTo(bot, st, z, me, goal, now, yaw, pitch, fwd, side, buttons);
        return true;
    }
    if (team != 1)
        return false;
    // TR: dismantle a restraint device (hold Use next to the transport, on the ground)
    bool busy = false;
    void* shackle = BrShackleLeft(busy);
    if (!shackle)
        return false;
    V3 aim = Center(truck);
    float d = Len2D(truckAt - me);
    if (d > BR_USE_REACH)
    {
        b.useSince = 0;
        V3 goal = truckAt + V3{ cosf(b.angle / RAD), sinf(b.angle / RAD), 0 } * 135.0f;
        BrWalkTo(bot, st, z, me, goal, now, yaw, pitch, fwd, side, buttons);
        return true;
    }
    if (!b.useSince)
        b.useSince = now;
    if (now - b.useSince > BR_USE_TRY && !busy)
    {
        // nothing started: another side of the transport
        b.angle += 90.0f;
        b.useSince = 0;
        static int reports = 0;
        if (reports++ < 20)
            Log("Battle Rush: '%s' got no restraint device from this side of the transport: trying another", String(F<int>(Vars(bot), EV_NETNAME)));
        return false;
    }
    fwd = side = 0;
    V3 eye = Eye(bot);
    yaw = YawOf(aim - eye);
    pitch = PitchOf(aim - eye);
    buttons |= BR_IN_USE;
    return true;
}
