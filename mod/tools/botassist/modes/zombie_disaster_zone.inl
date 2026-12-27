// botassist: Zombie Disaster Zone (mode 59, ZS Rift). Included by botassist.cpp at this point (one translation unit: it uses the shared helpers
// defined before it). Only runs in its own mode: ZSRiftWatch returns unless GameMode() == 59; the kill-money hook patches only the ZSRift vtable.

// Zombie Disaster Zone (mode 59): CSOGameRulesZSRift (vtable 0x1178504c, g_pGameRules = [0x121cac30]) and the
// object its code reads the round state from ([0x121d3ec4]: +0x27c freeze period, +0x27d, +0x214). Logged when
// they change: rules +0x21c phase (1 -> 2 when the vote ends), +0x224 vote phase, +0x23c / +0x240 vote times,
// +0x284 / +0x288, and how many monsters are alive
static std::string VtName(unsigned char* obj)
{
    if (!obj || !Readable(obj, 4))
        return "null";
    DWORD vt = *(DWORD*)obj;
    char buf[160];
    const char* name = "?";
    DWORD* col = Readable((void*)(vt - 4), 4) ? *(DWORD**)(vt - 4) : nullptr;
    if (col && Readable(col, 16))
    {
        unsigned char* td = (unsigned char*)col[3];
        if (td && Readable(td + 8, 4))
            name = (const char*)(td + 8);
    }
    snprintf(buf, sizeof(buf), "0x%08lX %.60s", vt - g_mpDelta, name);
    return buf;
}

