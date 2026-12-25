// botassist: Zombie 4: Darkness (mode 29, ZB4). Included by botassist.cpp at this point (one translation unit: it uses the shared helpers
// defined before it). Only runs in its own mode: Z4Watch returns unless GameMode() == MODE_Z4, Z4BotSkills is called only in that mode.

// ---------------------------------------------------------------- Zombie 4: Darkness (mode 29)
// CSOGameRulesZombie4Reboot (vtable 0x11968564). A zombie killed at night falls into a groggy state (player +0x2eef,
// entered at 0x11465b00 from CBasePlayer::Killed) and gets up 5 s later (the rules' death think, vfunc 0x118,
// 0x11462970). A zombie killed by day dies and respawns 7 s later (rules vfunc 0x1d4) through
// CBasePlayer::PlayerDeathThink (0x114c3cb0) -> respawn (0x113fa200, cdecl pev, copy corpse), unless the lethal hit
// came from a human with Concentrated Fire on (attacker +0x2ef8) by day and not from a grenade: the rules' damage
// hook (vfunc 0x1b8, 0x11462340) then sets victim +0x2ee8 = 1 and the "can respawn" check (0x114bdf00) lets it die
// for good. Day / night: rules +0x6e8 (1 = night), copied to each player's +0x2eec.
// The human skills are client commands handled by the rules' ClientCommand (vfunc 0x24, 0x11461460):
// "zb4 AdrShot" = Concentrated Fire (key 6: needs adrenaline +0x2f10 >= 30 of 100, burns it until it is gone),
// "zb4 Kick" = kick (key 5: along the view, knocks a zombie back; on a groggy zombie it takes some of its max health
// and gives adrenaline).
static const int MODE_Z4 = 29;
static const DWORD MP_Z4_VTABLE = 0x11968564, MP_RESPAWN = 0x113fa200;
static const int Z4_ZOMBIE = 0x2166, Z4_FINAL = 0x2ee8, Z4_GROGGY = 0x2eef, Z4_NIGHT = 0x2eec, Z4_ADRSHOT = 0x2ef8,
                 Z4_ADRENALINE = 0x2f10, Z4_RULES_NIGHT = 0x6e8;

static bool Z4Night()
{
    unsigned char* r = *(unsigned char**)(MP_GAMERULES + g_mpDelta);
    return r && Readable(r, 0x6f0) && *(DWORD*)r == MP_Z4_VTABLE + g_mpDelta && *(short*)(r + Z4_RULES_NIGHT) == 1;
}

static std::string Z4DeadState(void* e)
{
    unsigned char* v = Vars(e);
    unsigned char* p = (unsigned char*)PrivateOf(e);
    char buf[240];
    snprintf(buf, sizeof(buf), "dead flag %d, health %.0f, killed for good +0x2ee8 %d, groggy %d, night %d, died at %.1f / "
             "+0xf78 %.1f, next think %.1f, joining +0xcc0 %d, team %d",
             F<int>(v, EV_DEADFLAG), F<float>(v, EV_HEALTH), p ? *(int*)(p + Z4_FINAL) : -1, p ? p[Z4_GROGGY] : -1,
             p ? *(short*)(p + Z4_NIGHT) : -1, p ? *(float*)(p + 0xf74) : -1.0f, p ? *(float*)(p + 0xf78) : -1.0f,
             F<float>(v, 0x114), p ? *(int*)(p + 0xcc0) : -1, p ? *(int*)(p + 0x6c) : -1);
    return buf;
}

