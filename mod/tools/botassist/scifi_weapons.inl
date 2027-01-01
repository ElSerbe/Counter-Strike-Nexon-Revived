// ---------------------------------------------------------------- Gravity Repulsor, Giga Break, IGNITE-10: their special functions
// The server code of these weapons was only on Nexon's dedicated servers: this client's mp.dll keeps their animations
// (and client.dll their effects) but not what they do. botassist adds it, from the CSO wiki's descriptions (the user,
// 2026-11-21: "all their functions"; cso.fandom.com/wiki/Gravity_Repulsor, /Giga_Break, /IGNITE-10) and the user's
// videos. Numbers by mode (ByMode: scenario / zombie / the others) follow the game's own damage (iteminfo.json).
//
// Gravity Repulsor (weapon_leapstrikegun)
//  - each shot (gun_fixes.inl: a bullet and a small blast where it lands) also sends a pulse around the player that
//    pushes and hurts the enemies next to him; while hovering the shots hit harder.
//  - anti-gravity energy charges by itself (10 s); right click with it full: Repulsor Leap (hurts and pushes the
//    enemies around, then throws the player where he aims); when the leap ends with the gun in hand: Anti-Graviton
//    (hovers 6 s, shooting allowed); right click while hovering, or by itself when the hover ends with the gun in
//    hand: Gravity Strike (straight down; landing hurts, pushes and stuns a wide area; no damage taken until 1.5 s
//    after landing). The gauge restarts at 20% plus 5% for each enemy hit (at most 80%).
// Giga Break (weapon_beamgun)
//  - left click: bullets with a blast; every 6th shot in a row releases a bigger one.
//  - right click: swings that hit what's in front; the first one's energy wave goes forward; the second one in a row
//    (in zombie modes and Super Soldier also a small black hole) and the game itself starts Overflow-Alpha.
//  - special ammunition (weapon +0x168) charges by itself in 30 s; both mouse buttons together with it full: the game
//    itself starts Overflow-Beta (its 0x10bab850).
//  - in Overflow (the weapon's state +0x1c0 = 1/2, countdown +0x1cc, the game's own animations): left click = Overflow
//    Burst (one far target hit very hard), right click = Overflow Crash (a jump forward that the game ends with a fall,
//    its state +0x178; the landing crashes into the area; no damage taken meanwhile).
//  - zombie modes and Zombie Scenario: the Wingman shoots up to 2 enemies every 0.8 s; Overflow Shield (after 80 s
//    with it, 60 in scenario, and 20 hits): a hit that would kill is stopped, the zombies around pushed and hurt;
//    then 60 s before it can come back.
// IGNITE-10 (the Ignite Bomb, grenade type 0x15)
//  - primary: native grenade trajectory, exploding on contact (with a finite fallback lifetime).
//  - right click: immediate forward Ignite Blast, damaging and slowing enemies; one bomb.
static const int SF_EV_BUTTON = 0x1a4, SF_IN_ATTACK2 = 0x800, SF_FL_ONGROUND = 0x200, SF_FL_KILLME = 0x40000000;
static const int SF_EV_DMGTIME = 0x214, SF_GV_MAXCLIENTS = 0x90, SF_ENG_ENTOFINDEX = 77;
static const int WPN_STATE_GB = 0x1c0, WPN_IDLE = 0x144, WPN_AMMO_TYPE = 0x158;
static const int WPN_START_THROW = 0x5c, WPN_RELEASE_THROW = 0x60, WPN_GREN_TYPE = 0x220, PL_AMMO = 0x1034;
static const int WPN_VT_RETIRE = 0x2ac / 4;
static const DWORD MP_SET_MODEL = 0x121d3a64; // mp.dll's engine pointer: SetModel(edict, model)
typedef void* (*SfEntOfIndexFn)(int index);
typedef void (*SfSetModelFn)(void* edict, const char* model);

struct SfPlayer
{
    int buttons = 0;
    float energy = 0;      // Gravity Repulsor, 0-100
    void* lsgChargeWeapon = nullptr;
    int phase = 0;         // 0, 1 leap, 2 hover, 3 strike
    float phaseAt = 0, invulnUntil = 0;
    int leapHits = 0;
    bool lsgRight = false, lsgClick = false; // the right button: held in the last command, pressed since the last frame
    bool lsgEx = false;    // the Abyss Repulsor (its own effects)
    V3 leapVel = { 0, 0, 0 };
    float leapFor = 0;     // LeapTime
    float lsgStrikeDamage = 0, lsgStrikeRadius = 0;
    void* lsgAtt = nullptr; // the effect model following the player (jumpdash / flying / fall), its edict
    void* lsgHoverPriv = nullptr;
    bool lsgHoverEx = false;
    bool energyTold = false;
    float beta = 0;        // Giga Break special ammunition, 0-100
    float lastShot = -100;
    int shotRun = 0;
    float crashUntil = 0, gbCrashDiveAt = 0, waveAt = 0;
    void* gbChargeWeapon = nullptr;
    void* gbSwingWeapon = nullptr;
    void* gbCrashWeapon = nullptr;
    float gbLandedAt = 0; // the Crash is over here and the game still has it going since then
    int gbSwing = 0;
    bool gbCrashAirborne = false;
    float gbCrashDamage = 0, gbCrashRadius = 0, gbCrashSide = 0, gbCrashUp = 0, gbCrashGuard = 0;
    float heldSecs = 0;    // Giga Break in hand (shield)
    int hits = 0;
    bool shieldReady = false, shieldLe = false, shieldGlowSent = false, shieldBlastPending = false;
    void* shieldWeapon = nullptr;
    float shieldInvulnUntil = 0, shieldLastTraceAt = -100.0f;
    float shieldBack = 0, nextWingman = 0;
    float lastFrame = 0;
    void* drone = nullptr; // the Wingman's drone (an info_target), its private data
    void* droneEdict = nullptr;
    bool droneLe = false;
    float droneAnimStart = 0;
    int level = -1;
};
static SfPlayer g_sf[33];

struct SfPull
{
    V3 at;
    void* owner;
    float until, radius, force;
    int level;
    void* ownerPrivate;
};
static std::vector<SfPull> g_sfPulls;



static void ShPrint(void* player, const char* text); // modes/zombie_shelter.inl: a line in the middle of the screen
static void Beam(V3 a, V3 b, int r, int g, int bl, int life);

static void* SfEdictOf(int i)
{
    if(!g_IndexOfEdict||!g_pGlobals||!*g_pGlobals)return nullptr;
    SfEntOfIndexFn fn = (SfEntOfIndexFn)((void**)(MP_ENGFUNCS + g_mpDelta))[SF_ENG_ENTOFINDEX];
    return fn ? fn(i) : nullptr;
}

// Who plays in that place, for the loops over 1..32; nullptr past the match's last place. In a room of 10 the engine gives the
// numbers from 11 on to whatever comes: a grenade in flight was read as a player, and what a player has at +0x1018 is past the
// grenade's end: a fault in every frame while it flew (#363, 2026-12-27)
static void* SfPlayerAt(int i)
{
    int most = g_pGlobals && *g_pGlobals ? *(int*)((DWORD)*g_pGlobals + SF_GV_MAXCLIENTS) : 0;
    return i >= 1 && i <= most ? SfEdictOf(i) : nullptr;
}

// one of the engine's own table, and not just memory that can be read: what an item being freed leaves in its place can be
// anything ("0000" once, and it could be read a moment before; seen in a Team Deathmatch, 2026-12-24)
static bool SfIsEdict(void* e)
{
    char *first = (char*)SfEdictOf(0), *second = (char*)SfEdictOf(1);
    if (!e || !first || !second || second <= first)
        return e && Readable(e, 0x84);
    size_t each = second - first, at = (char*)e - first;
    return (char*)e >= first && at % each == 0 && at / each < 8192 && Readable(e, 0x84);
}

static int SfIndex(void* edict)
{
    int i = g_IndexOfEdict ? g_IndexOfEdict(edict) : 0;
    return i >= 1 && i <= 32 && SfPlayerAt(i) ? i : 0; // (not a thing of the map with a low number)
}

static bool SfLive(void* e)
{
    return e && *(int*)e == 0 /* edict_t free */ && Alive(e) && F<float>(Vars(e), EV_TAKEDAMAGE) != 0.0f;
}

static bool SfActor(void* e)
{
    return e && Readable(e,4) && !*(int*)e && (F<int>(Vars(e), EV_FLAGS) & (FL_CLIENT | FL_MONSTER));
}

static bool SfByMonster(void* attacker) // (an enemy of a mod: against people, not its own)
{
    int flags = attacker ? F<int>(Vars(attacker), EV_FLAGS) : 0;
    return (flags & FL_MONSTER) != 0 && !(flags & FL_CLIENT);
}
// Hidden (10): the humans and their Betrayer are of one team, so our weapons found nobody to hurt (user, 2026-12-29: the Betrayer's
// Murasame). Who hits whom there: modes/hidden.inl. touched: a blow that reached him, not somebody to look for or fly to
static int HdOfOneTeam(void* e, void* attacker, bool touched); // 1 an enemy, 0 not, -1 as in any mode
static bool SfEnemy(void* e, void* attacker)
{
    if (!e || e == attacker || !SfLive(e))
        return false;
    int flags = F<int>(Vars(e), EV_FLAGS);
    if ((flags & FL_CLIENT) && GameMode() == 10)
    {
        int foe = HdOfOneTeam(e, attacker, false);
        if (foe >= 0)
            return foe == 1;
    }
    if (flags & FL_CLIENT)
        return SfByMonster(attacker) || GameMode()==1 || GameMode()==4 || TeamOf(e) != TeamOf(attacker); // (1 and 4: Deathmatch and Bot Deathmatch, everyone alone)
    return (flags & FL_MONSTER) != 0 && !SfByMonster(attacker);
}

// Native inventory handles are valid even before an item has been deployed.
template<class Visitor>
static void SfForOwnedWeapons(void* owner, Visitor visit)
{
    auto player = (unsigned char*)PrivateOf(owner);
    if (!player || !Readable(player + PLAYER_ITEMS, PLAYER_ACTIVE_ITEM - PLAYER_ITEMS)) return;
    for (int slot = 0; slot < 6; ++slot) {
        auto w = ItemHandle(player + PLAYER_ITEMS + slot * 16);
        for (int n = 0; w && n < 16; ++n, w = ItemHandle(w + ITEM_NEXT))
            if (F<void*>(w, WPN_PLAYER) == player) visit(w);
    }
}

template<class Predicate>
static void* SfOwnedWeapon(void* owner, Predicate matches)
{
    if (!owner || !Alive(owner)) return nullptr;
    void* found = nullptr;
    SfForOwnedWeapons(owner, [&](void* w) { if (!found && matches(w)) found = w; });
    return found;
}

static const char* SfWeaponClass(void* weapon)
{
    auto pev = weapon && Readable(weapon, 12) ? F<unsigned char*>((unsigned char*)weapon, 8) : nullptr;
    return pev && Readable(pev,4) ? String(F<int>(pev,0)) : "";
}

static const char* SfActiveClass(void* player, void** weaponOut)
{
    // 2026-11-30 (the dead right click): the item in hand was read at +0x1024, but that is m_pLastItem -
    // 0x114dfba0 stores the gun being switched AWAY from there - so the class checked was the previous
    // weapon's and a Repulsor was never recognized: its gauge never charged, the leap never fired. The
    // real active item is the 8-byte handle at +0x1018 (botassist.cpp's PLAYER_ACTIVE_ITEM), unwrapped
    // with ItemHandle like the game itself does ([+0x1018] then cmp [eax+4], 0 to validate).
    unsigned char* p = (unsigned char*)PrivateOf(player);
    unsigned char* w = p && Readable(p + PLAYER_ACTIVE_ITEM, 8) ? ItemHandle(p + PLAYER_ACTIVE_ITEM) : nullptr;
    if (w && !Readable(w, 0x1c4))
        w = nullptr;
    if (weaponOut)
        *weaponOut = w;
    unsigned char* pev = w && Readable(w, 12) ? *(unsigned char**)((unsigned char*)w + 8) : nullptr;
    // (the item in hand gone, as after throwing the last grenade: its pev read 0xac0 and the frame hook faulted every
    // second or so, 2026-11-29)
    if (!pev || !Readable(pev + EV_CONTAINING_ENTITY, 4))
    {
        if (weaponOut)
            *weaponOut = nullptr;
        return "";
    }
    void* ce = *(void**)(pev + EV_CONTAINING_ENTITY);
    // (and one being freed has a pev that isn't one any more: its name was read at 0xd2264756, #278)
    unsigned char* its = SfIsEdict(ce) ? Vars(ce) : nullptr;
    static int freed = 0;
    if (!its && ce && freed++ < 5)
        Log("an item in hand that is no entity any more (%p): left alone", ce);
    const char* name = its && Readable(its + EV_CLASSNAME, 4) ? ClassName(ce) : "";
    if (Readable(name, 1))
        return name;
    if (weaponOut)
        *weaponOut = nullptr;
    return "";
}

static V3 SfAim(void* player)
{
    float f[3];
    AimVectors(Vars(player), f);
    return Vec(f);
}

// Bosses retain their scripted movement when weapons hit them.
// Match native boss models/classes and the scenario health fallback.
static bool SfBoss(void* e)
{
    if (!e) return false;
    auto v = Vars(e);
    int flags = F<int>(v, EV_FLAGS);
    if (!(flags & FL_MONSTER) || (flags & FL_CLIENT)) return false;
    const char* cls = ClassName(e);
    if (cls && !strcmp(cls, "zs_follower")) return false;
    const char* model = String(F<int>(v, 0xc8));
    if ((cls && strstr(cls, "boss")) || (model && strstr(model, "boss"))) return true;
    int mode = GameMode();
    return (mode == 15 || mode == 48 || mode == 50 || mode == 53 || mode == 59) &&
        (F<float>(v, 0x1dc) >= 20000.f || F<float>(v, EV_HEALTH) >= 20000.f);
}

static void SfKnock(void* e, V3 from, float force, float up)
{
    if (!SfActor(e) || SfBoss(e)) return;
    V3 d = Origin(e) - from;
    d.z = 0;
    float l = Len(d);
    d = l > 1 ? d * (1.0f / l) : V3{ 1, 0, 0 };
    float* v = (float*)(Vars(e) + EV_VELOCITY);
    v[0] = d.x * force;
    v[1] = d.y * force;
    if (up > 0)
        v[2] = up;
}

// v0.64: the launcher's own area damage, decompiled (FUN_0045fdf0, 2026-12-01) - the Repulsor's pulse, leap
// blast and Fall Strike all go through it. It is NOT the game's RadiusDamage: every entity it can SEE inside the
// radius takes the FULL number (its trace lines print one damage for the whole group: "pulse ... damage 329, 1
// hit(s)", "Fall Strike landed: damage 6080 within 10.0 m"), where RadiusDamage fades to nothing at the rim -
// with that falloff the same 329/6080 read weak in play (the user, 2026-12-01: "the damage still isn't right").
// And it reaches objects as well as players/monsters: its loop keeps anything with health and takedamage on a
// different side, which is how the scenario's breakables got hurt - ours could not break the barricade other
// weapons broke (the user, 2026-12-01). Damage goes through each entity's own TakeDamage (what RadiusDamage
// does too) with its bits: 2, DMG_BULLET (the call at 0x10c25980 passes 2), which breakables accept.
static const int SF_VT_TAKEDAMAGE = 0x44 / 4; // CBaseEntity::TakeDamage (the slot weapon_balance hooks)
typedef int(__fastcall* SfTakeDamageFn)(void* self, void* edx, void* inflictor, void* attacker, float damage, int bits,
                                        void* info);

// v0.64b: this build's TakeDamage takes a FIFTH argument - a damage-info block that the game's own callers build.
// RadiusDamage's wrapper (mp.dll 0x114040c0) fills it {0, 1, 0, 0, 0x1010000, 0x100, 0} and CBasePlayer::
// TakeDamage (0x114d7030) dereferences it at once (`cmpb $0, 0x1e(esi)`, the byte at +0x1e). Passing 0 faulted
// with 0xC0000005 at mp.dll+0x14d70bb / address 0x1E, our __except swallowed it and every blast did nothing -
// the user's 2026-12-02 report: "no damage at all, only knockback". The same block the game's explosion uses.
struct SfDmgInfo
{
    int a, b, c, d, e, f, g; // 0, 1, 0, 0, 0x1010000, 0x100, 0
    short h;                  // 0
    unsigned char i;          // +0x1e: the byte the engine tests
};
static void SfFillDmgInfo(SfDmgInfo& s)
{
    memset(&s, 0, sizeof(s));
    s.b = 1;
    s.e = 0x1010000;
    s.f = 0x100;
}

static bool SfCanTake(void* e, unsigned char** outV, void*** outVt)
{
    unsigned char* v = Vars(e);
    if (!Readable(v, EV_TAKEDAMAGE + 4) || F<float>(v, EV_TAKEDAMAGE) == 0.0f)
        return false;
    if (F<float>(v, EV_HEALTH) <= 0.0f && strcmp(ClassName(e), "vxl_missionspot")) // (Scenario TX's devices keep theirs elsewhere)
        return false;
    void* self = PrivateOf(e);
    if (!self || !Readable(self, 4))
        return false;
    void** vt = *(void***)self;
    if (!vt || !Readable(vt + SF_VT_TAKEDAMAGE, 4) || !vt[SF_VT_TAKEDAMAGE])
        return false;
    *outV = v;
    *outVt = vt;
    return true;
}