// the match's interface (mp 0x121d3cec returns it): vfunc 0x188 game mode, 0x318 asked by CSOGameRules::Think
// before its start countdown
static void MatchIface(int& mode, int& v318, int& v214)
{
    __try
    {
        typedef void* (*IfaceFn)();
        IfaceFn get = *(IfaceFn*)(0x121d3cec + g_mpDelta);
        void* m = get ? get() : nullptr;
        if (m)
        {
            typedef int(__thiscall * IntFn)(void*);
            typedef char(__thiscall * BoolFn)(void*);
            void** vt = *(void***)m;
            mode = ((IntFn)vt[0x188 / 4])(m);
            v318 = ((BoolFn)vt[0x318 / 4])(m);
            v214 = ((IntFn)vt[0x214 / 4])(m); // the damage code's encounter level
            static bool logged = false;
            if (!logged)
            {
                logged = true;
                Log("match interface %p (hw +0x%lX), vtable hw +0x%lX: 0x188 at +0x%lX, 0x214 at +0x%lX, 0x318 at +0x%lX", m,
                    (DWORD)m - g_hwLo, (DWORD)vt - g_hwLo, (DWORD)vt[0x188 / 4] - g_hwLo, (DWORD)vt[0x214 / 4] - g_hwLo,
                    (DWORD)vt[0x318 / 4] - g_hwLo);
            }
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

// CSOGameRulesZSRift doesn't start the match the usual way: its CheckWinConditions (rules vfunc 0x100) and
// "enough players" check (0x104) are stubs, so nothing says "Game Commencing" and the first real round (the rift's
// vote, buy time, waves) never begins. Offline the room-match branch of CSOGameRules::Think doesn't run either
// (match interface vfunc 0x318 off), and after 5 minutes it ends the match. Started like CSOGameRules'
// CheckWinConditions (0x11411850) does: the "#Game_Commencing" message (0x11498f80), round +0x534 1, and
// TerminateRound(3 s, draw) (0x11491680, cdecl), whose restart makes the first round.
static const DWORD MP_ROUND_MESSAGE = 0x11498f80, MP_TERMINATE_ROUND = 0x11491680;
static bool ZSRiftStart(unsigned char* cso)
{
    __try
    {
        typedef void(__cdecl * MessageFn)(const char*, int);
        typedef void(__cdecl * TerminateFn)(float, int);
        ((MessageFn)(MP_ROUND_MESSAGE + g_mpDelta))("#Game_Commencing", 10);
        ((TerminateFn)(MP_TERMINATE_ROUND + g_mpDelta))(3.0f, 3);
        cso[0x534] = 1;
        cso[0x30b] = 1; // complete reset: the restart doesn't count as a round played (+0x4cc), the rift's 5 do
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

// the rules' player stat levels (std::map at +0x288: user ID -> 9 levels, node key +0x10, levels +0x14)
static void ZSRiftLevels(unsigned char* rules, char* out, size_t size)
{
    out[0] = 0;
    __try
    {
        unsigned char* head = *(unsigned char**)(rules + 0x288);
        unsigned char* stack[64];
        int sp = 0;
        unsigned char* node = *(unsigned char**)(head + 4);
        size_t len = 0;
        while ((node && !node[0xd]) || sp)
        {
            while (node && !node[0xd] && sp < 64)
            {
                stack[sp++] = node;
                node = *(unsigned char**)node;
            }
            node = stack[--sp];
            int* lv = (int*)(node + 0x14);
            len += snprintf(out + len, size - len, " user %d: %d %d %d %d %d %d %d %d %d;", *(int*)(node + 0x10), lv[0],
                            lv[1], lv[2], lv[3], lv[4], lv[5], lv[6], lv[7], lv[8]);
            if (len >= size - 1)
                return;
            node = *(unsigned char**)(node + 8);
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        snprintf(out, size, " (unreadable)");
    }
}

// The rift's rounds never end here. CSOGameRulesZSRift's monster-kill handler (rules vfunc 0x334, 0x10767a20)
// counts the round's kills at rules +0x284, capped at the round's target (short +0xc of the round entry 0x1135bbc0
// returns from the zombie round manager [[0x121d3ec4] + 0xc]), but nothing compares the two, and its
// CheckWinConditions (0x100) is a stub. The other zombie modes clear a round with the manager's RoundEnd(2 = the
// humans win, 0) (0x1135f190, thiscall, once per round: manager +0x12c8): for mode 59 it counts the round won and
// either ends the match after the last one ("#CSO_CongAllRoundClear") or calls TerminateRound(.., 1); the next
// round's start pays the rift's round money.
static const DWORD MP_ZS_ROUND_ENTRY = 0x1135bbc0, MP_ZS_ROUND_END = 0x1135f190;
static int ZSRiftTarget(unsigned char* zsm)
{
    __try
    {
        typedef unsigned char*(__fastcall * EntryFn)(void*);
        unsigned char* e = ((EntryFn)(MP_ZS_ROUND_ENTRY + g_mpDelta))(zsm);
        return e && Readable(e + 0xc, 2) ? *(short*)(e + 0xc) : -1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return -1;
    }
}

static bool ZSRiftClearRound(unsigned char* zsm)
{
    __try
    {
        typedef void(__thiscall * EndFn)(void*, int, char);
        ((EndFn)(MP_ZS_ROUND_END + g_mpDelta))(zsm, 2, 0);
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

// Money per kill: the rift pays only at the start of each round (its StartMoney / RoundMoney stats), so a monster's
// killer also gets ZSRIFT_KILL_MONEY through the rules' monster-kill handler (ZSRift vtable slot 0x334, 0x10767a20:
// rules, monster, killer player), with the game's own money getter / setter (0x114b76d0 / 0x114cce40, thiscall on
// the player, as its upgrade purchases use them; the money on the HUD follows).
static const int ZSRIFT_KILL_MONEY = 5, ZSRIFT_MAX_MONEY = 999999;
static const DWORD MP_ZSRIFT_VTABLE = 0x1178504C, MP_ZSRIFT_MONSTER_KILLED = 0x10767a20, MP_GET_MONEY = 0x114b76d0,
                   MP_SET_MONEY = 0x114cce40;
typedef void(__fastcall* MonsterKilledFn)(void* rules, void* edx, void* monster, void* killer);
static MonsterKilledFn g_ZsrMonsterKilled;

static void ZsrPayKill(void* killer)
{
    __try
    {
        typedef int(__thiscall * GetFn)(void*);
        typedef void(__thiscall * SetFn)(void*, int);
        int money = ((GetFn)(MP_GET_MONEY + g_mpDelta))(killer);
        if (money >= 0 && money < ZSRIFT_MAX_MONEY)
            ((SetFn)(MP_SET_MONEY + g_mpDelta))(killer, min(money + ZSRIFT_KILL_MONEY, ZSRIFT_MAX_MONEY));
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

static void __fastcall HookedZsrMonsterKilled(void* rules, void* edx, void* monster, void* killer)
{
    g_ZsrMonsterKilled(rules, edx, monster, killer);
    if (killer)
        ZsrPayKill(killer);
}

static void HookZsrKillMoney()
{
    static bool tried = false;
    if (tried)
        return;
    tried = true;
    void** slot = (void**)(MP_ZSRIFT_VTABLE + g_mpDelta + 0x334);
    if (Readable(slot, 4) && *slot == (void*)(MP_ZSRIFT_MONSTER_KILLED + g_mpDelta))
    {
        g_ZsrMonsterKilled = (MonsterKilledFn)*slot;
        PatchSlot(slot, (void*)HookedZsrMonsterKilled);
    }
    Log("ZSRift: %s", g_ZsrMonsterKilled ? "each monster kill pays its killer" : "kill money NOT hooked (unexpected code)");
}

// The bots' traits. The rules keep every player's 9 trait levels (Health, Armor, Attack Damage, Ammo, Health
// Regeneration, Critical Hits, Boss Damage, Starting Money, Round Money) in the std::map at +0x288, keyed by the
// player's user ID (pev +0x2d8, read by 0x114b7f00): the server sends the people's (Packet_Host 14 -> mp event 0x15
// -> 0x10767e80, thiscall rules, id, levels[9]: sets them and tells the clients the totals). Bots have no user ID of
// their own, so they had none. The 9 places in mp.dll that read the ID to look a player's levels up there (all in
// the rift's rules, 0x10762730-0x10768dbc: health, armor, regeneration, damage, money) call ZsrUserId instead: a bot
// gets an ID of its own (0x7E000000 + its edict index); everyone else keeps theirs. Each bot gets as many levels as
// the host has in all (the user's rule, 2026-12-15), spread at random over the 9 traits (20 at most in one), set again
// when the host's total changes.
static const DWORD MP_ZSR_USER_ID = 0x114b7f00, MP_ZSR_SET_LEVELS = 0x10767e80;
static const DWORD ZSR_ID_SITES[] = { 0x1076277e, 0x1076280e, 0x1076335a, 0x1076749a, 0x10767536,
                                      0x10767818, 0x10768905, 0x10768bbd, 0x10768c2c };
static const int ZSR_BOT_ID = 0x7E000000, ZSR_STATS = 9, ZSR_MAX_LEVEL = 20, ZSR_USER_ID = 0x2d8;
static bool g_zsrIdsHooked = false;

static int __fastcall ZsrUserId(unsigned char* player)
{
    unsigned char* pev = player ? *(unsigned char**)(player + 8) : nullptr;
    if (!pev)
        return 0;
    if ((*(int*)(pev + EV_FLAGS) & FL_FAKECLIENT) && g_IndexOfEdict)
    {
        void* ed = *(void**)(pev + EV_CONTAINING_ENTITY);
        if (ed)
            return ZSR_BOT_ID + g_IndexOfEdict(ed);
    }
    return *(int*)(pev + ZSR_USER_ID);
}

static void HookZsrUserIds()
{
    static bool tried = false;
    if (tried)
        return;
    tried = true;
    unsigned char* target = (unsigned char*)(MP_ZSR_USER_ID + g_mpDelta);
    // the function must be the expected one: mov eax,[ecx+8]; test eax,eax; jnz; ret; mov eax,[eax+0x2d8]; ret
    static const unsigned char want[] = { 0x8b, 0x41, 0x08, 0x85, 0xc0, 0x75, 0x01, 0xc3, 0x8b, 0x80, 0xd8, 0x02, 0x00, 0x00, 0xc3 };
    if (!Readable(target, sizeof(want)) || memcmp(target, want, sizeof(want)))
    {
        Log("ZSRift: bots' traits NOT hooked (the user ID function isn't the expected code)");
        return;
    }
    int n = 0;
    for (DWORD site : ZSR_ID_SITES)
    {
        unsigned char* c = (unsigned char*)(site + g_mpDelta);
        if (!Readable(c, 5) || c[0] != 0xe8 || c + 5 + *(int*)(c + 1) != target)
            continue;
        DWORD old;
        VirtualProtect(c, 5, PAGE_EXECUTE_READWRITE, &old);
        *(int*)(c + 1) = (int)((unsigned char*)&ZsrUserId - (c + 5));
        VirtualProtect(c, 5, old, &old);
        FlushInstructionCache(GetCurrentProcess(), c, 5);
        n++;
    }
    g_zsrIdsHooked = n > 0;
    Log("ZSRift: bots' traits: %d of %d trait lookups give bots IDs of their own", n, (int)(sizeof(ZSR_ID_SITES) / 4));
}

// a player's 9 levels in the rules' map (false: none)
static bool ZsrLevelsOf(unsigned char* rules, int id, int* out)
{
    __try
    {
        unsigned char* head = *(unsigned char**)(rules + 0x288);
        unsigned char* node = *(unsigned char**)(head + 4); // the root
        while (node && !node[0xd])
        {
            int key = *(int*)(node + 0x10);
            if (key == id)
            {
                memcpy(out, node + 0x14, ZSR_STATS * 4);
                return true;
            }
            node = *(unsigned char**)(node + (id < key ? 0 : 8)); // left, right
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
    return false;
}

static bool ZsrSetLevels(unsigned char* rules, int id, int* levels)
{
    __try
    {
        typedef void(__thiscall * SetLevelsFn)(void* rules, int id, int* levels);
        ((SetLevelsFn)(MP_ZSR_SET_LEVELS + g_mpDelta))(rules, id, levels);
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

static void ZsrBotTraits(unsigned char* rules)
{
    static unsigned char* forRules = nullptr;
    static std::map<int, int> given; // bot edict index -> the total it was given
    if (rules != forRules)
        forRules = rules, given.clear();
    HookZsrUserIds();
    if (!g_zsrIdsHooked || !g_IndexOfEdict)
        return;
    void* host = nullptr;
    std::vector<void*> bots;
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        int f = F<int>(Vars(e), EV_FLAGS);
        if (!(f & FL_CLIENT))
            return;
        if (f & FL_FAKECLIENT)
            bots.push_back(e);
        else if (g_IndexOfEdict(e) == 1)
            host = e;
    });
    int lv[ZSR_STATS] = { 0 };
    if (!host || !ZsrLevelsOf(rules, F<int>(Vars(host), ZSR_USER_ID), lv))
        return; // the host's levels haven't come yet
    int total = 0;
    for (int i = 0; i < ZSR_STATS; i++)
        total += lv[i] > 0 ? lv[i] : 0;
    total = total > ZSR_STATS * ZSR_MAX_LEVEL ? ZSR_STATS * ZSR_MAX_LEVEL : total;
    for (void* b : bots)
    {
        int index = g_IndexOfEdict(b);
        auto g = given.find(index);
        if (g != given.end() && g->second == total)
            continue;
        int mine[ZSR_STATS] = { 0 };
        for (int k = 0; k < total; k++)
        {
            int i = rand() % ZSR_STATS;
            for (int tries = 0; mine[i] >= ZSR_MAX_LEVEL && tries < ZSR_STATS; tries++)
                i = (i + 1) % ZSR_STATS;
            mine[i]++;
        }
        bool ok = ZsrSetLevels(rules, ZSR_BOT_ID + index, mine);
        given[index] = total;
        if (ok)
            Log("ZSRift: bot '%s' gets %d trait levels like the host: %d %d %d %d %d %d %d %d %d",
                String(F<int>(Vars(b), EV_NETNAME)), total, mine[0], mine[1], mine[2], mine[3], mine[4], mine[5],
                mine[6], mine[7], mine[8]);
        else
            Log("ZSRift: setting bot '%s' trait levels FAILED", String(F<int>(Vars(b), EV_NETNAME)));
    }
}

static std::string ZSRiftDeadState(void* e)
{
    unsigned char* v = Vars(e);
    unsigned char* p = (unsigned char*)PrivateOf(e);
    char buf[200];
    snprintf(buf, sizeof(buf), "dead flag %d, health %.0f, respawn at %.1f, buy menu +0xe10 %d, joining +0xcc0 %d, "
             "observer +0xc7c %d / iuser1 %d, next think %.1f, team %d",
             F<int>(v, EV_DEADFLAG), F<float>(v, EV_HEALTH), p ? *(float*)(p + 0xf74) : -1.0f, p ? *(int*)(p + 0xe10) : -1,
             p ? *(int*)(p + 0xcc0) : -1, p ? *(int*)(p + 0xc7c) : -1, F<int>(v, 0x274), F<float>(v, 0x114),
             p ? *(int*)(p + 0x6c) : -1);
    return buf;
}

// A player who dies while a teammate lives becomes a spectator (0x114d5de0) until the rift's respawn time (player
// +0xf74): the rules' death think (vfunc 0x118, 0x10768180) turns dead flag 2 into 5 once it passes (not while the
// buy menu is open, player +0xe10 14) and respawns on the next one. Bots that died that way stayed spectators: one
// still dead 3 s after its respawn time goes through CBasePlayer::PlayerDeathThink (0x114c3cb0) from here.
static void ZSRiftRespawnBots(float now)
{
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        unsigned char* v = Vars(e);
        if ((F<int>(v, EV_FLAGS) & (FL_CLIENT | FL_FAKECLIENT)) != (FL_CLIENT | FL_FAKECLIENT))
            return;
        int dead = F<int>(v, EV_DEADFLAG);
        unsigned char* p = (unsigned char*)PrivateOf(e);
        if ((dead != 2 && dead != 5) || !p || *(float*)(p + 0xf74) <= 0 || now < *(float*)(p + 0xf74) + 3.0f)
            return;
        std::string before = ZSRiftDeadState(e);
        if (*(int*)(p + 0xe10) == 14)
            *(int*)(p + 0xe10) = 0;
        bool ok = CallPlayerDeathThink(p);
        if (ok && F<int>(v, EV_DEADFLAG) == 5)
            ok = CallPlayerDeathThink(p);
        Log("ZSRift: bot '%s' still dead after its respawn time (%s): death think%s -> %s", String(F<int>(v, EV_NETNAME)),
            before.c_str(), ok ? "" : " FAILED", ZSRiftDeadState(e).c_str());
    });
}

// The last round cleared: CSNZ_Server pays the room's players their Rift Tickets (POST /api/zsrift/clear, body
// {"difficulty": rift level, "rounds": rounds cleared}); a failed call is tried again from a new thread.
static volatile LONG g_zsrClearSending = 0;
static int g_zsrClearDifficulty = 0, g_zsrClearRounds = 0;
static DWORD WINAPI ReportZSRiftClear(LPVOID)
{
    char body[96];
    snprintf(body, sizeof(body), "{\"difficulty\":%d,\"rounds\":%d}", g_zsrClearDifficulty, g_zsrClearRounds);
    for (int attempt = 0; attempt < 5; attempt++)
    {
        std::string reply;
        if (HttpPost(L"/api/zsrift/clear", body, &reply))
        {
            Log("ZSRift: rift cleared at level %d: told the server (%s)", g_zsrClearDifficulty, reply.substr(0, 200).c_str());
            InterlockedExchange(&g_zsrClearSending, 0);
            return 0;
        }
        Sleep(3000);
    }
    Log("ZSRift: rift cleared at level %d, but the server isn't reachable: no Rift Tickets", g_zsrClearDifficulty);
    InterlockedExchange(&g_zsrClearSending, 0);
    return 0;
}

// The rift's stage hazards. Each round the rules draw their events (round start 0x10768dc0 builds them from
// maps/ZBS_ENC_<map>_dedi.json into the std::list at rules +0x290: node next +0, value +8). An environment event is
// an object with its own vtable: [0] destructor, [1] start (sets its first time: the info's ActiveDelay after obj
// +4, the round's start time; the rules call it from 0x1076a2f0 with +4 = now), [2] think (0x1076f4d0 Hurricane,
// 0x1076f580 Magnetic field, 0x1076f730 Petrified figure, 0x1076f260 Fire bomb, 0x1076f200 Airstrike, 0x1076f7e0
// Vigilant eye: on their timers they spawn zsrift_hurricane / zsrift_magneticfield / statues / zsrift_firebomb /
// zsrift_airstrikemissile inside the round's trigger_playerzone, open and close the eye, hurt the players), [3] a
// player's think (High gravity sets pev->gravity there, from the players' code 0x10768050, once its think 0x1076f480
// has turned it on). Nothing
// in this mp.dll calls [2] - Nexon's dedicated servers did, from code that isn't here - so the hazards were drawn
// and shown on the scoreboard and never happened. botassist calls each event's think every frame while the round
// runs, and its start first if the rules haven't (its +4 still 0).
static void ZsrEventsFrame()
{
    static unsigned char* lastHead = nullptr;
    static int told = 0;
    if (!g_mpDelta || GameMode() != 59)
        return;
    __try
    {
        unsigned char* cso = *(unsigned char**)(MP_CSO_RULES + g_mpDelta);
        unsigned char* r = *(unsigned char**)(MP_GAMERULES + g_mpDelta);
        if (!r || !cso || *(DWORD*)r != 0x1178504C + g_mpDelta || cso[0x27c] != 1 || cso[0x27d])
            return;
        unsigned char* head = *(unsigned char**)(r + 0x290);
        if (!head)
            return;
        float now = Now();
        int n = 0;
        char names[256];
        size_t len = 0;
        names[0] = 0;
        for (unsigned char* node = *(unsigned char**)head; node && node != head && n < 32; node = *(unsigned char**)node, n++)
        {
            unsigned char* obj = *(unsigned char**)(node + 8);
            if (!obj)
                continue;
            void** vt = *(void***)obj;
            DWORD v = (DWORD)vt - g_mpDelta;
            if (head != lastHead && len < sizeof(names) - 24)
                len += snprintf(names + len, sizeof(names) - len, " 0x%lX", v);
            // only the environment hazards' vtables (0x11785bcc .. 0x11785c44, 0x14 apart)
            if (v < 0x11785BCC || v > 0x11785C44 || (v - 0x11785BCC) % 0x14)
                continue;
            typedef void(__thiscall * EvFn)(void*);
            if (*(float*)(obj + 4) == 0.0f)
            {
                *(float*)(obj + 4) = now;
                ((EvFn)vt[1])(obj);
            }
            ((EvFn)vt[2])(obj);
        }
        if (head != lastHead)
        {
            lastHead = head;
            if (told++ < 200)
                Log("ZSRift: %d round events running (vtables%s; 0x11785BCC hurricane, BE0 magnetic field, BF4 high "
                    "gravity, C08 petrified figure, C1C fire bomb, C30 airstrike, C44 vigilant eye; others: zombies, "
                    "monster changes)", n, names);
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        if (told++ < 200)
            Log("ZSRift: the round events' think FAILED");
    }
}

// The hurricane (zsrift_hurricane, think 0x10770980) starts at the top of the round's zone, is dropped to the floor
// (0x115158a0, which leaves it up there when that point is inside a ceiling or a wall) and flies straight, through
// walls, towards where its player stood when it appeared; it hurts only who stands between its feet and its height, so
// on another floor it never touched anyone (#167). Its think takes its course from the entity (+0xdc, a unit vector)
// every frame: here it's turned to a living player, and brought to that player's floor when it's close. It goes after the
// same one for some seconds and then after another; it never stops on top of someone, it flies on and turns back (#283:
// after the nearest one only, it went one way, stood still over them and was gone).
static void ZsrSteerHurricanes()
{
    static const int HURRICANE_COURSE = 0xdc;
    static const float CLOSE = 500.0f, CLIMB = 24.0f; // per step: ten steps a second
    static const float CHASE = 7.0f, OVER = 60.0f; // seconds after one player; that near, it keeps its course
    struct Chase { void* storm; int serial; int prey; float until; };
    static std::vector<Chase> chases;
    static float next = 0;
    static int told = 0, turns = 0;
    float now = Now();
    if (now < next && next - now <= 0.5f)
        return;
    next = now + 0.1f;
    std::vector<void*> storms, players;
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        const char* cls = ClassName(e);
        if (cls && !strcmp(cls, "zsrift_hurricane"))
            storms.push_back(e);
        else if ((F<int>(Vars(e), EV_FLAGS) & FL_CLIENT) && Alive(e))
            players.push_back(e);
    });
    for (void* s : storms)
    {
        unsigned char* ent = (unsigned char*)PrivateOf(s);
        V3 at = Origin(s);
        if (!ent || !Readable(ent, HURRICANE_COURSE + 12) || players.empty())
            continue;
        int serial = ((int*)s)[1]; // (edict_t's serial number)
        auto c = std::find_if(chases.begin(), chases.end(), [&](const Chase& x) { return x.storm == s; });
        if (c == chases.end())
            c = chases.insert(chases.end(), Chase{ s, serial, 0, 0 });
        else if (c->serial != serial) // another one in its place
            *c = Chase{ s, serial, 0, 0 };
        void* prey = nullptr;
        for (void* p : players)
            if (SfIndex(p) == c->prey)
                prey = p;
        if (!prey || now >= c->until || c->until - now > CHASE + 1.0f)
        {
            // the nearest one first, then anyone but the one it was after
            std::vector<void*> others;
            for (void* p : players)
                if (p != prey)
                    others.push_back(p);
            if (c->prey && !others.empty())
                prey = others[rand() % others.size()];
            else if (!c->prey)
                prey = *std::min_element(players.begin(), players.end(), [&](void* a, void* b) { return Len2D(Origin(a) - at) < Len2D(Origin(b) - at); });
            c->prey = SfIndex(prey);
            c->until = now + CHASE;
            if (turns++ < 20)
                Log("ZSRift: a hurricane goes after player %d, %.0f u away (%d alive)", c->prey, Len2D(Origin(prey) - at), (int)players.size());
        }
        float best = Len2D(Origin(prey) - at);
        V3 to = Origin(prey) - at;
        float* course = (float*)(ent + HURRICANE_COURSE);
        if (best > OVER || (course[0] == 0.0f && course[1] == 0.0f))
        {
            course[0] = best > 1.0f ? to.x / best : 1.0f;
            course[1] = best > 1.0f ? to.y / best : 0.0f;
        }
        course[2] = 0.0f;
        if (best > CLOSE)
            continue;
        float up = F<float>(Vars(prey), EV_ABSMIN + 8) - at.z;
        if (up > -4.0f && up < 4.0f)
            continue;
        if (told++ < 20)
            Log("ZSRift: a hurricane %.0f u from a player, %.0f u off their floor: brought to it", best, -up);
        float o[3] = { at.x, at.y, at.z + (std::max)(-CLIMB, (std::min)(CLIMB, up)) };
        ((SfUtilSetOriginFn)(MP_UTIL_SET_ORIGIN + g_mpDelta))(Vars(s), o);
    }
}

// The route choice after each round ("Select Route": CNextMapSelectDlg in client.dll). The rules' Think runs the vote
// (0x10769950) from rules +0x224 = 1: at +0x230 it opens it (message 9, 0: show the window) for the vote time (the
// value 0x1071ee50 returns from 0x11e439e8), counts the players' "zsrift_nextmap <n>" (their entries in the std::map
// at rules +0x244, user ID -> choice, 0 = no vote yet; ClientCommand 0x10769080 only fills entries that are there),
// sends the progress each second (9, seconds), ends it when more than half voted or the time is up (10), picks the
// route most voted (ties at random, 1 or 2) and shows it (11), then sets the round's restart time (round +0x240). It
// stops if a restart is due (0x1149a300: round +0x240 set and passed). Two things only Nexon's servers did: starting
// it (the voters' entries, state 1) and message 8, which sets the window up (float end time, byte vote seconds, byte
// 1 if the next round is the boss's). botassist does them when it clears a round that isn't the last: it takes the
// round's restart away (the vote sets it again) and starts the vote 2 s later. The route picked is the game's: the
// next zone is still drawn by the round manager (0x1135cef0), as it always was offline.
static const DWORD MP_ZSR_VOTE_TIME = 0x1071ee50, MP_ZSR_VOTE_TIME_OBJ = 0x11e439e8, MP_ZSR_MAP_AT = 0x1073a800,
                   MP_ZSR_MSG_ID = 0x121d2a90, MP_ENG_MSG_BEGIN = 0x121d3b1c, MP_ENG_MSG_END = 0x121d3b20,
                   MP_ENG_WRITE_BYTE = 0x121d3b24, MP_ENG_WRITE_FLOAT = 0x121d3b38;

static float ZsrVoteSeconds();
static float g_zsrVoteStarted = 0; // when botassist started the last vote (0: none to watch)

// the vote must give the round its restart: if it hasn't long after its time, the round restarts anyway
static void ZsrWatchRouteVote(unsigned char* rules, unsigned char* cso)
{
    if (!g_zsrVoteStarted)
        return;
    float now = Now();
    if (*(float*)(cso + 0x240) != 0.0f)
    {
        g_zsrVoteStarted = 0; // the vote set it
        return;
    }
    if (now - g_zsrVoteStarted < ZsrVoteSeconds() + 20.0f && now >= g_zsrVoteStarted)
        return;
    *(float*)(cso + 0x240) = now + 3.0f;
    Log("ZSRift: the route vote didn't end (vote state %d): the next round starts anyway", *(int*)(rules + 0x224));
    *(int*)(rules + 0x224) = 0;
    g_zsrVoteStarted = 0;
}

static float ZsrVoteSeconds()
{
    __try
    {
        typedef float(__thiscall * TimeFn)(void*);
        float t = ((TimeFn)(MP_ZSR_VOTE_TIME + g_mpDelta))((void*)(MP_ZSR_VOTE_TIME_OBJ + g_mpDelta));
        return t > 1.0f && t < 120.0f ? t : 15.0f;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 15.0f;
    }
}

static bool ZsrAddVoter(unsigned char* rules, int id)
{
    __try
    {
        typedef int*(__thiscall * AtFn)(void* map, int* key);
        int* v = ((AtFn)(MP_ZSR_MAP_AT + g_mpDelta))(rules + 0x244, &id);
        if (v)
            *v = 0;
        return v != nullptr;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

static bool ZsrStartRouteVote(unsigned char* rules, unsigned char* cso, bool boss)
{
    int state = *(int*)(rules + 0x224);
    if (state >= 1 && state <= 3)
        return false; // one running (4: the last one is over)
    float now = Now(), secs = ZsrVoteSeconds();
    int voters = 0;
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        int f = F<int>(Vars(e), EV_FLAGS);
        if ((f & FL_CLIENT) && !(f & FL_FAKECLIENT) && ZsrAddVoter(rules, F<int>(Vars(e), ZSR_USER_ID)))
            voters++;
    });
    if (!voters)
        return false;
    __try
    {
        typedef void (*BeginFn)(int, int, const float*, void*);
        typedef void (*EndFn)();
        typedef void (*ByteFn)(int);
        typedef void (*FloatFn)(float);
        BeginFn begin = *(BeginFn*)(MP_ENG_MSG_BEGIN + g_mpDelta);
        EndFn end = *(EndFn*)(MP_ENG_MSG_END + g_mpDelta);
        ByteFn byte = *(ByteFn*)(MP_ENG_WRITE_BYTE + g_mpDelta);
        FloatFn flt = *(FloatFn*)(MP_ENG_WRITE_FLOAT + g_mpDelta);
        begin(2 /* MSG_ALL */, *(int*)(MP_ZSR_MSG_ID + g_mpDelta), nullptr, nullptr);
        byte(8);
        flt(now + 2.0f + secs);
        byte((int)secs);
        byte(boss ? 1 : 0);
        end();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        Log("ZSRift: the route window's setup message FAILED");
        return false;
    }
    *(float*)(cso + 0x240) = 0.0f; // no restart until the vote sets it
    *(float*)(rules + 0x230) = now + 2.0f;
    *(int*)(rules + 0x224) = 1;
    g_zsrVoteStarted = now;
    Log("ZSRift: route vote for the next round%s: %d voters, %.0f s", boss ? " (the boss's)" : "", voters, secs);
    return true;
}

// The surrender (ESC > Surrender: GameUI "GameGiveUp" sends "zsrift_gamevote"). The rules run it themselves: their
// ClientCommand (0x10769080) starts a vote of the people in the match (alone, they surrender at once; allowed 420 s
// after the match began (0x10761e00) and not in a round's first seconds (0x10761d40), messages 0x12..0x18 to the
// window) and their Think (0x10762010) counts it: more than half yes -> rules +0x219 = 1 and CheckWinConditions
// (vfunc 0x100), a stub here (0x10658290: return 1), so the match went on. botassist ends it as the round manager's
// RoundEnd (0x1135f190) ends a cleared rift: game over (round +0x27d), each player's record (0x1146d940, thiscall
// on the manager's +0x1378, the player), the rules' match end (vfunc 0x27c), TerminateRound(5 s, 2: the zombies won).
static const DWORD MP_ZSR_PLAYER_RECORD = 0x1146d940;
static bool ZsrEndSurrenderedSeh(unsigned char* rules, unsigned char* cso, void* rec, void** players, int n)
{
    __try
    {
        cso[0x27d] = 1;
        typedef void(__thiscall * RecordFn)(void*, void*);
        for (int i = 0; rec && i < n; i++)
            ((RecordFn)(MP_ZSR_PLAYER_RECORD + g_mpDelta))(rec, players[i]);
        typedef void(__thiscall * EndFn)(void*);
        ((EndFn)(*(DWORD*)(*(DWORD*)rules + 0x27c)))(rules);
        typedef void(__cdecl * TerminateFn)(float, int);
        ((TerminateFn)(MP_TERMINATE_ROUND + g_mpDelta))(5.0f, 2);
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

static bool ZsrEndSurrendered(unsigned char* rules, unsigned char* cso, unsigned char* zsm)
{
    void* players[64];
    int n = 0;
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        void* p = PrivateOf(e);
        if ((F<int>(Vars(e), EV_FLAGS) & FL_CLIENT) && p && n < 64)
            players[n++] = p;
    });
    void* rec = zsm && Readable(zsm + 0x1378, 4) ? *(void**)(zsm + 0x1378) : nullptr;
    return ZsrEndSurrenderedSeh(rules, cso, rec, players, n);
}

// The result screen at the match's end (CGameClearInfo in client.dll: "Stage Clear" or "Failed" with the time). The
// rules' vote think (0x10769950) sends it once the match is over (round +0x27d) and rules +0x220 is 1: message 14,
// byte rules +0x219 (0 cleared, else failed: the surrender sets it), float rules +0x214 (the time, seconds); then
// +0x220 = 2. Nothing here set +0x220 or the time (Nexon's servers did): botassist does when the rift is cleared
// (botassist clears its last round) or when the match ends without it (everyone dead, the time up, a surrender).
// Its level and trait EXP ("Difficulty Unlocked", "Trait EXP Obtained") come from CSNZ_Server (UMsg 86): POST
// /api/zsrift/result {cleared} has it pay the match's trait EXP and send them (manager/zsriftmanager.cpp OnRiftResult).
static volatile LONG g_zsrResultSending = 0;
static int g_zsrResultCleared = 0;
static DWORD WINAPI ReportZSRiftResult(LPVOID)
{
    char body[32];
    snprintf(body, sizeof(body), "{\"cleared\":%d}", g_zsrResultCleared);
    // after the rift clear's report (its unlocked levels are part of the screen)
    for (int i = 0; i < 40 && g_zsrClearSending; i++)
        Sleep(100);
    for (int attempt = 0; attempt < 3; attempt++)
    {
        std::string reply;
        if (HttpPost(L"/api/zsrift/result", body, &reply))
        {
            Log("ZSRift: result screen values asked for (%s)", reply.substr(0, 200).c_str());
            break;
        }
        Sleep(1000);
    }
    InterlockedExchange(&g_zsrResultSending, 0);
    return 0;
}

static void ZsrResultScreen(unsigned char* rules, unsigned char* cso, bool cleared, float start)
{
    if (*(int*)(rules + 0x220) != 0)
        return; // already set (or shown)
    float now = Now();
    float t = start > 0 && now > start ? now - start : 0.0f;
    *(float*)(rules + 0x214) = t;
    if (cleared)
        rules[0x219] = 0;
    else if (!rules[0x219])
        rules[0x219] = 1;
    *(int*)(rules + 0x220) = 1;
    if (InterlockedCompareExchange(&g_zsrResultSending, 1, 0) == 0)
    {
        g_zsrResultCleared = cleared ? 1 : 0;
        if (HANDLE h = CreateThread(nullptr, 0, ReportZSRiftResult, nullptr, 0, nullptr))
            CloseHandle(h);
        else
            InterlockedExchange(&g_zsrResultSending, 0);
    }
    Log("ZSRift: result screen: %s in %d:%02d", cleared ? "cleared" : rules[0x219] ? "failed" : "?", (int)t / 60,
        (int)t % 60);
}

// The players' health on the mode's HUD (the party panel at the top left, CPlayerStateGroup) and the scoreboard's HP
// column: both read client.dll's player table (0x03de9230 + index * 0x298, byte +0x74), which only the "HPInfo"
// message fills (client 0x02a5d670: byte player index, byte health %; 0 = "Dead"). Other modes' player modules send
// it (mp 0x108b0fd0: health / max health * 100); the rift never did. botassist sends it for everyone, on a change
// and every 3 s.
static const DWORD MP_HPINFO_MSG = 0x121d29f0, MP_ENG_WRITE_SHORT = 0x121d3b2c, MP_ENG_WRITE_LONG = 0x121d3b30;
static void ZsrSendHp(int index, int pct)
{
    __try
    {
        typedef void (*BeginFn)(int, int, const float*, void*);
        typedef void (*EndFn)();
        typedef void (*ByteFn)(int);
        int id = *(int*)(MP_HPINFO_MSG + g_mpDelta);
        if (id <= 0)
            return;
        (*(BeginFn*)(MP_ENG_MSG_BEGIN + g_mpDelta))(2 /* MSG_ALL */, id, nullptr, nullptr);
        (*(ByteFn*)(MP_ENG_WRITE_BYTE + g_mpDelta))(index);
        (*(ByteFn*)(MP_ENG_WRITE_BYTE + g_mpDelta))(pct);
        (*(EndFn*)(MP_ENG_MSG_END + g_mpDelta))();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

static void ZsrHealthInfo()
{
    static int last[33];
    static float full = 0;
    float now = Now();
    bool all = now >= full || now < full - 10.0f;
    if (all)
        full = now + 3.0f;
    bool sent[33] = { false };
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        unsigned char* v = Vars(e);
        if (!(F<int>(v, EV_FLAGS) & FL_CLIENT) || !g_IndexOfEdict)
            return;
        int i = g_IndexOfEdict(e);
        if (i < 1 || i > 32)
            return;
        float hp = F<float>(v, EV_HEALTH), max = F<float>(v, 0x1dc);
        int pct = F<int>(v, EV_DEADFLAG) != 0 || hp <= 0 ? 0 : (int)(hp / (max > 0 ? max : 100.0f) * 100.0f + 0.5f);
        pct = pct < 0 ? 0 : pct > 100 ? 100 : pct;
        if (pct == 0 && hp > 0 && F<int>(v, EV_DEADFLAG) == 0)
            pct = 1; // alive is never "Dead"
        sent[i] = true;
        if (!all && last[i] == pct + 1)
            return;
        last[i] = pct + 1;
        ZsrSendHp(i, pct);
    });
    for (int i = 1; i <= 32; i++)
        if (!sent[i])
            last[i] = 0; // a slot that comes back is sent again
}

// The scoreboard's "Trait Level": client.dll looks a player up (0x028dfb30) by the user ID of its player info
// (0x03de89b8 + index * 0x18, from the engine) in the levels message 0x10 (byte count, then u32 ID + u16 sum of the 9
// levels) that the rules send whenever levels change (0x10767e80). Bots are in the rules' map under botassist's own
// IDs (ZsrUserId), which the client doesn't know: every 3 s botassist sends the message again with each bot under the
// ID the client has for it (when it has one of its own), so their levels show.
static const DWORD CL_PLAYER_INFO = 0x03de89b8, CL_IMAGE_BASE = 0x1900000;
static void ZsrSendLevelRows(const int* ids, const int* sums, int n)
{
    __try
    {
        typedef void (*BeginFn)(int, int, const float*, void*);
        typedef void (*EndFn)();
        typedef void (*IntFn)(int);
        IntFn byte = *(IntFn*)(MP_ENG_WRITE_BYTE + g_mpDelta), shrt = *(IntFn*)(MP_ENG_WRITE_SHORT + g_mpDelta),
              lng = *(IntFn*)(MP_ENG_WRITE_LONG + g_mpDelta);
        (*(BeginFn*)(MP_ENG_MSG_BEGIN + g_mpDelta))(2, *(int*)(MP_ZSR_MSG_ID + g_mpDelta), nullptr, nullptr);
        byte(0x10);
        byte(n);
        for (int k = 0; k < n; k++)
        {
            lng(ids[k]);
            shrt(sums[k]);
        }
        (*(EndFn*)(MP_ENG_MSG_END + g_mpDelta))();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

static void ZsrScoreboardLevels(unsigned char* rules)
{
    static float next = 0;
    float now = Now();
    if (now < next && now > next - 10.0f)
        return;
    next = now + 3.0f;
    HMODULE client = GetModuleHandleA("client.dll");
    if (!client || !g_IndexOfEdict)
        return;
    DWORD cl = (DWORD)client - CL_IMAGE_BASE;
    struct Row { int id, sum; };
    std::vector<Row> rows;
    bool needed = false;
    static std::string reported;
    std::string seen;
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        unsigned char* v = Vars(e);
        int f = F<int>(v, EV_FLAGS);
        if (!(f & FL_CLIENT))
            return;
        int i = g_IndexOfEdict(e);
        if (i < 1 || i > 32)
            return;
        bool bot = (f & FL_FAKECLIENT) != 0;
        int key = bot ? ZSR_BOT_ID + i : F<int>(v, ZSR_USER_ID);
        int lv[ZSR_STATS] = { 0 };
        if (!ZsrLevelsOf(rules, key, lv))
            return;
        int sum = 0;
        for (int k = 0; k < ZSR_STATS; k++)
            sum += lv[k] > 0 ? lv[k] : 0;
        int clientId = Readable((void*)(cl + CL_PLAYER_INFO + i * 0x18), 4) ? *(int*)(cl + CL_PLAYER_INFO + i * 0x18) : 0;
        if (bot)
        {
            char b[48];
            snprintf(b, sizeof(b), " %d:%d", i, clientId);
            seen += b;
        }
        bool dup = false;
        for (auto& r : rows)
            dup |= r.id == clientId;
        if (bot && clientId != 0 && !dup && clientId != key)
        {
            needed = true;
            key = clientId;
        }
        rows.push_back({ key, sum });
    });
    if (seen != reported)
    {
        reported = seen;
        Log("ZSRift: the client's IDs for the bots (index:ID):%s", seen.c_str());
    }
    if (!needed || rows.empty() || rows.size() > 255)
        return;
    int ids[255], sums[255], n = 0;
    for (auto& r : rows)
        ids[n] = r.id, sums[n++] = r.sum;
    ZsrSendLevelRows(ids, sums, n);
}

// Bots' ammo: what they buy comes with one magazine here (the "primammo" they buy after it doesn't take), so after a
// few seconds of shooting the game's bot AI draws the knife. Every 4 s each living bot gets its ammo back as the
// game's own buy gives it (0x113f21a0 under the player's own-buy flag +0x18b4, money put back after).
static const DWORD MP_ZSR_BUY_ITEM = 0x113f21a0;
static void ZsrFillAmmo(unsigned char* pl)
{
    __try
    {
        typedef int(__cdecl * BuyFn)(void*, const char*);
        BuyFn buy = (BuyFn)(MP_ZSR_BUY_ITEM + g_mpDelta);
        int* money = (int*)(pl + 0xca8);
        int had = *money;
        unsigned char was = pl[0x18b4];
        pl[0x18b4] = 1;
        *money = 16000;
        for (int k = 0; k < 3; k++)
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

static void ZsrBotsAmmo()
{
    static float next = 0;
    float now = Now();
    if (now < next && now > next - 10.0f)
        return;
    next = now + 4.0f;
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        int f = F<int>(Vars(e), EV_FLAGS);
        unsigned char* pl = (unsigned char*)PrivateOf(e);
        if ((f & FL_CLIENT) && (f & FL_FAKECLIENT) && pl && Alive(e) && Readable(pl + 0x18b4, 1))
            ZsrFillAmmo(pl);
    });
}

static void ZSRiftWatch()
{
    static float next = 0;
    static std::string last;
    static void* clearsRules = nullptr; // the rules object the count below belongs to (a new one each map)
    static int clears = 0;              // rounds this match cleared (botassist clears every one of them)
    static void* startRules = nullptr;  // the rules object the match start below belongs to
    static float matchStart = 0;        // when its first round began (the result screen's time)
    if (!g_mpDelta || !g_pGlobals || !*g_pGlobals || g_edictToVars < 0 || GameMode() != 59)
        return;
    ZsrEventsFrame();
    ZsrSteerHurricanes();
    float now = Now();
    if (now >= next - 10.0f && now < next)
        return;
    next = now + 1.0f;
    unsigned char* cso = *(unsigned char**)(MP_CSO_RULES + g_mpDelta);
    unsigned char* r = *(unsigned char**)(MP_GAMERULES + g_mpDelta);
    if (!r || !Readable(r, 0x2d0) || !cso || !Readable(cso, 0x560))
        return;
    HookZsrKillMoney();
    ZsrBotTraits(r);
    if (cso[0x27c] == 1)
    {
        ZsrHealthInfo();
        ZsrScoreboardLevels(r);
        ZsrBotsAmmo();
    }
    static bool wasOver = false;
    if (r != startRules || (wasOver && !cso[0x27d]))
        startRules = r, matchStart = 0; // a new map, or a new match after the last one
    wasOver = cso[0x27d] != 0;
    if (!matchStart && cso[0x27c] == 1 && !cso[0x27d])
        matchStart = now;
    if (cso[0x27d] && matchStart)
        ZsrResultScreen(r, cso, false, matchStart); // over without the rift cleared (no-op once it is set)
    int monsters = 0, players = 0;
    std::map<std::string, int> classes;
    std::string health;
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        unsigned char* v = Vars(e);
        int flags = F<int>(v, EV_FLAGS);
        char h[96];
        if (flags & FL_CLIENT)
        {
            players++;
            snprintf(h, sizeof(h), " '%s' %.0f/%.0f", String(F<int>(v, EV_NETNAME)), F<float>(v, EV_HEALTH),
                     F<float>(v, EV_ARMORVALUE));
            health += h;
        }
        else if ((flags & FL_MONSTER) && F<float>(v, EV_HEALTH) > 0)
        {
            if (monsters++ < 3)
            {
                snprintf(h, sizeof(h), " %s %.0f", ClassName(e), F<float>(v, EV_HEALTH));
                health += h;
            }
            classes[ClassName(e)]++;
        }
    });
    int mode = -1, v318 = -1, v214 = -1;
    MatchIface(mode, v318, v214);
    // start the match once the intro time is over (+4 0) when the game won't
    static float introOver = -1;
    if (cso[0x27c] || cso[0x27d] || cso[0x534] || *(int*)(cso + 4) || v318 > 0 || *(DWORD*)r != 0x1178504C + g_mpDelta)
        introOver = -1;
    else if (introOver < 0 || now < introOver)
        introOver = now;
    else if (now - introOver >= 3.0f)
    {
        introOver = -1;
        bool ok = ZSRiftStart(cso);
        clears = 0;
        Log("ZSRift: the match didn't start by itself (room-match check 0x318 off): started it%s", ok ? "" : " - FAILED");
    }
    // clear the round once its kills reach the target
    unsigned char* zsm = *(unsigned char**)(cso + 0xc);
    int target = zsm && Readable(zsm, 0x1300) ? ZSRiftTarget(zsm) : -1;
    // the surrender vote passed (rules +0x219), but the game's CheckWinConditions is a stub: the match ends here
    if (r[0x219] && cso[0x27c] == 1 && !cso[0x27d] && *(DWORD*)r == 0x1178504C + g_mpDelta)
    {
        bool ok = ZsrEndSurrendered(r, cso, zsm && Readable(zsm, 0x1380) ? zsm : nullptr);
        ZsrResultScreen(r, cso, false, matchStart);
        Log("ZSRift: the players surrendered: match over%s", ok ? "" : " - FAILED");
    }
    if (cso[0x27c] == 1 && !cso[0x27d] && !*(int*)(cso + 4) && *(DWORD*)r == 0x1178504C + g_mpDelta && target > 0 &&
        *(int*)(r + 0x284) >= target && !zsm[0x12c8])
    {
        bool ok = ZSRiftClearRound(zsm);
        if (r != clearsRules)
        {
            clearsRules = r;
            clears = 0;
        }
        clears += ok;
        int total = *(int*)(zsm + 0x290);
        Log("ZSRift: round %d of %d cleared (area %d of the map's; %d of %d kills; %d rounds before it)%s", clears, total,
            *(short*)(zsm + 0x288), *(int*)(r + 0x284), target, *(int*)(cso + 0x4cc), ok ? "" : " - FAILED"); // (areas are drawn: 6, 8, 4...)
        // the next round: the players choose the route (the boss's before the last one)
        if (ok && total > 0 && clears < total)
            ZsrStartRouteVote(r, cso, clears == total - 1);
        // the boss round was the last one: the rift is cleared
        if (ok && total > 0 && clears == total)
            ZsrResultScreen(r, cso, true, matchStart);
        if (ok && total > 0 && clears == total && InterlockedCompareExchange(&g_zsrClearSending, 1, 0) == 0)
        {
            g_zsrClearDifficulty = v214;
            g_zsrClearRounds = clears;
            HANDLE t = CreateThread(nullptr, 0, ReportZSRiftClear, nullptr, 0, nullptr);
            if (t)
                CloseHandle(t);
            else
                InterlockedExchange(&g_zsrClearSending, 0);
        }
    }
    ZsrWatchRouteVote(r, cso);
    if (cso[0x27c] == 1)
        ZSRiftRespawnBots(now);
    char buf[1024];
    snprintf(buf, sizeof(buf),
             "rules %s, round %s: started(+27c) %d over(+27d) %d +4 %d +240 %.1f start(+248) %.1f freeze(+250) %d +254 "
             "%d +274 %d +2de %d +534 %d +556 %d +214 %d; rules phase(+21c) %d vote(+224) %d +23c %.1f +240 %.1f +284 %d "
             "+20c %.1f +211 %d +218 %d; iface mode %d 0x318 %d 0x214 %d; %d monsters, %d clients; round %d, target %d, "
             "%d played of %d",
             VtName(r).c_str(), cso == r ? "= rules" : VtName(cso).c_str(), cso[0x27c], cso[0x27d], *(int*)(cso + 4),
             *(float*)(cso + 0x240), *(float*)(cso + 0x248), *(int*)(cso + 0x250), *(int*)(cso + 0x254),
             *(int*)(cso + 0x274), cso[0x2de], cso[0x534], cso[0x556], cso[0x214], *(int*)(r + 0x21c),
             *(int*)(r + 0x224), *(float*)(r + 0x23c), *(float*)(r + 0x240), *(int*)(r + 0x284), *(float*)(r + 0x20c),
             r[0x211], r[0x218], mode, v318, v214, monsters, players, zsm ? *(short*)(zsm + 0x288) : -1, target,
             *(int*)(cso + 0x4cc), zsm ? *(int*)(zsm + 0x290) : -1);
    // logged when the round or the rift's phase changes (not on every kill)
    char key[96];
    snprintf(key, sizeof(key), "%d %d %d %d %d %d %d %d %d %d", cso[0x27c], cso[0x27d], *(int*)(cso + 4), cso[0x534],
             *(int*)(r + 0x21c), *(int*)(r + 0x224), v318, v214, target, *(int*)(cso + 0x4cc));
    std::string state = key;
    if (state != last)
    {
        std::string names;
        for (auto& c : classes)
            names += " " + c.first + " x" + std::to_string(c.second);
        char levels[600];
        ZSRiftLevels(r, levels, sizeof(levels));
        Log("ZSRift %.1f: %s%s; levels%s; health/armor%s", now, buf, names.c_str(), levels, health.c_str());
        last = state;
    }
}