static bool Z4Respawn(void* e)
{
    __try
    {
        typedef void(__cdecl * RespawnFn)(void* pev, int copyCorpse);
        unsigned char* v = Vars(e);
        *(int*)(v + 0x1a4) = 0;          // pev->button, as PlayerDeathThink leaves it
        *(float*)(v + 0x114) = -1.0f;    // pev->nextthink
        ((RespawnFn)(MP_RESPAWN + g_mpDelta))(v, 0);
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

// Tougher zombies: health +30 %, armor x2. The rules' MakeZombie (vfunc 0x28c, 0x11461f40, thiscall rules, player,
// infector, class) sets them: a first zombie gets the match's zombie health (CSO match +0x218: players / first zombies
// x 1000) and 1000 armor; an infected human gets half its infector's health (at least 2000) and armor (at least 500),
// x the class's night factor at night. The result goes to the player's base health +0x2e8c (what a respawn, the end
// of the groggy state and the night bonus start from), pev health 0x178 / max health 0x1dc and armor 0x1e8. A first
// zombie is scaled; an infected one already inherits its (scaled) infector's half, so only the floors are scaled
// (2000 -> 2600 health, 500 -> 1000 armor), or the bonus would compound down the chain of infections.
static const float Z4_HEALTH_SCALE = 1.3f, Z4_ARMOR_SCALE = 2.0f;
static const DWORD MP_Z4_MAKE_ZOMBIE = 0x11461f40;
typedef void(__fastcall* Z4MakeZombieFn)(void* rules, void* edx, void* player, void* infector, int cls);
static Z4MakeZombieFn g_Z4MakeZombie;

static void __fastcall HookedZ4MakeZombie(void* rules, void* edx, void* player, void* infector, int cls)
{
    float infHealth = 0, infArmor = 0;
    __try
    {
        if (infector)
        {
            unsigned char* iv = *(unsigned char**)((unsigned char*)infector + 8);
            infHealth = *(float*)(iv + 0x178);
            infArmor = *(float*)(iv + 0x1e8);
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        infector = nullptr;
    }
    g_Z4MakeZombie(rules, edx, player, infector, cls);
    __try
    {
        unsigned char* p = (unsigned char*)player;
        unsigned char* v = *(unsigned char**)(p + 8);
        float health = *(float*)(p + 0x2e8c), armor = *(float*)(v + 0x1e8);
        bool scaleHealth = !infector || infHealth * 0.5f < 2000.0f;
        bool scaleArmor = !infector || infArmor * 0.5f < 500.0f;
        if (scaleHealth)
        {
            float k = Z4_HEALTH_SCALE * ZombieHealthScale(); // (and the room's zombie health)
            *(float*)(p + 0x2e8c) = health * k;
            *(float*)(v + 0x178) = *(float*)(v + 0x178) * k;
            *(float*)(v + 0x1dc) = *(float*)(p + 0x2e8c);
        }
        if (scaleArmor)
            *(float*)(v + 0x1e8) = armor * Z4_ARMOR_SCALE;
        static int reports = 0;
        if (reports++ < 40)
            Log("ZB4: '%s' turns zombie (%s): health %.0f -> %.0f, armor %.0f -> %.0f", String(*(int*)(v + EV_NETNAME)),
                infector ? "infected" : "first zombie", health, *(float*)(p + 0x2e8c), armor, *(float*)(v + 0x1e8));
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

// The zombie classes a bot can get (issue #175: bots were only ever Normal, Light or Heavy). MakeZombie gives a bot a
// random class itself: player vfunc 0x21c (is a bot) -> RANDOM_LONG(0, 2) into player +0x218e, so Night Stalker (3)
// and Spin Diver (4) never came up (z4 class models, 0x11d3c7f0: 0 normal, 1 light, 2 heavy, 3 hide, 4 humpback; a
// person needs item z4seta for 3 and 4). The upper bound (push 2 at MakeZombie +0x30) becomes 4.
static const int Z4_CLASSES = 5;
static void Z4BotClasses()
{
    unsigned char* at = (unsigned char*)(MP_Z4_MAKE_ZOMBIE + g_mpDelta);
    static const unsigned char before[] = { 0x85, 0xc0, 0x74, 0x10, 0xa1 }, after[] = { 0x6a, 0x02, 0x6a, 0x00, 0xff, 0xd0 };
    if (!Readable(at, 0x40) || memcmp(at + 0x26, before, sizeof(before)) || memcmp(at + 0x2f, after, sizeof(after)))
    {
        Log("ZB4: bots' zombie classes NOT widened (unexpected code)");
        return;
    }
    DWORD old;
    VirtualProtect(at + 0x30, 1, PAGE_EXECUTE_READWRITE, &old);
    at[0x30] = Z4_CLASSES - 1;
    VirtualProtect(at + 0x30, 1, old, &old);
    FlushInstructionCache(GetCurrentProcess(), at + 0x30, 1);
    Log("ZB4: bots get any of the %d zombie classes (Night Stalker and Spin Diver too)", Z4_CLASSES);
}

static void HookZ4MakeZombie()
{
    static bool tried = false;
    if (tried)
        return;
    tried = true;
    void** slot = (void**)(MP_Z4_VTABLE + g_mpDelta + 0x28c);
    if (Readable(slot, 4) && *slot == (void*)(MP_Z4_MAKE_ZOMBIE + g_mpDelta))
    {
        g_Z4MakeZombie = (Z4MakeZombieFn)*slot;
        PatchSlot(slot, (void*)HookedZ4MakeZombie);
    }
    Log("ZB4: %s", g_Z4MakeZombie ? "zombies get +30 % health and x2 armor" : "zombie health NOT hooked (unexpected code)");
    Z4BotClasses();
}

// Every dead zombie that wasn't killed for good should be up again within seconds (groggy 5 s, dead 7 s): one still
// down well after that goes through the game's own death think, then its respawn, and the log tells its state.
struct Z4Dead
{
    float since = 0, lastTry = 0;
    int tries = 0;
};
static std::map<void*, Z4Dead> g_z4Dead;

// Two HE grenades for a human when the buy window closes (issue 329). Every other zombie mode does it (0x11456a80, from
// their ClientCommand): with no other explosive in the grenade slot, one or two "weapon_hegrenade" until there are two.
// This mode's ClientCommand (0x11461460) only knows its own commands, so the player kept what the set had: one, or none
// with a flashbang or a smoke grenade. Once a round for each player. With one of those two it's a single HE beside it (issue 329).
static const DWORD MP_WEAPON_INFO = 0x121d3d18, MP_WEAPON_TYPES = 0x122072dc;
static int Z4Grenades(unsigned char* p) // how many HE there are to give
{
    __try
    {
        auto info = (*(void***(__cdecl**)())(MP_WEAPON_INFO + g_mpDelta))();
        if (!info)
            return 0;
        typedef bool(__fastcall * KindFn)(void*, void*, int, int);
        typedef int(__fastcall * AmmoFn)(void*, void*, const char*);
        auto slot = *(int**)(p + 0xff8);
        bool other = false; // a flashbang or a smoke grenade
        unsigned char* item = slot && slot[1] ? *(unsigned char**)(p + 0xffc) : nullptr;
        for (int i = 0; item && i < 16; i++)
        {
            int id = *(int*)(item + 0xe4), kind = *(int*)(MP_WEAPON_TYPES + g_mpDelta + id * 0x2c);
            if (((KindFn)(*info)[0x18 / 4])(info, nullptr, id, kind) && kind == 1)
                return 0;
            other = other || id == 25 || id == 9;
            auto next = *(int**)(item + 0xd8);
            item = next && next[1] ? *(unsigned char**)(item + 0xdc) : nullptr;
        }
        int ammo = ((AmmoFn)(*info)[0x20 / 4])(info, nullptr, "HEGrenade");
        int has = ammo < 0 ? -1 : *(int*)(p + 0x1034 + ammo * 4);
        return has == 0 ? (other ? 1 : 2) : has == 1 && !other ? 1 : 0;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

// a set comes as one cl_prebuy with everything in it, and no client_buy_close after it
static std::map<void*, float> g_z4Bought; // when to look at each one's grenades: the game hasn't bought them yet
static void Z4PlayerCommand(void* e, const std::string& c)
{
    if (GameMode() == MODE_Z4 && (c == "client_buy_close" || c == "cl_prebuy" || c == "cl_rebuy"))
        g_z4Bought[e] = Now() + 0.3f;
}

static void Z4GiveGrenades(void* e)
{
    static std::map<void*, float> given; // the round's start, for each one who has had them
    auto p = (unsigned char*)PrivateOf(e);
    auto match = *(unsigned char**)(MP_CSO_RULES + g_mpDelta);
    if (!p || !Readable(p, 0x2f20) || p[Z4_ZOMBIE] || !Alive(e) || !match || !Readable(match, 0x280))
        return;
    float start = *(float*)(match + 0x248);
    auto it = given.find(e);
    if (it != given.end() && it->second == start)
        return;
    given[e] = start;
    int n = Z4Grenades(p);
    p[0x18b4] = 1; // (one more of the same may be taken, as the game's own code does it)
    for (int i = 0; i < n; i++)
        GiveItem(p, "weapon_hegrenade");
    p[0x18b4] = 0;
    static int told = 0;
    if (told++ < 6)
        Log("ZB4: %d HE grenades for '%s' as the buy window closed", n, String(F<int>(Vars(e), EV_NETNAME)));
}

static void Z4GrenadesWatch()
{
    float now = Now();
    for (auto it = g_z4Bought.begin(); it != g_z4Bought.end();)
    {
        if (now < it->second && it->second - now < 1.0f)
        {
            ++it;
            continue;
        }
        void* e = it->first;
        bool soon = now - it->second < 2.0f && now >= it->second;
        it = g_z4Bought.erase(it);
        if (soon && Vars(e) && PrivateOf(e))
            Z4GiveGrenades(e);
    }
}

// The music of a round's start (issue 329): the client has it (message 0x121d2988, 0x1b, 6 and its number: 0x11 plays
// ZB4_start.mp3) and the game's own rules of this mode never ask for it, only for the voice "Zombi_Start".
static const DWORD MP_MSG_HUD_EFFECT = 0x121d2988;
static void Z4StartMusic()
{
    static float lastStart = -1;
    auto match = *(unsigned char**)(MP_CSO_RULES + g_mpDelta);
    if (!match || !Readable(match, 0x280) || !g_MessageBegin || !g_WriteByte || !g_MessageEnd)
        return;
    float start = *(float*)(match + 0x248); // (the round's start)
    if (start == lastStart || !match[0x27c] || match[0x27d])
        return;
    lastStart = start;
    int id = *(int*)(MP_MSG_HUD_EFFECT + g_mpDelta);
    static float asked = -100; // (the first round starts twice, a moment apart)
    if (id <= 0 || Now() - start > 10.0f || (Now() >= asked && Now() - asked < 3.0f))
        return;
    asked = Now();
    g_MessageBegin(2 /* MSG_ALL */, id, nullptr, nullptr);
    g_WriteByte(0x1b);
    g_WriteByte(6);
    g_WriteByte(0x11);
    g_MessageEnd();
    static int told = 0;
    if (told++ < 5)
        Log("ZB4: the round's start music (%.1f s after the start)", Now() - start);
}

static void Z4Watch()
{
    static float next = 0;
    if (!g_mpDelta || !g_pGlobals || !*g_pGlobals || g_edictToVars < 0 || GameMode() != MODE_Z4)
    {
        g_z4Dead.clear();
        return;
    }
    HookZ4MakeZombie();
    Z4StartMusic();
    Z4GrenadesWatch();
    float now = Now();
    if (now >= next - 10.0f && now < next)
        return;
    next = now + 0.5f;
    std::set<void*> seen;
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        unsigned char* v = Vars(e);
        if (!(F<int>(v, EV_FLAGS) & FL_CLIENT))
            return;
        unsigned char* p = (unsigned char*)PrivateOf(e);
        if (!p || !Readable(p, 0x2f20))
            return;
        const char* name = String(F<int>(v, EV_NETNAME));
        // Groggy (0x11465b00) leaves the zombie at 1 health, untouchable, with PlayerDeathThink as its entity think to
        // get it up 5 s later (the rules' vfunc 0x118, 0x11462970): a bot's think doesn't run, so groggy bots lay there
        // all night and took no damage (reports 2026-11-23/24). Down too, then: the same death think gets them up.
        bool groggy = p[Z4_ZOMBIE] && p[Z4_GROGGY] && F<int>(v, EV_DEADFLAG) == 0 && F<float>(v, EV_HEALTH) > 0 &&
                      (F<int>(v, EV_FLAGS) & FL_FAKECLIENT);
        bool dead = F<int>(v, EV_DEADFLAG) != 0 || F<float>(v, EV_HEALTH) <= 0 || groggy;
        auto it = g_z4Dead.find(e);
        if (!dead)
        {
            if (it != g_z4Dead.end())
            {
                Log("ZB4: zombie '%s' is up again after %.0f s%s", name, now - it->second.since,
                    it->second.tries ? " (botassist's help)" : "");
                g_z4Dead.erase(it);
            }
            return;
        }
        if (!p[Z4_ZOMBIE] && it == g_z4Dead.end())
            return; // a human killed (infected humans come back as zombies by themselves)
        seen.insert(e);
        Z4Dead& d = g_z4Dead[e];
        if (d.since == 0)
        {
            d.since = now;
            Log("ZB4: zombie '%s' down (%s)%s", name, Z4DeadState(e).c_str(),
                *(int*)(p + Z4_FINAL) == 1 ? ": killed for good by Concentrated Fire" : "");
        }
        if (*(int*)(p + Z4_FINAL) == 1)
            return;
        float wait = p[Z4_GROGGY] ? 9.0f : 11.0f;
        if (now - d.since < wait || now - d.lastTry < 2.0f)
            return;
        d.lastTry = now;
        std::string before = Z4DeadState(e);
        bool ok;
        const char* how;
        if (d.tries++ < 2)
        {
            ok = CallPlayerDeathThink(p);
            if (ok && F<int>(v, EV_DEADFLAG) == 3)
                ok = CallPlayerDeathThink(p);
            how = "death think";
        }
        else
        {
            // not between rounds (the CSO match object: +0x27c started, +0x27d over)
            unsigned char* cso = *(unsigned char**)(MP_CSO_RULES + g_mpDelta);
            if (!cso || !Readable(cso, 0x280) || cso[0x27c] != 1 || cso[0x27d])
                return;
            ok = Z4Respawn(e);
            how = "respawn";
        }
        if (d.tries <= 4)
            Log("ZB4: zombie '%s' still down %.0f s after dying (%s): %s%s -> %s", name, now - d.since, before.c_str(), how,
                ok ? "" : " FAILED", Z4DeadState(e).c_str());
    });
    for (auto it = g_z4Dead.begin(); it != g_z4Dead.end();)
        it = seen.count(it->first) ? std::next(it) : g_z4Dead.erase(it);
}

// The human bots' skills: Concentrated Fire on a zombie in sight that is worth finishing (hurt, or close with a full
// gauge) by day, when only it kills for good (at night only to save themselves); a kick at a zombie in their face, or
// at a groggy one at their feet (takes its max health, gives adrenaline). The view is turned to the zombie for the
// kick's trace and given back.
struct Z4Bot
{
    float nextCheck = 0, nextAdr = 0, nextKick = 0;
};
static std::map<void*, Z4Bot> g_z4Bots;

// The zombie bots' skill (issue #175: they never used it). A person double-taps forward: the rules' 0x114635a0
// (thiscall rules, player, buttons) checks alive, not groggy (+0x2eef), not ducking, on the ground, +0x2ef1 clear,
// then calls the skill itself, 0x114616b0 (thiscall rules, player): not already in it (+0x2eee), past its cooldown
// (+0x2f0c), enough adrenaline (+0x2f10; else "#CSO_ZB4_Not_Enough_Adrenaline"), then by class (+0x218e): Normal and
// Heavy a burst of speed, Light a dash that turns it see-through, Night Stalker a leap (movetype 5), Spin Diver its
// spin (flag 0x80000). It goes along the view, so the view is turned to the human for the call and given back.
static const DWORD MP_Z4_ZOMBIE_SKILL = 0x114616b0;
static const int Z4_CLASS = 0x218e, Z4_IN_SKILL = 0x2eee, Z4_SKILL_BLOCK = 0x2ef1, Z4_SKILL_READY = 0x2f0c;
struct Z4Zombie
{
    float next = 0;
    int uses = 0;
};
static std::map<void*, Z4Zombie> g_z4Zombies;

static bool Z4CallSkill(void* bot)
{
    __try
    {
        typedef void(__fastcall * SkillFn)(void* rules, void* edx, void* player);
        void* rules = *(void**)(MP_GAMERULES + g_mpDelta);
        if (!rules || *(DWORD*)rules != MP_Z4_VTABLE + g_mpDelta)
            return false;
        ((SkillFn)(MP_Z4_ZOMBIE_SKILL + g_mpDelta))(rules, nullptr, PrivateOf(bot));
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

static void Z4ZombieSkill(void* bot, unsigned char* p)
{
    Z4Zombie& z = g_z4Zombies[bot];
    float now = Now();
    if (now < z.next && now > z.next - 30.0f)
        return;
    z.next = now + 0.4f;
    unsigned char* v = Vars(bot);
    int flags = F<int>(v, EV_FLAGS);
    if (F<int>(v, EV_DEADFLAG) != 0 || p[Z4_GROGGY] || p[Z4_IN_SKILL] || p[Z4_SKILL_BLOCK] || !(flags & 0x200) ||
        (flags & 0x4000) || now < *(float*)(p + Z4_SKILL_READY))
        return;
    int cls = p[Z4_CLASS];
    // how far a human may be for this class's skill to bring it there
    float nearD = cls == 4 ? 120.0f : 200.0f, farD = cls == 1 ? 1100.0f : cls == 4 ? 650.0f : 850.0f;
    V3 me = Origin(bot), eye = Eye(bot);
    void* best = nullptr;
    float bestD = 1e9f;
    ForEntitiesNear(me, farD, [&](void* e) {
        unsigned char* ev = Vars(e);
        if (e == bot || !(F<int>(ev, EV_FLAGS) & FL_CLIENT) || !Alive(e))
            return;
        unsigned char* q = (unsigned char*)PrivateOf(e);
        if (!q || !Readable(q, 0x2f20) || q[Z4_ZOMBIE])
            return;
        float d = Len(Origin(e) - me);
        if (d < nearD || d > farD || d >= bestD || fabsf(Origin(e).z - me.z) > 120.0f || !CanSee(bot, eye, e))
            return;
        best = e;
        bestD = d;
    });
    if (!best)
        return;
    float* va = (float*)(v + EV_VANGLE);
    V3 to = Center(best) - eye;
    if (fabsf(AngleDiff(YawOf(to), va[1])) > 35.0f || Rnd() > 0.5f) // heading its way already; not every chance
        return;
    float keep[3] = { va[0], va[1], va[2] };
    va[0] = -atan2f(to.z, Len2D(to)) * RAD;
    va[1] = YawOf(to);
    float adr = *(float*)(p + Z4_ADRENALINE);
    bool ok = Z4CallSkill(bot);
    va[0] = keep[0];
    va[1] = keep[1];
    va[2] = keep[2];
    bool used = p[Z4_IN_SKILL] != 0;
    z.next = now + (used ? 5.0f : 2.0f);
    static const char* const names[Z4_CLASSES] = { "Normal", "Light", "Heavy", "Night Stalker", "Spin Diver" };
    if (used ? z.uses++ < 6 : !ok)
        Log("ZB4: zombie bot '%s' (%s) %s at '%s' %.0f u away (adrenaline %.0f)", String(F<int>(v, EV_NETNAME)),
            cls < Z4_CLASSES ? names[cls] : "?", !ok ? "skill call FAILED" : used ? "uses its skill" : "tried its skill",
            String(F<int>(Vars(best), EV_NETNAME)), bestD, adr);
}

static void Z4BotSkills(void* bot)
{
    unsigned char* p = (unsigned char*)PrivateOf(bot);
    if (!p || !Readable(p, 0x2f20))
        return;
    if (p[Z4_ZOMBIE])
    {
        Z4ZombieSkill(bot, p);
        return;
    }
    Z4Bot& z = g_z4Bots[bot];
    float now = Now();
    if (now < z.nextCheck && now > z.nextCheck - 5.0f)
        return;
    z.nextCheck = now + 0.25f;
    V3 me = Origin(bot), eye = Eye(bot);
    void* best = nullptr;
    float bestD = 1e9f;
    void* kickAt = nullptr;
    float kickD = 1e9f;
    ForEntitiesNear(me, 1200.0f, [&](void* e) {
        unsigned char* v = Vars(e);
        if (e == bot || !(F<int>(v, EV_FLAGS) & FL_CLIENT))
            return;
        unsigned char* q = (unsigned char*)PrivateOf(e);
        if (!q || !Readable(q, 0x2f20) || !q[Z4_ZOMBIE])
            return;
        float d = Len(Origin(e) - me);
        bool groggy = q[Z4_GROGGY] != 0;
        if (F<int>(v, EV_DEADFLAG) != 0 && !groggy)
            return;
        if (!CanSee(bot, eye, e))
            return;
        if (d < 85.0f && d < kickD && (groggy || Alive(e)))
        {
            kickAt = e;
            kickD = d;
        }
        if (!groggy && Alive(e) && d < bestD)
        {
            best = e;
            bestD = d;
        }
    });
    // Concentrated Fire
    float adr = *(float*)(p + Z4_ADRENALINE);
    bool night = Z4Night();
    if (best && !p[Z4_ADRSHOT] && now >= z.nextAdr && adr >= 30.0f)
    {
        unsigned char* v = Vars(best);
        float hp = F<float>(v, EV_HEALTH), maxHp = F<float>(v, 0x1dc);
        bool hurt = maxHp > 0 && hp <= maxHp * 0.5f;
        bool use = night ? adr >= 90.0f && bestD < 350.0f
                         : (hurt && bestD < 1000.0f) || (adr >= 90.0f && bestD < 700.0f) || (hp <= 1500.0f && bestD < 800.0f);
        if (use && Rnd() < 0.6f)
        {
            FakeCommand(bot, "zb4", "AdrShot");
            z.nextAdr = now + 4.0f;
            Log("ZB4: bot '%s' uses Concentrated Fire (adrenaline %.0f, %s): zombie '%s' %.0f u away, health %.0f/%.0f",
                String(F<int>(Vars(bot), EV_NETNAME)), adr, night ? "night" : "day",
                String(F<int>(v, EV_NETNAME)), bestD, hp, maxHp);
        }
        else
            z.nextAdr = now + 1.0f;
    }
    // kick
    if (kickAt && now >= z.nextKick)
    {
        z.nextKick = now + 1.2f + Rnd() * 0.8f;
        bool groggy = ((unsigned char*)PrivateOf(kickAt))[Z4_GROGGY] != 0;
        if (groggy || Rnd() < 0.5f)
        {
            unsigned char* v = Vars(bot);
            float* va = (float*)(v + EV_VANGLE);
            float keep[3] = { va[0], va[1], va[2] };
            V3 to = Center(kickAt) - eye;
            va[0] = -atan2f(to.z, Len2D(to)) * RAD;
            va[1] = YawOf(to);
            FakeCommand(bot, "zb4", "Kick");
            va[0] = keep[0];
            va[1] = keep[1];
            va[2] = keep[2];
            DLog("ZB4 bot '%s': kicks %s zombie '%s' (%.0f u)", String(F<int>(v, EV_NETNAME)), groggy ? "the groggy" : "the",
                 String(F<int>(Vars(kickAt), EV_NETNAME)), kickD);
        }
    }
}