// v0.66: the Fall Strike's slow - the last piece of the launcher's landing line still missing
// ("Fall Strike landed: ... push within 6.0 m, slow 1.75 s"). The launcher's area helper (FUN_0045fdf0)
// ends its per-victim pass by handing the victim's player object to its status function (vtable +0x1d0,
// id 0x56) as (time, speed, gravity, 1, -1); that status chain is one of the pieces the launcher patches
// into its own build, so CSNR uses the engine's own TIMED SPEED instead: FUN_114d13d0(player, seconds,
// speed, flag, mode) stores now + seconds at player+0x2df8 and the speed at +0x2dfc, and ResetMaxSpeed
// (vfunc 0x1ac, 0x114c9960) caps maxspeed to it while the time has not passed - the same function the
// game's own stuns/slows call (mp.dll 0x10720cd0 is one: "FUN_114d13d0(player, t, speed, 1, 0)",
// followed by vfunc 0x1ac). Mode 0 is the max-speed cap (mode 1 is a speed ADD, the +0x2e00/+0x2e04
// pair); flag 1 is what the game's callers pass. Its 5th stack argument is unused - the body's epilogue
// is `ret 0x14`, so all five must be pushed or the callee mispops the stack.
// The launcher's DiveExploFixedMoveSpeed/Gravity are its own server props (datos.pak): mp.dll's
// LEAPSTRIKEGUN_prop ends at LeapExploRadius, so it carries neither. 100 u/s is the game's own slow-speed
// value (REVIVEGUN_prop LaserSlowSpeedZombie 100.0; THANATOS11_prop ExpSlowSpeed 86.0 - a walk, which is
// what a 1.75 s slow after a 6080 strike is), and the time is the launcher's trace value.
static const DWORD MP_TIMED_SPEED = 0x114d13d0;
static const int SF_VT_RESET_MAXSPEED = 0x1ac / 4;
typedef void(__fastcall* SfTimedSpeedFn)(void* self, void* edx, float seconds, float speed, int flag, int mode,
                                         int extra);
typedef void(__fastcall* SfResetSpeedFn)(void* self, void* edx);

static bool SfSlowPlayer(void* e, float seconds, float speed)
{
    if (!e || seconds <= 0.0f || strcmp(ClassName(e), "player") != 0)
        return false; // only players carry the timed-speed fields (brush entities keep their own vtables)
    unsigned char* v = Vars(e);
    if (!Readable(v, EV_HEALTH + 4) || F<float>(v, EV_HEALTH) <= 0.0f)
        return false;
    void* self = PrivateOf(e);
    if (!self || !Readable(self, 4))
        return false;
    void** vt = *(void***)self;
    if (!vt || !Readable(vt + SF_VT_RESET_MAXSPEED, 4) || !vt[SF_VT_RESET_MAXSPEED])
        return false;
    __try
    {
        ((SfTimedSpeedFn)(MP_TIMED_SPEED + g_mpDelta))(self, nullptr, seconds, speed, 1, 0, 1);
        ((SfResetSpeedFn)vt[SF_VT_RESET_MAXSPEED])(self, nullptr); // apply it this frame, like the game's callers
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        static int faults = 0;
        if (faults++ < 3)
            Log("repulsor: slow on %s faulted 0x%08lX (no slow)", ClassName(e), GetExceptionCode());
        return false;
    }
}

static bool SfObstacle(void* e, void* owner);
static void WbHookVtable(void* entityPrivate);

static bool g_blastThrough = false; // whoever stands before another doesn't shield them from the blast (the mods' shots: #392)
static int SfBlast(V3 at, void* attacker, float damage, float radius, int bits, float slowTime = 0.0f,
                   float slowSpeed = 0.0f, int* slowedOut = nullptr)
{
    if (damage <= 0.0f || !attacker)
        return 0;
    unsigned char* apev = Vars(attacker);
    int n = 0, slowed = 0;
    bool byMonster = SfByMonster(attacker);
    ForEntitiesNear(at, radius, [&](void* e) {
        if (e == attacker || (byMonster && (F<int>(Vars(e), EV_FLAGS) & FL_MONSTER) && !(F<int>(Vars(e), EV_FLAGS) & FL_CLIENT)))
            return;
        unsigned char* v = nullptr;
        void** vt = nullptr;
        if (!SfCanTake(e, &v, &vt))
            return;
        // (no side check: the launcher's own loop keeps everything unless friendly fire is on, and the
        // engine's TakeDamage enforces the friendly-fire rule where it applies - the playroom's fake-client
        // zombies share the shooter's team, so a team test here would skip every one of them)
        V3 lo = Vec((float*)(v + EV_ABSMIN)), hi = Vec((float*)(v + EV_ABSMAX));
        V3 c = (lo + hi) * 0.5f;
        if (Len(c - at) > 1.0f)
        {
            TraceResult tr;
            if (!Trace(at, c, attacker, g_blastThrough ? 1 : 0, tr) && tr.pHit != e)
                return; // something solid in between (its own trace check)
        }
        if (SfObstacle(e, attacker)) WbHookVtable(PrivateOf(e));
        SfDmgInfo info;
        SfFillDmgInfo(info);
        float hp0 = F<float>(v, EV_HEALTH), armor = F<float>(v, EV_ARMORVALUE);
        __try
        {
            ((SfTakeDamageFn)vt[SF_VT_TAKEDAMAGE])(PrivateOf(e), nullptr, apev, apev, damage, bits, &info);
            n++;
            // v0.64c: what the engine actually took off (armor absorbs, shields block) - the user's "damage is
            // still not right" needs the applied number, not the asked one
            static int told = 0;
            if (told++ < 12)
                Log("repulsor: blast on %s: asked %.0f, hp %.0f -> %.0f (armor %.0f)", ClassName(e), damage, hp0,
                    Alive(e) ? F<float>(v, EV_HEALTH) : 0.0f, armor);
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            static int faults = 0;
            if (faults++ < 3)
                Log("repulsor: TakeDamage on %s faulted 0x%08lX (no damage)", ClassName(e), GetExceptionCode());
        }
        // the slow rides the same per-victim pass: the launcher hands every player it can see the status
        // call after the damage (FUN_0045fdf0's slow branch), not just those whose damage went through
        if (slowTime > 0.0f && Alive(e) && SfSlowPlayer(e, slowTime, slowSpeed))
        {
            slowed++;
            static int told = 0;
            if (told++ < 8)
                Log("repulsor: slow on %s: %.2f s at %.0f u/s (the engine's timed speed)", ClassName(e), slowTime,
                    slowSpeed);
        }
    });
    if (slowedOut)
        *slowedOut = slowed;
    return n;
}

// the thing the round actually flew into (the landing's surface). A brush's origin can sit outside the blast
// radius, so the radius pass alone never reaches a large barricade; the trace at the landing point finds the
// surface and damages it directly. Players and monsters are left to the radius pass (no double damage).
static void SfDamageObjectAt(V3 at, V3 dir, void* attacker, float damage)
{
    if (damage <= 0.0f || !attacker)
        return;
    TraceResult tr;
    Trace(at, at + dir * 32.0f, attacker, 0, tr);
    void* e = tr.pHit;
    if (tr.flFraction >= 1.0f || !e)
        return;
    unsigned char* v = nullptr;
    void** vt = nullptr;
    if (!SfCanTake(e, &v, &vt))
        return;
    if (F<int>(v, EV_FLAGS) & (FL_CLIENT | FL_MONSTER))
        return;
    if (SfObstacle(e, attacker)) WbHookVtable(PrivateOf(e));
    SfDmgInfo info;
    SfFillDmgInfo(info);
    __try
    {
        ((SfTakeDamageFn)vt[SF_VT_TAKEDAMAGE])(PrivateOf(e), nullptr, Vars(attacker), Vars(attacker), damage, 2, &info);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return;
    }
    static int told = 0;
    if (told++ < 10)
        Log("repulsor: the round hit %s (damage %.0f, its own TakeDamage)", ClassName(e), damage);
}

// The damage of a rebuilt weapon's skill, dealt in its owner's name whatever they hold by then: the wolves of Lycaon hurt as if the K1A
// Deimos in hand had fired, with that gun's damage to zombies on top (#326)
static int g_sfSkillDamage = 0;

// one entity, the engine's own TakeDamage (what the launcher's loop ends in: bits 2, the damage-info block)
static bool SfHurt(void* e, void* attacker, float damage, int bits)
{
    unsigned char* v = nullptr;
    void** vt = nullptr;
    if (!attacker || damage <= 0.0f || !e || e == attacker || !SfCanTake(e, &v, &vt))
        return false;
    if (SfObstacle(e, attacker)) WbHookVtable(PrivateOf(e));
    SfDmgInfo info;
    SfFillDmgInfo(info);
    int before = g_sfSkillDamage;
    __try
    {
        g_sfSkillDamage++;
        ((SfTakeDamageFn)vt[SF_VT_TAKEDAMAGE])(PrivateOf(e), nullptr, Vars(attacker), Vars(attacker), damage, bits,
                                               &info);
        g_sfSkillDamage = before;
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        g_sfSkillDamage = before;
        return false;
    }
}

// Scenario obstacles use ordinary bullet damage even when the attack is a
// reconstructed skill. Their own TakeDamage handles break animations and HP.
static bool SfScenarioCombat()
{
    int mode=GameMode();return CoopMode()||mode==15||mode==17||mode==48||mode==59;
}
static bool SfObstacle(void* e,void* owner)
{
    if(!e||!Readable(e,4)||*(int*)e||e==owner||!SfScenarioCombat())return false;
    unsigned char* v=nullptr;void** vt=nullptr;
    return SfCanTake(e,&v,&vt)&&!(F<int>(v,EV_FLAGS)&(FL_CLIENT|FL_MONSTER));
}
static bool SfDamageTarget(void* e,void* owner)
{
    if(GameMode()==10&&e&&e!=owner&&SfLive(e)&&(F<int>(Vars(e),EV_FLAGS)&FL_CLIENT)&&HdOfOneTeam(e,owner,true)==1)return true;
    return SfEnemy(e,owner)||SfObstacle(e,owner);
}
static bool SfPreferDamageTarget(void* candidate,void* current,float distance,float best)
{
    if(!current)return distance<best;
    if(SfActor(candidate)!=SfActor(current))return SfActor(candidate);
    return distance<best;
}
static V3 SfDamagePoint(void* e,V3 from,void* owner)
{
    if(!SfObstacle(e,owner))return Center(e);
    auto v=Vars(e);
    V3 lo=F<V3>(v,EV_ABSMIN),hi=F<V3>(v,EV_ABSMAX);
    return {(std::max)(lo.x,(std::min)(hi.x,from.x)),(std::max)(lo.y,(std::min)(hi.y,from.y)),(std::max)(lo.z,(std::min)(hi.z,from.z))};
}
static bool SfObstacleReach(void* e,V3 at,float radius,void* owner)
{
    if(!SfObstacle(e,owner))return false;
    auto v=Vars(e);
    V3 lo=F<V3>(v,EV_ABSMIN),hi=F<V3>(v,EV_ABSMAX);
    V3 nearest={(std::max)(lo.x,(std::min)(hi.x,at.x)),(std::max)(lo.y,(std::min)(hi.y,at.y)),(std::max)(lo.z,(std::min)(hi.z,at.z))};
    if(Len(nearest-at)>radius)return false;
    TraceResult tr={};Trace(at,Center(e),owner,0,tr);
    return tr.flFraction>=1.f || tr.pHit==e;
}

// Native RadiusDamage may ignore scenario brushes; the shared blast fallback
// preserves its normal visual, falloff and single-hit behavior.
static void SfGbBlast(V3 at,void* player,float damage,float radius,void* direct=nullptr,
                      unsigned char* excluded=nullptr,float knock=0,float up=0,int scale=0);

// the game's blast at `at` (TE_EXPLOSION + RadiusDamage, the attacker unhurt) and a push for the enemies around;
// returns how many enemies were in reach
static int SfArea(V3 at, void* attacker, float damage, float radius, float knock, float up, int scale)
{
    int n = 0;
    ForEntitiesNear(at, radius, [&](void* e) {
        if (!SfEnemy(e, attacker))
            return;
        n++;
        if (knock > 0)
            SfKnock(e, at, knock, up);
    });
    SfGbBlast(at,attacker,damage,radius,nullptr,nullptr,0,0,scale);
    return n;
}

static void SfSay(void* player, const char* text)
{
    if (!(F<int>(Vars(player), EV_FLAGS) & FL_FAKECLIENT))
        ShPrint(player, text);
}

// ---------------------------------------------------------------- the weapons' own numbers
// Every special weapon's numbers are in its prop object (weapon +0x204): mp.dll registers each one with the game's
// value (tools/weaponprop_keys.py lists names, offsets and values; the server's WeaponProp metadata could override
// them, ours sends none). A value is a vector (mVal, +0x1c/+0x20) read by the getter 0x106444d0 (thiscall, index).
// The user (2026-11-21): "adjust them to their official numbers". Distances are in meters (x39.37 units: the Gravity
// Repulsor's 2 / 4 / 10 m match the video's ~80 / 160 / 400 units).
static const int SF_WPN_PROP = 0x204;
static const DWORD SF_PROP_GET = 0x106444d0;
typedef float(__fastcall* SfPropGetFn)(void* value, void* edx, int index);
static const float SF_METER = 39.37f;

// A value is usable when its vector holds at least one number in memory that can be read. Not every tier of a weapon has
// the values the others do: past the end of its prop object is something else (Genocider, #239 and #243: 0xF for an
// address, an exception at every shot and no blast).
static bool SfPropUsable(unsigned char* value)
{
    if (!value || !Readable(value, 0x24))
        return false;
    DWORD from = *(DWORD*)(value + 0x1c), to = *(DWORD*)(value + 0x20);
    return from >= 0x10000 && to > from && to - from <= 0x1000 && !((to - from) & 3) && !(from & 3) && Readable((void*)from, 4);
}

static bool CgSetting(void* weapon, int offset, float* v); // custom_guns_game.inl: a mod's weapon has its own ("settings")

static float SfProp(void* weapon, int offset, float fallback)
{
    float own;
    if (CgSetting(weapon, offset, &own))
        return own;
    unsigned char* prop = weapon && Readable((unsigned char*)weapon + SF_WPN_PROP, 4)
                              ? *(unsigned char**)((unsigned char*)weapon + SF_WPN_PROP) : nullptr;
    unsigned char* value = prop ? prop + offset : nullptr;
    if (!SfPropUsable(value))
        return fallback;
    float v = ((SfPropGetFn)(SF_PROP_GET + g_mpDelta))(value, nullptr, 0);
    return v == v ? v : fallback; // (NaN)
}

// a number with its three versions: the others / zombie modes / scenario (co-op)
static float SfPropMode(void* weapon, int pvp, int zombie, int scenario, float fPvp, float fZombie, float fScenario)
{
    return CoopMode() ? SfProp(weapon, scenario, fScenario)
                      : ZombieMode(GameMode()) ? SfProp(weapon, zombie, fZombie) : SfProp(weapon, pvp, fPvp);
}

// ---------------------------------------------------------------- Gravity Repulsor
static void SfSound(void* edict, const char* sample);

// LEAPSTRIKEGUN_prop (the Abyss Repulsor's has the same layout); the game's values as fallbacks
enum
{
    LSGP_GAUGE_INTERVAL = 0xa8, LSGP_GAUGE_INTERVAL_Z = 0xe0, LSGP_GAUGE_INTERVAL_S = 0x118, LSGP_MAX_SPECIAL = 0x150,
    LSGP_PROJ_SPEED = 0x2a0, LSGP_PROJ_RADIUS = 0x310, LSGP_PROJ_DMG = 0x348, LSGP_PROJ_DMG_Z = 0x380,
    LSGP_PROJ_DMG_S = 0x3b8, LSGP_PROJ_BMODE_RATIO = 0x3f0, LSGP_KB_GROUND = 0x428, LSGP_KB_JUMP = 0x460,
    LSGP_KB_FJUMP = 0x498, LSGP_KB_DUCK = 0x4d0, LSGP_AMODE_RADIUS = 0x540, LSGP_AMODE_DMG = 0x578,
    LSGP_AMODE_DMG_Z = 0x5b0, LSGP_AMODE_DMG_S = 0x5e8, LSGP_AMODE_BMODE_RATIO = 0x620, LSGP_AMODE_FX_SCALE = 0x658, LSGP_LEAP_SPEED = 0x690,
    LSGP_LEAP_SPEED_Z = 0x6c8, LSGP_LEAP_SPEED_S = 0x700, LSGP_LEAP_TIME = 0x738, LSGP_LEAP_TIME_Z = 0x770,
    LSGP_LEAP_TIME_S = 0x7a8, LSGP_LEAP_MIN_PITCH = 0x7e0, LSGP_LEAP_RADIUS = 0x818
};

// Training's zombie targets use the zombie damage properties.
static float SfLsgDamage(void* weapon, int normal, int zombie, int scenario,
                         float normalBase, float zombieBase, float scenarioBase)
{
    constexpr float damageScale = 1.7f;
    if (GameMode() == MODE_TRAINING)
        return SfProp(weapon, zombie, zombieBase) * damageScale;
    return SfPropMode(weapon, normal, zombie, scenario, normalBase, zombieBase, scenarioBase) * damageScale;
}

static float SfLsgBonus(void* player, void* weapon)
{
    int i = SfIndex(player);
    return i && g_sf[i].phase == 2 ? SfProp(weapon, LSGP_PROJ_BMODE_RATIO, 2.0f) : 1.0f;
}

// The game's own effect files (the user, 2026-11-21: "its files must be in the game, leapstrikegun is its ID"): the
// packs (Data/Packer) still have sprites/ef_leapstrikegun_shoot.spr (a blue hexagon grid, 26 frames), _hit.spr (the
// violet burst, 15), _jump.spr (a blue shock ring, 30), _fly.spr (a cyan ring, 30) and models/ef_leapstrikegun_landing.mdl
// (the landing blast: its textures jumpfx, lendexplo_ground, lendexplo1/2; one 30-frame sequence); the Abyss Repulsor
// has the same set as ef_leapstrikegunex_* (red). Their users, the anti-gravity round and the dive, were server
// entities that are gone (leapstrikegun_proj / _dive: their names are precached by 0x10e65e11, no class). The user's
// video shows the round's violet burst where it lands (the hit sprite) and the blast on landing; botassist plays the
// sprites with the TE_EXPLOSION the game's barrels use (no sound, light or particles) and the landing model as a short
// lived entity. Sprites are 256 px: TE_EXPLOSION's scale is in tenths, 10 = 256 units.
static const int LSG_FX_SHOOT = 0, LSG_FX_HIT = 1, LSG_FX_JUMP = 2;
static int g_lsgSprite[2][3] = {};
// More of the game's own files (2026-11-21; their names were in another offline server's launcher, the files are the
// game's): models/ef_leapstrikegun_jumpfx.mdl (30 frames, the swirl left on the ground by the leap), _jumpdash.mdl
// (30, looping: the trail while leaping), _flying.mdl (91: the aura while hovering), _fall.mdl (31: the dive) and
// sprites/ef_leapstrikegun_projectile.spr (15 frames: the anti-gravity round); the Abyss Repulsor's ex ones too.
static const int SF_EV_AIMENT = 0x1b8, SF_EV_VANGLE_OFS = 0x74, SF_MOVETYPE_FOLLOW = 12, LSG_EV_MOVETYPE = 0x118,
                 LSG_MOVETYPE_NOCLIP = 8;
static void WpInstallSpriteLoader();
static const char* const kLsgPulse[2] = { "sprites/ef_leapstrikegun_explo.spr", "sprites/ef_leapstrikegunex_explo.spr" };
static const char* const kLsgHoverRing[2] = { "sprites/ef_leapstrikegun_fly.spr", "sprites/ef_leapstrikegunex_fly.spr" };
static std::string g_lsgFxMap; // the map they were precached for
static const int SF_EV_SEQUENCE = 0x138, SF_EV_FRAME = 0x140, SF_EV_ANIMTIME = 0x144, SF_EV_FRAMERATE = 0x148;
static const int SF_EV_SCALE = 0x154, SF_EV_RENDERMODE = 0x160, SF_EV_RENDERAMT = 0x164; // (mp.dll's entvars save table)

static void SfLsgPrecache(PrecacheFn model, PrecacheFn sound)
{
    static const char* kSprites[2][3] = {
        { "sprites/ef_leapstrikegun_shoot.spr", "sprites/ef_leapstrikegun_hit.spr", "sprites/ef_leapstrikegun_jump.spr" },
        { "sprites/ef_leapstrikegunex_shoot.spr", "sprites/ef_leapstrikegunex_hit.spr", "sprites/ef_leapstrikegunex_jump.spr" } };
    WpInstallSpriteLoader();
    for (int g = 0; g < 2; ++g)
    {
        model(kLsgPulse[g]);
        model(kLsgHoverRing[g]);
        for (int k = 0; k < 3; ++k)
            g_lsgSprite[g][k] = model(kSprites[g][k]);
    }
    model("models/ef_leapstrikegun_landing.mdl");
    static const char* kMore[] = { "models/ef_leapstrikegun%s_jumpfx.mdl", "models/ef_leapstrikegun%s_jumpdash.mdl",
                                   "models/ef_leapstrikegun%s_flying.mdl", "models/ef_leapstrikegun%s_fall.mdl",
                                   "sprites/ef_leapstrikegun%s_projectile.spr" };
    for (int g = 0; g < 2; g++)
        for (const char* m : kMore)
        {
            char name[96];
            sprintf_s(name, m, g ? "ex" : "");
            model(name); // (all ten are in the game's packs, checked 2026-11-21)
        }
    model("models/ef_leapstrikegunex_landing.mdl");
    sound("weapons/leapstrikegun-1_exp.wav");
    sound("weapons/leapstrikegun-1.wav"); // the shot (the user, 2026-11-21: "no sound when shooting")
    sound("weapons/leapstrikegunex-1.wav");
    sound("weapons/leapstrikegunex-1_exp.wav");
    sound("weapons/leapstrikegun_change_fly_exp.wav");
    std::string map = String(*(int*)((DWORD)*g_pGlobals + GV_MAPNAME));
    if (map == g_lsgFxMap)
        return; // (this comes with every weapon somebody buys: 4,000 pairs of the lines below in the log of #308)
    g_lsgFxMap = map;
    Log("Gravity Repulsor revision 5: scaled Gravity Strike landing shockwave");
    Log("Abyss Repulsor revision 3: shared scaled landing shockwave");
}

static const DWORD MP_ENTITY_CREATE5 = 0x113e6940;
static const DWORD MP_UTIL_SET_ORIGIN = 0x11519ec0;
typedef void* (__cdecl* SfCreate5Fn)(const char*, const float*, const float*, void*, int);
typedef void (__cdecl* SfUtilSetOriginFn)(unsigned char*, const float*);

static bool SfLsgFxReady()
{
    return !g_lsgFxMap.empty() && g_lsgFxMap == String(*(int*)((DWORD)*g_pGlobals + GV_MAPNAME));
}

// one of the gun's sprites, played once at `at`
static void SfLsgSprite(bool ex, int which, V3 at, int scale, int framerate)
{
    int index = g_lsgSprite[ex ? 1 : 0][which];
    if (!index || !SfLsgFxReady() || !g_MessageBegin || !g_WriteByte || !g_WriteShort || !g_WriteCoord || !g_MessageEnd)
        return;
    float a[3] = { at.x, at.y, at.z };
    g_MessageBegin(4 /* MSG_PVS */, 23 /* SVC_TEMPENTITY */, a, nullptr);
    g_WriteByte(3); // TE_EXPLOSION (CSO's: 4 bytes after the sprite, see GunBlast)
    g_WriteCoord(a[0]);
    g_WriteCoord(a[1]);
    g_WriteCoord(a[2]);
    g_WriteShort(index);
    g_WriteByte(scale);
    g_WriteByte(framerate);
    g_WriteByte(2 | 4 | 8); // no light, no sound, no particles
    g_WriteByte(0);
    g_MessageEnd();
}

// short-lived entities: the landing blast's model, the sound of a round where it lands
struct SfFx
{
    void* edict;
    void* priv;
    float until;
    int level;
    float start = 0, fps = 0; // a sprite: its frame follows the clock (sprites don't play by themselves)
    int frames = 0;
    bool loop = false;
};
static std::vector<SfFx> g_sfFx;

static void SfFxSpawn(V3 at, const char* model, const char* sound, float life)
{
    if (!SfLsgFxReady())
        return;
    static const char kClass[] = "info_target";
    const char* base = *(const char**)((DWORD)*g_pGlobals + GV_STRINGBASE);
    void* edict = ((CreateNamedFn)(MP_CREATE_NAMED + g_mpDelta))((int)(kClass - base), 0);
    void* priv = edict ? PrivateOf(edict) : nullptr;
    if (!priv)
        return;
    unsigned char* v = Vars(edict);
    float* o = (float*)(v + EV_ORIGIN);
    o[0] = at.x, o[1] = at.y, o[2] = at.z;
    if (model)
    {
        (*(SfSetModelFn*)(MP_SET_MODEL + g_mpDelta))(edict, model);
        F<int>(v, EV_SOLID_OFS) = 0;
        F<int>(v, SF_EV_SEQUENCE) = 0;
        F<float>(v, SF_EV_FRAME) = 0;
        F<float>(v, SF_EV_ANIMTIME) = Now();
        F<float>(v, SF_EV_FRAMERATE) = 1.0f;
    }
    // Link the existing custom effect entity into the world, as the latest
    // release does. Keep its constructor, movement mode and animation fields.
    const float origin[3] = { at.x, at.y, at.z };
    ((SfUtilSetOriginFn)(MP_UTIL_SET_ORIGIN + g_mpDelta))(v, origin);
    if (sound)
        SfSound(edict, sound);
    g_sfFx.push_back({ edict, priv, Now() + life, g_nav.level });
}

// the launcher's sprite temp entity (type 0x11, its pulse-ring fallback): a view-parallel sprite at a
// point, sent to one player. Exactly two bytes after the sprite - TE 3 (the explosion) takes four, and a
// wrong count drops the client ("CL_ParseServerMessage: Bad server message", 2026-11-20).
static void SfTeSprite(int spriteIndex, void* playerEdict, const float* at)
{
    if (!spriteIndex || !playerEdict || !g_MessageBegin || !g_WriteByte || !g_WriteShort || !g_WriteCoord || !g_MessageEnd)
        return;
    g_MessageBegin(1 /* MSG_ONE, the launcher's own choice */, 23 /* SVC_TEMPENTITY */, nullptr, playerEdict);
    g_WriteByte(0x11);
    g_WriteCoord(at[0]);
    g_WriteCoord(at[1]);
    g_WriteCoord(at[2]);
    g_WriteShort(spriteIndex);
    g_WriteByte(10);   // scale, tenths
    g_WriteByte(0xff); // alpha
    g_MessageEnd();
}

// the round's flat ring where it lands: the oriented sprite on an entity lying flat (pitch 90), additive
static SfFx* SfLsgFlatSprite(V3 at, const char* sprite, float scale, float life, int frames, float fps, bool loop)
{
    const size_t before = g_sfFx.size();
    SfFxSpawn(at, sprite, nullptr, life);
    if (g_sfFx.size() == before)
        return nullptr;
    SfFx& f = g_sfFx.back();
    unsigned char* v = Vars(f.edict);
    float* ang = (float*)(v + EV_ANGLES);
    ang[0] = 90.0f, ang[1] = 0, ang[2] = 0;
    F<float>(v, SF_EV_FRAMERATE) = 0;
    for (int axis = 0; axis < 3; ++axis)
        F<float>(v, SF_EV_SCALE + axis * sizeof(float)) = scale;
    F<int>(v, SF_EV_RENDERMODE) = 5; // kRenderTransAdd
    F<float>(v, SF_EV_RENDERAMT) = 255.0f;
    f.start = Now();
    f.fps = fps;
    f.frames = frames;
    f.loop = loop;
    return &f;
}

// the round itself: the projectile sprite flying from the gun to where the shot lands
static void SfLsgProjectile(bool ex, V3 from, V3 to, float speed)
{
    float dist = Len(to - from);
    if (dist < 40.0f || !SfLsgFxReady() || speed < 100.0f)
        return;
    size_t before = g_sfFx.size();
    SfFxSpawn(from, ex ? "sprites/ef_leapstrikegunex_projectile.spr" : "sprites/ef_leapstrikegun_projectile.spr",
              nullptr, dist / speed);
    if (g_sfFx.size() == before)
        return;
    SfFx& f = g_sfFx.back();
    unsigned char* v = Vars(f.edict);
    V3 dir = (to - from) * (1.0f / dist);
    float* vel = (float*)(v + EV_VELOCITY);
    vel[0] = dir.x * speed, vel[1] = dir.y * speed, vel[2] = dir.z * speed;
    F<int>(v, LSG_EV_MOVETYPE) = LSG_MOVETYPE_NOCLIP;
    F<float>(v, SF_EV_FRAMERATE) = 0;
    F<float>(v, SF_EV_SCALE) = 0.25f;
    F<int>(v, SF_EV_RENDERMODE) = 5;
    F<float>(v, SF_EV_RENDERAMT) = 255.0f;
    f.start = Now();
    f.fps = 30.0f;
    f.frames = ex ? 14 : 15;
    f.loop = true;
}

// an effect model that follows the player (MOVETYPE_FOLLOW: the engine keeps it on the aiment, offset by v_angle)
static void SfLsgAttachOff(SfPlayer& s)
{
    for (SfFx& f : g_sfFx)
        if (f.edict == s.lsgAtt && (!s.lsgHoverPriv || f.priv == s.lsgHoverPriv))
            f.until = 0; // (removed by SfFxFrame)
    s.lsgAtt = nullptr;
    s.lsgHoverPriv = nullptr;
}

static void SfLsgAttach(void* player, SfPlayer& s, const char* kind)
{
    SfLsgAttachOff(s);
    char model[96];
    sprintf_s(model, "models/ef_leapstrikegun%s_%s.mdl", s.lsgEx ? "ex" : "", kind);
    size_t before = g_sfFx.size();
    SfFxSpawn(Origin(player), model, nullptr, 12.0f);
    if (g_sfFx.size() == before)
        return;
    SfFx& f = g_sfFx.back();
    unsigned char* v = Vars(f.edict);
    F<int>(v, LSG_EV_MOVETYPE) = SF_MOVETYPE_FOLLOW;
    F<void*>(v, SF_EV_AIMENT) = *(void**)(Vars(player) + EV_CONTAINING_ENTITY);
    float* ofs = (float*)(v + SF_EV_VANGLE_OFS);
    ofs[0] = ofs[1] = ofs[2] = 0;
    s.lsgAtt = f.edict;
}

static void SfLsgHoverFx(void* player, SfPlayer& s)
{
    const bool ducking = (F<int>(Vars(player), EV_FLAGS) & 0x4000) != 0;
    const V3 feet = Origin(player) - V3{ 0, 0, (ducking ? 16.0f : 34.0f) + (s.lsgEx ? 5.0f : 0.0f) };
    if (s.lsgHoverPriv && s.lsgHoverEx != s.lsgEx)
        SfLsgAttachOff(s);
    if (!s.lsgAtt || *(int*)s.lsgAtt != 0 || PrivateOf(s.lsgAtt) != s.lsgHoverPriv)
    {
        const int variant = s.lsgEx ? 1 : 0;
        auto fx = SfLsgFlatSprite(feet, kLsgHoverRing[variant], s.lsgEx ? 0.50f : 0.75f, 7.0f,
                                  s.lsgEx ? 20 : 30, 30.0f, true);
        if (!fx)
            return;
        s.lsgAtt = fx->edict;
        s.lsgHoverPriv = fx->priv;
        s.lsgHoverEx = s.lsgEx;
    }
    using SetOriginFn = void(__cdecl*)(void*, const V3*);
    ((SetOriginFn)(0x11519ec0 + g_mpDelta))(Vars(s.lsgAtt), &feet);
}

static void SfFxFrame(float now)
{
    for (size_t i = 0; i < g_sfFx.size();)
    {
        SfFx& f = g_sfFx[i];
        bool alive = f.level == g_nav.level && *(int*)f.edict == 0 && PrivateOf(f.edict) == f.priv;
        if (alive && now < f.until)
        {
            if (f.frames)
                F<float>(Vars(f.edict), SF_EV_FRAME) =
                    f.loop ? fmodf((now - f.start) * f.fps, (float)f.frames)
                           : (std::min)((float)(f.frames - 1), (now - f.start) * f.fps);
            i++;
            continue;
        }
        if (alive)
            F<int>(Vars(f.edict), EV_FLAGS) |= SF_FL_KILLME;
        g_sfFx.erase(g_sfFx.begin() + i);
    }
}

static bool SfLsgIsEx(void* weapon)
{
    unsigned char* pev = weapon && Readable((unsigned char*)weapon + 8, 4) ? *(unsigned char**)((unsigned char*)weapon + 8)
                                                                          : nullptr;
    return pev && !strcmp(String(*(int*)pev), "weapon_leapstrikegunex");
}

// called by gun_fixes.inl after each shot: the shot's sound, the round flying (ProjSpeed) and its explosion where it
// lands with the game's numbers: ProjExploRadius (2 m), ProjExploDamage 20 / 220 zombie / 538 scenario, x2 while
// hovering (ProjExploDamageBModeRatio), the knockback of the target's state (ground 450, jump 350, forward jump 350,
// ducking 260) on zombies and monsters; then the hit and hexagon sprites, the flat ring and the "-1_exp" sound.
// (Earlier botassist fired a bullet, a small blast and a pulse around the player, its own guesses: gone.)
static void FvDeal(void* enemy, void* owner, float damage);

static void SfLsgShot(void* player, void* weapon, const float* hit, void* directTarget)
{
    bool ex = SfLsgIsEx(weapon);
    V3 at = Vec(hit);
    SfSound(*(void**)(Vars(player) + EV_CONTAINING_ENTITY), ex ? "weapons/leapstrikegunex-1.wav" : "weapons/leapstrikegun-1.wav");
    SfLsgProjectile(ex, Eye(player) + SfAim(player) * 24.0f - V3{ 0, 0, 8 }, at, SfProp(weapon, LSGP_PROJ_SPEED, 2000.0f));
    float radius = SfProp(weapon, LSGP_PROJ_RADIUS, 2.0f) * SF_METER;
    float damage = SfLsgDamage(weapon, LSGP_PROJ_DMG, LSGP_PROJ_DMG_Z, LSGP_PROJ_DMG_S, 20.0f, 220.0f, 538.0f) *
                   SfLsgBonus(player, weapon);
    if (ZombieMode(GameMode()) || CoopMode())
        ForEntitiesNear(at, radius, [&](void* e) {
            if (!SfEnemy(e, player))
                return;
            int fl = F<int>(Vars(e), EV_FLAGS);
            float kb = !(fl & SF_FL_ONGROUND) ? SfProp(weapon, LSGP_KB_JUMP, 350.0f)
                       : (fl & 0x4000 /* FL_DUCKING */) ? SfProp(weapon, LSGP_KB_DUCK, 260.0f)
                                                       : SfProp(weapon, LSGP_KB_GROUND, 450.0f);
            SfKnock(e, at, kb, 0);
        });
    // A projectile that contacts an enemy deals its full impact damage. The
    // blast still falls off for enemies around that hit and cannot hit it twice.
    const bool directHit = !ex && SfDamageTarget(directTarget, player);
    SfGbBlast(at,player,damage,radius,directTarget,directHit?Vars(directTarget):nullptr);
    if (directHit)
        FvDeal(directTarget, player, damage);
    SfLsgSprite(ex, LSG_FX_HIT, at, 6, 30);
    SfLsgSprite(ex, LSG_FX_SHOOT, at, 4, 40);
    const V3 torso = Center(player) + V3{ 0, 0, 4.0f };
    const float scale = SfProp(weapon, LSGP_AMODE_FX_SCALE, 3.6f);
    SfLsgFlatSprite(torso, kLsgPulse[ex ? 1 : 0], scale, 0.30f, 15, 50.0f, false);
    float pulseDamage = SfLsgDamage(weapon, LSGP_AMODE_DMG, LSGP_AMODE_DMG_Z, LSGP_AMODE_DMG_S, 11.0f, 314.0f, 666.0f);
    const int owner = SfIndex(player);
    if (owner && g_sf[owner].phase == 2)
        pulseDamage *= SfProp(weapon, LSGP_AMODE_BMODE_RATIO, 2.0f);
    const float pulseRadius = SfProp(weapon, LSGP_AMODE_RADIUS, 10.0f) * SF_METER;
    SfGbBlast(torso,player,pulseDamage,pulseRadius);
    SfFxSpawn(at, nullptr, ex ? "weapons/leapstrikegunex-1_exp.wav" : "weapons/leapstrikegun-1_exp.wav", 1.0f);
}

// The video (the user's, "CSN:S Gravity Repulsor Review", 2026-11-21) and the game's own help panel: the gauge fills
// in about 10 s (+9-10%/s on the HUD); the leap takes the player up (to the training room's ceiling); hovering lasts
// about 6 s and he can shoot meanwhile; when it ends with the gun in hand the Gravity Strike goes off by itself (panel:
// "right-click during Anti-Graviton to use directly, or it automatically activates if you're using a weapon when the
// Anti-Graviton ends"); after landing the gauge was at about 25%. Hover and fall go through the player's own gravity
// (pev +0x12c: the client predicts it, no jerks), the leap is one push.
static const int SF_EV_GRAVITY = 0x12c;
// The game's numbers (LEAPSTRIKEGUN_prop): the gauge gains 1 every GaugeChargeInterval (0.25 s, zombie 0.1 s: the
// video's 10 s); the leap goes at LeapSpeed (760 / 930 zombie / 500 scenario) for LeapTime (0.75 s), at least
// LeapMinPitch (25 degrees) up; its blast covers LeapExploRadius (4 m) with AModeExploDamage (11 / 314 / 666); the
// landing shockwave uses AModeExploRadius (10 m). The strike
// gives back up to MaxSpecialCharge (80). The hover's length has no number of its own: 6 s from the video.
static const float LSG_HOVER_S = 6.0f;

// What the game still has (2026-11-21): client.dll's LeapStrikeGunEffectManager draws the gauge and the charged look
// (the purple lightning, the change_* sounds) from the weapon's +0x168 (0-100; 100 = charged) and its state +0x1c0
// (2 and up: the flying sounds); mp.dll resets +0x168 when the gun is dropped (0x10e662e0: "when dropped and picked up
// again the energy resets") and has CLeapStrikeGunModule, the player movement of the leap (1), the hover (2) and the
// dive (3), but what started it, the anti-gravity rounds (leapstrikegun_proj) and the dive (leapstrikegun_dive) are
// gone. botassist keeps the gauge and the state in the weapon so the game shows them, and does the moves itself.
// Gravity Repulsor and Abyss Repulsor (weapon_leapstrikegunex: CLeapStrikeGunEX shares every function but its
// precache and spawn).
static const int WPN_LSG_ENERGY = 0x168, WPN_LSG_STATE = 0x1c0;
static const DWORD MP_EMIT_SOUND = 0x114fe930; // cdecl edict, channel, sample, volume, attenuation, flags, pitch
typedef void (*EmitSoundFn)(void* edict, int channel, const char* sample, float vol, float attn, int flags, int pitch);

static bool SfIsLsg(const char* cls)
{
    return !strcmp(cls, "weapon_leapstrikegun") || !strcmp(cls, "weapon_leapstrikegunex");
}

static void SfSound(void* edict, const char* sample)
{
    __try
    {
        ((EmitSoundFn)(MP_EMIT_SOUND + g_mpDelta))(edict, 1 /* CHAN_WEAPON */, sample, 1.0f, 0.8f, 0, 100);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

static void SfLsgSetState(void* weapon, int phase)
{
    if (weapon)
        *(int*)((unsigned char*)weapon + WPN_LSG_STATE) = phase;
}

static float SfLsgStrikeDamage(void* weapon)
{
    const float base = SfLsgDamage(weapon, LSGP_AMODE_DMG, LSGP_AMODE_DMG_Z, LSGP_AMODE_DMG_S, 11.0f, 314.0f, 666.0f);
    const float hoverRatio = SfProp(weapon, LSGP_AMODE_BMODE_RATIO, 2.0f);
    // The Training reference shows roughly 2.3k at 3 m. Tune the landing
    // separately from the hover pulse while keeping mode stats and falloff.
    constexpr float landingRatio = 5.25f;
    return base * hoverRatio * landingRatio;
}

static bool FvSight(V3 from, void* enemy, void* owner);
static void SboNativeHit(void* owner);

static int SfLsgShockwave(void* player, V3 at, float damage, float radius)
{
    if (radius <= 0 || damage <= 0)
        return 0;
    const V3 landing = Origin(player);
    int hits = 0;
    ForEntitiesNear(landing, radius, [&](void* target) {
        if (!SfDamageTarget(target, player))
            return;
        const float distance = SfObstacle(target,player)?Len(SfDamagePoint(target,landing,player)-landing):Len(Origin(target)-landing);
        if (distance >= radius || !FvSight(at, target, player))
            return;
        const float health = F<float>(Vars(target), EV_HEALTH);
        FvDeal(target, player, damage * (1.0f - distance / radius));
        if (F<float>(Vars(target), EV_HEALTH) < health)
        {
            ++hits;
            SfKnock(target, at, 900.0f, 300.0f);
        }
    });
    if (hits)
        SboNativeHit(player);
    return hits;
}

static void SfLsgStrike(void* player, void* weapon, SfPlayer& s, float now)
{
    unsigned char* v = Vars(player);
    float* vel = (float*)(v + EV_VELOCITY);
    vel[0] *= 0.2f;
    vel[1] *= 0.2f;
    vel[2] = -1600.0f;
    F<float>(v, SF_EV_GRAVITY) = 3.0f; // straight down, fast
    s.lsgStrikeDamage = SfLsgStrikeDamage(weapon);
    s.lsgStrikeRadius = SfProp(weapon, LSGP_AMODE_RADIUS, 10.0f) * SF_METER;
    s.phase = 3;
    s.phaseAt = now;
    s.invulnUntil = now + 4.0f; // until it lands (then 1.5 s more)
    SfLsgSetState(weapon, 3);
    SfLsgAttach(player, s, "fall");
}

// where the leap goes: the aim, at least LeapMinPitch up, at LeapSpeed
static V3 SfLsgLeapVelocity(void* player, void* weapon)
{
    V3 aim = SfAim(player);
    float flat = sqrtf(aim.x * aim.x + aim.y * aim.y);
    float pitch = atan2f(aim.z, flat), minPitch = SfProp(weapon, LSGP_LEAP_MIN_PITCH, 25.0f) / RAD;
    if (pitch < minPitch)
        pitch = minPitch;
    float yaw = atan2f(aim.y, aim.x);
    float speed = SfPropMode(weapon, LSGP_LEAP_SPEED, LSGP_LEAP_SPEED_Z, LSGP_LEAP_SPEED_S, 760.0f, 930.0f, 500.0f);
    return V3{ cosf(pitch) * cosf(yaw), cosf(pitch) * sinf(yaw), sinf(pitch) } * speed;
}

static void SfLsgRecharge(SfPlayer& s, void* weapon, float dt)
{
    if (s.lsgChargeWeapon != weapon) {
        s.energy = 0;
        s.lsgChargeWeapon = weapon;
    }
    if (!weapon || s.phase != 0) return;
    int& energy = F<int>((unsigned char*)weapon, WPN_LSG_ENERGY);
    if (energy < 0) energy = 0; // (a re-used entity's garbage: it would never fill)
    if (energy >= 100) return;
    float interval = SfPropMode(weapon, LSGP_GAUGE_INTERVAL, LSGP_GAUGE_INTERVAL_Z, LSGP_GAUGE_INTERVAL_S, .25f, .1f, .25f);
    s.energy += dt / (std::max)(.01f, interval);
    int add = (int)s.energy;
    s.energy -= add;
    energy = (std::min)(100, energy + add);
}

// The weapons' common frame (0x11528830) takes the right button out of the player's buttons as soon as the gun may use it, and this
// gun's own second attack is empty: with the gauge full, the click was gone before SfFrame looked at it and nothing happened (#333).
// It's read here, before that.
static const DWORD MP_LSG_TABLES[] = { 0x11872804, 0x11873160 }; // CSimpleWpn<CLeapStrikeGun>, <CLeapStrikeGunEX>: the guns made
static WeaponFn g_lsgPost = nullptr;
static void __fastcall SfLsgPost(void* weapon, void* edx)
{
    unsigned char* owner = F<unsigned char*>((unsigned char*)weapon, 0xd0);
    unsigned char* v = owner ? F<unsigned char*>(owner, 8) : nullptr;
    int index = v ? SfIndex(*(void**)(v + EV_CONTAINING_ENTITY)) : 0;
    if (index >= 1 && index <= 32)
    {
        bool right = (F<int>(v, SF_EV_BUTTON) & SF_IN_ATTACK2) != 0;
        if (right && !g_sf[index].lsgRight)
            g_sf[index].lsgClick = true;
        g_sf[index].lsgRight = right;
    }
    g_lsgPost(weapon, edx);
}

static bool SfLsgWatchClick()
{
    int found = 0;
    for (DWORD table : MP_LSG_TABLES)
    {
        void** vt = (void**)(table + g_mpDelta);
        DWORD old;
        if (!Readable(vt, 169 * 4) || vt[111] != (void*)(0x11528830 + g_mpDelta) || vt[168] != (void*)(0x10657440 + g_mpDelta) ||
            !VirtualProtect(vt + 111, 4, PAGE_READWRITE, &old))
            continue;
        g_lsgPost = (WeaponFn)vt[111];
        vt[111] = (void*)SfLsgPost;
        VirtualProtect(vt + 111, 4, old, &old);
        found++;
    }
    return found == 2;
}

static void SfLsgFrame(void* player, SfPlayer& s, void* weapon, bool active, int pressed, float now, float dt)
{
    unsigned char* v = Vars(player);
    float* vel = (float*)(v + EV_VELOCITY);
    bool ground = (F<int>(v, EV_FLAGS) & SF_FL_ONGROUND) != 0;
    int* energy = active ? (int*)((unsigned char*)weapon + WPN_LSG_ENERGY) : nullptr;
    if (active && s.phase != 3)
        s.lsgEx = SfLsgIsEx(weapon);

    if (energy && (pressed & SF_IN_ATTACK2))
    {
        if (s.phase == 0 && *energy >= 100)
        {
            // Repulsor Leap: the enemies around are hurt and pushed, then the player is thrown where he aims
            s.leapHits = SfArea(Origin(player), player,
                                SfLsgDamage(weapon, LSGP_AMODE_DMG, LSGP_AMODE_DMG_Z, LSGP_AMODE_DMG_S, 11.0f, 314.0f, 666.0f),
                                SfProp(weapon, LSGP_LEAP_RADIUS, 4.0f) * SF_METER, 650.0f, 250.0f, 0);
            SfLsgSprite(s.lsgEx, LSG_FX_JUMP, Origin(player) - V3{ 0, 0, 20 }, 10, 30);
            SfFxSpawn(Origin(player) - V3{ 0, 0, 34 },
                      s.lsgEx ? "models/ef_leapstrikegunex_jumpfx.mdl" : "models/ef_leapstrikegun_jumpfx.mdl", nullptr, 1.1f);
            SfLsgAttach(player, s, "jumpdash");
            s.leapVel = SfLsgLeapVelocity(player, weapon);
            s.leapFor = SfPropMode(weapon, LSGP_LEAP_TIME, LSGP_LEAP_TIME_Z, LSGP_LEAP_TIME_S, 0.75f, 0.75f, 0.75f);
            vel[0] = s.leapVel.x, vel[1] = s.leapVel.y, vel[2] = s.leapVel.z;
            *energy = 0;
            s.energy = 0;
            s.phase = 1;
            s.phaseAt = now;
            SfLsgSetState(weapon, 1);
            return;
        }
        if (s.phase == 2)
        {
            SfLsgStrike(player, weapon, s, now); // Gravity Strike, used directly
            return;
        }
    }
    if (s.phase == 1 && now - s.phaseAt < s.leapFor)
    {
        vel[0] = s.leapVel.x, vel[1] = s.leapVel.y, vel[2] = s.leapVel.z; // the leap keeps its speed for LeapTime
        if (s.lsgAtt == nullptr && active) // (the trail)
            SfLsgAttach(player, s, "jumpdash");
    }
    else if (s.phase == 1)
    {
        if (active)
        {
            s.phase = 2; // Anti-Graviton: hovers, free to move and shoot
            s.phaseAt = now;
            vel[2] = 0;
            F<float>(v, SF_EV_GRAVITY) = 0.001f;
            SfLsgSetState(weapon, 2);
            SfLsgAttachOff(s);
            SfLsgHoverFx(player, s);
        }
        else
        {
            s.phase = 0;
            s.energy = 0;
        }
    }
    else if (s.phase == 2)
    {
        if (!active)
        {
            F<float>(v, SF_EV_GRAVITY) = 1.0f;
            s.phase = 0;
        }
        else if (now - s.phaseAt >= LSG_HOVER_S || ground)
            SfLsgStrike(player, weapon, s, now); // the hover ended with the gun in hand: the strike goes off by itself
        else
        {
            if (vel[2] < -40.0f || vel[2] > 40.0f)
                vel[2] *= 0.5f;
            SfLsgHoverFx(player, s);
        }
    }
    else if (s.phase == 3)
    {
        if (ground)
        {
            F<float>(v, SF_EV_GRAVITY) = 1.0f;
            const V3 origin = Origin(player);
            TraceResult tr;
            Trace(origin, origin - V3{ 0, 0, 120 }, player, 1, tr);
            const V3 floor = (tr.flFraction < 1.0f && !tr.fStartSolid ? Vec(tr.vecEndPos)
                : origin - V3{ 0, 0, (F<int>(v, EV_FLAGS) & 0x4000) ? 18.0f : 36.0f }) + V3{ 0, 0, 2.0f };
            const int hits = SfLsgShockwave(player, floor + V3{ 0, 0, 12.0f },
                                           s.lsgStrikeDamage, s.lsgStrikeRadius);
            SfSound(*(void**)(v + EV_CONTAINING_ENTITY), "weapons/leapstrikegun_change_fly_exp.wav");
            SfFxSpawn(floor, s.lsgEx ? "models/ef_leapstrikegunex_landing.mdl" : "models/ef_leapstrikegun_landing.mdl",
                      nullptr, 1.1f);
            SfLsgSprite(s.lsgEx, LSG_FX_HIT, floor + V3{ 0, 0, 40 }, 14, 30);
            s.invulnUntil = now + 1.5f;
            s.phase = 0;
            if (active)
                SfLsgSetState(weapon, 0);
            SfLsgAttachOff(s);
            if (energy) // energy back for the enemies the leap and the strike hit, at most MaxSpecialCharge (80)
                *energy = (std::max)(*energy, (std::min)((int)SfProp(weapon, LSGP_MAX_SPECIAL, 80.0f),
                                                         20 + (s.leapHits + hits) * 5));
        }
        else if (now - s.phaseAt > 3.0f)
        {
            F<float>(v, SF_EV_GRAVITY) = 1.0f;
            s.invulnUntil = now;
            s.phase = 0;
        }
        else if (vel[2] > -1600.0f)
            vel[2] = -1600.0f;
    }
    if (energy && s.phase == 0 && *(int*)((unsigned char*)weapon + WPN_LSG_STATE) != 0)
        SfLsgSetState(weapon, 0);
    if (s.phase == 0 && s.lsgAtt)
        SfLsgAttachOff(s);
}

// ---------------------------------------------------------------- Giga Break
static bool SfGbZombieRules()
{
    const int mode = GameMode();
    return ZombieMode(mode) || mode == MODE_TRAINING;
}

static bool SfBlackHoleMode()
{
    return !CoopMode() && SfGbZombieRules();
}

static bool SfWingmanMode()
{
    return SfGbZombieRules() || CoopMode();
}


enum
{
    GBP_CLIP2_TOTAL = 0x118, GBP_CLIP2_TIME = 0x150, GBP_CLIP2_AMOUNT = 0x1f8, GBP_SHOOT_DMG = 0x5b0,
    GBP_SHOT_EXP_COUNT = 0x6c8, GBP_SHOT_EXP_RADIUS = 0x700, GBP_SHOT_EXP_DMG = 0x738,
    GBP_FULL_EXP_COUNT = 0x818, GBP_FULL_EXP_RADIUS = 0x850, GBP_FULL_EXP_DMG = 0x888, GBP_SHOOT_CYCLE = 0xb98,
    GBP_SWING1_DELAY = 0xce8, GBP_SWING1_RADIUS = 0xdc8, GBP_SWING1_DMG = 0xe00,
    GBP_SWING1_KB_Z = 0xee0, GBP_SWING1_UP_Z = 0xf88, GBP_SWING2_DELAY = 0xff8, GBP_SWING2_RANGE = 0x10a0,
    GBP_SWING2_RADIUS = 0x10d8, GBP_SWING2_DMG = 0x1110, GBP_HOLE_TIME_Z = 0x11f0, GBP_HOLE_RANGE = 0x1260,
    GBP_HOLE_RADIUS = 0x1298, GBP_HOLE_FORCE = 0x12d0,
    GBP_BURST_RANGE = 0x1340, GBP_BURST_RADIUS = 0x1378, GBP_BURST_DMG = 0x13b0,
    GBP_CRASH_MOVE = 0x1730, GBP_CRASH_JUMP = 0x1768, GBP_CRASH_GOD = 0x17a0, GBP_CRASH_DIVE_TIME = 0x1810,
    GBP_CRASH_DIVE_SPEED = 0x1848, GBP_CRASH_RADIUS = 0x18b8,
    GBP_CRASH_DMG = 0x18f0, GBP_CRASH_SIDE = 0x1998, GBP_CRASH_UP = 0x1a40,
    GBP_WING_OUTER = 0x1d50, GBP_WING_INNER = 0x1d88, GBP_WING_TIME = 0x1dc0, GBP_WING_DMG = 0x1df8,
    GBP_WING_CLOSE_TIME = 0x2098, GBP_WING_CLOSE_DMG = 0x20d0,
    GBP_SHIELD_HITS_Z = 0x24c0, GBP_SHIELD_HITS_S = 0x24f8, GBP_SHIELD_TIME_Z = 0x2568, GBP_SHIELD_TIME_S = 0x25a0,
    GBP_SHIELD_COOLDOWN_Z = 0x2610, GBP_SHIELD_COOLDOWN_S = 0x2648, GBP_SHIELD_GOD_TIME = 0x2680,
    GBP_SHIELD_DMG = 0x26b8, GBP_SHIELD_RADIUS = 0x2760, GBP_SHIELD_KB = 0x2798, GBP_SHIELD_UP = 0x2840
};
static const int WPN_GB_SPECIAL = 0x168, WPN_GB_CRASH = 0x178, WPN_GB_POWER_LEFT = 0x1cc;

// The Giga Break's effects are client.dll's own: its event handler (0x2564420, event_args +0x30 fparam1, +0x40 bparam1,
// +0x44 bparam2 = which effect) plays them with the game's sprites, models and sounds: 0 the basic shot (beamgun-1,
// the client's bullets; bparam1 1 = the hexagon hit ef_beamgun_shootA_hit.spr + beamgun-1_exp1 at fparam1 units along
// the aim, 4 = the charged hit), 1 shootB1's wave, 2 shootB2's black hole (ef_beamgun_shootB2_exp/landx, exp2 sprite,
// beamgun-2, at fparam1), 3 the Overflow Burst (charge_shootA + chargeshootAhit sprites, beamgun-4/-4_exp, at fparam1),
// 4 the Crash's jump (1) and landing (3), 5 the Wingman's shots (targets' entity indexes in iparam1, iparam2, fparam1,
// fparam2; beamgun-5), 6 Overflow-Beta's aura, 7 the Overflow Shield (ef_beamgun_skill). The server sends them with
// PLAYBACK_EVENT_FULL ([0x121d3c5c], the weapon's event index +0x218); the shots' sending was in the server code that is
// gone, so botassist sends 0, 2, 3, 5 and 7 (1, 4 and 6 the game still sends). The user (2026-11-21): "every two shots
// or so it blows up on the target with a hexagonal sprite opening".
static const DWORD MP_PLAYBACK_EVENT = 0x121d3c5c, MP_VEC3_ORIGIN = 0x121d3a3c;
static const int WPN_EVENT = 0x218;
enum { GBEV_SHOT = 0, GBEV_BLACKHOLE = 2, GBEV_BURST = 3, GBEV_CRASH = 4, GBEV_WINGMAN = 5, GBEV_SHIELD = 7 };
typedef void (*PlaybackEventFn)(int flags, void* invoker, unsigned short ev, float delay, const float* origin,
                                const float* angles, float f1, float f2, int i1, int i2, int b1, int b2);

static void SfGbEvent(void* player, void* weapon, int which, float f1, float f2, int i1, int i2, int b1)
{
    PlaybackEventFn fn = *(PlaybackEventFn*)(MP_PLAYBACK_EVENT + g_mpDelta);
    unsigned short ev = weapon ? *(unsigned short*)((unsigned char*)weapon + WPN_EVENT) : 0;
    if (!fn || !ev)
        return;
    const float* zero = (const float*)(MP_VEC3_ORIGIN + g_mpDelta);
    fn(0 /* everyone, the shooter too: his client doesn't play these by itself */, player, ev, 0.0f, zero, zero, f1, f2,
       i1, i2, b1, which);
}

static void FvDeal(void* enemy, void* owner, float damage);

static float SfGbMode(void* weapon, int normal, float pvp, float zombie, float scenario)
{
    if (CoopMode()) return SfProp(weapon, normal + 112, scenario);
    if (SfGbZombieRules()) return SfProp(weapon, normal + 56, zombie);
    return SfProp(weapon, normal, pvp);
}

struct FvIdentity
{
    void* edict = nullptr;
    void* priv = nullptr;
    int serial = 0, level = -1;
};

static FvIdentity FvId(void* e)
{
    return { e, e ? PrivateOf(e) : nullptr, e ? *(int*)((unsigned char*)e + 4) : 0, g_nav.level };
}

static bool FvValid(const FvIdentity& id)
{
    return id.level == g_nav.level && id.edict && Readable(id.edict, 8) && *(int*)id.edict == 0 &&
           *(int*)((unsigned char*)id.edict + 4) == id.serial && PrivateOf(id.edict) == id.priv;
}

// Native blast damage may skip damageable brushes. Remember their health
// and apply the bullet-compatible fallback only if RadiusDamage missed them.
static void SfGbBlast(V3 at,void* player,float damage,float radius,void* direct,
                      unsigned char* excluded,float knock,float up,int scale)
{
    struct ObjectHit {FvIdentity id;float health;};
    std::vector<ObjectHit> objects;
    auto collect=[&](void* e){
        if(!SfObstacle(e,player)||(excluded&&Vars(e)==excluded))return;
        for(const auto& h:objects)if(h.id.edict==e)return;
        objects.push_back({FvId(e),F<float>(Vars(e),EV_HEALTH)});
    };
    if(direct)collect(direct);
    ForEntitiesNear(at,radius,[&](void* e){
        if(SfEnemy(e,player)&&knock>0)SfKnock(e,at,knock,up);
        if(SfObstacleReach(e,at,radius,player))collect(e);
    });
    float point[3]={at.x,at.y,at.z};
    GunBlast(point,Vars(player),damage,radius,scale,excluded);
    for(const auto& h:objects)
        if(FvValid(h.id)&&SfObstacle(h.id.edict,player)&&
           F<float>(Vars(h.id.edict),EV_HEALTH)>=h.health)
            SfHurt(h.id.edict,player,damage,2);
}

static void SfBgPrimary(void* player, void* weapon, bool normalShot, int anim, bool burst)
{
    const int index = SfIndex(player);
    if (!index) return;
    SfPlayer& state = g_sf[index];
    float hit[3];
    if (normalShot)
    {
        const float damage = SfGbMode(weapon, GBP_SHOOT_DMG, 40.0f, 850.0f, 3600.0f);
        TraceResult aimed={};V3 eye=Eye(player),aim=SfAim(player);Trace(eye,eye+aim*8192.f,player,0,aimed);
        FvIdentity object=SfObstacle(aimed.pHit,player)?FvId(aimed.pHit):FvIdentity{};
        float objectHealth=FvValid(object)?F<float>(Vars(object.edict),EV_HEALTH):0.f;
        void* directTarget=nullptr;
        if (!GunBullet(weapon, 0.008f, (int)damage, 3, BULLET_762, hit,&directTarget))
            return;
        if(FvValid(object)&&object.edict==directTarget&&SfObstacle(object.edict,player)&&F<float>(Vars(object.edict),EV_HEALTH)>=objectHealth)
            SfHurt(object.edict,player,damage,2);
        const float now = Now();
        const int smallCount = (std::max)(1, (int)SfProp(weapon, GBP_SHOT_EXP_COUNT, 2.0f));
        const int largeCount = (std::max)(1, (int)SfProp(weapon, GBP_FULL_EXP_COUNT, 10.0f));
        const float cycle = SfProp(weapon, GBP_SHOOT_CYCLE, 0.3f);
        state.shotRun = now - state.lastShot <= (std::max)(0.5f, cycle * 1.5f) ? state.shotRun + 1 : 1;
        state.lastShot = now;
        const bool large = state.shotRun >= largeCount;
        const bool release = large || state.shotRun % smallCount == 0;
        SfGbEvent(player, weapon, GBEV_SHOT, Len(Vec(hit) - Eye(player)), 0, 0, 0, large ? 4 : release ? 1 : 0);
        if (release)
        {
            const float damage = large ? SfGbMode(weapon, GBP_FULL_EXP_DMG, 10.0f, 11760.0f, 19000.0f)
                                       : SfGbMode(weapon, GBP_SHOT_EXP_DMG, 10.0f, 600.0f, 1800.0f);
            const float radius = large ? SfProp(weapon, GBP_FULL_EXP_RADIUS, 4.0f)
                                       : SfProp(weapon, GBP_SHOT_EXP_RADIUS, 2.0f);
            SfGbBlast(Vec(hit),player,damage,radius*SF_METER,directTarget);
        }
        if (large) state.shotRun = 0;
    }
    else if (burst)
    {
        const V3 eye = Eye(player);
        const float range = SfProp(weapon, GBP_BURST_RANGE, 100.0f) * SF_METER;
        TraceResult tr;
        V3 aim = SfAim(player);
        Trace(eye, eye + aim * range, player, 0, tr);
        const V3 impact = Vec(tr.vecEndPos);
        const V3 at = impact - aim * 12.0f;
        SfGbEvent(player, weapon, GBEV_BURST, Len(impact - eye), 0, 0, 0, 0);
        const float radius = SfProp(weapon, GBP_BURST_RADIUS, 6.0f) * SF_METER;
        const float damage = SfGbMode(weapon, GBP_BURST_DMG, 40.0f, 16800.0f, 78500.0f);
        unsigned char* direct = SfEnemy(tr.pHit, player) ? Vars(tr.pHit) : nullptr;
        const float point[3] = { at.x, at.y, at.z };
        SfGbBlast(at,player,damage,radius,tr.pHit,direct);
        if (direct)
        {
            const float health = F<float>(direct, EV_HEALTH);
            FvDeal(tr.pHit, player, damage);
            if (F<float>(direct, EV_HEALTH) < health)
                SboNativeHit(player);
        }
    }
    (void)anim;
}

static void SfBgMelee(void* player, void* weapon, int swing)
{
    const V3 eye = Eye(player);
    const V3 aim = SfAim(player);
    if (swing == 2)
    {
        const float radius = SfProp(weapon, GBP_SWING1_RADIUS, 5.5f) * SF_METER;
        const float damage = SfGbMode(weapon, GBP_SWING1_DMG, 20.0f, 3000.0f, 3000.0f);
        bool hit = false;
        TraceResult obstacleTrace={};Trace(eye,eye+aim*radius,player,0,obstacleTrace);
        void* directObject=SfObstacle(obstacleTrace.pHit,player)?obstacleTrace.pHit:nullptr;
        if(directObject)SfHurt(directObject,player,damage,2);
        ForEntitiesNear(eye, radius, [&](void* enemy) {
            if(SfObstacle(enemy,player)){
                if(enemy!=directObject&&SfObstacleReach(enemy,eye,radius,player)&&Len(Center(enemy)-eye)<=radius&&
                   (Center(enemy).x-eye.x)*aim.x+(Center(enemy).y-eye.y)*aim.y+(Center(enemy).z-eye.z)*aim.z>=0)SfHurt(enemy,player,damage,2);
                return;
            }
            if (!SfEnemy(enemy, player)) return;
            const V3 delta = Center(enemy) - eye;
            if (Len(delta) > radius || delta.x * aim.x + delta.y * aim.y + delta.z * aim.z < 0
                || !FvSight(eye, enemy, player))
                return;
            const float health = F<float>(Vars(enemy), EV_HEALTH);
            FvDeal(enemy, player, damage);
            hit |= F<float>(Vars(enemy), EV_HEALTH) < health;
            if (SfGbZombieRules())
                SfKnock(enemy, eye, SfProp(weapon, GBP_SWING1_KB_Z, 1800.0f), SfProp(weapon, GBP_SWING1_UP_Z, 190.0f));
        });
        if (hit) SboNativeHit(player);
        return;
    }

    const float range = SfProp(weapon, GBP_SWING2_RANGE, 10.0f) * SF_METER;
    TraceResult tr;
    Trace(eye, eye + aim * range, player, 0, tr);
    const V3 at = Vec(tr.vecEndPos) - aim * 12.0f;
    const float radius = SfProp(weapon, GBP_SWING2_RADIUS, 4.0f) * SF_METER;
    const float damage = SfGbMode(weapon, GBP_SWING2_DMG, 5.0f, 2000.0f, 2000.0f);
    const float point[3] = { at.x, at.y, at.z };
    SfGbBlast(at,player,damage,radius,tr.pHit);
    if (SfBlackHoleMode())
    {
        const float holeRange = SfProp(weapon, GBP_HOLE_RANGE, 10.0f) * SF_METER;
        Trace(eye, eye + aim * holeRange, player, 0, tr);
        const V3 hole = Vec(tr.vecEndPos) - aim * 12.0f;
        g_sfPulls.push_back({ hole, player, Now() + SfProp(weapon, GBP_HOLE_TIME_Z, 0.4f),
                              SfProp(weapon, GBP_HOLE_RADIUS, 5.0f) * SF_METER,
                              SfProp(weapon, GBP_HOLE_FORCE, 800.0f), g_nav.level, PrivateOf(player) });
        SfGbEvent(player, weapon, GBEV_BLACKHOLE, Len(hole - eye), 0, 0, 0, 0);
    }
}

static void SfBgSecondary(void* player, void* weapon, int anim)
{
    const int index = SfIndex(player);
    if (!index) return;
    SfPlayer& state = g_sf[index];
    const float now = Now();
    if (anim == 2 || anim == 3)
    {
        state.gbSwing = anim;
        state.gbSwingWeapon = weapon;
        const float delay = anim == 2 ? SfProp(weapon, GBP_SWING1_DELAY, 0.2f)
                                      : SfProp(weapon, GBP_SWING2_DELAY, 0.3f);
        state.waveAt = now + delay;
    }
    else if (anim == 0xb)
    {
        const V3 aim = SfAim(player);
        const float flat = Len2D(aim);
        const float speed = SfProp(weapon, GBP_CRASH_MOVE, 250.0f);
        auto vars = Vars(player);
        V3& velocity = F<V3>(vars, EV_VELOCITY);
        if (flat > 0.1f)
        {
            velocity.x = aim.x * speed / flat;
            velocity.y = aim.y * speed / flat;
        }
        const float jump = SfProp(weapon, GBP_CRASH_JUMP, 350.0f);
        velocity.z = jump > 0.0f ? jump : 350.0f;
        const float diveDelay = SfProp(weapon, GBP_CRASH_DIVE_TIME, 0.4f);
        state.gbCrashDiveAt = now + (diveDelay > 0.0f ? diveDelay : 0.4f);
        state.crashUntil = now + 3.0f;
        state.gbCrashAirborne = false;
        state.gbCrashWeapon = weapon;
        state.gbCrashDamage = SfGbMode(weapon, GBP_CRASH_DMG, 40.0f, 18000.0f, 65000.0f);
        state.gbCrashRadius = SfProp(weapon, GBP_CRASH_RADIUS, 7.0f) * SF_METER;
        state.gbCrashSide = SfGbMode(weapon, GBP_CRASH_SIDE, 0.0f, 2000.0f, 0.0f);
        state.gbCrashUp = SfGbMode(weapon, GBP_CRASH_UP, 0.0f, 190.0f, 0.0f);
        state.gbCrashGuard = SfProp(weapon, GBP_CRASH_GOD, 1.0f);
        state.invulnUntil = now + 3.0f;
    }
}

// The Wingman's drone: the original server put it next to the player (client.dll only shoots from it, event 5);
// the user (2026-11-21) wanted it seen. An info_target with the game's models/ef_beamgun_wingman.mdl (precached with
// the drums in grenade_fixes.inl, so only on maps loaded since botassist hooked mp.dll), flying (MOVETYPE_NOCLIP,
// not solid) to a spot beside the player's head, facing where he looks; removed when the Giga Break isn't in hand.
static const int SF_EV_MOVETYPE = 0x118, SF_MOVETYPE_NOCLIP = 8;

// Giga Break or Giga Break LE (weapon_beamgunle: CBeamGunLe shares every function of CBeamGun but its precache, its
// prop and its Wingman model; client.dll picks the LE's sprites and models itself, InGameID 0x2d6)
static bool SfIsGb(const char* cls)
{
    return !strcmp(cls, "weapon_beamgun") || !strcmp(cls, "weapon_beamgunle");
}

static bool SfDroneAlive(SfPlayer& s)
{
    return s.droneEdict && *(int*)s.droneEdict == 0 && PrivateOf(s.droneEdict) == s.drone;
}

static void SfDroneRemove(SfPlayer& s)
{
    if (SfDroneAlive(s))
        F<int>(Vars(s.droneEdict), EV_FLAGS) |= SF_FL_KILLME;
    s.drone = s.droneEdict = nullptr;
}

static void SfDroneFrame(void* player, SfPlayer& s, bool want, bool le)
{
    if (!want || g_drumsMap.empty() || g_drumsMap != String(*(int*)((DWORD)*g_pGlobals + GV_MAPNAME)))
    {
        SfDroneRemove(s);
        return;
    }
    if (SfDroneAlive(s) && s.droneLe != le)
        SfDroneRemove(s); // switched between the Giga Break and its LE: the other drone
    if (!SfDroneAlive(s))
    {
        static const char kClass[] = "info_target";
        const char* base = *(const char**)((DWORD)*g_pGlobals + GV_STRINGBASE);
        void* edict = ((CreateNamedFn)(MP_CREATE_NAMED + g_mpDelta))((int)(kClass - base), 0);
        void* priv = edict ? PrivateOf(edict) : nullptr;
        if (!priv)
            return;
        unsigned char* v = Vars(edict);
        float* o = (float*)(v + EV_ORIGIN);
        V3 at = Eye(player);
        o[0] = at.x, o[1] = at.y, o[2] = at.z;
        (*(SfSetModelFn*)(MP_SET_MODEL + g_mpDelta))(edict, le ? "models/ef_beamgunle_wingman.mdl"
                                                               : "models/ef_beamgun_wingman.mdl");
        s.droneLe = le;
        s.droneAnimStart = Now();
        F<int>(v, SF_EV_SEQUENCE) = 0;
        F<float>(v, SF_EV_FRAME) = 0;
        F<float>(v, SF_EV_ANIMTIME) = s.droneAnimStart;
        F<float>(v, SF_EV_FRAMERATE) = 1.0f;
        F<int>(v, SF_EV_MOVETYPE) = SF_MOVETYPE_NOCLIP;
        F<int>(v, EV_SOLID_OFS) = 0;
        s.drone = priv;
        s.droneEdict = edict;
    }
    // In the authored idle, the root is at +10 forward and +36 high.
    // The two turrets are already separated in local Y; use player yaw.
    unsigned char* v = Vars(s.droneEdict);
    const float yaw = F<float>(Vars(player), EV_VANGLE + 4);
    const V3 forward = { cosf(yaw / RAD), sinf(yaw / RAD), 0 };
    const V3 mount = Origin(player) - forward * 10.0f + V3{ 0, 0, 4.0f };
    using SetOriginFn = void(__cdecl*)(void*, const V3*);
    reinterpret_cast<SetOriginFn>(0x11519ec0 + g_mpDelta)(v, &mount);
    F<V3>(v, EV_VELOCITY) = V3{};
    F<V3>(v, EV_ANGLES) = V3{ 0, yaw, 0 };
    const float now = Now();
    const float seconds = (std::max)(0.0f, now - s.droneAnimStart);
    // info_target has no animation think; publish the original 241-frame
    // sequence's normalized phase so the renderer animates it continuously.
    F<float>(v, SF_EV_FRAME) = fmodf(seconds, 8.0f) * 32.0f;
    F<float>(v, SF_EV_ANIMTIME) = now;
}

// The original Wingman renderer is shared by enemies and breakables.
static void SfGbObstacleEvent(void* player, void* weapon, void* target, V3 point);
struct GbWingmanPending {
    FvIdentity owner, target;
    void* weapon = nullptr;
    float at = 0;
};
static GbWingmanPending g_gbWingmanPending[33];

static bool SfGbWingmanShot(void* player, void* weapon, void* target)
{
    if (!SfDamageTarget(target,player)) return false;
    const V3 eye=Eye(player);
    const bool obstacle=SfObstacle(target,player);
    const float inner=SfProp(weapon,GBP_WING_INNER,5.f)*SF_METER;
    const float outer=SfProp(weapon,GBP_WING_OUTER,8.f)*SF_METER;
    const float distance=Len(SfDamagePoint(target,eye,player)-eye);
    if (distance>outer || (obstacle ? !SfObstacleReach(target,eye,outer,player) : !FvSight(eye,target,player)))
        return false;
    if (obstacle) {
        TraceResult tr={}; Trace(eye,Center(target),player,0,tr);
        V3 point=tr.pHit==target?Vec(tr.vecEndPos):SfDamagePoint(target,eye,player);
        SfGbObstacleEvent(player,weapon,target,point);
    } else {
        SfGbEvent(player,weapon,GBEV_WINGMAN,0,0,g_IndexOfEdict(target),0,0);
    }
    float damage=distance<=inner?SfGbMode(weapon,GBP_WING_CLOSE_DMG,0,75,75):
        SfGbMode(weapon,GBP_WING_DMG,0,100,250);
    FvDeal(target,player,damage);
    return true;
}

static void SfGbRecharge(SfPlayer& state, void* weapon, float dt)
{
    if (state.gbChargeWeapon != weapon) {
        state.gbChargeWeapon = weapon;
        state.beta = 0;
        state.shotRun = 0;
        state.lastShot = -100.f;
    }
    if (!weapon) return;
    auto w = (unsigned char*)weapon;
    if (!F<int>(w, WPN_STATE_GB))
    {
        const int capacity = (std::max)(0, (int)SfProp(weapon, GBP_CLIP2_TOTAL, 100.0f));
        int& special = F<int>(w, WPN_GB_SPECIAL);
        if (special < capacity)
        {
            const float interval = SfGbMode(weapon, GBP_CLIP2_TIME, 1.0f, 1.0f, 1.0f);
            state.beta += dt * SfProp(weapon, GBP_CLIP2_AMOUNT, 5.0f) / (std::max)(0.05f, interval);
            const int add = (int)state.beta;
            state.beta -= add;
            special = (std::min)(capacity, special + add);
        }
    }

}

static void GbChordFrame(void* weapon); // gun_fixes.inl

static void SfBgFrame(void* player, SfPlayer& state, void* weapon, bool active, int pressed, float now, float dt)
{
    if (state.crashUntil)
    {
        const bool matching = active && state.gbCrashWeapon == weapon;
        const bool ground = (F<int>(Vars(player), EV_FLAGS) & SF_FL_ONGROUND) != 0;
        state.gbCrashAirborne |= !ground;
        auto w = static_cast<unsigned char*>(weapon);
        const int phase = matching ? F<int>(w, WPN_GB_CRASH) : 0;
        if (matching && phase == 1 && !ground && now >= state.gbCrashDiveAt)
        {
            F<int>(w, WPN_GB_CRASH) = 2;
            const float speed = SfProp(weapon, GBP_CRASH_DIVE_SPEED, 500.0f);
            auto& velocity = F<V3>(Vars(player), EV_VELOCITY);
            velocity.z = (std::min)(velocity.z, -(speed > 0.0f ? speed : 500.0f));
            using SendAnim = void(__fastcall*)(void*, void*, int, int);
            auto table = F<void**>(w, 0);
            reinterpret_cast<SendAnim>(table[0x294 / sizeof(void*)])(w, nullptr, 12, 0);
        }
        const bool nativeContact = phase == 3;
        const bool landed = nativeContact || (state.gbCrashAirborne && ground);
        if (landed && now < state.crashUntil)
        {
            state.crashUntil = 0;
            SfGbBlast(Origin(player) - V3{ 0, 0, 20 }, player, state.gbCrashDamage, state.gbCrashRadius,
                      nullptr,nullptr,(std::max)(0.0f,state.gbCrashSide),(std::max)(0.0f,state.gbCrashUp));
            state.invulnUntil = now + state.gbCrashGuard;
            if (matching)
                SfGbEvent(player, weapon, GBEV_CRASH, 0, 0, 0, 0, 3);
        }
        else if (now >= state.crashUntil)
            state.crashUntil = 0;
    }

    if (!active)
    {
        int index=SfIndex(player);
        if(index>=1&&index<=32)g_gbWingmanPending[index]={};
        state.gbSwingWeapon = nullptr;
        state.waveAt = 0;
        state.shotRun = 0;
        state.lastShot = -100.f;
        return;
    }

    auto w = (unsigned char*)weapon;
    // The game ends an Overflow (and a Crash) only in WeaponIdle (0x10ba18c0, 0x10baba70), which doesn't run while a button
    // is held, and its SecondaryAttack (0x10ba0ff0) does nothing while the state is Overflow with no time left. So a Crash just
    // before the end left the right click dead and the gauge still until a shot (#273). Its times count down to 0 (the weapon
    // clock 0x10657cf0 is always 0): with none left and no Crash going, the Overflow is over.
    if (F<int>(w, WPN_GB_CRASH) && !state.crashUntil)
    {
        if (!state.gbLandedAt || now < state.gbLandedAt)
            state.gbLandedAt = now;
        else if (now - state.gbLandedAt > 1.0f)
            F<int>(w, WPN_GB_CRASH) = 0;
    }
    else
        state.gbLandedAt = 0;
    GbChordFrame(weapon);
    const int overflow = F<int>(w, WPN_STATE_GB);
    if ((overflow == 1 || overflow == 2) && !F<int>(w, WPN_GB_CRASH) && F<float>(w, WPN_GB_POWER_LEFT) < 0.0f)
    {
        using SendAnim = void(__fastcall*)(void*, void*, int, int);
        reinterpret_cast<SendAnim>(F<void**>(w, 0)[0x294 / sizeof(void*)])(w, nullptr, 7, 0); // as the game does
        F<int>(w, WPN_STATE_GB) = 0;
        static int told = 0;
        if (told++ < 10)
            Log("Giga Break: the Overflow ran out (state %d), back to normal", overflow);
    }

    if (state.waveAt && now >= state.waveAt)
    {
        state.waveAt = 0;
        if (state.gbSwingWeapon == weapon)
            SfBgMelee(player, weapon, state.gbSwing);
    }

    const int wingIndex=SfIndex(player);
    if (!SfWingmanMode() || wingIndex<1 || wingIndex>32) return;
    auto& pending=g_gbWingmanPending[wingIndex];
    if (pending.at) {
        if (!FvValid(pending.owner) || pending.owner.edict!=player || pending.weapon!=weapon ||
            !FvValid(pending.target)) pending={};
        else if (now>=pending.at) {
            void* target=pending.target.edict;
            pending={};
            if (SfGbWingmanShot(player,weapon,target)) {
                // Preserve separation even after an unusually long server frame.
                state.nextWingman=(std::max)(state.nextWingman,now+.05f);
                return;
            }
        }
    }
    if (!pending.at && now>=state.nextWingman) {
        const V3 eye=Eye(player);
        const float inner=SfProp(weapon,GBP_WING_INNER,5.f)*SF_METER;
        const float outer=SfProp(weapon,GBP_WING_OUTER,8.f)*SF_METER;
        std::vector<std::pair<float,void*>> targets;
        ForEntitiesNear(eye,outer,[&](void* target) {
            if (!SfDamageTarget(target,player)) return;
            const bool obstacle=SfObstacle(target,player);
            if (obstacle ? !SfObstacleReach(target,eye,outer,player) : !FvSight(eye,target,player)) return;
            float distance=Len(SfDamagePoint(target,eye,player)-eye);
            if (distance<=outer) targets.push_back({distance,target});
        });
        std::sort(targets.begin(),targets.end());
        bool close=!targets.empty()&&targets.front().first<=inner;
        float interval=(std::max)(.05f,close?SfProp(weapon,GBP_WING_CLOSE_TIME,.3f):
            SfProp(weapon,GBP_WING_TIME,.6f));
        state.nextWingman=now+interval;
        if (targets.size()>1)
            pending={FvId(player),FvId(targets[1].second),weapon,now+interval*.5f};
        if (!targets.empty()) SfGbWingmanShot(player,weapon,targets[0].second);
    }

}

// Ignite-10's native throw detour calls this before the later effect helpers.
static void IbThrown(void* grenade,void* ownerPev);
static void SfIgniteThrown(void* grenade,void* ownerPev){IbThrown(grenade,ownerPev);}

#include "frostbite_fixes.inl"
#include "janus1_fixes.inl"
#include "vortex_drill_fixes.inl"
#include "aug_guardians_fixes.inl"
static void KnifeRunSpeed(void* helper, void* weapon, int offset); // (murasame_fixes.inl)
#include "tyrant_mace_fixes.inl"
#include "demolition_hammer_fixes.inl"
#include "ignite7_fixes.inl"
#include "desert_hammer_fixes.inl"
#include "m3dragonex_fixes.inl"
#include "ignitebomb_fixes.inl"
#include "drakar_fixes.inl"
#include "drakar_client_fixes.inl"
#include "m249_ra_fixes.inl"
#include "dual_katana_fixes.inl"
#include "hdaggerb_fixes.inl"
#include "photon_launcher_fixes.inl"
#include "electron3_fixes.inl"
#include "electron11_fixes.inl"
#include "magma_fixes.inl"
#include "icecream_fixes.inl"
#include "hyper_gaebolg_fixes.inl"
#include "rolling_vulcan_fixes.inl"
#include "minigun_umbra_fixes.inl"
#include "naberius_fixes.inl"
#include "sylphid_fixes.inl"
// MPToCL2 case 37 controls the native looping armor screen overlay.
// Types 7/8 select beamgun_loop.webm and beamgunle_loop.webm.
static bool GbPublishShield(void* player, bool le, bool enabled)
{
    const int message = *reinterpret_cast<int*>(0x121d298c + g_mpDelta);
    const int index = SfIndex(player);
    if (!index || !message || !g_MessageBegin || !g_WriteByte || !g_WriteShort || !g_MessageEnd)
        return false;
    g_MessageBegin(1, message, nullptr, player);
    g_WriteByte(37);
    g_WriteShort(index);
    g_WriteByte(enabled ? 1 : 0);
    g_WriteShort(le ? 8 : 7);
    g_MessageEnd();
    return true;
}

static void* GbPossessedWeapon(void* player)
{
    auto owner = static_cast<unsigned char*>(PrivateOf(player));
    if (!owner)
        return nullptr;
    auto weapon = ItemHandle(owner + PLAYER_ITEMS + 16);
    auto pev = weapon && Readable(weapon, 12) ? F<unsigned char*>(weapon, 8) : nullptr;
    if (pev && SfIsGb(String(F<int>(pev, 0))))
        return weapon;

    void* active = nullptr;
    if (SfIsGb(SfActiveClass(player, &active)))
        return active;
    return nullptr;
}

static void GbResetShield(void* player, SfPlayer& state)
{
    if (state.shieldGlowSent)
        GbPublishShield(player, state.shieldLe, false);
    state.shieldGlowSent = state.shieldReady = state.shieldBlastPending = false;
    state.shieldWeapon = nullptr;
    state.heldSecs = 0;
    state.hits = 0;
    state.shieldBack = state.shieldInvulnUntil = 0;
}

static float GbShieldPositive(void* weapon, int property, float fallback)
{
    const float value = SfProp(weapon, property, fallback);
    return value > 0.0f ? value : fallback;
}

static void GbShieldFrame(void* player, SfPlayer& state, float now, float dt)
{
    void* weapon = SfWingmanMode() ? GbPossessedWeapon(player) : nullptr;
    if (state.shieldWeapon != weapon)
    {
        GbResetShield(player, state);
        state.shieldWeapon = weapon;
        if (weapon)
        {
            auto pev = F<unsigned char*>(static_cast<unsigned char*>(weapon), 8);
            state.shieldLe = !strcmp(String(F<int>(pev, 0)), "weapon_beamgunle");
        }
    }
    if (!weapon)
        return;

    state.heldSecs += dt;
    const float needTime = GbShieldPositive(weapon, CoopMode() ? GBP_SHIELD_TIME_S : GBP_SHIELD_TIME_Z,
                                             CoopMode() ? 60.0f : 80.0f);
    const int needHits = (int)GbShieldPositive(weapon, CoopMode() ? GBP_SHIELD_HITS_S : GBP_SHIELD_HITS_Z, 20.0f);
    if (!state.shieldReady && now >= state.shieldBack && state.heldSecs >= needTime && state.hits >= needHits)
    {
        state.shieldReady = true;
        Log("Giga Break: Overflow Shield ready after %.1f seconds and %d hits", state.heldSecs, state.hits);
    }
    if (state.shieldGlowSent != state.shieldReady && GbPublishShield(player, state.shieldLe, state.shieldReady))
        state.shieldGlowSent = state.shieldReady;

    if (state.shieldBlastPending)
    {
        SfGbBlast(Origin(player), player,
               GbShieldPositive(weapon, GBP_SHIELD_DMG + (CoopMode() ? 112 : 56), CoopMode() ? 16000.0f : 6000.0f),
               GbShieldPositive(weapon, GBP_SHIELD_RADIUS, 7.0f) * SF_METER,
               nullptr,nullptr,GbShieldPositive(weapon, GBP_SHIELD_KB + (CoopMode() ? 112 : 56), CoopMode() ? 500.0f : 1700.0f),
               GbShieldPositive(weapon, GBP_SHIELD_UP + (CoopMode() ? 112 : 56), CoopMode() ? 100.0f : 150.0f));
        SfGbEvent(player, weapon, GBEV_SHIELD, 0, 0, 0, 0, 0);
        state.shieldBlastPending = false;
    }
}

static void GbSelectSkin(unsigned char* header, unsigned char* entity)
{
    if (!g_gbClientProp || !header || !entity || !Readable(header, 244) ||
        memcmp(header, "IDST", 4) || !Readable(entity, 0x348))
        return;
    using ClientEntity = unsigned char*(__cdecl*)();
    auto view = *(ClientEntity*)(0x3a83a6c + g_gbClientDelta);
    auto local = *(ClientEntity*)(0x3a83a68 + g_gbClientDelta);
    if (!view || view() != entity)
        return;

    auto client = local ? local() : nullptr;
    const int index = client && Readable(client, 4) ? F<int>(client, 0) : 0;
    void* owner = index > 0 && index < 33 ? SfPlayerAt(index) : nullptr;
    if (!owner || *(int*)owner || !PrivateOf(owner) || !Alive(owner))
        return;

    const char* name = reinterpret_cast<const char*>(header + 8);
    if (!strstr(name, "v_beamgun"))
        return;
    void* weapon = nullptr;
    if (!SfIsGb(SfActiveClass(owner, &weapon)) || !weapon)
        return;
    const auto w = static_cast<unsigned char*>(weapon);
    // Skin 0's two glow textures are entirely black. Skin 1 is the authored
    // light-on pair; override the viewmodel after prediction/network updates.
    const bool ready = F<int>(w, WPN_GB_SPECIAL) >= GB_BETA_COST;
    F<unsigned short>(entity, 0x310) = ready ? 1 : 0;
}


enum WeaponNetKind { NetNone, NetCq, NetWw, NetBp, NetAc, NetFg, NetFf, NetSbo, NetPm, NetGnc, NetWp, NetAcWorld, NetAcVisual, NetGbWingman };
struct WeaponNetState
{
    unsigned char type, magic, version, kind;
    int id;
    int data[16];
};
static_assert(sizeof(WeaponNetState)==72,"weapon state wire size");
static WeaponNetState g_weaponNetClient={};
static DWORD g_weaponNetReceived=0;
static unsigned g_weaponNetBusterPlayers=0;
static DWORD g_weaponNetBusterReceived=0;
static unsigned g_weaponNetGeneration=0;
static DWORD g_weaponNetDelta=0;
using WeaponNetMessageFn=int(__cdecl*)(const char*,int,void*);
static WeaponNetMessageFn g_weaponNetOriginal=nullptr;
static const WeaponNetState* WeaponNet(WeaponNetKind kind,void* weapon=nullptr)
{
    if(g_weaponNetClient.kind!=kind||GetTickCount()-g_weaponNetReceived>2500)return nullptr;
    if(weapon&&(!Readable(weapon,0xe8)||F<int>((unsigned char*)weapon,0xe4)!=g_weaponNetClient.id))return nullptr;
    return &g_weaponNetClient;
}
static void AcReceiveVisual(const WeaponNetState& packet);
static void SfGbObstacleEvent(void* player, void* weapon, void* target, V3 point)
{
    const int message=*(int*)(0x121d298c+g_mpDelta);
    if (!message || !g_MessageBegin || !g_WriteByte || !g_MessageEnd || !g_IndexOfEdict) return;
    WeaponNetState packet={0xe7,0xa9,1,NetGbWingman,
        !strcmp(SfWeaponClass(weapon),"weapon_beamgunle")?726:725,{}};
    packet.data[0]=SfIndex(player);
    packet.data[1]=g_IndexOfEdict(target);
    V3 origin=Origin(player),angles=F<V3>(Vars(player),EV_VANGLE);
    memcpy(packet.data+2,&origin,sizeof origin);
    memcpy(packet.data+5,&angles,sizeof angles);
    memcpy(packet.data+8,&point,sizeof point);
    g_MessageBegin(2,message,nullptr,nullptr);
    auto bytes=(unsigned char*)&packet;
    for(size_t i=0;i<sizeof packet;++i)g_WriteByte(bytes[i]);
    g_MessageEnd();
}
static void GbReceiveWingman(const WeaponNetState& packet)
{
    V3 origin,angles,point;
    memcpy(&origin,packet.data+2,sizeof origin);
    memcpy(&angles,packet.data+5,sizeof angles);
    memcpy(&point,packet.data+8,sizeof point);
    __try { GbClientObstacleEvent(packet.id,packet.data[0],packet.data[1],origin,angles,point); }
    __except(EXCEPTION_EXECUTE_HANDLER) {}
}
static int __cdecl WeaponNetMessage(const char* name,int size,void* data)
{
    if(size==sizeof(WeaponNetState)&&data){
        WeaponNetState next;memcpy(&next,data,sizeof next);
        if(next.type==0xe7&&next.magic==0xa9&&next.version==1&&next.kind<=NetGbWingman){
            if(next.kind==NetAcVisual){AcReceiveVisual(next);return 1;}
            if(next.kind==NetGbWingman){GbReceiveWingman(next);return 1;}
            if(next.kind==NetAcWorld){g_weaponNetBusterPlayers=(unsigned)next.data[0];g_weaponNetBusterReceived=GetTickCount();return 1;}
            if(next.kind!=g_weaponNetClient.kind||next.id!=g_weaponNetClient.id||next.data[15]!=g_weaponNetClient.data[15])++g_weaponNetGeneration;
            g_weaponNetClient=next;g_weaponNetReceived=GetTickCount();return 1;
        }
    }
    return g_weaponNetOriginal(name,size,data);
}
using WeaponWorldEntityFn=int(__cdecl*)(int,unsigned char*,const char*);
static WeaponWorldEntityFn g_weaponWorldEntity=nullptr;
static int __cdecl WeaponWorldEntity(int type,unsigned char* entity,const char* name)
{
    if(entity&&name&&Readable(entity,0x348)&&
       (!_stricmp(name,"models/ef_murasame_Bmode_thired2.mdl")||
        !_strnicmp(name,"sprites/ef_murasame_dg02_",25))){
        auto get=*(unsigned char*(__cdecl**)())(0x3a83a68+g_weaponNetDelta);
        auto local=get?get():nullptr;int owner=F<int>(entity,0x344);
        if(local&&owner>0&&owner<=32&&F<int>(local,0)==owner&&
           !*(int*)(0x3df46d8+g_weaponNetDelta))return 0;
    }
    return g_weaponWorldEntity(type,entity,name);
}
static void FixWeaponNetClient(HMODULE client)
{
    DWORD delta=(DWORD)client-0x1900000;
    if(g_weaponNetOriginal&&g_weaponNetDelta==delta)return;
    auto fn=(unsigned char*)(0x2808950+delta);
    const unsigned char expected[]={0x53,0x8b,0xdc,0x83,0xec,0x08};
    if(!Readable(fn,6)||memcmp(fn,expected,6)){Log("Weapon state protocol: unexpected message dispatcher");return;}
    g_weaponNetDelta=delta;
    g_weaponNetOriginal=(WeaponNetMessageFn)DetourCdecl(fn,6,(void*)WeaponNetMessage);
    auto add=(unsigned char*)GetProcAddress(client,"HUD_AddEntity");
    const unsigned char addPrologue[]={0x55,0x8b,0xec,0x83,0xe4,0xf8};
    if(add&&Readable(add,6)&&!memcmp(add,addPrologue,6))g_weaponWorldEntity=(WeaponWorldEntityFn)DetourCdecl(add,6,(void*)WeaponWorldEntity);
    Log("Weapon state protocol revision 2: %s",g_weaponNetOriginal?"installed":"failed");
}
static void WeaponNetAnimation(const WeaponNetState& s,int serial,int sequence,int remaining,void* weapon)
{
    static unsigned generation=~0u;static int played=0;
    if(generation!=g_weaponNetGeneration){generation=g_weaponNetGeneration;played=0;}
    if(serial==played||sequence<0)return;played=serial;
    if(remaining<=0)return;
    ((void(__cdecl*)(int,int,int,int,float))(0x2a29180+g_weaponNetDelta))(sequence,F<int>((unsigned char*)weapon,0xe4),0,1,0);
}

#include "conqueror_fixes.inl"
#include "pulse_reactor_fixes.inl"
#include "windwalker_fixes.inl"
#include "brionac_fixes.inl"
#include "hellfire_fixes.inl"
#include "turtle_rabbit_fixes.inl"
#include "arcana_fixes.inl"
#include "twin_hawk_fixes.inl" // Twin Hawk: the shockwave as it reloads (#435)
#include "thunderflash_fixes.inl"
#include "destroyer_fixes.inl"
#include "starforge_fixes.inl"
#include "firefox_fixes.inl"
#include "ascalon_fixes.inl"
#include "prometheus_fixes.inl"
#include "genocider_fixes.inl"
#include "lycaon_fixes.inl"
#include "thunderfall_fixes.inl"
#include "inkdragon_fixes.inl"
#include "murasame_fixes.inl"
#include "gnoass_fixes.inl"
#include "kraken_fixes.inl"
#include "electronvii_fixes.inl"
#include "prism_fixes.inl"
#include "coindart_fixes.inl"
#include "whipflail_fixes.inl"
#include "m32_zombie_killer_fixes.inl"
#include "recoil_blitz_fixes.inl"


// Register time-based charge states on acquisition, regardless of selection.
// Individual weapon frames retain their own charge rates and cap logic.
static void SfRegisterPassiveWeapons(void* owner)
{
    SfForOwnedWeapons(owner, [&](void* w) {
        if (F<int>((unsigned char*)w, 0xe4) == 29) {
            int knife = DhIndex(w);
            int brionac = knife == 90 ? 0 : knife == 132 ? 1 : knife == 133 ? 2 : -1;
            if (g_bpInstalled && brionac >= 0) BpState((void*)(BP_OBJECTS[brionac] + g_mpDelta), w);
            else if (knife == 81 && g_tmInstalled && CustomActiveItem((unsigned char*)PrivateOf(owner)) != w) {
                // Native helper slot 26 is the timed gauge update (weapon, reason).
                ((void(__fastcall*)(void*,void*,void*,int))(0x10df6fe0+g_mpDelta))((void*)(TM_HELPER+g_mpDelta),nullptr,w,0);
            }
            else if (knife == 129 && g_flailDeploy && CustomActiveItem((unsigned char*)PrivateOf(owner)) != w) {
                auto helper=(unsigned char*)(0x11c1a670+g_mpDelta);
                if(Readable(helper,8)&&F<DWORD>(helper,0)==0x1186a66c+g_mpDelta)
                    ((void(__fastcall*)(void*,void*,void*,int))(0x10e03760+g_mpDelta))(helper,nullptr,w,0);
            }
            else if (g_sboInstalled && SboTier(w) >= 0) SboState(w);
            else if (g_mraInstalled && knife >= 106 && knife <= 111)
                MraState((void*)(MRA_OBJECTS[knife - 106] + g_mpDelta), w);
            return;
        }
        if (g_acPost && AcVariant(w) >= 0) AcState(w);
        else if (g_hgInstalled && HgTier(w) >= 0) HgState(w);
        else if (g_ffPrimary && FfWeapon(w)) FfState(w);
        else if (g_pmSecondary && PmWeapon(w)) PmState(w);
        else if (g_gncPrimary && GncTier(w) >= 0) GncState(w);
        else if (g_wpPrimary && WpWeapon(w)) WpState(w);
        else if (g_asuSecondary && AsuWeapon(w)) AsuState(w);
        else if (g_inkPrimary && InkWeapon(w)) InkState(w);
        else if (g_gnoInstalled && GnoTier(w) >= 0) GnoState(w);
        else if (g_kraInstalled && KraWeapon(w)) KraState(w);
        else if (g_coinPost && CoinWeapon(w)) CoinGetState(w);
        else if (g_m32Post && M32Weapon(w)) M32Remember(w);
        else if (g_blitzPost && BlitzTier(w) >= 0) BlitzState(w);
        else if (g_syPostFrame && SyWeapon(w)) SyState(w);
        else if (g_nbPrimary && NbWeapon(w)) NbState(w);
        else if (g_cqSecondary && CqWeapon(w)) CqState(w);
        else if (g_hfPost && HfWeapon(w)) HfState(w);
        else if (g_fvPrimary && FvIsWeapon(w) && CustomActiveItem((unsigned char*)PrivateOf(owner)) != w) {
            // The native Frost Viper update also handles active attack animations.
            // Copy only its time-based energy increment for holstered weapons.
            auto weapon=(unsigned char*)w;
            if(Now()>F<float>(weapon,0x21c)) {
                int cap=(int)SfProp(w,0xd90,100);
                int amount=(int)FvMode(w,0xdc8,1,2,2);
                F<int>(weapon,0x168)=(std::max)(0,(std::min)(cap,F<int>(weapon,0x168)+amount));
                F<float>(weapon,0x21c)=Now()+(std::max)(.01f,SfProp(w,0xe70,.6f));
            }
        }
    });
}

static void WeaponNetFrame()
{
    if(!g_MessageBegin||!g_MessageEnd||!g_WriteByte)return;
    int message=*(int*)(0x121d298c+g_mpDelta);if(message<=0||message>255)return;
    struct Sent { void* owner; void* weapon; WeaponNetState state; float at; int level; };
    static Sent sent[33]={};
    float now=Now(),weaponTime=((float(__cdecl*)())(0x10657cf0+g_mpDelta))();
    int maximum=(std::min)(32,*(int*)((DWORD)*g_pGlobals+SF_GV_MAXCLIENTS));
    unsigned worldBuster=0;
    for(auto& s:g_ac)if(AcActive(s)&&F<int>((unsigned char*)s.weapon.priv,0x1c0)>=2){int index=SfIndex(s.owner.edict);if(index)worldBuster|=1u<<(index-1);}
    static unsigned oldBuster=0;static float worldAt=-100;static int worldLevel=-1;
    if(worldBuster!=oldBuster||worldLevel!=g_nav.level||now<worldAt||(worldBuster&&now-worldAt>=.75f)){
        WeaponNetState world={0xe7,0xa9,1,NetAcWorld,0,{}};world.data[0]=(int)worldBuster;
        g_MessageBegin(2,message,nullptr,nullptr);auto bytes=(unsigned char*)&world;for(size_t i=0;i<sizeof world;++i)g_WriteByte(bytes[i]);g_MessageEnd();
        oldBuster=worldBuster;worldAt=now;worldLevel=g_nav.level;
    }
    for(int index=1;index<=maximum;++index){
        void* owner=SfPlayerAt(index);
        if(!owner||*(int*)owner||!PrivateOf(owner)||!(F<int>(Vars(owner),EV_FLAGS)&FL_CLIENT)||
           (F<int>(Vars(owner),EV_FLAGS)&FL_FAKECLIENT)){sent[index]={};continue;}
        WeaponNetState packet={0xe7,0xa9,1,NetNone,0,{}};
        void* active=nullptr;if(Alive(owner))SfActiveClass(owner,&active);
        auto w=(unsigned char*)active;auto& d=packet.data;
        if(w&&Readable(w,0x164)){
            packet.id=F<int>(w,0xe4);
            if(CqWeapon(w)){packet.kind=NetCq;d[0]=CqAmmo(w);d[1]=(int)SfProp(w,1228,1);}
            else if(WwWeapon(w)&&WwOwns(g_ww[index].owner,g_ww[index].weapon)){
                auto& s=g_ww[index];packet.kind=NetWw;d[0]=F<int>(w,0x160);d[1]=s.boosted;d[2]=(int)(10000*s.energy/(std::max)(1.f,SfProp(w,3024,100)));
            }
            else if(BpActive(g_bp[index].owner,g_bp[index].weapon,g_bp[index].variant)&&g_bp[index].weapon.priv==w){
                auto& s=g_bp[index];packet.kind=NetBp;d[0]=BpBody(0,s);d[1]=F<int>(w,0x160);d[2]=F<int>(w,0x1c0);
                d[3]=(int)((F<float>(w,584)-now)*1000);d[4]=F<int>(w,588);d[5]=(int)((F<float>(w,592)-now)*1000);
                for(int j=0;j<3;++j)d[6+j]=(int)((F<float>(w,0x134+j*8)-weaponTime)*1000);
                d[9]=s.animation;d[10]=s.serial;d[11]=(int)((s.animationUntil-now)*1000);d[12]=1;
            }
            else if(FfWeapon(w)){packet.kind=NetFf;d[0]=F<int>(w,0x168);d[1]=F<int>(w,0x174);}
            else if(PmWeapon(w)){packet.kind=NetPm;d[0]=F<int>(w,0x168);}
            else if(GncTier(w)>=0){packet.kind=NetGnc;d[0]=GncSkin(w);d[1]=F<int>(w,0x168);}
            else if(WpWeapon(w)){
                for(auto& s:g_wpPlayers)if(s.weapon.priv==w&&s.owner.edict==owner&&WpActive(s)){
                    packet.kind=NetWp;d[0]=F<int>(w,0x160);d[1]=F<int>(w,0x168);d[2]=F<int>(w,0x218);d[3]=F<int>(w,0x21c);
                    d[4]=d[1]>=(int)SfProp(w,4648,100);d[5]=F<unsigned char>(w,0x220);d[6]=now<s.colorUntil;
                    d[7]=s.mode==1||s.mode==2||(d[5]&&(d[3]==1||d[3]==2));break;
                }
            }
            else {
                for(auto& s:g_ac)if(s.weapon.priv==w&&s.owner.edict==owner&&AcActive(s)){
                    packet.kind=NetAc;d[0]=F<int>(w,0x168);d[1]=F<int>(w,0x1c0);d[2]=F<int>(w,0x220);
                    float duration=(std::max)(.001f,AcProp(w,896,30));d[3]=(int)(duration*1000);d[4]=(int)((std::max)(0.f,(std::min)(duration,s.until-now))*1000);
                    d[5]=s.animation;d[6]=s.animationSerial;for(int j=0;j<3;++j)d[7+j]=(int)((F<float>(w,0x134+j*8)-weaponTime)*1000);break;
                }
                if(packet.kind==NetNone)for(auto& s:g_fgStates)if(s.weapon.priv==w&&s.owner.edict==owner&&FvValid(s.weapon)){
                    packet.kind=NetFg;d[0]=s.stage;d[1]=s.hammer;d[2]=s.resultSerial;d[3]=s.success;d[4]=(int)((now-s.resultAt)*1000);
                    d[5]=s.animationSerial;d[6]=s.animation;d[7]=(int)((s.animationUntil-now)*1000);break;
                }
                if(packet.kind==NetNone)for(auto& s:g_sboPlayers)if(s.weapon.priv==w&&s.owner.edict==owner&&SboActive(s)){
                    packet.kind=NetSbo;d[0]=SboReady(s)?100:F<int>(w,0x160);d[1]=SboSkin(s);d[2]=SboReady(s);d[3]=SboCharged(s);
                    d[4]=SboGlow(s);d[5]=s.tier;d[6]=s.anim;d[7]=s.serial;d[8]=(int)((s.animationUntil-now)*1000);break;
                }
            }
        }
        if(packet.kind==NetNone)packet.id=0;
        auto& previous=sent[index];bool switched=previous.owner!=PrivateOf(owner)||previous.weapon!=active||previous.level!=g_nav.level||previous.state.id!=packet.id||previous.state.kind!=packet.kind;
        static unsigned serial=0;packet.data[15]=switched?(int)++serial:previous.state.data[15];
        if(!switched&&(now-previous.at<.065f||(now-previous.at<.75f&&!memcmp(&packet,&previous.state,sizeof packet))))continue;
        if(packet.kind==NetNone&&previous.state.kind==NetNone&&!switched)continue;
        g_MessageBegin(1,message,nullptr,owner);
        auto bytes=(unsigned char*)&packet;for(size_t i=0;i<sizeof packet;++i)g_WriteByte(bytes[i]);g_MessageEnd();
        previous={PrivateOf(owner),active,packet,now,g_nav.level};
    }
}

// ---------------------------------------------------------------- every frame
// one weapon's part of the frame, by its name in the "perf:" and "hitch:" lines (hitch_watch.inl)
static void HwPart(const char* name);
#define SF_PART(frame, ...) (HwPart("weapon fixes: " #frame), frame(__VA_ARGS__))
static void SfFrame()
{
    if (!g_pGlobals || !*g_pGlobals || !g_IndexOfEdict)
        return;
    float now = Now();
    int maxClients = *(int*)((DWORD)*g_pGlobals + SF_GV_MAXCLIENTS);
    for (int i = 1; i <= maxClients && i <= 32; i++)
    {
        SfPlayer& s = g_sf[i];
        if (s.level != g_nav.level)
        {
            s = SfPlayer();
            s.level = g_nav.level;
        }
        void* e = SfPlayerAt(i);
        if (!e || *(int*)e != 0 || !PrivateOf(e) || !(F<int>(Vars(e), EV_FLAGS) & FL_CLIENT))
        {
            if (s.droneEdict)
                SfDroneRemove(s); // (the player left)
            g_gbWingmanPending[i]={};
            continue;
        }
        float dt = s.lastFrame > 0 && now > s.lastFrame && now - s.lastFrame < 1.0f ? now - s.lastFrame : 0.0f;
        s.lastFrame = now;
        if (!Alive(e))
        {
            if (s.phase >= 2)
                F<float>(Vars(e), SF_EV_GRAVITY) = 1.0f; // (hovering or falling: the gravity back)
            s.phase = 0;
            s.crashUntil = s.waveAt = 0;
            g_gbWingmanPending[i]={};
            GbResetShield(e, s);
            s.gbChargeWeapon = nullptr;
            s.lsgChargeWeapon = nullptr;
            s.energy = s.beta = 0;
            SfDroneRemove(s);
            if (s.lsgAtt)
                SfLsgAttachOff(s);
            continue;
        }
        int buttons = F<int>(Vars(e), SF_EV_BUTTON);
        int pressed = buttons & ~s.buttons;
        s.buttons = buttons;
        void* weapon = nullptr;
        const char* cls = SfActiveClass(e, &weapon);
        __try
        {
            SfRegisterPassiveWeapons(e);
            void* lsg = SfIsLsg(cls) ? weapon : SfOwnedWeapon(e, [](void* w){return SfIsLsg(SfWeaponClass(w));});
            void* gb = SfIsGb(cls) ? weapon : SfOwnedWeapon(e, [](void* w){return SfIsGb(SfWeaponClass(w));});
            SfLsgRecharge(s, lsg, dt);
            SfGbRecharge(s, gb, dt);
            SfLsgFrame(e, s, weapon, SfIsLsg(cls), g_lsgPost ? s.lsgClick ? SF_IN_ATTACK2 : 0 : pressed, now, dt);
            s.lsgClick = false;
            GbShieldFrame(e, s, now, dt);
            SfBgFrame(e, s, weapon, SfIsGb(cls), pressed, now, dt);
            SfDroneFrame(e, s, SfIsGb(cls) && SfWingmanMode(), !strcmp(cls, "weapon_beamgunle"));
        }
        __except (ExceptNote(GetExceptionInformation(), "the sci-fi weapons", g_faultsScifi))
        {
        }
    }
    // Conqueror charge must continue even if an unrelated weapon frame faults.
    __try { SF_PART(CqFrame); }
    __except(EXCEPTION_EXECUTE_HANDLER) { static int faults=0;if(faults++<5)Log("Conqueror frame exception 0x%08lX",GetExceptionCode()); }
    __try
    {
        SF_PART(IbFrame);
        SF_PART(SfFxFrame, now);
        SF_PART(SafeFvFrame);
        SF_PART(J1Frame);
        SF_PART(VdFrame);
        SF_PART(AgFrame);
        SF_PART(TmFrame);
        SF_PART(IcFrame);
        SF_PART(DhFrame);
        SF_PART(ImFrame);
        SF_PART(DehFrame);
        SF_PART(MdFrame);
        SF_PART(DkFrame);
        SF_PART(RaFrame);
        SF_PART(PhotonLauncherFrame);
        SF_PART(ElFrame);
        SF_PART(GhFrame);
        SF_PART(UmFrame);
        SF_PART(NbFrame);
        SF_PART(SyFrame);
        SF_PART(WwFrame);
        SF_PART(BpFrame);
        SF_PART(HfFrame);
        SF_PART(TrFrame);
        SF_PART(AcFrame);
        SF_PART(ThFrame);
        SF_PART(HgFrame);
        SF_PART(DrFrame);
        SF_PART(FgFrame);
        SF_PART(FfFrame);
        SF_PART(SboFrame);
        SF_PART(PmFrame);
        SF_PART(GncFrame);
        SF_PART(WpFrame);
        SF_PART(AsuFrame);
        SF_PART(InkFrame);
        SF_PART(MraFrame);
        SF_PART(GnoFrame);
        SF_PART(KraFrame);
        SF_PART(El7Frame);
        SF_PART(PrismFrame);
        SF_PART(CoinFrame);
        SF_PART(WhipFlailFrame);
        SF_PART(M32Frame);
        SF_PART(BlitzFrame);
        SF_PART(WeaponNetFrame);
        for (size_t k = 0; k < g_sfPulls.size();)
        {
            SfPull& p = g_sfPulls[k];
            if (p.level != g_nav.level || now >= p.until || !p.owner || *(int*)p.owner != 0
                || PrivateOf(p.owner) != p.ownerPrivate || !Alive(p.owner))
            {
                g_sfPulls.erase(g_sfPulls.begin() + k);
                continue;
            }
            ForEntitiesNear(p.at, p.radius, [&](void* e) {
                if (!SfEnemy(e, p.owner) || SfBoss(e) || !FvSight(p.at, e, p.owner))
                    return;
                V3 d = p.at - Origin(e);
                float l = Len(d);
                if (l < 1 || l > p.radius)
                    return;
                float* v = (float*)(Vars(e) + EV_VELOCITY);
                v[0] = d.x / l * p.force;
                v[1] = d.y / l * p.force;
            });
            k++;
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

// weapon_balance.inl's TakeDamage hook (every player, and the monsters of the co-op modes): no damage while a move
// protects the player; the Overflow Shield stops a hit that would kill; hits by a Giga Break count for the shield
static float SfOnDamage(void* victimPriv, void* attackerPev, float damage)
{
    damage = MraOnDamage(victimPriv, damage);
    if (damage <= 0) return damage;
    damage = SboOnDamage(victimPriv, damage);
    if (damage <= 0)
        return damage;
    damage = DkOnDamage(victimPriv, damage);
    if (damage <= 0)
        return damage;
    damage = FvOnDamage(victimPriv, attackerPev, damage);
    if (damage <= 0)
        return damage;
    unsigned char* vp = (unsigned char*)victimPriv;
    unsigned char* vpev = vp ? *(unsigned char**)(vp + 8) : nullptr;
    if (!vpev)
        return damage;
    void* victim = *(void**)(vpev + EV_CONTAINING_ENTITY);
    float now = Now();
    int vi = (F<int>(vpev, EV_FLAGS) & FL_CLIENT) ? SfIndex(victim) : 0;
    if (vi)
    {
        SfPlayer& s = g_sf[vi];
        if (now < s.invulnUntil)
            return 0;
    }
    return damage;
}

// A zombie infection is fatal regardless of HP. Scenario and ordinary
// damage consume the shield only when the incoming hit would kill.
static bool GbShieldBlocks(void* victimPriv, void* attackerPev, float damage, bool infectionOnly)
{
    auto v = victimPriv ? F<unsigned char*>(static_cast<unsigned char*>(victimPriv), 8) : nullptr;
    if (!v || !(F<int>(v, EV_FLAGS) & FL_CLIENT))
        return false;
    void* victim = F<void*>(v, EV_CONTAINING_ENTITY);
    const int index = SfIndex(victim);
    if (!index)
        return false;
    SfPlayer& state = g_sf[index];
    const float now = Now();
    if (now < state.shieldInvulnUntil)
        return true;
    if (damage <= 0.0f || !state.shieldReady || !SfWingmanMode() ||
        !state.shieldWeapon || state.shieldWeapon != GbPossessedWeapon(victim))
        return false;

    auto ap = static_cast<unsigned char*>(attackerPev);
    void* attacker = ap ? F<void*>(ap, EV_CONTAINING_ENTITY) : nullptr;
    const bool attackerPlayer = attacker && (F<int>(ap, EV_FLAGS) & FL_CLIENT);
    auto attackerPrivate = attackerPlayer ? static_cast<unsigned char*>(PrivateOf(attacker)) : nullptr;
    auto victimPrivate = static_cast<unsigned char*>(victimPriv);
    const bool zombieEnemy = attackerPlayer && attacker != victim &&
        ((attackerPrivate && Readable(attackerPrivate + 0x2166, 1) && attackerPrivate[0x2166]) ||
         (TeamOf(attacker) == 1 && TeamOf(victim) == 2));
    const bool humanVictim = Readable(victimPrivate + 0x2166, 1) && !victimPrivate[0x2166];
    const bool infection = !CoopMode() && SfGbZombieRules() && zombieEnemy && humanVictim;
    const float hp = F<float>(v, EV_HEALTH);
    if (now - state.shieldLastTraceAt >= 0.25f)
    {
        state.shieldLastTraceAt = now;
        Log("Giga Break shield incoming: mode %d, damage %.1f, health %.1f, attacker team %d, victim team %d, zombie %d, infection %d",
            GameMode(), damage, hp, attackerPlayer ? TeamOf(attacker) : 0, TeamOf(victim), zombieEnemy, infection);
    }
    if (!infection && (infectionOnly || damage < hp))
        return false;

    state.shieldReady = false;
    state.shieldBlastPending = true;
    state.heldSecs = 0;
    state.hits = 0;
    state.shieldBack = now + GbShieldPositive(state.shieldWeapon,
        CoopMode() ? GBP_SHIELD_COOLDOWN_S : GBP_SHIELD_COOLDOWN_Z, CoopMode() ? 60.0f : 80.0f);
    state.shieldInvulnUntil = now + GbShieldPositive(state.shieldWeapon, GBP_SHIELD_GOD_TIME, 2.0f);
    if (state.shieldGlowSent && GbPublishShield(victim, state.shieldLe, false))
        state.shieldGlowSent = false;
    Log("Giga Break: Overflow Shield prevented %s (incoming damage %.1f)", infection ? "infection" : "fatal damage", damage);
    return true;
}

static bool SafeGbShieldBlocks(void* victim, void* attacker, float damage, bool infectionOnly)
{
    __try { return GbShieldBlocks(victim, attacker, damage, infectionOnly); }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        static unsigned reports = 0;
        if (reports++ < 4)
            Log("Giga Break shield: damage check failed 0x%08lX", GetExceptionCode());
        return false;
    }
}

static void SafeGbCreditHit(void* victimPriv, void* attackerPev, float damage)
{
    if (damage <= 0.0f || !attackerPev)
        return;
    __try
    {
        auto ap = static_cast<unsigned char*>(attackerPev);
        if (!(F<int>(ap, EV_FLAGS) & FL_CLIENT))
            return;
        void* attacker = F<void*>(ap, EV_CONTAINING_ENTITY);
        const int index = SfIndex(attacker);
        auto vp = victimPriv ? F<unsigned char*>(static_cast<unsigned char*>(victimPriv), 8) : nullptr;
        if (!index || !vp || !SfEnemy(F<void*>(vp, EV_CONTAINING_ENTITY), attacker))
            return;
        void* weapon = nullptr;
        if (!SfIsGb(SfActiveClass(attacker, &weapon)) || !weapon)
            return;
        SfPlayer& state = g_sf[index];
        if (state.shieldWeapon == weapon && !state.shieldReady && !state.shieldBlastPending)
        {
            ++state.hits;
            if (state.hits == 20)
                Log("Giga Break: Overflow Shield reached 20 enemy hits (%.1f seconds possessed)", state.heldSecs);
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
}

static float SafeSfOnDamage(void* victimPriv, void* attackerPev, float damage)
{
    __try
    {
        return SfOnDamage(victimPriv, attackerPev, damage);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return damage;
    }
}
