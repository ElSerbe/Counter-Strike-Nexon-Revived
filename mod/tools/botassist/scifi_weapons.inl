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
//  - thrown, it lies on the ground like a mine (up to 20 s) and blows up when an enemy comes near (or hits it);
//  - right click: Ignite Blast, it goes off in front of the player at once (damage and a strong push; one bomb).
static const int SF_EV_BUTTON = 0x1a4, SF_IN_ATTACK2 = 0x800, SF_FL_ONGROUND = 0x200, SF_FL_KILLME = 0x40000000;
static const int SF_EV_DMGTIME = 0x214, SF_GV_MAXCLIENTS = 0x90, SF_ENG_ENTOFINDEX = 77;
static const int WPN_STATE_GB = 0x1c0, WPN_STATE_END_GB = 0x1cc, WPN_IDLE = 0x144, WPN_AMMO_TYPE = 0x158;
static const int WPN_START_THROW = 0x5c, WPN_RELEASE_THROW = 0x60, WPN_GREN_TYPE = 0x220, PL_AMMO = 0x1034;
static const int WPN_VT_RETIRE = 0x2ac / 4;
static const DWORD MP_SET_MODEL = 0x121d3a64; // mp.dll's engine pointer: SetModel(edict, model)
typedef void* (*SfEntOfIndexFn)(int index);
typedef void (*SfSetModelFn)(void* edict, const char* model);

struct SfPlayer
{
    int buttons = 0;
    int rawButtons = 0;    // this frame's buttons as the engine delivered them (the ItemPostFrame hook): before
                           // mp.dll's shared ItemPostFrame clears IN_ATTACK2, so the frame tick sees the click
    float energy = 0;      // Gravity Repulsor: the fraction below one gauge point of the gun being charged
    void* lsgGaugeOf = nullptr; // the gun that fraction belongs to (its whole points are the gun's own +0x168:
                           // v0.61 - the launcher's gauge IS that field, its leap zeroes it and its HUD reads
                           // it, so every Repulsor ENTITY keeps its own count and the count never travels
                           // with the player; v0.60 kept it per player and a fresh Gravity Repulsor showed the
                           // Abyss one's charge, the user 2026-12-01. A gun change resets the fraction only.)
    float lsgOldGravity = 1.0f; // the gravity before the leap's 0.03125 (every exit restores it from here)
    bool lsgLowGravity = false; // the leap's gravity is in place
    int lsgLevel = -1;     // the map instance the fraction belongs to (a new map starts it at 0 again)
    int phase = 0;         // 0, 1 leap, 2 hover, 3 strike
    float phaseAt = 0, invulnUntil = 0;
    int leapHits = 0;
    bool lsgEx = false;    // the Abyss Repulsor (its own effects)
    V3 leapVel = { 0, 0, 0 };
    float leapFor = 0;     // LeapTime
    float nextFly = 0;     // Anti-Graviton: the next ring under the feet
    bool lsgDiveSlow = false; // v0.63: the Fall Strike's last step is at 400 u/s (the launcher's "vz kept at -400")
    void* lsgAtt = nullptr; // the effect model following the player (jumpdash / flying / fall), its edict
    float lsgAttRenew = 0;  // when the flying aura's 91 frames end (played again)
    void* lsgOwned = nullptr; // the Repulsor waiting in the inventory (v0.58: it charges while holstered)
    bool lsgTold = false, lsgFullTold = false;
    bool energyTold = false;
    float beta = 0;        // Giga Break special ammunition, 0-100
    bool betaTold = false;
    float lastShot = -100;
    int shotRun = 0;
    bool crashing = false;
    void* crashWeapon = nullptr;
    float heldSecs = 0;    // Giga Break in hand (shield)
    int hits = 0;
    bool shieldReady = false;
    float shieldBack = 0, nextWingman = 0;
    float blastAt = 0;     // IGNITE-10: the Ignite Blast's moment
    void* blastWeapon = nullptr;
    float lastFrame = 0;
    void* drone = nullptr; // the Wingman's drone (an info_target), its private data
    void* droneEdict = nullptr;
    bool droneLe = false;
    float bdCharge = 0;    // Arcana: fractional clip2 charge accumulator
    int bdPrevClip2 = -1;
    void* bdWeapon = nullptr;
    int asusasShots = 0;   // Recoil Blitz T3: shot counter for 5th-shot special blast
    float asusasCharge = 0;
    int asusasPrevAmmo = -1;
    void* asusasWeapon = nullptr;
    int satShots = 0, satStage = 0; // Genocider: B-Mode counter/stage & C-Mode gauge
    float satCharge = 0;
    int satPrevGauge = -1;
    void* satWeapon = nullptr;
    float gnomeCharge = 0; // Gnoass: B-Mode clip2 recharge & C-Mode hold state
    int gnomePrevClip2 = -1;
    void* gnomeWeapon = nullptr;
    bool gnomeCharging = false;
    float gnomeStart = 0;
    int gnomeStage = 0;
    float huntGauge = 0;   // Thunder Flash: auto-recharge gauge & charge stage
    int huntPrevClip = -1, huntPrevGauge = -1;
    void* huntWeapon = nullptr;
    int huntLastStage = 0;
    int level = -1;
};
static SfPlayer g_sf[33];

struct SfHuntProj
{
    void* edict;
    void* priv;
    V3 pos, vel;
    void* owner;
    float until, grav, dmg, radius;
    bool bMode, tier6;
    int level;
};
static std::vector<SfHuntProj> g_sfHuntProjs;
static int g_huntExpSpr[2][2] = {};

struct SfGnomeProj
{
    void* edict;
    void* priv;
    V3 pos, vel;
    void* owner;
    float until, dmg, radius, pullDur;
    bool tier6;
    int level;
};
static std::vector<SfGnomeProj> g_sfGnomeProjs;

struct SfSatStrike
{
    V3 at;
    void* owner;
    float atTime, dmg, radius;
    int wave;
    float wave2Dmg, wave2Radius;
    int wave2Max;
    int level;
};
static std::vector<SfSatStrike> g_sfSatStrikes;

struct SfAsusasBall
{
    void* edict;
    void* priv;
    V3 pos, vel;
    void* owner;
    float until, dmg, radius;
    int level;
};
static std::vector<SfAsusasBall> g_sfAsusasBalls;

struct SfBdMissile
{
    V3 pos, vel;
    void* owner;
    float until, dmg, radius, kbXY, kbZ;
    const char* fxModel;
    int level;
};
static std::vector<SfBdMissile> g_sfBdMissiles;

struct SfPull
{
    V3 at;
    void* owner;
    float until;
    float radius = 220.0f;
};
static std::vector<SfPull> g_sfPulls;

// a Repulsor round in flight: the blast waits where it lands until the round gets there (the launcher's
// trace: "projectile exploded" only when the projectile arrives - the user, 2026-11-30: the explosion used
// to be instant, not waiting for the projectile)
struct SfLsgRound
{
    V3 at;
    V3 dir; // where the round was going, for the surface it lands on (SfDamageObjectAt)
    unsigned char* playerPev;
    float atTime, damage, radius, kbJump, kbDuck, kbGround;
    bool ex, knock;
    int level;
};
static std::vector<SfLsgRound> g_sfRounds;

struct SfMine
{
    void* edict;
    void* priv;
    void* owner;
    float since, until;
    bool armed;
    int level;
};
static std::vector<SfMine> g_sfMines;

static void ShPrint(void* player, const char* text); // modes/zombie_shelter.inl: a line in the middle of the screen
static void Beam(V3 a, V3 b, int r, int g, int bl, int life);
static DWORD CwTakeDamage(void* victim, void* attackerPev, float damage); // custom_weapons.inl

static void* SfEdictOf(int i)
{
    SfEntOfIndexFn fn = (SfEntOfIndexFn)((void**)(MP_ENGFUNCS + g_mpDelta))[SF_ENG_ENTOFINDEX];
    return fn ? fn(i) : nullptr;
}

static int SfIndex(void* edict)
{
    int i = g_IndexOfEdict ? g_IndexOfEdict(edict) : 0;
    return i >= 1 && i <= 32 ? i : 0;
}

static bool SfLive(void* e)
{
    return e && *(int*)e == 0 /* edict_t free */ && Alive(e) && F<float>(Vars(e), EV_TAKEDAMAGE) != 0.0f;
}

static bool SfEnemy(void* e, void* attacker)
{
    if (!e || e == attacker || !SfLive(e))
        return false;
    int flags = F<int>(Vars(e), EV_FLAGS);
    if (flags & FL_CLIENT)
        return TeamOf(e) != TeamOf(attacker);
    return (flags & FL_MONSTER) != 0;
}

static const int WPN_LSG_ENERGY = 0x168, WPN_LSG_STATE = 0x1c0; // (hoisted: SfActiveClass checks the reach)

static const char* SfActiveClass(void* player, void** weaponOut)
{
    // 2026-11-30 (the dead right click): the item in hand was read at +0x1024, but that is m_pLastItem -
    // 0x114dfba0 stores the gun being switched AWAY from there - so the class checked was the previous
    // weapon's and a Repulsor was never recognized: its gauge never charged, the leap never fired. The
    // real active item is the 8-byte handle at +0x1018 (botassist.cpp's PLAYER_ACTIVE_ITEM), unwrapped
    // with ItemHandle like the game itself does ([+0x1018] then cmp [eax+4], 0 to validate).
    unsigned char* p = (unsigned char*)PrivateOf(player);
    unsigned char* w = p ? ItemHandle(p + PLAYER_ACTIVE_ITEM) : nullptr;
    if (w && !Readable(w, WPN_LSG_STATE + 4))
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
    return ce && Readable(ce, 4) ? ClassName(ce) : "";
}

static V3 SfAim(void* player)
{
    float f[3];
    AimVectors(Vars(player), f);
    return Vec(f);
}

static void SfKnock(void* e, V3 from, float force, float up)
{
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
    if (!Readable(v, EV_TAKEDAMAGE + 4) || F<float>(v, EV_HEALTH) <= 0.0f || F<float>(v, EV_TAKEDAMAGE) == 0.0f)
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

static int SfBlast(V3 at, void* attacker, float damage, float radius, int bits, float slowTime = 0.0f,
                   float slowSpeed = 0.0f, int* slowedOut = nullptr)
{
    if (damage <= 0.0f || !attacker)
        return 0;
    unsigned char* apev = Vars(attacker);
    int n = 0, slowed = 0;
    ForEntitiesNear(at, radius, [&](void* e) {
        if (e == attacker)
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
            if (!Trace(at, c, attacker, 0, tr) && tr.pHit != e)
                return; // something solid in between (its own trace check)
        }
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

// one entity, the engine's own TakeDamage (what the launcher's loop ends in: bits 2, the damage-info block)
static bool SfHurt(void* e, void* attacker, float damage, int bits)
{
    unsigned char* v = nullptr;
    void** vt = nullptr;
    if (!attacker || damage <= 0.0f || !e || e == attacker || !SfCanTake(e, &v, &vt))
        return false;
    SfDmgInfo info;
    SfFillDmgInfo(info);
    __try
    {
        ((SfTakeDamageFn)vt[SF_VT_TAKEDAMAGE])(PrivateOf(e), nullptr, Vars(attacker), Vars(attacker), damage, bits,
                                               &info);
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

// The Giga Break's area damage, the launcher's own model (CSOLatam FUN_00459000, decompiled 2026-12-02): every
// entity it can see inside the radius takes the FULL number through its own TakeDamage (bits 2) - not
// RadiusDamage, which fades to nothing at the rim and skips brush entities. That is why the Overflow Burst, the
// black hole blast and the Crash did nothing to the scenario's zombie bosses and left its barricades standing
// (the user, 2026-12-02). `dir`/`object`: also damage what a short trace hits at the point, so a brush whose
// origin sits outside the radius still breaks.
static int SfBgBlast(V3 at, void* attacker, float damage, float radius, float knock, float up, V3 dir, bool object)
{
    if (knock > 0)
        ForEntitiesNear(at, radius, [&](void* e) {
            if (SfEnemy(e, attacker))
                SfKnock(e, at, knock, up);
        });
    int n = SfBlast(at, attacker, damage, radius, 2);
    if (object)
        SfDamageObjectAt(at, dir, attacker, damage);
    return n;
}

// the Repulsor's own blast: the launcher's full-damage model above, its TE_EXPLOSION sprite, the push for the
// enemies around; returns how many enemies were in reach
static int SfLsgBlast(V3 at, void* attacker, float damage, float radius, float knock, float up, int scale,
                      float slowTime = 0.0f, float slowSpeed = 0.0f, int* slowedOut = nullptr)
{
    int n = 0;
    ForEntitiesNear(at, radius, [&](void* e) {
        if (!SfEnemy(e, attacker))
            return;
        n++;
        if (knock > 0)
            SfKnock(e, at, knock, up);
    });
    float a[3] = { at.x, at.y, at.z };
    GunExplosion(a, scale);
    SfBlast(at, attacker, damage, radius, 2, slowTime, slowSpeed, slowedOut);
    return n;
}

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
    float a[3] = { at.x, at.y, at.z };
    GunBlast(a, Vars(attacker), damage, radius, scale);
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

static float SfProp(void* weapon, int offset, float fallback)
{
    unsigned char* prop = weapon && Readable((unsigned char*)weapon + SF_WPN_PROP, 4)
                              ? *(unsigned char**)((unsigned char*)weapon + SF_WPN_PROP) : nullptr;
    unsigned char* value = prop ? prop + offset : nullptr;
    if (!SfPropUsable(value))
        return fallback;
    float v = ((SfPropGetFn)(SF_PROP_GET + g_mpDelta))(value, nullptr, 0);
    return v == v ? v : fallback; // (NaN)
}

// v0.62: the variant is the launcher's own classifier, decompiled 2026-12-01 (its FUN_0043cf00): the
// ROOM'S MODE ID against its .data lists - 25 zombie modes (DAT_00777000, the same set as botassist's
// ZOMBIE_MODES) and 4 scenario modes (DAT_00777100 = {15,17,48,59}) - and NOTHING else, no monster
// scan at all. v0.60's SfMonstersLive (a living FL_MONSTER) was the wrong rule twice over: the
// playroom's spawned zombies are fake-client PLAYERS (census flags 0x2208, no FL_MONSTER), so the
// sandbox (mode 55) read "pvp" and every number went weak (damage 11 against 17000-HP zombies, leap
// 760, hover 1.5 s - the user, 2026-12-01) while the reference's own trace in the SAME room charged
// the zombie rows (pulse 329, leap 930 u/s, glide 4.00 s - mode 55 IS in its list); and a monster-less
// mode-15 room charged 0.25 s / 1.50 s because 15 is in the SCENARIO list, not because "no monsters".
static int SfVariant()
{
    static int last = -1;
    int mode = GameMode();
    int v = (mode == 15 || mode == 17 || mode == 48 || mode == 59) ? 2 : (LauncherZombieMode(mode) ? 1 : 0);
    if (v != last) // log the chosen numbers and the reason they were chosen
    {
        Log("sci-fi weapons: damage numbers -> %s (mode %d: %s)",
            v == 2 ? "scenario" : v == 1 ? "zombie" : "pvp", mode,
            v == 2 ? "the launcher's scenario list {15,17,48,59}"
                   : v == 1 ? "the launcher's zombie-mode list" : "in no list");
        last = v;
    }
    return v;
}

// a number with its three versions: the others / zombie modes / scenario; the variant follows the
// launcher's mode-id classifier (SfVariant above), never the room's monster content
static float SfPropMode(void* weapon, int pvp, int zombie, int scenario, float fPvp, float fZombie, float fScenario)
{
    switch (SfVariant())
    {
    case 2: return SfProp(weapon, scenario, fScenario);
    case 1: return SfProp(weapon, zombie, fZombie);
    default: return SfProp(weapon, pvp, fPvp);
    }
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
    LSGP_AMODE_DMG_Z = 0x5b0, LSGP_AMODE_DMG_S = 0x5e8, LSGP_AMODE_BMODE_RATIO = 0x620, LSGP_LEAP_SPEED = 0x690,
    LSGP_LEAP_SPEED_Z = 0x6c8, LSGP_LEAP_SPEED_S = 0x700, LSGP_LEAP_TIME = 0x738, LSGP_LEAP_TIME_Z = 0x770,
    LSGP_LEAP_TIME_S = 0x7a8, LSGP_LEAP_MIN_PITCH = 0x7e0, LSGP_LEAP_RADIUS = 0x818
};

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
static const int LSG_FX_SHOOT = 0, LSG_FX_HIT = 1, LSG_FX_JUMP = 2, LSG_FX_FLY = 3;
static int g_lsgSprite[2][4] = {};
// More of the game's own files (2026-11-21; their names were in another offline server's launcher, the files are the
// game's): models/ef_leapstrikegun_jumpfx.mdl (30 frames, the swirl left on the ground by the leap), _jumpdash.mdl
// (30, looping: the trail while leaping), _flying.mdl (91: the aura while hovering), _fall.mdl (31: the dive) and
// sprites/ef_leapstrikegun_projectile.spr (15 frames: the anti-gravity round); the Abyss Repulsor's ex ones too.
static const int SF_EV_AIMENT = 0x1b8, SF_EV_VANGLE_OFS = 0x74, SF_MOVETYPE_FOLLOW = 12, LSG_EV_MOVETYPE = 0x118,
                 LSG_MOVETYPE_NOCLIP = 8;
static bool g_lsgRing[2] = {}; // the flat ring (ef_leapstrikegun_explo_h.spr, made by model_aliases.inl) precached
static int g_lsgRingIdx[2] = {}; // its precache index, for the TE 0x11 view-parallel copy
static int g_lsgExploSpr[2] = {}; // the game's own ef_leapstrikegun{,ex}_explo.spr (in the packs): the TE ring copy's sprite
static const char* kLsgRing[2] = { "sprites/ef_leapstrikegun_explo_h.spr", "sprites/ef_leapstrikegunex_explo_h.spr" };
static const DWORD MP_ENTITY_CREATE5 = 0x113e6940;  // info_target factory (cdecl: classname, origin, angles, owner, 0 -> CBaseEntity*, +8 = pev)
static const DWORD MP_UTIL_SET_ORIGIN = 0x11519ec0; // cdecl (pev, &origin): the game's own entity linker
typedef void* (__cdecl* SfCreate5Fn)(const char*, const float*, const float*, void*, int);
typedef void (__cdecl* SfUtilSetOriginFn)(unsigned char*, const float*);
static std::string g_lsgFxMap; // the map they were precached for
static const int SF_EV_SEQUENCE = 0x138, SF_EV_FRAME = 0x140, SF_EV_ANIMTIME = 0x144, SF_EV_FRAMERATE = 0x148;
static const int SF_EV_SCALE = 0x154, SF_EV_RENDERMODE = 0x160, SF_EV_RENDERAMT = 0x164; // (mp.dll's entvars save table)

static void SfLsgPrecache(PrecacheFn model, PrecacheFn sound)
{
    static const char* kSprites[2][4] = {
        { "sprites/ef_leapstrikegun_shoot.spr", "sprites/ef_leapstrikegun_hit.spr", "sprites/ef_leapstrikegun_jump.spr",
          "sprites/ef_leapstrikegun_fly.spr" },
        { "sprites/ef_leapstrikegunex_shoot.spr", "sprites/ef_leapstrikegunex_hit.spr",
          "sprites/ef_leapstrikegunex_jump.spr", "sprites/ef_leapstrikegunex_fly.spr" } };
    for (int g = 0; g < 2; g++)
        for (int k = 0; k < 4; k++)
            g_lsgSprite[g][k] = model(kSprites[g][k]);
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
    for (int g = 0; g < 2; g++) // only when the file can be served: a missing model stops the map
    {
        g_lsgExploSpr[g] = model(g ? "sprites/ef_leapstrikegunex_explo.spr" : "sprites/ef_leapstrikegun_explo.spr");
        g_lsgRing[g] = GameFileExists(kLsgRing[g]);
        if (g_lsgRing[g] && g_fsSelf && g_fsOpen)
        {
            // v0.60 (the lag while firing): an entity whose sprite never loads renders nothing and the
            // client re-tries the failed load every frame, so an OPEN, not an existence check, decides
            // whether an entity wears it. v0.61: the open now succeeds - the name is served by remap as
            // the game's own sprite with its type byte oriented (model_aliases.inl) - so this is the
            // launcher's ring, not a gamble
            void* probe = HookedFsOpenForward(g_fsSelf, kLsgRing[g]);
            if (probe)
                ((FsCloseFn)(*(void***)g_fsSelf)[0x34 / 4])(g_fsSelf, nullptr, probe);
            if ((g_lsgRing[g] = probe != nullptr))
                g_lsgRingIdx[g] = model(kLsgRing[g]);
            else
                Log("repulsor: the flat ring %s can't be opened by the file system: the pulse ring is the TE copy",
                    kLsgRing[g]);
        }
        else if (g_lsgRing[g])
            g_lsgRingIdx[g] = model(kLsgRing[g]);
    }
    model("models/ef_leapstrikegunex_landing.mdl");
    sound("weapons/leapstrikegun-1_exp.wav");
    sound("weapons/leapstrikegun-1.wav"); // the shot (the user, 2026-11-21: "no sound when shooting")
    sound("weapons/leapstrikegunex-1.wav");
    sound("weapons/leapstrikegunex-1_exp.wav");
    sound("weapons/leapstrikegun_change_fly_exp.wav");
    g_lsgFxMap = String(*(int*)((DWORD)*g_pGlobals + GV_MAPNAME));
}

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

// v0.64c: the launcher's ring animation, read out of its .data (2026-12-02). FUN_00463a60 holds the start
// frame for 75% of the ring's life and then walks it to the end frame over the rest:
//   frame = start - (int)((end - start) * (t - 0.75) * -4.0) + 1, clamped to end
// and the scale divides by the FRAME'S OWN factor (DAT_00777958, variant * 15 + frame) - not one factor per
// variant, which is what v0.62..64 used:
//   scale = ((maxR - 12) * frac + 12) / (frameScale[variant][frame] * 256)
// Holding the start frame and jumping to the end in the last 0.05 s (our old rule) flashed a different image
// once per ring - the "ring flickers a little on every shot" the user reported on 2026-12-02 - and the fixed
// factor made the ring pop in size while the frame moved.
static const float kLsgFrameScale[2][15] = {
    { 0.17f, 0.21f, 0.27f, 0.30f, 0.32f, 0.34f, 0.33f, 0.33f, 0.34f, 0.35f, 0.37f, 0.38f, 0.39f, 0.40f, 0.43f },
    { 0.06f, 0.12f, 0.17f, 0.21f, 0.23f, 0.25f, 0.25f, 0.26f, 0.25f, 0.26f, 0.25f, 0.35f, 0.35f, 0.35f, 0.46f } };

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
    float scale0 = 0, scale1 = 0, scaleTime = 0; // a growing ring: scale0 -> scale1 over scaleTime s (from its start)
    int spin = 0;                                // degrees a second around the vertical (the Abyss's pulse ring)
    float spinBase = 0;                          // where the spin starts (the shooter's yaw at the shot)
    void* follow = nullptr;                      // the pulse ring: the shooter's pev it stays on (its tick moves it)
    int frame0 = -1, frame1 = -1;                // the launcher's ring frames: held, the end frame in the last 0.05 s
    int ringVariant = -1;                        // v0.64c: a pulse ring (0 Gravity / 1 Abyss): its own frame+scale maths
    float ringMaxR = 0, ringShow = 0.80f;        // DAT_00777944 / DAT_007779e0
};
static std::vector<SfFx> g_sfFx;

static void SfFxSpawn(V3 at, const char* model, const char* sound, float life)
{
    if (!SfLsgFxReady())
        return;
    // 2026-11-30, sf_effect_test: entities made the CSOLatam launcher's way draw in this client (all four
    // probe channels passed, the user's own session): info_target through the game's own 5-arg factory
    // 0x113e6940, MOVETYPE_NOCLIP, SOLID_NOT, and the game's UTIL_SetOrigin. The old recipe (CreateNamed
    // with a string-table offset + a raw EV_ORIGIN write, no movetype, never linked) was the "log sehat,
    // layar kosong" bug: every entity effect (projectile, ring, landing, Wingman) was real but invisible
    // (the user, 2026-11-30 18:12: no radius effect when shooting).
    static const char kClass[] = "info_target";
    float zero[3] = { 0, 0, 0 };
    float o[3] = { at.x, at.y, at.z };
    __try
    {
        void* obj = ((SfCreate5Fn)(MP_ENTITY_CREATE5 + g_mpDelta))(kClass, o, zero, nullptr, 0);
        unsigned char* pev = obj && Readable((unsigned char*)obj, 12) ? *(unsigned char**)((unsigned char*)obj + 8) : nullptr;
        void* edict = pev ? *(void**)(pev + EV_CONTAINING_ENTITY) : nullptr;
        void* priv = edict ? PrivateOf(edict) : nullptr;
        if (!priv)
            return;
        if (model)
        {
            (*(SfSetModelFn*)(MP_SET_MODEL + g_mpDelta))(edict, model);
            F<int>(pev, SF_EV_SEQUENCE) = 0;
            F<float>(pev, SF_EV_FRAME) = 0;
            F<float>(pev, SF_EV_ANIMTIME) = Now();
            F<float>(pev, SF_EV_FRAMERATE) = 1.0f;
        }
        F<int>(pev, LSG_EV_MOVETYPE) = LSG_MOVETYPE_NOCLIP;
        F<int>(pev, EV_SOLID_OFS) = 0;
        ((SfUtilSetOriginFn)(MP_UTIL_SET_ORIGIN + g_mpDelta))(pev, o); // the game's own link into the world
        if (sound)
            SfSound(edict, sound);
        g_sfFx.push_back({ edict, priv, Now() + life, g_nav.level });
        static int logged = 0;
        if (logged++ < 10)
            Log("sf fx: spawned %s%s at (%.0f %.0f %.0f) for %.2f s", model ? model : "(sound)",
                sound && model ? " + sound" : "", o[0], o[1], o[2], life);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        Log("sf fx: spawn exception 0x%08lX", GetExceptionCode());
    }
}

// v0.62: SfLsgRing (a flat copy of the ring where each round lands) is GONE: the launcher's landing
// (its FUN_00462f30, decompiled) draws only the hit sprite, plays the -1_exp sound and damages - the
// flat _h.spr belongs to the SHOT's pulse ring around the shooter and nowhere else (the user,
// 2026-12-01: the horizontal ring turned up at the projectile's explosion instead of around him).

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

// the pulse ring around the shooter (the launcher's spawner FUN_00463de0 + its tick FUN_00463b30, both
// decompiled 2026-12-01): an info_target in MOVETYPE_NOCLIP - NOT MOVETYPE_FOLLOW, whose physics
// overwrites the entity's angles with the player's every frame and stood v0.61's ring up vertical (the
// user, 2026-12-01) - flat (pitch 90), additive, at the shooter's ORIGIN (its tick: UTIL_SetOrigin(ring,
// &shooter->origin) + the shooter's velocity copied, so botassist moves it in SfFxFrame). The launcher's
// own numbers, read out of its .data: out to 180 u (Gravity) / 260 u (Abyss) in 0.16 / 0.08 s (scaleTime
// DAT_007779fc), shown 0.80 s (DAT_007779e0), frames 2 -> 12 / 7 -> 13 (DAT_007778e8 / DAT_00777a04,
// held then the end frame in the last 0.05 s), its scale (maxR * frac + 12) / (frameScale * 256) with
// frameScale 0.270 / 0.250 (DAT_00777958: variant * 15 + frame), and the Abyss spins 360 degrees a
// second FROM THE SHOOTER'S YAW at the shot.
static void SfLsgPulseRing(void* player, bool ex)
{
    if (!SfLsgFxReady())
        return;
    if (g_lsgRing[ex ? 1 : 0])
    {
        // v0.60: g_lsgRing is an OPEN verdict now, not an existence one - an entity whose sprite
        // never loads renders nothing and the client re-tries the failed load every frame (that
        // was the lag while firing); the entity is only made when the FS can serve the sprite
        // v0.65, the user 2026-12-02: the ring's plane pinned 1 u over the FLOOR (v0.63) z-fought the floor
        // and flickered on every shot; shooting while jumping lifted it off the floor and it was smooth. The
        // launcher's own tick (FUN_00463b30) keeps it at the shooter's ORIGIN - the hull centre, ~36 u over the
        // floor - and follows the whole origin every frame, which is what the user asks for now ("for the ring's
        // position just follow CSOLatam"). No floor pin, no z offset.
        V3 at = Origin(player); // the launcher: at the shooter's origin, not his eyes
        size_t before = g_sfFx.size();
        SfFxSpawn(at, kLsgRing[ex ? 1 : 0], nullptr, 0.80f);
        if (g_sfFx.size() != before)
        {
            SfFx& f = g_sfFx.back();
            unsigned char* v = Vars(f.edict);
            unsigned char* pv = Vars(player);
            float* ang = (float*)(v + EV_ANGLES);
            ang[0] = 90.0f;                                  // flat (re-asserted every frame in SfFxFrame)
            f.spinBase = ex ? *(float*)(pv + EV_VANGLE + 4) : 0; // the Abyss spins from the shooter's yaw
            ang[1] = f.spinBase, ang[2] = 0;
            F<int>(v, SF_EV_RENDERMODE) = 5;
            F<float>(v, SF_EV_RENDERAMT) = 255.0f;
            F<float>(v, SF_EV_FRAMERATE) = 0;
            f.start = Now();
            f.follow = pv; // the ring rides the shooter (NOCLIP: SfFxFrame places it, no FOLLOW physics)
            f.frame0 = ex ? 7 : 2, f.frame1 = ex ? 13 : 12;
            f.ringVariant = ex ? 1 : 0;
            f.ringMaxR = ex ? 260.0f : 180.0f; // DAT_00777944
            f.ringShow = 0.80f;                // DAT_007779e0
            f.scaleTime = ex ? 0.08f : 0.16f;  // DAT_007779fc
            f.spin = ex ? 360 : 0;
        }
    }
    V3 eye = Eye(player);
    float at[3] = { eye.x, eye.y, eye.z };
    // the TE copy uses the game's OWN ring sprite (in the packs, always openable). v0.61: it goes out only
    // when the flat sprite could not be served (the launcher's own fallback condition: "%s missing on this
    // map -> view-parallel ... + shooter's TE_SPRITE copy") - with the remap the entity ring draws, and the
    // billboard at the eye (the "vertical tilted ring" seen while backing up, v0.60's only ring) is gone
    if (!g_lsgRing[ex ? 1 : 0])
        SfTeSprite(g_lsgExploSpr[ex ? 1 : 0] ? g_lsgExploSpr[ex ? 1 : 0] : g_lsgRingIdx[ex ? 1 : 0],
                   *(void**)(Vars(player) + EV_CONTAINING_ENTITY), at);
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
    f.frames = 15;
    f.loop = true;
}

// an effect model that follows the player (MOVETYPE_FOLLOW: the engine keeps it on the aiment, offset by v_angle)
static void SfLsgAttachOff(SfPlayer& s)
{
    for (SfFx& f : g_sfFx)
        if (f.edict == s.lsgAtt)
            f.until = 0; // (removed by SfFxFrame)
    s.lsgAtt = nullptr;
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

static void SfFxFrame(float now)
{
    for (size_t i = 0; i < g_sfFx.size();)
    {
        SfFx& f = g_sfFx[i];
        bool alive = f.level == g_nav.level && *(int*)f.edict == 0 && PrivateOf(f.edict) == f.priv;
        if (alive && now < f.until)
        {
            unsigned char* v = Vars(f.edict);
            if (f.frames)
                F<float>(v, SF_EV_FRAME) =
                    f.loop ? fmodf((now - f.start) * f.fps, (float)f.frames)
                           : (std::min)((float)(f.frames - 1), (now - f.start) * f.fps);
            if (f.ringVariant >= 0) // v0.64c: the launcher's ring (FUN_00463a60) - frame and scale per frame
            {
                float t = f.ringShow > 0 ? (now - f.start) / f.ringShow : 1.0f;
                if (t < 0)
                    t = 0;
                int frame = f.frame0;
                if (t > 0.75f) // held for 75% of the life, then walked to the end frame (the launcher's -4.0)
                {
                    frame = f.frame0 - (int)((f.frame1 - f.frame0) * (t - 0.75f) * -4.0f) + 1;
                    if (frame > f.frame1)
                        frame = f.frame1;
                }
                if (frame < 0)
                    frame = 0;
                if (frame > 14)
                    frame = 14;
                F<float>(v, SF_EV_FRAME) = (float)frame;
                float frac = f.scaleTime > 0 ? (std::min)(1.0f, t * f.ringShow / f.scaleTime) : 1.0f;
                F<float>(v, SF_EV_SCALE) =
                    ((f.ringMaxR - 12.0f) * frac + 12.0f) / (kLsgFrameScale[f.ringVariant][frame] * 256.0f);
            }
            else if (f.frame0 >= 0) // (a held frame pair of some other effect)
                F<float>(v, SF_EV_FRAME) = (f.until - now) > 0.05f ? (float)f.frame0 : (float)f.frame1;
            if (f.ringVariant < 0 && f.scaleTime > 0) // a growing sprite that is not the ring
                F<float>(v, SF_EV_SCALE) =
                    f.scale0 + (f.scale1 - f.scale0) * (std::min)(1.0f, (now - f.start) / f.scaleTime);
            if (f.follow) // the launcher's ring tick (FUN_00463b30): onto the shooter, with his velocity
            {
                unsigned char* fp = (unsigned char*)f.follow;
                void* fed = nullptr;
                if (Readable(fp, EV_CONTAINING_ENTITY + 4))
                    fed = *(void**)(fp + EV_CONTAINING_ENTITY); // the edict's first dword is its free flag
                if (fed && Readable((unsigned char*)fed, 4) && *(int*)fed == 0)
                {
                    // v0.65: the whole origin, like the launcher's tick (UTIL_SetOrigin(ring, &shooter->origin))
                    float o[3] = { *(float*)(fp + EV_ORIGIN), *(float*)(fp + EV_ORIGIN + 4),
                                   *(float*)(fp + EV_ORIGIN + 8) };
                    ((SfUtilSetOriginFn)(MP_UTIL_SET_ORIGIN + g_mpDelta))(v, o); // the game's own link
                    *(V3*)(v + EV_VELOCITY) = *(V3*)(fp + EV_VELOCITY);
                }
                else
                    f.follow = nullptr; // the shooter is gone: the ring stays where it was
            }
            if (f.spin) // the Abyss ring spins around the vertical, from the shooter's yaw at the shot
            {
                float* ang = (float*)(v + EV_ANGLES);
                ang[0] = 90.0f; // flat, re-asserted (nothing else may tilt it)
                ang[1] = fmodf(f.spinBase + f.spin * (now - f.start), 360.0f);
            }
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
static void SfLsgShot(void* player, void* weapon, const float* hit)
{
    bool ex = SfLsgIsEx(weapon);
    V3 at = Vec(hit);
    V3 from = Eye(player) + SfAim(player) * 24.0f - V3{ 0, 0, 8 };
    float speed = SfProp(weapon, LSGP_PROJ_SPEED, 2000.0f);
    SfSound(*(void**)(Vars(player) + EV_CONTAINING_ENTITY), ex ? "weapons/leapstrikegunex-1.wav" : "weapons/leapstrikegun-1.wav");
    SfLsgPulseRing(player, ex); // the ring around the shooter: out to 180/260 u in 0.16/0.08 s, 0.80 s, following, the Abyss's spins
    // v0.61, the launcher's own per-shot pulse (FUN_00464000, its trace: "Abyss shot: projectile 2000 u/s +
    // pulse 10.0 m (damage 314, N hit(s))"): every shot also hurts the enemies around the SHOOTER - a plain
    // radius damage with AModeExploRadius (10 m) and AModeExploDamage (11 / 314 / 666), the hover's
    // AModeExploDamageBModeRatio (x2) on top of it; that payload's knockback fields are all zero. v0.60 had
    // only the visuals: the ring hurt nothing at all (the user, 2026-12-01)
    int si = SfIndex(player);
    float pulseDmg = SfPropMode(weapon, LSGP_AMODE_DMG, LSGP_AMODE_DMG_Z, LSGP_AMODE_DMG_S, 11.0f, 314.0f, 666.0f) *
                     (si && g_sf[si].phase == 2 ? SfProp(weapon, LSGP_AMODE_BMODE_RATIO, 2.0f) : 1.0f);
    int pulseHits = SfLsgBlast(Origin(player), player, pulseDmg, SfProp(weapon, LSGP_AMODE_RADIUS, 10.0f) * SF_METER, 0,
                               0, 0);
    static int pulses = 0;
    if (pulses++ < 10)
        Log("repulsor: shot pulse: %d hit(s), damage %.0f within %.0f u of the shooter%s", pulseHits, pulseDmg,
            SfProp(weapon, LSGP_AMODE_RADIUS, 10.0f) * SF_METER, si && g_sf[si].phase == 2 ? " (x2: hovering)" : "");
    float dist = Len(at - from);
    float flight = speed > 100.0f ? dist / speed : 0.0f;
    if (flight > 0.05f)
        SfLsgProjectile(ex, from, at, speed);
    // everything else lands with the round, never before it (the launcher's trace: "projectile exploded")
    SfLsgRound r = {};
    r.at = at;
    r.dir = dist > 1.0f ? (at - from) * (1.0f / dist) : V3{ 0, 0, 1 };
    r.playerPev = Vars(player);
    r.atTime = Now() + flight;
    r.damage = SfPropMode(weapon, LSGP_PROJ_DMG, LSGP_PROJ_DMG_Z, LSGP_PROJ_DMG_S, 20.0f, 220.0f, 538.0f) *
               SfLsgBonus(player, weapon);
    r.radius = SfProp(weapon, LSGP_PROJ_RADIUS, 2.0f) * SF_METER;
    r.kbJump = SfProp(weapon, LSGP_KB_JUMP, 350.0f);
    r.kbDuck = SfProp(weapon, LSGP_KB_DUCK, 260.0f);
    r.kbGround = SfProp(weapon, LSGP_KB_GROUND, 450.0f);
    r.ex = ex;
    r.knock = LauncherZombieMode(GameMode()) || CoopMode();
    r.level = g_nav.level;
    g_sfRounds.push_back(r);
    static int logged = 0;
    if (logged++ < 10)
        Log("sf fx: round in flight %.0f u / %.0f u/s, landing in %.2f s (damage %.0f, radius %.0f)", dist, speed, flight, r.damage, r.radius);
}

// every frame: the rounds in flight land when they arrive (the launcher: the projectile explodes, knocks
// and sounds when it gets there)
static void SfLsgRoundsFrame(float now)
{
    for (size_t i = 0; i < g_sfRounds.size();)
    {
        SfLsgRound& r = g_sfRounds[i];
        bool sameLevel = r.level == g_nav.level;
        // alive = the shooter's edict is still in use (its first dword is the free flag - the SfFx rule;
        // the first version read the pev's first dword instead, which is never 0, so every round was
        // silently dropped: no blast, no damage, the projectile just vanished - 2026-11-30 22:48)
        void* ed = r.playerPev && Readable(r.playerPev + EV_CONTAINING_ENTITY, 4)
                       ? *(void**)(r.playerPev + EV_CONTAINING_ENTITY) : nullptr;
        bool alive = ed && Readable((unsigned char*)ed, 4) && *(int*)ed == 0;
        if (sameLevel && alive && now < r.atTime)
        {
            i++;
            continue;
        }
        if (sameLevel && alive)
        {
            __try
            {
                float h[3] = { r.at.x, r.at.y, r.at.z };
                (void)h;
                if (r.knock)
                    ForEntitiesNear(r.at, r.radius, [&](void* e) {
                        void* edict = *(void**)(r.playerPev + EV_CONTAINING_ENTITY);
                        if (!edict || !SfEnemy(e, edict))
                            return;
                        int fl = F<int>(Vars(e), EV_FLAGS);
                        float kb = !(fl & SF_FL_ONGROUND) ? r.kbJump
                                   : (fl & 0x4000 /* FL_DUCKING */) ? r.kbDuck : r.kbGround;
                        SfKnock(e, r.at, kb, 0);
                    });
                // v0.64: the launcher's own area damage (full number, line of sight, objects too) plus the
                // surface the round flew into - the game's RadiusDamage this used to call faded to nothing at
                // the rim and never reached a barricade whose brush origin sat outside the 2 m blast (the
                // user, 2026-12-01: other weapons broke it, the Abyss did not)
                void* shooter = *(void**)(r.playerPev + EV_CONTAINING_ENTITY);
                SfBlast(r.at, shooter, r.damage, r.radius, 2);
                SfDamageObjectAt(r.at, r.dir, shooter, r.damage);
                // v0.62: the launcher's landing (FUN_00462f30) draws the hit sprite, plays the sound
                // and damages - the flat ring and the shoot sprite are gone from here (the ring is
                // the SHOT's, around the shooter; the shoot sprite is a muzzle effect)
                SfLsgSprite(r.ex, LSG_FX_HIT, r.at, 6, 30);
                // (v0.60: 0.10 s - the sound is emitted at the spawn itself, the entity has no other
                // job, and a shorter life leaves less around while firing continuously)
                SfFxSpawn(r.at, nullptr, r.ex ? "weapons/leapstrikegunex-1_exp.wav" : "weapons/leapstrikegun-1_exp.wav", 0.10f);
            }
            __except (EXCEPTION_EXECUTE_HANDLER)
            {
                Log("sf fx: round landing exception 0x%08lX", GetExceptionCode());
            }
        }
        g_sfRounds.erase(g_sfRounds.begin() + i);
    }
}

// The video (the user's, "CSN:S Gravity Repulsor Review", 2026-11-21) and the game's own help panel: the gauge fills
// in about 10 s (+9-10%/s on the HUD); the leap takes the player up (to the training room's ceiling); hovering lasts
// about 6 s and he can shoot meanwhile; when it ends with the gun in hand the Gravity Strike goes off by itself (panel:
// "right-click during Anti-Graviton to use directly, or it automatically activates if you're using a weapon when the
// Anti-Graviton ends"); after landing the gauge was at about 25%. Hover and fall go through the player's own gravity
// (pev +0x12c: the client predicts it, no jerks), the leap is one push.
static const int SF_EV_GRAVITY = 0x12c;
// the hover's grant follows the variant like every other number: the launcher's own trace prints
// "Anti-Graviton: gliding 4.00 s, gravity 0.01, max 290 u/s" in the sandbox (mode 55, in its zombie
// list) and "gliding 1.50 s" in a mode-15 room (in its SCENARIO list) - so 4.0 s zombie, 1.5 s the
// others (v0.62: the variant is the mode-id classifier, SfVariant; the video's "about 6 s" is retired
// since v0.60)
static float SfLsgHoverS()
{
    return SfVariant() == 1 ? 4.0f : 1.5f;
}
// the glide's horizontal speed cap (the same trace, in BOTH variants: "max 290 u/s"): the leap's
// leftover 760-930 u/s is capped so the glide steers - uncapped it carried the player sideways
// through the air, which read as "must aim up first to get anywhere"
static const float LSG_GLIDE_MAX = 290.0f;

// What the game still has (2026-11-21): client.dll's LeapStrikeGunEffectManager draws the gauge and the charged look
// (the purple lightning, the change_* sounds) from the weapon's +0x168 (0-100; 100 = charged) and its state +0x1c0
// (2 and up: the flying sounds); mp.dll resets +0x168 when the gun is dropped (0x10e662e0: "when dropped and picked up
// again the energy resets") and has CLeapStrikeGunModule, the player movement of the leap (1), the hover (2) and the
// dive (3), but what started it, the anti-gravity rounds (leapstrikegun_proj) and the dive (leapstrikegun_dive) are
// gone. botassist keeps the gauge and the state in the weapon so the game shows them, and does the moves itself.
// Gravity Repulsor and Abyss Repulsor (weapon_leapstrikegunex: CLeapStrikeGunEX shares every function but its
// precache and spawn).
static const DWORD MP_EMIT_SOUND = 0x114fe930; // cdecl edict, channel, sample, volume, attenuation, flags, pitch
// Every weapon's ItemPostFrame (vtable slot 111) is this one shared function: thiscall (this in ecx), plain ret,
// no stack arguments (627 instructions, not one [ebp+8]). It clears IN_ATTACK2 from pev->button on the
// skill-check path (`and [pev+0x1a4], 0xfffff7ff` at 0x11528ec6, the manager at 0x121cac30 refusing the skill),
// so a right click the game's own skill logic refuses is gone from pev before the next StartFrame — the Abyss
// Repulsor's right click never reached the frame tick (the user, 2026-11-30: it only worked as right+left,
// the left click's path skips the clear). botassist detours the entry and stashes the raw buttons first,
// purely an observation; the frame tick restores the bit it lost. Prologue (file image): 55 8b ec a1 <imm32:
// a global, ASLR moves its high bytes> 83 ec 14 53 56 57 8b f9 — compare the stable bytes, copy all 16
// (whole instructions to the next boundary, the runtime-relocated immediate with them).
static const DWORD MP_ITEMPOSTFRAME = 0x11528830;
static const unsigned char MP_ITEMPOSTFRAME_SIG[] = { 0x55, 0x8b, 0xec, 0xa1, 0xac, 0x3d };
static const int MP_ITEMPOSTFRAME_LEN = 16;
typedef void(__fastcall* SfPostFrameFn)(void* weapon, void* edx);
static SfPostFrameFn g_itemPostFrame;
static bool g_rawClickTold = false;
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

// the tracked Repulsor is still that gun and still owned by this player (a re-buy or a dropped weapon
// leaves the cache stale; the frame rescans the inventory then)
static bool SfLsgOwnedOk(void* w, void* player)
{
    if (!w || !Readable((unsigned char*)w, WPN_LSG_STATE + 4))
        return false;
    unsigned char* pl = (unsigned char*)PrivateOf(player);
    if (!pl || *(unsigned char**)((unsigned char*)w + WPN_PLAYER) != pl)
        return false;
    unsigned char* pev = Readable((unsigned char*)w, 12) ? *(unsigned char**)((unsigned char*)w + 8) : nullptr;
    if (!pev || !Readable(pev + EV_CONTAINING_ENTITY, 4))
        return false;
    void* ed = *(void**)(pev + EV_CONTAINING_ENTITY);
    if (!ed || !Readable((unsigned char*)ed, 4) || *(int*)ed != 0 || PrivateOf(ed) != w)
        return false;
    const char* cls = Readable(pev, 4) ? String(*(int*)pev) : nullptr;
    return cls && SfIsLsg(cls);
}

static void SfLsgStrike(void* player, void* weapon, SfPlayer& s, float now)
{
    unsigned char* v = Vars(player);
    float* vel = (float*)(v + EV_VELOCITY);
    vel[0] *= 0.2f;
    vel[1] *= 0.2f;
    vel[2] = -3600.0f; // the launcher's trace: "Fall Strike (glide ended): god 1.50 s, 3600 u/s down"
    F<float>(v, SF_EV_GRAVITY) = 0.0f; // v0.63: its dive is a flat 3600 u/s (the trace's "moving 3600 u/s by hull
                                       // trace (vz kept at -400)"); gravity 3.0 accelerated it to ~5000 u/s and
                                       // the landing shook the camera hard (the user, 2026-12-01)
    s.phase = 3;
    s.phaseAt = now;
    s.lsgDiveSlow = false;
    s.invulnUntil = now + 4.0f; // until it lands (then 1.5 s more)
    Log("repulsor: Fall Strike (glide ended): god 1.50 s, %.0f u/s down", -vel[2]);
    SfLsgSetState(weapon, 3);
    SfLsgAttach(player, s, "fall");
}

// where the leap goes: the player's v_angle pitch (the launcher's FUN_00460d00 reads pev+0x74 DIRECTLY,
// no punchangle - a just-fired kick must not skew the launch), clamped up. The launcher clamps to HALF
// LeapMinPitch ("Repulser Leap aimed low: raised to the lowest pitch, 12.5 degrees up (LeapMinPitch 25
// x 0.5)" - the 0.5 is its own .data multiplier); the game's prop is the FULL 25 degrees, and the user's
// video of the real weapon ("the leap takes the player up to the training room's ceiling", ~300 u) needs
// it: 930 u/s x sin 25 rises ~295 u in the 0.75 s leap, while half the clamp barely lifts 150 u and reads
// as a dash the way the camera points (the user, 2026-12-01: "it should go up, it follows the camera").
// Aiming up steeper still follows the aim. The pitch is logged with the leap, like the launcher's line.
static V3 SfLsgLeapVelocity(void* player, void* weapon, float* pitchOut)
{
    unsigned char* v = Vars(player);
    float pitch = -*(float*)(v + EV_VANGLE) / RAD; // v_angle.x: GoldSrc pitch, positive is down
    float yaw = *(float*)(v + EV_VANGLE + 4) / RAD;
    float minPitch = SfProp(weapon, LSGP_LEAP_MIN_PITCH, 25.0f) / RAD;
    if (pitch < minPitch)
    {
        pitch = minPitch;
        Log("repulsor: leap aimed low: raised to the lowest pitch, %.1f degrees up (LeapMinPitch %.0f)",
            minPitch * RAD, SfProp(weapon, LSGP_LEAP_MIN_PITCH, 25.0f));
    }
    if (pitchOut)
        *pitchOut = pitch * RAD;
    float speed = SfPropMode(weapon, LSGP_LEAP_SPEED, LSGP_LEAP_SPEED_Z, LSGP_LEAP_SPEED_S, 760.0f, 930.0f, 500.0f);
    return V3{ cosf(pitch) * cosf(yaw), cosf(pitch) * sinf(yaw), sinf(pitch) } * speed;
}

static void SfLsgFrame(void* player, SfPlayer& s, void* weapon, bool active, int pressed, float now, float dt)
{
    unsigned char* v = Vars(player);
    float* vel = (float*)(v + EV_VELOCITY);
    bool ground = (F<int>(v, EV_FLAGS) & SF_FL_ONGROUND) != 0;
    void* ew = active && weapon ? weapon : nullptr; // the gun the gauge lives in this frame
    int* energy = ew ? (int*)((unsigned char*)ew + WPN_LSG_ENERGY) : nullptr;
    if (active && weapon)
    {
        s.lsgEx = SfLsgIsEx(weapon);
        s.lsgOwned = weapon;
    }
    // v0.58 (the launcher's trace: "a Repulsor given to a player is tracked at once (its gauge charges
    // before it is ever drawn)"; "gauge charging with the Repulsor holstered: +1 every 0.25 s"): the
    // gauge fills from the pickup, in hand or not. The gun waits in the player's inventory (player
    // +0xfb8, six 16-byte slots of 8-byte handles; a primary sits alone in its slot), so while another
    // weapon is held the frame charges the tracked Repulsor found there.
    if (!ew && s.phase == 0)
    {
        if (!SfLsgOwnedOk(s.lsgOwned, player))
        {
            s.lsgOwned = nullptr;
            unsigned char* pl = (unsigned char*)PrivateOf(player);
            if (pl && Readable(pl + PLAYER_ITEMS, 16 * 6))
                for (int slot = 0; slot < 6 && !s.lsgOwned; slot++)
                {
                    unsigned char* it = ItemHandle(pl + PLAYER_ITEMS + 16 * slot);
                    unsigned char* pev = it ? *(unsigned char**)(it + 8) : nullptr;
                    const char* cls = pev && Readable(pev, 4) ? String(*(int*)pev) : nullptr;
                    if (cls && SfIsLsg(cls))
                        s.lsgOwned = it;
                }
            if (s.lsgOwned && !s.lsgTold)
            {
                s.lsgTold = true;
                Log("repulsor: a Repulsor in the inventory is tracked at once (its gauge charges before it is ever drawn)");
            }
        }
        if (SfLsgOwnedOk(s.lsgOwned, player))
        {
            ew = s.lsgOwned;
            energy = (int*)((unsigned char*)ew + WPN_LSG_ENERGY);
            s.lsgEx = SfLsgIsEx(ew);
        }
    }
    if (energy && s.phase == 0)
    {
        if (s.lsgLevel != g_nav.level)
        {
            // a new map/match starts the gauge over, as when the reference gives the gun ("tracked
            // at once ... gauge 0"); the level counter is the fx's own way to tell instances apart
            s.lsgLevel = g_nav.level;
            s.energy = 0;
            s.lsgGaugeOf = nullptr;
            s.lsgFullTold = false;
        }
        if (s.lsgGaugeOf != ew)
        {
            // v0.61: a different gun's fraction. The whole points ARE the gun's +0x168 (the launcher's own
            // store: its leap zeroes that field, its HUD reads it): a give starts at 0, mp.dll's drop reset
            // (0x10e662e0) leaves a re-picked gun at 0, and a second Repulsor keeps its own count - the
            // gauge never travels with the player, so the "exactly the same gauge on another Repulsor" of
            // v0.60's player copy (the user, 2026-12-01) cannot happen any more
            s.lsgGaugeOf = ew;
            s.energy = 0;
            s.lsgFullTold = *energy >= 100;
        }
        int gauge = *energy;
        if (gauge < 0 || gauge > 100) // (a re-used entity's garbage)
            gauge = 0;
        if (gauge < 100)
        {
            float interval = SfPropMode(ew, LSGP_GAUGE_INTERVAL, LSGP_GAUGE_INTERVAL_Z, LSGP_GAUGE_INTERVAL_S, 0.25f, 0.1f,
                                        0.25f);
            s.energy += dt / (std::max)(0.01f, interval); // (the fraction below one point)
            int add = (int)s.energy;
            if (add > 0)
            {
                s.energy -= add;
                int was = gauge;
                gauge = (std::min)(100, gauge + add);
                if (was < 100 && gauge >= 100 && !s.lsgFullTold)
                {
                    s.lsgFullTold = true;
                    Log("repulsor: gauge full (100): the right click starts the Repulser Leap");
                }
            }
        }
        if (*energy != gauge)
            *energy = gauge; // the field is the gauge: the HUD (client.dll reads +0x168) is always current
    }
    if (active && energy && (pressed & SF_IN_ATTACK2))
    {
        Log("repulsor: right click (energy %d, phase %d)", *energy, s.phase);
        if (s.phase == 0 && *energy >= 100)
        {
            // Repulsor Leap: the enemies around are hurt and pushed, then the player is thrown where he aims
            s.leapHits = SfLsgBlast(Origin(player), player,
                                SfPropMode(weapon, LSGP_AMODE_DMG, LSGP_AMODE_DMG_Z, LSGP_AMODE_DMG_S, 11.0f, 314.0f, 666.0f),
                                SfProp(weapon, LSGP_LEAP_RADIUS, 4.0f) * SF_METER, 650.0f, 250.0f, 0);
            SfLsgSprite(s.lsgEx, LSG_FX_JUMP, Origin(player) - V3{ 0, 0, 20 }, 10, 30);
            SfFxSpawn(Origin(player) - V3{ 0, 0, 34 },
                      s.lsgEx ? "models/ef_leapstrikegunex_jumpfx.mdl" : "models/ef_leapstrikegun_jumpfx.mdl", nullptr, 1.1f);
            SfLsgAttach(player, s, "jumpdash");
            float leapPitch = 0;
            s.leapVel = SfLsgLeapVelocity(player, weapon, &leapPitch);
            s.leapFor = SfPropMode(weapon, LSGP_LEAP_TIME, LSGP_LEAP_TIME_Z, LSGP_LEAP_TIME_S, 0.75f, 0.75f, 0.75f);
            Log("repulsor: Repulser Leap: blast %d hit(s), %.0f u/s for %.2f s, pitch %.0f", s.leapHits,
                Len(s.leapVel), s.leapFor, leapPitch);
            vel[0] = s.leapVel.x, vel[1] = s.leapVel.y, vel[2] = s.leapVel.z;
            // v0.61 (the user, 2026-12-01: the leap went flat where he looked, not diagonally up): the
            // launcher's own push (f_leap) writes the velocity once, with the player's gravity made 0.03125
            // (max of its .data DAT_00827d3c and the gun's gravity prop, a row this game doesn't have) and
            // FL_ONGROUND cleared (`pev+0x1c8 &= ~0x200`, its old gravity kept in the module state +0x38).
            // The walk code zeroes a grounded player's vertical speed, so v0.60's leap - ground flag on,
            // gravity 1.0 - was a horizontal dash the way the player looked
            s.lsgOldGravity = F<float>(v, SF_EV_GRAVITY);
            F<float>(v, SF_EV_GRAVITY) = 0.03125f;
            s.lsgLowGravity = true;
            F<int>(v, EV_FLAGS) &= ~SF_FL_ONGROUND;
            *energy = 0;
            s.energy = 0;
            s.lsgFullTold = false;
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
            F<float>(v, SF_EV_GRAVITY) = 0.01f; // the launcher's trace: "gravity 0.01"
            SfLsgSetState(weapon, 2);
            SfLsgAttach(player, s, "flying");
            s.lsgAttRenew = now + 91.0f / 30.0f;
            Log("repulsor: Anti-Graviton: hovering (gravity 0.01), the strike when it ends or a right click");
        }
        else
        {
            // (v0.61: the leap's gravity back too, not only the hover's)
            if (s.lsgLowGravity)
                F<float>(v, SF_EV_GRAVITY) = s.lsgOldGravity;
            s.lsgLowGravity = false;
            s.phase = 0;
            s.energy = 0;
        }
    }
    else if (s.phase == 2)
    {
        if (!active)
        {
            if (s.lsgLowGravity)
                F<float>(v, SF_EV_GRAVITY) = s.lsgOldGravity; // (v0.61: the player's own gravity, not a bare 1.0)
            s.lsgLowGravity = false;
            s.phase = 0;
        }
        else if (now - s.phaseAt >= SfLsgHoverS() || (ground && now - s.phaseAt > 0.2f))
            SfLsgStrike(player, weapon, s, now); // the hover ended with the gun in hand: the strike goes off by itself
        else
        {
            // v0.62, the launcher's glide tick (FUN_00462590, phase 2, decompiled): EVERY frame the
            // velocity IS the current view's horizontal at the glide cap, with vz zeroed - a free
            // flight steered by looking (v0.61 kept the leap's leftover direction and only damped it,
            // so the hover went where the leap had pointed, not where the player steered)
            float p = *(float*)(v + EV_VANGLE) / RAD, y = *(float*)(v + EV_VANGLE + 4) / RAD;
            vel[0] = LSG_GLIDE_MAX * cosf(p) * cosf(y);
            vel[1] = LSG_GLIDE_MAX * cosf(p) * sinf(y);
            vel[2] = 0;
            if (now >= s.lsgAttRenew)
            {
                SfLsgAttach(player, s, "flying"); // (its 91 frames don't loop by themselves)
                s.lsgAttRenew = now + 91.0f / 30.0f;
            }
            if (now >= s.nextFly)
            {
                s.nextFly = now + 1.0f;
                SfLsgSprite(s.lsgEx, LSG_FX_FLY, Origin(player) - V3{ 0, 0, 34 }, 4, 30);
            }
        }
    }
    else if (s.phase == 3)
    {
        // v0.63, the launcher's landing step: its hull trace drops the last stretch at 400 u/s ("Fall Strike
        // moving 3600 u/s by hull trace (vz kept at -400)"), and that is what keeps the landing a normal one.
        // Slamming in at 3600 shook the client's camera hard (the user, 2026-12-01); the last 150 u are now
        // taken at 400.
        if (!ground && !s.lsgDiveSlow)
        {
            TraceResult tr;
            if (!Trace(Origin(player), Origin(player) - V3{ 0, 0, 150 }, player, 0, tr) && vel[2] < -400.0f)
            {
                float dive = -vel[2];
                vel[2] = -400.0f;
                s.lsgDiveSlow = true;
                Log("repulsor: Fall Strike moving %.0f u/s by hull trace (vz kept at -400, no hard landing)", dive);
            }
        }
        if (ground || now - s.phaseAt > 3.0f)
        {
            if (s.lsgLowGravity)
                F<float>(v, SF_EV_GRAVITY) = s.lsgOldGravity; // (v0.61: the player's own gravity, not a bare 1.0)
            s.lsgLowGravity = false;
            // v0.63, the launcher's own Fall Strike numbers (its trace: "Fall Strike landed: 1 hit(s) (damage
            // 6080 within 10.0 m, push within 6.0 m, slow 1.75 s)"). mp.dll's prop table ends at LeapExploRadius,
            // so no field carries this number: AModeExploDamageZombie x BModeRatio was 658, nine times weak (the
            // user, 2026-12-01: "the damage still isn't right"). Damage falls off to 10 m, the push only reaches
            // 6 m. v0.66: the 1.75 s slow is SfSlowPlayer's - the engine's own timed speed, applied to every
            // player the strike can see (the launcher's landing line, FUN_0045fdf0's slow branch).
            float strike = 6080.0f;
            float radius = 10.0f * SF_METER, push = 6.0f * SF_METER;
            V3 at = Origin(player) - V3{ 0, 0, 30 };
            int slowed = 0;
            int hits = SfLsgBlast(at, player, strike, radius, 0, 0, 0, 1.75f, 100.0f, &slowed);
            ForEntitiesNear(at, push, [&](void* e) {
                if (SfEnemy(e, player))
                    SfKnock(e, at, 900.0f, 300.0f);
            });
            if (active)
                Log("repulsor: Fall Strike landed: %d hit(s) (damage %.0f within %.0f u, push within %.0f u), "
                    "slow 1.75 s at 100 u/s on %d player(s)",
                    hits, strike, radius, push, slowed);
            SfSound(*(void**)(v + EV_CONTAINING_ENTITY), "weapons/leapstrikegun_change_fly_exp.wav");
            TraceResult tr;
            Trace(Origin(player), Origin(player) - V3{ 0, 0, 120 }, player, 1, tr);
            V3 floor = Vec(tr.vecEndPos) + V3{ 0, 0, 2 };
            SfFxSpawn(floor, s.lsgEx ? "models/ef_leapstrikegunex_landing.mdl" : "models/ef_leapstrikegun_landing.mdl",
                      nullptr, 1.1f);
            SfLsgSprite(s.lsgEx, LSG_FX_HIT, floor + V3{ 0, 0, 40 }, 14, 30);
            s.invulnUntil = now + 1.5f;
            s.phase = 0;
            void* lsg = active && weapon ? weapon : (SfLsgOwnedOk(s.lsgOwned, player) ? s.lsgOwned : nullptr);
            SfLsgSetState(lsg, 0);
            SfLsgAttachOff(s);
            // energy back for the enemies the leap and the strike hit: the reference's trace says
            // "+15 per enemy, cap 80 per leap" ("fall strike hit 1 enemy(ies) -> gauge +15 (cap 80
            // per leap)") - added INTO this gun's own field (v0.61), the launcher's gauge store
            if (energy)
            {
                int refund = (std::min)((int)SfProp(weapon, LSGP_MAX_SPECIAL, 80.0f), 15 * (s.leapHits + hits));
                *energy = (std::min)(100, *energy + refund);
            }
            if (active)
                Log("repulsor: energy from hits: %d enemy(ies) -> gauge %d (cap 80 per leap)",
                    s.leapHits + hits, energy ? *energy : 0);
        }
        else if (vel[2] > -1600.0f)
            vel[2] = -1600.0f;
    }
    if (ew && s.phase == 0 && *(int*)((unsigned char*)ew + WPN_LSG_STATE) != 0)
        SfLsgSetState(ew, 0);
    if (s.phase == 0 && s.lsgAtt)
        SfLsgAttachOff(s);
}

// ---------------------------------------------------------------- Giga Break
static bool SfBlackHoleMode()
{
    int mode = GameMode();
    return mode == 57 /* Super Soldier */ || (LauncherZombieMode(mode) && !CoopMode());
}

static bool SfWingmanMode()
{
    return LauncherZombieMode(GameMode());
}


// The user's video ("CSN:S Review Giga Break & Giga Break LE", training room against a zombie target, 2026-11-21):
// basic shots ~865 each (bullet + blast), and after a run of shots a bigger release (~1290); right click = melee swings
// (~96 each), the combo ends with a wide energy wave and the weapon changes (Overflow-Alpha, ~4 s); in Overflow the
// right click dashes into the target behind a hexagon shield (Overflow Crash, ~1920) and the left click hits one far
// target very hard (Overflow Burst, ~17000). The special ammunition gauge (bottom right) fills ~3.3%/s (30 s).
// Zombie numbers from the video; scenario x3.5 and the others x0.05 (the game's 2400 / 680 / 32 for a bullet).
// The rest is the game's own (mp.dll, 2026-11-21): SecondaryAttack 0x10ba0ff0 plays shootB1 (2) or, pressed again in
// time, shootB2 (3) and sets +0x64 = 2/3 with an end time +0x1dc; when it ends 0x10ba1570 sends shootB1's event (the
// wave) or, after shootB2, starts Overflow-Alpha (+0x1c0 = 1, +0x1cc its length). 0x10bab850 (every frame) marks the
// weapon charged (pev +0x120) when the special ammunition (+0x168, vfunc 0x2ec) reaches its prop value (+0x204 prop,
// +0x230) and, with both buttons down (player +0xec4 & 0x801), starts Overflow-Beta (+0x1c0 = 2) and spends it. In
// Overflow the right click sets +0x178 = 1 (Crash), 0x10baba70 then pulls the player down and on landing sets 3 and
// plays the end. What the server code doesn't have any more: the charging, every damage, the Crash's jump. The
// user (2026-11-21): in the video's first 7 s it's only shots and a reload.
// The game's numbers (BEAMGUN_prop, official numbers): ShootADamage 40 / 850 zombie / 3600 scenario; the special
// ammunition gains Clip2ChargeAmount (5) every Clip2ChargeTime (1 s) up to Clip2TotalAmount (100), full at
// Clip2ConsumeToFullCharge (100): 20 s; Overflow lengths (TempChargeDuration 2.5 s, FullChargeDuration 7 s) and
// state/crash transitions (0x10ba18c0) run natively via HookedBgPostFrame; Overflow-Beta activation uses
// FullChargeExplosion (6 m, 5 / 3000 / 3000, kb 1500 / 200 in zombie, 1 s god time); ShootB1 (0.2 s) uses 5.5 m,
// 20 / 3000 / 3000, kb 1800 / 190; ShootB2 (0.3 s) uses 10 m range, 4 m radius, 5 / 2000 / 2000; Overflow Crash
// launches at 250 horiz / 350 up, dives at -500 after 0.4 s, and lands with ChargeShootB (7 m, 40 / 18000 / 65000,
// kb 2000 / 190 in zombie, 1 s god time).
enum
{
    GBP_CLIP2_TOTAL = 0x118, GBP_CLIP2_TIME = 0x150, GBP_CLIP2_TIME_Z = 0x188, GBP_CLIP2_TIME_S = 0x1c0,
    GBP_CLIP2_AMOUNT = 0x1f8, GBP_GOD_TIME = 0x2d8, GBP_EXPLO_RADIUS = 0x310, GBP_EXPLO_DMG = 0x348,
    GBP_EXPLO_DMG_Z = 0x380, GBP_EXPLO_DMG_S = 0x3b8, GBP_KB_SIDE = 0x3f0, GBP_KB_SIDE_Z = 0x428, GBP_KB_SIDE_S = 0x460,
    GBP_KB_UP = 0x498, GBP_KB_UP_Z = 0x4d0, GBP_KB_UP_S = 0x508, GBP_SHOOT_DMG = 0x5b0, GBP_SHOOT_DMG_Z = 0x5e8,
    GBP_SHOOT_DMG_S = 0x620,
    GBP_SHOOTB1_RANGE = 0x0dc8, GBP_SHOOTB1_DMG = 0x0e00, GBP_SHOOTB1_DMG_Z = 0x0e38, GBP_SHOOTB1_DMG_S = 0x0e70,
    GBP_SHOOTB1_KB_SIDE = 0x0ea8, GBP_SHOOTB1_KB_SIDE_Z = 0x0ee0, GBP_SHOOTB1_KB_SIDE_S = 0x0f18,
    GBP_SHOOTB1_KB_UP = 0x0f50, GBP_SHOOTB1_KB_UP_Z = 0x0f88, GBP_SHOOTB1_KB_UP_S = 0x0fc0,
    GBP_SHOOTB2_RANGE = 0x10a0, GBP_SHOOTB2_RADIUS = 0x10d8, GBP_SHOOTB2_DMG = 0x1110, GBP_SHOOTB2_DMG_Z = 0x1148,
    GBP_SHOOTB2_DMG_S = 0x1180, GBP_SHOOTB2_PULL = 0x12d0,
    GBP_BURST_DIST = 0x1340, GBP_BURST_RADIUS = 0x1378, GBP_BURST_DMG = 0x13b0, GBP_BURST_DMG_Z = 0x13e8,
    GBP_BURST_DMG_S = 0x1420, GBP_BURST_WIDTH = 0x16c0,
    GBP_CRASH_MOVE_VEL = 0x1730, GBP_CRASH_JUMP_VEL = 0x1768, GBP_CRASH_GOD_TIME = 0x17a0,
    GBP_CRASH_RADIUS = 0x18b8, GBP_CRASH_DMG = 0x18f0, GBP_CRASH_DMG_Z = 0x1928, GBP_CRASH_DMG_S = 0x1960,
    GBP_CRASH_KB_SIDE = 0x1998, GBP_CRASH_KB_SIDE_Z = 0x19d0, GBP_CRASH_KB_SIDE_S = 0x1a08,
    GBP_CRASH_KB_UP = 0x1a40, GBP_CRASH_KB_UP_Z = 0x1a78, GBP_CRASH_KB_UP_S = 0x1ab0
};
static const int GB_RELEASE_EVERY = 2, WPN_GB_ACTION = 0x64, WPN_GB_SPECIAL = 0x168, WPN_GB_CRASH = 0x178,
                 WPN_PROP = 0x204, PROP_GB_SPECIAL_MAX = 0x230, PL_RAW_BUTTON = 0xec4;
static const DWORD MP_PROP_GET = 0x106444d0; // float thiscall(prop value, 0)
typedef float(__fastcall* PropGetFn)(void* value, void* edx, int index);

// The Giga Break's effects are client.dll's own: its event handler (0x2564420, event_args +0x30 fparam1, +0x40 bparam1,
// +0x44 bparam2 = which effect) plays them with the game's sprites, models and sounds: 0 the basic shot (beamgun-1,
// the client's bullets; bparam1 1 = the hexagon hit ef_beamgun_shootA_hit.spr + beamgun-1_exp1 at fparam1 units along
// the aim, 4 = the charged hit), 1 shootB1's wave, 2 shootB2's black hole (ef_beamgun_shootB2_exp/landx, exp2 sprite,
// beamgun-2, at fparam1), 3 the Overflow Burst (charge_shootA + chargeshootAhit sprites, beamgun-4/-4_exp, at fparam1),
// 4 the Crash's jump (1) and landing (3: ef_beamgun_jump_land.mdl + beamgun_jump_end.wav), 5 the Wingman's shots
// (targets' entity indexes in iparam1, iparam2, fparam1, fparam2; beamgun-5), 6 Overflow-Beta's aura, 7 the Overflow
// Shield (ef_beamgun_skill). The server sends them with PLAYBACK_EVENT_FULL ([0x121d3c5c], the weapon's event index
// +0x218); mp.dll only sends 1, 4(b1=1) and 6, so botassist sends 0, 2, 3, 4(b1=3 on land), 5 and 7. The user
// (2026-11-21): "every two shots or so it blows up on the target with a hexagonal sprite opening".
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
    // flags 0: send to everybody INCLUDING the shooter. The game's own calls pass 1 because client.dll predicts
    // those effects itself (FEV_NOTHOST skips the host, who already played it); botassist's effects are not
    // predicted, so 1 leaves the player's own screen empty (measured 2026-12-02: "semua fx hilang").
    fn(0, player, ev, 0.0f, zero, zero, f1, f2, i1, i2, b1, which);
}

static float SfGbSpecialMax(void* weapon)
{
    unsigned char* prop = *(unsigned char**)((unsigned char*)weapon + WPN_PROP);
    // its values (mVal, a vector at +0x1c/+0x20) come only from the server's WeaponProp metadata; empty, the game's
    // getter prints "IWeaponProp::Get Size of mVal : 0" and returns nothing usable: 100 then (the gauge's percent)
    unsigned char* value = prop ? prop + PROP_GB_SPECIAL_MAX : nullptr;
    if (!SfPropUsable(value))
        return 100.0f;
    return ((PropGetFn)(MP_PROP_GET + g_mpDelta))(value, nullptr, 0);
}

static float SfGb(float zombie, float pvp)
{
    return ByMode(pvp, zombie, zombie * 3.5f);
}

static void SfApplyDamage(void* victimPriv, void** vt, unsigned char* apev, float dmg, int bits)
{
    SfDmgInfo info;
    SfFillDmgInfo(info);
    __try
    {
        ((SfTakeDamageFn)vt[SF_VT_TAKEDAMAGE])(victimPriv, nullptr, apev, apev, dmg, bits, &info);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

// Overflow Burst (ChargeShootA, anim 9/10): piercing laser up to ChargeShootADistance (100 m) with width
// ChargeShootABeamWidth (40 u) plus ChargeShootARadius (6 m) impact blast, using official BEAMGUN_prop values
static void SfBgOverflowBurst(void* player, void* weapon)
{
    V3 eye = Eye(player), aim = SfAim(player);
    float maxDist = SfProp(weapon, GBP_BURST_DIST, 100.0f) * SF_METER;
    float radius = SfProp(weapon, GBP_BURST_RADIUS, 6.0f) * SF_METER;
    float width = SfProp(weapon, GBP_BURST_WIDTH, 40.0f);
    float dmg = SfPropMode(weapon, GBP_BURST_DMG, GBP_BURST_DMG_Z, GBP_BURST_DMG_S, 40.0f, 16800.0f, 78500.0f);
    TraceResult tr;
    Trace(eye, eye + aim * maxDist, player, 1 /* world only: laser pierces enemies */, tr);
    float dist = tr.flFraction * maxDist;
    V3 at = eye + aim * (std::max)(0.0f, dist - 12.0f);
    SfGbEvent(player, weapon, GBEV_BURST, dist, 0, 0, 0, 0);
    std::vector<void*> victims;
    V3 mid = eye + aim * (dist * 0.5f);
    float searchR = dist * 0.5f + (std::max)(radius, width + 48.0f);
    ForEntitiesNear(mid, searchR, [&](void* e) {
        if (e == player)
            return;
        unsigned char* v = nullptr;
        void** vt = nullptr;
        if (!SfCanTake(e, &v, &vt))
            return;
        V3 lo = Vec((float*)(v + EV_ABSMIN)), hi = Vec((float*)(v + EV_ABSMAX));
        V3 c = (lo + hi) * 0.5f;
        float entR = (std::min)(48.0f, Len2D(hi - lo) * 0.5f);
        bool inBeam = false;
        V3 to = c - eye;
        float proj = to.x * aim.x + to.y * aim.y + to.z * aim.z;
        if (proj >= 0.0f && proj <= dist)
        {
            V3 closest = eye + aim * proj;
            if (Len(c - closest) <= width + entR)
            {
                TraceResult los;
                if (Trace(eye, c, player, 1, los))
                    inBeam = true;
            }
        }
        bool inBlast = false;
        if (!inBeam && Len(c - at) <= radius)
        {
            TraceResult los;
            if (Trace(at, c, player, 1, los))
                inBlast = true;
        }
        if (inBeam || inBlast)
            victims.push_back(e);
    });
    unsigned char* apev = Vars(player);
    for (void* e : victims)
    {
        unsigned char* v = nullptr;
        void** vt = nullptr;
        if (!SfCanTake(e, &v, &vt))
            continue;
        SfApplyDamage(PrivateOf(e), vt, apev, dmg, 2);
        if (SfEnemy(e, player))
            SfKnock(e, at, 500.0f, 200.0f);
    }
}

// gun_fixes.inl, after the game's PrimaryAttack: normalShot = a round taken, burst = an Overflow Burst played (9/10)
static void SfBgPrimary(void* player, void* weapon, bool normalShot, int anim, bool burst)
{
    int i = SfIndex(player);
    if (!i)
        return;
    SfPlayer& s = g_sf[i];
    float now = Now();
    float hit[3];
    if (normalShot)
    {
        if (!GunBullet(weapon, 0.008f,
                       (int)SfPropMode(weapon, GBP_SHOOT_DMG, GBP_SHOOT_DMG_Z, GBP_SHOOT_DMG_S, 40.0f, 850.0f, 3600.0f), 2,
                       BULLET_762, hit))
            return;
        float dist = Len(Vec(hit) - Eye(player));
        s.shotRun = now - s.lastShot < 1.0f ? s.shotRun + 1 : 1;
        s.lastShot = now;
        // consecutive basic attacks release energy: every second shot in a row the hexagon blows up on the target
        bool release = s.shotRun % GB_RELEASE_EVERY == 0;
        SfGbEvent(player, weapon, GBEV_SHOT, dist, 0, 0, 0, release ? 1 : 0);
        unsigned char* pv = Vars(player);
        float take = F<float>(pv, EV_TAKEDAMAGE);
        F<float>(pv, EV_TAKEDAMAGE) = 0; // (the game's own explosion sprite comes with the event: no TE_EXPLOSION)
        ((RadiusDamageFn)(MP_RADIUS_DAMAGE + g_mpDelta))(hit[0], hit[1], hit[2], pv, pv, SfGb(185, 10), 70.0f, 0,
                                                         0x1000000);
        F<float>(pv, EV_TAKEDAMAGE) = take;
        if (release)
        {
            ForEntitiesNear(Vec(hit), 140.0f, [&](void* e) {
                if (SfEnemy(e, player))
                    SfKnock(e, Vec(hit), 250.0f, 120.0f);
            });
            F<float>(pv, EV_TAKEDAMAGE) = 0;
            ((RadiusDamageFn)(MP_RADIUS_DAMAGE + g_mpDelta))(hit[0], hit[1], hit[2], pv, pv, SfGb(425, 25), 140.0f, 0,
                                                             0x1000000);
            F<float>(pv, EV_TAKEDAMAGE) = take;
        }
    }
    else if (burst)
        SfBgOverflowBurst(player, weapon);
    (void)anim;
}

// ShootB1 (anim 2, fires at 0.2 s when weapon+0x64 finishes 2 -> 0): forward energy sweep up to 5.5 m
static void SfBgShootB1(void* player, void* weapon)
{
    V3 eye = Eye(player), aim = SfAim(player);
    float range = SfProp(weapon, GBP_SHOOTB1_RANGE, 5.5f) * SF_METER;
    float dmg = SfPropMode(weapon, GBP_SHOOTB1_DMG, GBP_SHOOTB1_DMG_Z, GBP_SHOOTB1_DMG_S, 20.0f, 3000.0f, 3000.0f);
    float side = SfPropMode(weapon, GBP_SHOOTB1_KB_SIDE, GBP_SHOOTB1_KB_SIDE_Z, GBP_SHOOTB1_KB_SIDE_S,
                            -9999.0f, 1800.0f, -9999.0f);
    float up = SfPropMode(weapon, GBP_SHOOTB1_KB_UP, GBP_SHOOTB1_KB_UP_Z, GBP_SHOOTB1_KB_UP_S,
                          -9999.0f, 190.0f, -9999.0f);
    std::vector<void*> victims;
    ForEntitiesNear(eye, range, [&](void* e) {
        if (!SfEnemy(e, player) || !PrivateOf(e))
            return;
        V3 c = Center(e);
        V3 to = c - eye;
        float dist = Len(to);
        if (dist > range)
            return;
        if (dist > 1.0f)
        {
            float dot = (to.x * aim.x + to.y * aim.y + to.z * aim.z) / dist;
            if (dist > 32.0f ? dot < 0.35f : dot < 0.0f)
                return;
        }
        TraceResult tr;
        Trace(eye, c, player, 1, tr);
        if (tr.flFraction < 1.0f)
            return;
        victims.push_back(e);
    });
    for (void* e : victims)
    {
        if (!SfLive(e) || !PrivateOf(e))
            continue;
        SfHurt(e, player, dmg, 2);
        if (side > 0)
            SfKnock(e, Origin(player), side, up > 0 ? up : 0);
    }
}

// ShootB2 (anim 3, fires at 0.3 s when weapon+0x64 finishes 3 -> 0): blast + black hole up to 10 m
static void SfBgShootB2(void* player, void* weapon)
{
    V3 eye = Eye(player), aim = SfAim(player);
    float range = SfProp(weapon, GBP_SHOOTB2_RANGE, 10.0f) * SF_METER;
    float radius = SfProp(weapon, GBP_SHOOTB2_RADIUS, 4.0f) * SF_METER;
    float dmg = SfPropMode(weapon, GBP_SHOOTB2_DMG, GBP_SHOOTB2_DMG_Z, GBP_SHOOTB2_DMG_S, 5.0f, 2000.0f, 2000.0f);
    TraceResult tr;
    Trace(eye, eye + aim * range, player, 0, tr);
    float dist = (std::max)(0.0f, tr.flFraction * range - 16.0f);
    V3 at = eye + aim * dist;
    SfGbEvent(player, weapon, GBEV_BLACKHOLE, dist, 0, 0, 0, 0);
    SfBgBlast(at, player, dmg, radius, 0, 0, aim, true);
    if (SfBlackHoleMode())
        g_sfPulls.push_back({ at, player, Now() + 0.40f, radius }); // the launcher: 0.40 s hold (trace 2026-12-02)
}

// Overflow-Beta activation blast (when 0x10bab850 transitions weapon+0x1c0 from 0 -> 2)
static void SfBgOverflowBeta(void* player, void* weapon)
{
    int i = SfIndex(player);
    if (!i)
        return;
    SfPlayer& s = g_sf[i];
    float side = SfPropMode(weapon, GBP_KB_SIDE, GBP_KB_SIDE_Z, GBP_KB_SIDE_S, -9999.0f, 1500.0f, -9999.0f);
    float up = SfPropMode(weapon, GBP_KB_UP, GBP_KB_UP_Z, GBP_KB_UP_S, -9999.0f, 200.0f, -9999.0f);
    SfBgBlast(Origin(player), player,
              SfPropMode(weapon, GBP_EXPLO_DMG, GBP_EXPLO_DMG_Z, GBP_EXPLO_DMG_S, 5.0f, 3000.0f, 3000.0f),
              SfProp(weapon, GBP_EXPLO_RADIUS, 6.0f) * SF_METER, side > 0 ? side : 0, up > 0 ? up : 0,
              V3{ 0, 0, 0 }, false);
    s.invulnUntil = (std::max)(s.invulnUntil, Now() + SfProp(weapon, GBP_GOD_TIME, 1.0f));
    s.betaTold = false;
}

// Overflow Crash landing (when 0x10baba70 transitions weapon+0x178 to 3)
static void SfBgCrashLand(void* player, void* weapon)
{
    int i = SfIndex(player);
    if (!i)
        return;
    SfPlayer& s = g_sf[i];
    s.crashing = false;
    s.crashWeapon = nullptr;
    SfGbEvent(player, weapon, GBEV_CRASH, 0, 0, 0, 0, 3);
    float side = SfPropMode(weapon, GBP_CRASH_KB_SIDE, GBP_CRASH_KB_SIDE_Z, GBP_CRASH_KB_SIDE_S,
                            -9999.0f, 2000.0f, -9999.0f);
    float up = SfPropMode(weapon, GBP_CRASH_KB_UP, GBP_CRASH_KB_UP_Z, GBP_CRASH_KB_UP_S,
                          -9999.0f, 190.0f, -9999.0f);
    SfBgBlast(Origin(player), player,
              SfPropMode(weapon, GBP_CRASH_DMG, GBP_CRASH_DMG_Z, GBP_CRASH_DMG_S, 40.0f, 18000.0f, 65000.0f),
              SfProp(weapon, GBP_CRASH_RADIUS, 7.0f) * SF_METER, side > 0 ? side : 0, up > 0 ? up : 0,
              V3{ 0, 0, 0 }, false);
    s.invulnUntil = Now() + SfProp(weapon, GBP_CRASH_GOD_TIME, 1.0f);
}

static void SfBgCrashAbort(void* player, SfPlayer& s)
{
    if (!s.crashing)
        return;
    if (s.crashWeapon && Readable((unsigned char*)s.crashWeapon + WPN_EVENT, 2))
    {
        SfGbEvent(player, s.crashWeapon, GBEV_CRASH, 0, 0, 0, 0, 0);
        if (Readable((unsigned char*)s.crashWeapon + WPN_GB_CRASH, 4))
            *(int*)((unsigned char*)s.crashWeapon + WPN_GB_CRASH) = 0;
    }
    s.crashing = false;
    s.crashWeapon = nullptr;
}

static void SfBgBeforePostFrame(void* weapon, int& preAction)
{
    unsigned char* w = (unsigned char*)weapon;
    unsigned char* playerPriv = Readable(w + WPN_PLAYER, 4) ? *(unsigned char**)(w + WPN_PLAYER) : nullptr;
    unsigned char* pev = WeaponOwnerPev(weapon);
    void* player = pev ? *(void**)(pev + EV_CONTAINING_ENTITY) : nullptr;
    if (playerPriv && pev && player && g_bgTick && Readable(playerPriv + PL_RAW_BUTTON, 4))
    {
        *(int*)(playerPriv + PL_RAW_BUTTON) = *(int*)(pev + SF_EV_BUTTON);
        int preState = *(int*)(w + WPN_STATE_GB);
        int preCrash = *(int*)(w + WPN_GB_CRASH);
        g_bgTick(weapon, nullptr);
        int postState = *(int*)(w + WPN_STATE_GB);
        int postCrash = *(int*)(w + WPN_GB_CRASH);
        if (preState == 0 && postState == 2)
            SfBgOverflowBeta(player, weapon);
        if (preCrash != 3 && postCrash == 3)
            SfBgCrashLand(player, weapon);
    }
    preAction = Readable(w + WPN_GB_ACTION, 4) ? *(int*)(w + WPN_GB_ACTION) : 0;
}

static void SfBgAfterPostFrame(void* weapon, int preAction)
{
    unsigned char* w = (unsigned char*)weapon;
    unsigned char* pev = WeaponOwnerPev(weapon);
    void* player = pev ? *(void**)(pev + EV_CONTAINING_ENTITY) : nullptr;
    if (!player || !Readable(w + WPN_GB_ACTION, 4))
        return;
    int postAction = *(int*)(w + WPN_GB_ACTION);
    if (preAction == 2 && postAction == 0)
        SfBgShootB1(player, weapon);
    else if (preAction == 3 && postAction == 0)
        SfBgShootB2(player, weapon);
}

// gun_fixes.inl, after the game's SecondaryAttack when it did something
static void SfBgSecondary(void* player, void* weapon, int anim)
{
    int i = SfIndex(player);
    if (!i)
        return;
    SfPlayer& s = g_sf[i];
    if (anim == 0xb)
    {
        // Overflow Crash: the launcher's own launch (CSOLatam FUN_0045b0f0, decompiled 2026-12-02). Its direction
        // is the MOVEMENT KEYS, not the crosshair: IN_FORWARD/IN_BACK (0x8/0x10) and IN_MOVELEFT/IN_MOVERIGHT
        // (0x200/0x400) turned by the view's yaw; with no movement key it is "leap straight up (no movement key
        // held: slam in place)", the launcher's own log line. The speed is ChargeShootBMoveVelocity and the rise
        // ChargeShootBJumpVelocity; when it already moves faster than 30 u/s the launcher adds that speed to the
        // move speed, up to twice it. (botassist used to launch along the aim, which is why the jump read "too
        // far forward, speed not like the reference" - the user, 2026-12-02.)
        unsigned char* pv = Vars(player);
        int btn = F<int>(pv, SF_EV_BUTTON);
        int fwd = ((btn >> 3) & 1) - ((btn >> 4) & 1);    // IN_FORWARD - IN_BACK
        int side = ((btn >> 10) & 1) - ((btn >> 9) & 1);  // IN_MOVERIGHT - IN_MOVELEFT
        float* vel = (float*)(pv + EV_VELOCITY);
        float moveVel = SfProp(weapon, GBP_CRASH_MOVE_VEL, 250.0f);
        float jumpVel = SfProp(weapon, GBP_CRASH_JUMP_VEL, 350.0f);
        if (!fwd && !side)
        {
            vel[0] = 0;
            vel[1] = 0;
            vel[2] = jumpVel;
        }
        else
        {
            float yaw = F<float>(pv, EV_VANGLE + 4) / RAD;
            float cy = cosf(yaw), sy = sinf(yaw);
            float dx = cy * (float)fwd + sy * (float)side;
            float dy = sy * (float)fwd - cy * (float)side;
            float l = sqrtf(dx * dx + dy * dy);
            dx = l > 0.01f ? dx / l : 0.0f;
            dy = l > 0.01f ? dy / l : 0.0f;
            float had = sqrtf(vel[0] * vel[0] + vel[1] * vel[1]);
            float speed = moveVel;
            if (moveVel > 0.0f && had >= 30.0f) // the launcher's DAT_00828364 = 30.0
                speed = moveVel + (had < moveVel ? had : moveVel);
            vel[0] = dx * speed;
            vel[1] = dy * speed;
            vel[2] = jumpVel;
        }
        s.crashing = true;
        s.crashWeapon = weapon;
        s.invulnUntil = (std::max)(s.invulnUntil, Now() + 3.0f);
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
    std::string map = String(*(int*)((DWORD)*g_pGlobals + GV_MAPNAME));
    if (!want || g_drumsMap.empty() || map != g_drumsMap)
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
        F<int>(v, SF_EV_MOVETYPE) = SF_MOVETYPE_NOCLIP;
        F<int>(v, EV_SOLID_OFS) = 0;
        s.drone = priv;
        s.droneEdict = edict;
    }
    // beside the head (the side the client shoots from alternates; the drone stays on the right)
    unsigned char* v = Vars(s.droneEdict);
    float yaw = F<float>(Vars(player), EV_VANGLE + 4) / RAD;
    V3 right = { sinf(yaw), -cosf(yaw), 0 };
    V3 want3 = Eye(player) + right * 28.0f + V3{ 0, 0, 14 };
    V3 cur = Origin(s.droneEdict);
    V3 d = want3 - cur;
    float* vel = (float*)(v + EV_VELOCITY);
    if (Len(d) > 300.0f) // left behind (teleport, respawn): straight there
    {
        float* o = (float*)(v + EV_ORIGIN);
        o[0] = want3.x, o[1] = want3.y, o[2] = want3.z;
        vel[0] = vel[1] = vel[2] = 0;
    }
    else
    {
        vel[0] = d.x * 12.0f;
        vel[1] = d.y * 12.0f;
        vel[2] = d.z * 12.0f;
    }
    float* ang = (float*)(v + EV_ANGLES);
    ang[0] = 0;
    ang[1] = F<float>(Vars(player), EV_VANGLE + 4);
    ang[2] = 0;
}

static void SfBgFrame(void* player, SfPlayer& s, void* weapon, bool active, int pressed, float now, float dt)
{
    if (!active)
    {
        SfBgCrashAbort(player, s);
        return;
    }
    unsigned char* w = (unsigned char*)weapon;
    int state = *(int*)(w + WPN_STATE_GB);
    s.heldSecs += dt;
    // the special ammunition charges (its full value is the weapon's prop); full, the game shows it charged and both
    // buttons start Overflow-Beta (handled natively by 0x10ba18c0 in HookedBgPostFrame)
    if (state == 0)
    {
        float full = SfGbSpecialMax(weapon);
        int* special = (int*)(w + WPN_GB_SPECIAL);
        if (full > 0 && *special < (int)full)
        {
            float every = SfPropMode(weapon, GBP_CLIP2_TIME, GBP_CLIP2_TIME_Z, GBP_CLIP2_TIME_S, 1.0f, 1.0f, 1.0f);
            s.beta += dt * SfProp(weapon, GBP_CLIP2_AMOUNT, 5.0f) / (std::max)(0.05f, every);
            int add = (int)s.beta;
            if (add > 0)
            {
                s.beta -= add;
                *special = (std::min)((int)full, *special + add);
                if (*special >= (int)full && !s.betaTold)
                {
                    s.betaTold = true;
                    SfSay(player, "Giga Break: special ammunition charged - both mouse buttons: Overflow-Beta");
                }
            }
        }
        else if (full > 0 && *special < (int)full / 2)
            s.betaTold = false;
    }
    if (SfWingmanMode() && now >= s.nextWingman)
    {
        s.nextWingman = now + 0.8f;
        V3 eye = Eye(player);
        std::vector<std::pair<float, void*>> targets;
        ForEntitiesNear(eye, 900.0f, [&](void* e) {
            if (!SfEnemy(e, player))
                return;
            TraceResult tr;
            if (Trace(eye, Center(e), player, 1, tr))
                targets.push_back({ Len(Center(e) - eye), e });
        });
        std::sort(targets.begin(), targets.end());
        int idx[2] = { 0, 0 };
        for (size_t k = 0; k < targets.size() && k < 2; k++)
            idx[k] = g_IndexOfEdict ? g_IndexOfEdict(targets[k].second) : 0;
        if (idx[0])
            SfGbEvent(player, weapon, GBEV_WINGMAN, 0, 0, idx[0], idx[1], 0); // the Wingman's own shots
        for (size_t k = 0; k < targets.size() && k < 2; k++)
        {
            V3 c = Center(targets[k].second);
            float at[3] = { c.x, c.y, c.z };
            unsigned char* pv = Vars(player);
            float take = F<float>(pv, EV_TAKEDAMAGE);
            F<float>(pv, EV_TAKEDAMAGE) = 0;
            ((RadiusDamageFn)(MP_RADIUS_DAMAGE + g_mpDelta))(at[0], at[1], at[2], pv, pv, ByMode(15, 150, 300), 40.0f, 0, 2);
            F<float>(pv, EV_TAKEDAMAGE) = take;
        }
    }
    if (SfWingmanMode() && !s.shieldReady && now >= s.shieldBack &&
        s.heldSecs >= (CoopMode() ? 60.0f : 80.0f) && s.hits >= 20)
    {
        s.shieldReady = true;
        SfSay(player, "Giga Break: Overflow Shield ready");
    }
}

// ---------------------------------------------------------------- IGNITE-10
static void SfIgniteExplode(V3 at, void* owner, bool impact)
{
    if (!owner || *(int*)owner != 0)
        return;
    if (impact)
        SfArea(at, owner, ByMode(60, 750, 750), 95.0f, 1250.0f, 200.0f, 12);
    else
        SfArea(at + V3{ 0, 0, 12 }, owner, ByMode(120, 1500, 1500), 170.0f, 300.0f, 150.0f, 30);
}

// grenade_fixes.inl: the bomb the game just threw (as an HE grenade)
static void SfIgniteThrown(void* grenade, void* ownerPev)
{
    unsigned char* g = (unsigned char*)grenade;
    unsigned char* pev = g && Readable(g + 8, 4) ? *(unsigned char**)(g + 8) : nullptr;
    if (!pev || strcmp(String(*(int*)pev), "grenade"))
        return;
    void* edict = *(void**)(pev + EV_CONTAINING_ENTITY);
    std::string map = String(*(int*)((DWORD)*g_pGlobals + GV_MAPNAME));
    if (!g_drumsMap.empty() && map == g_drumsMap)
        (*(SfSetModelFn*)(MP_SET_MODEL + g_mpDelta))(edict, "models/w_ignitebomb.mdl");
    *(float*)(pev + SF_EV_DMGTIME) = Now() + 60.0f; // its own fuse never runs out: it's a mine
    void* owner = ownerPev ? *(void**)((unsigned char*)ownerPev + EV_CONTAINING_ENTITY) : nullptr;
    g_sfMines.push_back({ edict, grenade, owner, Now(), Now() + 20.0f, false, g_nav.level });
}

static void SfMinesFrame(float now)
{
    for (size_t i = 0; i < g_sfMines.size();)
    {
        SfMine m = g_sfMines[i];
        bool gone = m.level != g_nav.level || *(int*)m.edict != 0 || PrivateOf(m.edict) != m.priv;
        if (!gone)
        {
            unsigned char* v = Vars(m.edict);
            F<float>(v, SF_EV_DMGTIME) = now + 60.0f;
            V3 at = Origin(m.edict);
            float* vel = (float*)(v + EV_VELOCITY);
            if (!m.armed && ((F<int>(v, EV_FLAGS) & SF_FL_ONGROUND) || Len(Vec(vel)) < 20.0f) && now - m.since > 0.3f)
                g_sfMines[i].armed = m.armed = true;
            float reach = m.armed ? 110.0f : 60.0f;
            bool boom = now >= m.until || !m.owner || *(int*)m.owner != 0;
            if (!boom)
                ForEntitiesNear(at, reach, [&](void* e) {
                    if (!boom && SfEnemy(e, m.owner))
                        boom = true;
                });
            if (boom)
            {
                if (m.owner && *(int*)m.owner == 0)
                    SfIgniteExplode(at, m.owner, false);
                F<int>(v, EV_FLAGS) |= SF_FL_KILLME;
                gone = true;
            }
        }
        if (gone)
            g_sfMines.erase(g_sfMines.begin() + i);
        else
            i++;
    }
}

static void SfIgniteFrame(void* player, SfPlayer& s, void* weapon, bool active, int pressed, float now)
{
    unsigned char* w = (unsigned char*)weapon;
    if (s.blastWeapon && now >= s.blastAt)
    {
        void* bw = s.blastWeapon;
        s.blastWeapon = nullptr;
        SfIgniteExplode(Eye(player) + SfAim(player) * 75.0f, player, true);
        unsigned char* p = (unsigned char*)PrivateOf(player);
        if (p && ItemHandle(p + PLAYER_ACTIVE_ITEM) == bw) // (the same +0x1018 handle, not m_pLastItem +0x1024)
        {
            int* ammo = (int*)(p + PL_AMMO + *(int*)((unsigned char*)bw + WPN_AMMO_TYPE) * 4);
            if (*ammo > 0)
                (*ammo)--;
            if (*ammo <= 0)
                ((void(__fastcall*)(void*, void*))(*(void***)bw)[WPN_VT_RETIRE])(bw, nullptr);
        }
        return;
    }
    if (!active || !(pressed & SF_IN_ATTACK2) || *(int*)(w + WPN_GREN_TYPE) != GREN_IGNITE || s.blastWeapon)
        return;
    unsigned char* p = (unsigned char*)PrivateOf(player);
    int ammo = p ? *(int*)(p + PL_AMMO + *(int*)(w + WPN_AMMO_TYPE) * 4) : 0;
    if (ammo <= 0 || *(float*)(w + WPN_START_THROW) != 0.0f || *(float*)(w + WPN_NEXT_PRIMARY) > 0.0f)
        return; // no bomb, or the pin is being pulled
    if (g_sendWeaponAnim)
        g_sendWeaponAnim(weapon, nullptr, 4 /* bmode */, 0);
    *(float*)(w + WPN_NEXT_PRIMARY) = 1.0f;
    *(float*)(w + WPN_NEXT_SECONDARY) = 1.0f;
    *(float*)(w + WPN_IDLE) = 1.0f;
    s.blastWeapon = weapon;
    s.blastAt = now + 0.3f;
}

// ---------------------------------------------------------------- Arcana (CBurstDischarge*)
static void SfBdPrecache(PrecacheFn model, PrecacheFn sound)
{
    static const char* kMdls[] = {
        "models/ef_burstdischarge02.mdl",
        "models/ef_burstdischarge6_02.mdl",
        "models/ef_burstdischargeadv02.mdl",
        "sprites/ef_burstdischarge_laser.spr",
        "sprites/ef_burstdischarge6_laser.spr",
        "sprites/ef_burstdischargeadv_laser.spr",
    };
    static const char* kSnds[] = {
        "weapons/burstdischarge-1.wav",
        "weapons/burstdischarge-2.wav",
    };
    for (const char* m : kMdls)
        if (GameFileExists(m))
            model(m);
    for (const char* s : kSnds)
    {
        char full[128];
        snprintf(full, sizeof(full), "sound/%s", s);
        if (GameFileExists(full))
            sound(s);
    }
}

static void SfBdPrimary(void* weapon, float spread)
{
    unsigned char* player = *(unsigned char**)((unsigned char*)weapon + WPN_PLAYER);
    if (!player || !Readable(player + 8, 4))
        return;
    unsigned char* pev = *(unsigned char**)(player + 8);
    void* edict = pev ? *(void**)(pev + EV_CONTAINING_ENTITY) : nullptr;
    if (!edict)
        return;
    float dmg = SfPropMode(weapon, 0x118, 0x150, 0x188, 24.0f, 1014.0f, 3129.0f);
    float range = SfProp(weapon, 0x038, 15.1f) * SF_METER;
    float halfCos = cosf(SfProp(weapon, 0x0a8, 90.0f) * 0.5f / RAD);
    int maxTargets = (int)SfProp(weapon, 0x0e0, 3.0f);
    if (maxTargets < 1)
        maxTargets = 1;

    BdBullet(weapon, spread, (int)dmg);

    V3 eye = Eye(edict), aim = SfAim(edict);
    TraceResult directTr;
    void* directHit = nullptr;
    if (!Trace(eye, eye + aim * BD_DISTANCE, edict, 0, directTr) && SfEnemy(directTr.pHit, edict))
        directHit = directTr.pHit;

    std::vector<std::pair<float, void*>> targets;
    ForEntitiesNear(eye, range, [&](void* e) {
        if (e == directHit || !SfEnemy(e, edict))
            return;
        V3 c = Center(e);
        V3 d = c - eye;
        float dist = Len(d);
        if (dist < 1.0f || dist > range)
            return;
        float dot = (d.x * aim.x + d.y * aim.y + d.z * aim.z) / dist;
        if (dot < halfCos)
            return;
        TraceResult tr;
        if (!Trace(eye, c, edict, 1, tr) && tr.pHit != e)
            return;
        targets.push_back({ dist, e });
    });
    std::sort(targets.begin(), targets.end());
    int extra = maxTargets - (directHit ? 1 : 0);
    unsigned char* apev = Vars(edict);
    for (int k = 0; k < extra && k < (int)targets.size(); k++)
    {
        void* t = targets[k].second;
        unsigned char* tv = nullptr;
        void** tvt = nullptr;
        if (!SfCanTake(t, &tv, &tvt))
            continue;
        SfDmgInfo info;
        SfFillDmgInfo(info);
        ((SfTakeDamageFn)tvt[SF_VT_TAKEDAMAGE])(PrivateOf(t), nullptr, apev, apev, dmg, 2, &info);
        Beam(eye + aim * 18.0f, Center(t), 100, 180, 255, 2);
    }
}

static void SfBdFireB(void* weapon)
{
    unsigned char* pev = WeaponOwnerPev(weapon);
    void* edict = pev ? *(void**)(pev + EV_CONTAINING_ENTITY) : nullptr;
    if (!edict)
        return;
    const char* cls = ClassName(*(void**)(*(unsigned char**)((unsigned char*)weapon + 8) + EV_CONTAINING_ENTITY));
    const char* fxModel = "models/ef_burstdischarge02.mdl";
    if (cls && strstr(cls, "6"))
        fxModel = "models/ef_burstdischarge6_02.mdl";
    else if (cls && strstr(cls, "adv"))
        fxModel = "models/ef_burstdischargeadv02.mdl";

    float dmg = SfPropMode(weapon, 0x700, 0x738, 0x770, 31.0f, 10140.0f, 29140.0f);
    float radius = SfProp(weapon, 0x508, 4.0f) * SF_METER;
    float speed = SfProp(weapon, 0x7a8, 1600.0f);
    float life = SfProp(weapon, 0x7e0, 2.0f);
    float kbXY = SfPropMode(weapon, 0x540, 0x578, 0x5b0, 0.0f, 1200.0f, 500.0f);
    float kbZ = SfPropMode(weapon, 0x5e8, 0x620, 0x658, 0.0f, 200.0f, 100.0f);
    V3 aim = SfAim(edict);
    V3 start = Eye(edict) + aim * 24.0f;
    g_sfBdMissiles.push_back({ start, aim * speed, edict, Now() + life, dmg, radius, kbXY, kbZ, fxModel, g_nav.level });
    Beam(start, start + aim * 140.0f, 120, 200, 255, 2);
}

static void SfBdFrame(void* player, SfPlayer& s, void* weapon, const char* cls, float now, float dt)
{
    if (!weapon || strncmp(cls, "weapon_burstdischarge", 21))
        return;
    unsigned char* w = (unsigned char*)weapon;
    int* state = (int*)(w + 0x1c0);
    int* clip2 = (int*)(w + 0x168);
    float transEnd = *(float*)(w + 0x21c);

    if (s.bdWeapon != weapon)
    {
        s.bdWeapon = weapon;
        s.bdCharge = 0.0f;
        s.bdPrevClip2 = *clip2;
    }

    if (*state == 0)
    {
        if (*clip2 > s.bdPrevClip2)
            s.bdCharge = 0.0f; // mp.dll already incremented clip2
        else if (*clip2 < 100)
        {
            float interval = (std::max)(0.05f, SfProp(weapon, 0x348, 0.15f));
            s.bdCharge += dt / interval;
            int add = (int)s.bdCharge;
            if (add > 0)
            {
                s.bdCharge -= add;
                *clip2 = (std::min)(100, *clip2 + add);
            }
        }
        if (*clip2 >= 100)
            *state = 1;
        s.bdPrevClip2 = *clip2;
    }
    else
    {
        s.bdCharge = 0.0f;
        s.bdPrevClip2 = *clip2;
        if (*state == 2 && now >= transEnd)
            *state = 3;
        else if (*state == 4 && now >= transEnd)
            *state = 0;
        else if (*state == 3 && *(int*)(w + 0x220) <= 0)
            *state = 0;
    }
}

static void SfBdMissilesFrame(float now)
{
    static float lastAt = 0.0f;
    float dt = lastAt > 0.0f && now > lastAt && now - lastAt < 0.2f ? now - lastAt : 0.01f;
    lastAt = now;
    for (size_t i = 0; i < g_sfBdMissiles.size();)
    {
        SfBdMissile& m = g_sfBdMissiles[i];
        if (m.level != g_nav.level || !m.owner || *(int*)m.owner != 0)
        {
            g_sfBdMissiles.erase(g_sfBdMissiles.begin() + i);
            continue;
        }
        V3 nextPos = m.pos + m.vel * dt;
        TraceResult tr;
        bool hit = !Trace(m.pos, nextPos, m.owner, 0, tr) || tr.flFraction < 1.0f;
        if (hit || now >= m.until)
        {
            float len = Len(m.vel);
            V3 dir = len > 1.0f ? m.vel * (1.0f / len) : V3{ 1, 0, 0 };
            V3 impact = hit ? Vec(tr.vecEndPos) - dir * 8.0f : nextPos;
            const char* fx = GameFileExists(m.fxModel) ? m.fxModel : nullptr;
            SfFxSpawn(impact, fx, "weapons/burstdischarge-2.wav", 1.0f);
            float impArr[3] = { impact.x, impact.y, impact.z };
            GunExplosion(impArr, 24);
            SfLsgBlast(impact, m.owner, m.dmg, m.radius, m.kbXY, m.kbZ, 0);
            SfDamageObjectAt(impact, dir, m.owner, m.dmg);
            g_sfBdMissiles.erase(g_sfBdMissiles.begin() + i);
            continue;
        }
        m.pos = nextPos;
        i++;
    }
}

// ---------------------------------------------------------------- Recoil Blitz T3 (CASUSAS12)
static void SfAsusasPrecache(PrecacheFn model, PrecacheFn sound)
{
    static const char* kMdls[] = {
        "models/ef_asusas12_Hit.mdl",
        "models/ef_asusas12_Hit02.mdl",
        "models/ef_asusas12_ball01.mdl",
        "sprites/ef_asusas12_Bhit.spr",
    };
    static const char* kSnds[] = {
        "weapons/asusas12-2.wav",
        "weapons/asusas12-2_exp.wav",
        "weapons/asusas12_exp1.wav",
        "weapons/asusas12_charge.wav",
    };
    for (const char* m : kMdls)
        if (GameFileExists(m))
            model(m);
    for (const char* s : kSnds)
    {
        char full[128];
        snprintf(full, sizeof(full), "sound/%s", s);
        if (GameFileExists(full))
            sound(s);
    }
}

static void SfAsusasPrimary(void* weapon)
{
    unsigned char* pev = WeaponOwnerPev(weapon);
    void* player = pev ? *(void**)(pev + EV_CONTAINING_ENTITY) : nullptr;
    int idx = SfIndex(player);
    if (!idx)
        return;
    SfPlayer& s = g_sf[idx];
    s.asusasShots++;
    int need = (int)SfPropMode(weapon, 0x188, 0x1c0, 0x1f8, 0.0f, 5.0f, 5.0f);
    if (need <= 0 || s.asusasShots < need)
        return;
    s.asusasShots = 0;

    float dmg = SfPropMode(weapon, 0x0e0, 0x118, 0x150, 0.0f, 7990.0f, 6400.0f);
    float radius = SfPropMode(weapon, 0x4d0, 0x508, 0x540, 0.0f, 8.0f, 8.0f) * SF_METER;
    float kbXY = SfPropMode(weapon, 0x230, 0x268, 0x2a0, 0.0f, 1500.0f, 0.0f);
    float kbZ = SfPropMode(weapon, 0x2d8, 0x310, 0x348, 0.0f, 150.0f, 0.0f);
    if (dmg <= 0.0f || radius <= 0.0f)
        return;

    V3 eye = Eye(player), aim = SfAim(player);
    TraceResult tr;
    Trace(eye, eye + aim * 800.0f, player, 0, tr);
    V3 impact = Vec(tr.vecEndPos) - aim * 10.0f;
    const char* hitMdl = GameFileExists("models/ef_asusas12_Hit.mdl") ? "models/ef_asusas12_Hit.mdl" : nullptr;
    SfFxSpawn(impact, hitMdl, "weapons/asusas12_exp1.wav", 1.0f);
    SfLsgBlast(impact, player, dmg, radius, kbXY, kbZ, 0);
    SfDamageObjectAt(impact, aim, player, dmg);
}

static void SfAsusasSecondary(void* weapon)
{
    unsigned char* w = (unsigned char*)weapon;
    unsigned char* pev = WeaponOwnerPev(weapon);
    void* player = pev ? *(void**)(pev + EV_CONTAINING_ENTITY) : nullptr;
    if (!player)
        return;
    int* ammo = (int*)(w + 0x168);
    if (*ammo > 0)
        (*ammo)--;
    SfSound(player, "weapons/asusas12-2.wav");

    float speed = SfProp(weapon, 0x968, 1400.0f);
    float dmg = SfPropMode(weapon, 0xa80, 0xab8, 0xaf0, 2.0f, 3068.0f, 3900.0f);
    float radius = SfPropMode(weapon, 0x9a0, 0x9d8, 0xa10, 8.0f, 8.0f, 8.0f) * SF_METER;
    V3 aim = SfAim(player);
    V3 start = Eye(player) + aim * 24.0f;

    void* edict = nullptr;
    void* priv = nullptr;
    if (SfLsgFxReady() && GameFileExists("models/ef_asusas12_ball01.mdl"))
    {
        float o[3] = { start.x, start.y, start.z }, zero[3] = { 0, 0, 0 };
        void* obj = ((SfCreate5Fn)(MP_ENTITY_CREATE5 + g_mpDelta))("info_target", o, zero, nullptr, 0);
        unsigned char* bpev = obj && Readable((unsigned char*)obj, 12) ? *(unsigned char**)((unsigned char*)obj + 8) : nullptr;
        edict = bpev ? *(void**)(bpev + EV_CONTAINING_ENTITY) : nullptr;
        priv = edict ? PrivateOf(edict) : nullptr;
        if (priv)
        {
            (*(SfSetModelFn*)(MP_SET_MODEL + g_mpDelta))(edict, "models/ef_asusas12_ball01.mdl");
            F<int>(bpev, LSG_EV_MOVETYPE) = LSG_MOVETYPE_NOCLIP;
            F<int>(bpev, EV_SOLID_OFS) = 0;
            ((SfUtilSetOriginFn)(MP_UTIL_SET_ORIGIN + g_mpDelta))(bpev, o);
        }
        else
            edict = nullptr;
    }
    g_sfAsusasBalls.push_back({ edict, priv, start, aim * speed, player, Now() + 2.0f, dmg, radius, g_nav.level });
}

static void SfAsusasFrame(void* player, SfPlayer& s, void* weapon, const char* cls, float dt)
{
    if (!weapon || strcmp(cls, "weapon_asusas12"))
        return;
    unsigned char* w = (unsigned char*)weapon;
    int* ammo = (int*)(w + 0x168);
    int maxAmmo = (int)SfPropMode(weapon, 0x770, 0x7a8, 0x7e0, 2.0f, 2.0f, 2.0f);
    if (s.asusasWeapon != weapon)
    {
        s.asusasWeapon = weapon;
        s.asusasCharge = 0.0f;
        s.asusasPrevAmmo = *ammo;
    }
    if (*ammo > s.asusasPrevAmmo)
        s.asusasCharge = 0.0f;
    else if (*ammo < maxAmmo)
    {
        float chargeTime = (std::max)(0.5f, SfPropMode(weapon, 0x818, 0x850, 0x888, 20.0f, 9.0f, 10.0f));
        s.asusasCharge += dt / chargeTime;
        if (s.asusasCharge >= 1.0f)
        {
            s.asusasCharge -= 1.0f;
            (*ammo)++;
            SfSound(player, "weapons/asusas12_charge.wav");
        }
    }
    else
        s.asusasCharge = 0.0f;
    s.asusasPrevAmmo = *ammo;
}

static void SfAsusasBallsFrame(float now)
{
    static float lastAt = 0.0f;
    float dt = lastAt > 0.0f && now > lastAt && now - lastAt < 0.2f ? now - lastAt : 0.01f;
    lastAt = now;
    for (size_t i = 0; i < g_sfAsusasBalls.size();)
    {
        SfAsusasBall& b = g_sfAsusasBalls[i];
        if (b.level != g_nav.level || !b.owner || *(int*)b.owner != 0)
        {
            if (b.edict && *(int*)b.edict == 0 && PrivateOf(b.edict) == b.priv)
                F<int>(Vars(b.edict), EV_FLAGS) |= SF_FL_KILLME;
            g_sfAsusasBalls.erase(g_sfAsusasBalls.begin() + i);
            continue;
        }
        V3 nextPos = b.pos + b.vel * dt;
        TraceResult tr;
        bool hit = !Trace(b.pos, nextPos, b.owner, 0, tr) || tr.flFraction < 1.0f;
        if (hit || now >= b.until)
        {
            float len = Len(b.vel);
            V3 dir = len > 1.0f ? b.vel * (1.0f / len) : V3{ 1, 0, 0 };
            V3 impact = hit ? Vec(tr.vecEndPos) - dir * 8.0f : nextPos;
            if (b.edict && *(int*)b.edict == 0 && PrivateOf(b.edict) == b.priv)
                F<int>(Vars(b.edict), EV_FLAGS) |= SF_FL_KILLME;
            const char* fx = GameFileExists("models/ef_asusas12_Hit02.mdl") ? "models/ef_asusas12_Hit02.mdl" : nullptr;
            SfFxSpawn(impact, fx, "weapons/asusas12-2_exp.wav", 1.0f);
            float impArr[3] = { impact.x, impact.y, impact.z };
            GunExplosion(impArr, 28);
            SfLsgBlast(impact, b.owner, b.dmg, b.radius, 600.0f, 120.0f, 0);
            SfDamageObjectAt(impact, dir, b.owner, b.dmg);
            g_sfAsusasBalls.erase(g_sfAsusasBalls.begin() + i);
            continue;
        }
        b.pos = nextPos;
        if (b.edict && *(int*)b.edict == 0 && PrivateOf(b.edict) == b.priv)
        {
            float p[3] = { b.pos.x, b.pos.y, b.pos.z };
            ((SfUtilSetOriginFn)(MP_UTIL_SET_ORIGIN + g_mpDelta))(Vars(b.edict), p);
        }
        i++;
    }
}

// ---------------------------------------------------------------- Genocider (CSatelliteMG*)
static void SfSatPrecache(PrecacheFn model, PrecacheFn sound)
{
    static const char* kMdls[] = {
        "models/ef_satellitemg_explosion.mdl",
        "models/ef_satellitemg_explosion2.mdl",
        "models/ef_satellitemg_hitB.mdl",
    };
    static const char* kSnds[] = {
        "weapons/satellitemg-1_exp.wav",
        "weapons/satellitemg-2.wav",
        "weapons/satellitemg-2_exp.wav",
    };
    for (const char* m : kMdls)
        if (GameFileExists(m))
            model(m);
    for (const char* s : kSnds)
    {
        char full[128];
        snprintf(full, sizeof(full), "sound/%s", s);
        if (GameFileExists(full))
            sound(s);
    }
}

static int SfSatTier(const char* cls)
{
    if (!cls || strncmp(cls, "weapon_satellitemg", 18))
        return 0;
    const char* suf = cls + 18;
    if (!*suf)
        return 1;
    if (!strcmp(suf, "ex"))
        return 6;
    if (*suf >= '2' && *suf <= '5' && !suf[1])
        return *suf - '0';
    return 0;
}

static void SfSatPrimary(void* weapon)
{
    unsigned char* pev = WeaponOwnerPev(weapon);
    void* player = pev ? *(void**)(pev + EV_CONTAINING_ENTITY) : nullptr;
    int idx = SfIndex(player);
    if (!idx)
        return;
    const char* cls = ClassName(*(void**)(*(unsigned char**)((unsigned char*)weapon + 8) + EV_CONTAINING_ENTITY));
    int tier = SfSatTier(cls);
    if (tier < 2)
        return;

    SfPlayer& s = g_sf[idx];
    float thresh = 10.0f;
    if (tier >= 5)
    {
        thresh = SfProp(weapon, 0x1604, 0.0f);
        if (thresh <= 0.0f)
            thresh = SfProp(weapon, 0x15cc, 7.0f);
    }
    else
        thresh = SfProp(weapon, 0x574, 10.0f);
    if (thresh < 1.0f)
        thresh = 7.0f;

    s.satShots++;
    if (s.satShots < (int)thresh)
        return;
    s.satShots = 0;
    s.satStage = (s.satStage % 3) + 1;

    float dmg = 0.0f;
    if (tier >= 5)
    {
        if (s.satStage == 1)
            dmg = SfPropMode(weapon, 0x13d4, 0x140c, 0x1444, 10.0f, 2970.0f, 2700.0f);
        else if (s.satStage == 2)
            dmg = SfPropMode(weapon, 0x147c, 0x14b4, 0x14ec, 14.0f, 5500.0f, 5000.0f);
        else
            dmg = SfPropMode(weapon, 0x1524, 0x155c, 0x1594, 18.0f, 8250.0f, 7500.0f);
    }
    else
    {
        if (s.satStage == 1)
            dmg = SfPropMode(weapon, 0x76c, 0x7a4, 0x7dc, 7.0f, 1000.0f, 1000.0f);
        else if (s.satStage == 2)
            dmg = SfPropMode(weapon, 0x814, 0x84c, 0x884, 11.0f, 1600.0f, 1600.0f);
        else
            dmg = SfPropMode(weapon, 0x8bc, 0x8f4, 0x92c, 15.0f, 2500.0f, 2500.0f);
    }

    float maxDist = SfProp(weapon, 0x5e4, 30.0f) * SF_METER;
    float radius = SfProp(weapon, 0x53c, 4.0f) * SF_METER;
    V3 eye = Eye(player), aim = SfAim(player);
    TraceResult tr;
    Trace(eye, eye + aim * maxDist, player, 0, tr);
    V3 hit = Vec(tr.vecEndPos) - aim * 8.0f;
    Beam(hit + V3{ 0, 0, 500.0f }, hit, 80, 200, 255, 6);
    const char* mdl = (s.satStage == 3 && GameFileExists("models/ef_satellitemg_hitB.mdl"))
                          ? "models/ef_satellitemg_hitB.mdl"
                          : (GameFileExists("models/ef_satellitemg_explosion.mdl") ? "models/ef_satellitemg_explosion.mdl"
                                                                                  : nullptr);
    SfFxSpawn(hit, mdl, "weapons/satellitemg-1_exp.wav", 1.0f);
    SfLsgBlast(hit, player, dmg, radius, 200.0f, 80.0f, 0);
    SfDamageObjectAt(hit, aim, player, dmg);
}

static void SfSatSecondary(void* weapon)
{
    unsigned char* pev = WeaponOwnerPev(weapon);
    void* player = pev ? *(void**)(pev + EV_CONTAINING_ENTITY) : nullptr;
    int idx = SfIndex(player);
    if (!idx)
        return;
    const char* cls = ClassName(*(void**)(*(unsigned char**)((unsigned char*)weapon + 8) + EV_CONTAINING_ENTITY));
    int tier = SfSatTier(cls);
    if (tier < 4)
        return;
    if (g_sendWeaponAnim)
        g_sendWeaponAnim(weapon, nullptr, 5 /* shootB */, 0);

    float now = Now();
    float god = SfProp(weapon, 0xaac, 1.0f);
    g_sf[idx].invulnUntil = (std::max)(g_sf[idx].invulnUntil, now + god);

    V3 eye = Eye(player), aim = SfAim(player);
    TraceResult tr;
    Trace(eye, eye + aim * 1200.0f, player, 0, tr);
    V3 hit = Vec(tr.vecEndPos) - aim * 10.0f;
    float dist = Len(hit - eye);
    float speed = (std::max)(100.0f, SfProp(weapon, 0xb1c, 700.0f));
    float maxDur = SfProp(weapon, 0xb8c, 1.5f);
    float flight = (std::min)(maxDur, (std::max)(0.15f, dist / speed));

    float dmg1 = tier >= 5 ? SfPropMode(weapon, 0x17c4, 0x17fc, 0x1834, 8.0f, 5000.0f, 10000.0f)
                           : SfPropMode(weapon, 0xc6c, 0xca4, 0xcdc, 8.0f, 3500.0f, 3500.0f);
    float dmg2 = tier >= 5 ? SfPropMode(weapon, 0x186c, 0x18a4, 0x18dc, 3.0f, 2750.0f, 2750.0f)
                           : SfPropMode(weapon, 0xed4, 0xf0c, 0xf44, 3.0f, 1960.0f, 1960.0f);
    float r1 = SfProp(weapon, 0xb54, 5.0f) * SF_METER;
    float r2 = SfProp(weapon, 0xe64, 15.0f) * SF_METER;
    int maxT = (int)SfProp(weapon, 0xe9c, 5.0f);
    float delay2 = SfProp(weapon, 0xd14, 0.7f);

    g_sfSatStrikes.push_back({ hit, player, now + flight, dmg1, r1, 1, dmg2, r2, maxT, g_nav.level });
    g_sfSatStrikes.push_back({ hit, player, now + flight + delay2, dmg2, r2, 2, dmg2, r2, maxT, g_nav.level });
}

static void SfSatFrame(SfPlayer& s, void* weapon, const char* cls, float dt)
{
    int tier = SfSatTier(cls);
    if (!weapon || tier < 4)
        return;
    unsigned char* w = (unsigned char*)weapon;
    int* gauge = (int*)(w + 0x168);
    int maxG = (int)SfProp(weapon, 0x9cc, 90.0f);
    if (s.satWeapon != weapon)
    {
        s.satWeapon = weapon;
        s.satCharge = 0.0f;
        s.satPrevGauge = *gauge;
    }
    if (*gauge > s.satPrevGauge)
        s.satCharge = 0.0f;
    else if (*gauge < maxG)
    {
        float amt = SfProp(weapon, 0xa04, 3.0f);
        float every = (std::max)(0.1f, SfProp(weapon, 0xa3c, 1.0f));
        s.satCharge += dt * amt / every;
        int add = (int)s.satCharge;
        if (add > 0)
        {
            s.satCharge -= add;
            *gauge = (std::min)(maxG, *gauge + add);
        }
    }
    else
        s.satCharge = 0.0f;
    s.satPrevGauge = *gauge;
}

static void SfSatStrikesFrame(float now)
{
    for (size_t i = 0; i < g_sfSatStrikes.size();)
    {
        SfSatStrike st = g_sfSatStrikes[i];
        if (st.level != g_nav.level || !st.owner || *(int*)st.owner != 0)
        {
            g_sfSatStrikes.erase(g_sfSatStrikes.begin() + i);
            continue;
        }
        if (now < st.atTime)
        {
            i++;
            continue;
        }
        g_sfSatStrikes.erase(g_sfSatStrikes.begin() + i);
        if (st.wave == 1)
        {
            Beam(st.at + V3{ 0, 0, 700.0f }, st.at, 120, 220, 255, 8);
            const char* fx = GameFileExists("models/ef_satellitemg_explosion2.mdl")
                                 ? "models/ef_satellitemg_explosion2.mdl"
                                 : nullptr;
            SfFxSpawn(st.at, fx, "weapons/satellitemg-2_exp.wav", 1.2f);
            float a[3] = { st.at.x, st.at.y, st.at.z };
            GunExplosion(a, 30);
            SfLsgBlast(st.at, st.owner, st.dmg, st.radius, 400.0f, 150.0f, 0);
            SfDamageObjectAt(st.at, V3{ 0, 0, -1 }, st.owner, st.dmg);
        }
        else
        {
            std::vector<std::pair<float, void*>> targets;
            ForEntitiesNear(st.at, st.wave2Radius, [&](void* e) {
                if (SfEnemy(e, st.owner))
                    targets.push_back({ Len(Center(e) - st.at), e });
            });
            std::sort(targets.begin(), targets.end());
            int cap = (std::max)(1, st.wave2Max);
            for (int k = 0; k < cap && k < (int)targets.size(); k++)
            {
                V3 tc = Center(targets[k].second);
                Beam(tc + V3{ 0, 0, 600.0f }, tc, 140, 230, 255, 6);
                const char* fx = GameFileExists("models/ef_satellitemg_hitB.mdl") ? "models/ef_satellitemg_hitB.mdl" : nullptr;
                SfFxSpawn(tc, fx, "weapons/satellitemg-2_exp.wav", 0.9f);
                SfBlast(tc, st.owner, st.wave2Dmg, 120.0f, 2);
            }
        }
    }
}

// ---------------------------------------------------------------- Gnoass (CGnomePistol1..6)
static void SfGnomePrecache(PrecacheFn model, PrecacheFn sound)
{
    static const char* kMdls[] = {
        "models/ef_gnomepistol6_B01.mdl",
        "models/ef_gnomepistol6C_absorb.mdl",
        "models/ef_gnomepistol6C_trail.mdl",
        "models/ef_gnomepistolC_absorb.mdl",
        "models/ef_gnomepistolC_trail.mdl",
        "sprites/ef_gnomepistol6Chit02.spr",
        "sprites/ef_gnomepistolChit02.spr",
    };
    static const char* kSnds[] = {
        "weapons/gnomepistol6_2.wav",
        "weapons/gnomepistol6_charging.wav",
        "weapons/gnomepistol6_charging_start.wav",
        "weapons/gnomepistol6_exp1.wav",
        "weapons/gnomepistol6_exp2.wav",
        "weapons/gnomepistol6_spin.wav",
    };
    for (const char* m : kMdls)
        if (GameFileExists(m))
            model(m);
    for (const char* s : kSnds)
    {
        char full[128];
        snprintf(full, sizeof(full), "sound/%s", s);
        if (GameFileExists(full))
            sound(s);
    }
}

static int SfGnomeTier(const char* cls)
{
    if (!cls || strncmp(cls, "weapon_gnomepistol", 18))
        return 0;
    const char* suf = cls + 18;
    if (!*suf)
        return 1;
    if (*suf >= '1' && *suf <= '6' && !suf[1])
        return *suf - '0';
    return 0;
}

static void SfGnomeFireA(void* weapon)
{
    unsigned char* pev = WeaponOwnerPev(weapon);
    void* player = pev ? *(void**)(pev + EV_CONTAINING_ENTITY) : nullptr;
    if (!player)
        return;
    const char* cls = ClassName(*(void**)(*(unsigned char**)((unsigned char*)weapon + 8) + EV_CONTAINING_ENTITY));
    if (SfGnomeTier(cls) < 2)
        return;
    float expDmg = SfPropMode(weapon, 0x574, 0x5ac, 0x5e4, 4.0f, 26.0f, 94.0f);
    float expR = SfPropMode(weapon, 0x61c, 0x654, 0x68c, 2.0f, 2.0f, 2.0f) * SF_METER;
    if (expDmg <= 0.0f || expR <= 0.0f)
        return;
    V3 eye = Eye(player), aim = SfAim(player);
    TraceResult tr;
    Trace(eye, eye + aim * 4096.0f, player, 0, tr);
    V3 impact = Vec(tr.vecEndPos) - aim * 8.0f;
    float a[3] = { impact.x, impact.y, impact.z };
    GunExplosion(a, 6);
    SfBlast(impact, player, expDmg, expR, 2);
}

static void SfGnomeFireB(void* player, void* weapon)
{
    unsigned char* w = (unsigned char*)weapon;
    int* clip2 = (int*)(w + 0x168);
    if (*clip2 > 0)
        (*clip2)--;
    SfSound(player, "weapons/gnomepistol6_2.wav");

    const char* cls = ClassName(*(void**)(*(unsigned char**)(w + 8) + EV_CONTAINING_ENTITY));
    int tier = SfGnomeTier(cls);
    float dmg = SfPropMode(weapon, 0x8f4, 0x92c, 0x964, 10.0f, 378.0f, 1660.0f);
    float kbXY = SfPropMode(weapon, 0xc74, 0xcac, 0xce4, 0.0f, 1000.0f, 500.0f);

    V3 eye = Eye(player), aim = SfAim(player);
    TraceResult tr;
    Trace(eye, eye + aim * 1200.0f, player, 0, tr);
    V3 impact = Vec(tr.vecEndPos) - aim * 10.0f;
    const char* fx = GameFileExists("models/ef_gnomepistol6_B01.mdl") ? "models/ef_gnomepistol6_B01.mdl" : nullptr;
    SfFxSpawn(impact, fx, "weapons/gnomepistol6_exp1.wav", 1.0f);
    SfLsgBlast(impact, player, dmg, 120.0f, kbXY, 120.0f, 0);
    SfDamageObjectAt(impact, aim, player, dmg);

    if (tier >= 6)
    {
        float invuln = SfPropMode(weapon, 0x2324, 0x235c, 0x2394, 0.0f, 1.5f, 1.5f);
        int idx = SfIndex(player);
        if (idx && invuln > 0.0f)
            g_sf[idx].invulnUntil = (std::max)(g_sf[idx].invulnUntil, Now() + invuln);
    }
}

static void SfGnomeSec23(void* weapon)
{
    unsigned char* pev = WeaponOwnerPev(weapon);
    void* player = pev ? *(void**)(pev + EV_CONTAINING_ENTITY) : nullptr;
    if (player)
        SfGnomeFireB(player, weapon);
}

static void SfGnomeSec46(void* weapon)
{
    unsigned char* pev = WeaponOwnerPev(weapon);
    void* player = pev ? *(void**)(pev + EV_CONTAINING_ENTITY) : nullptr;
    int idx = SfIndex(player);
    if (!idx)
        return;
    SfPlayer& s = g_sf[idx];
    if (!s.gnomeCharging)
    {
        s.gnomeCharging = true;
        s.gnomeStart = Now();
        s.gnomeStage = 1;
        SfSound(player, "weapons/gnomepistol6_charging_start.wav");
    }
}

static void SfGnomeLaunchC(void* player, void* weapon, int tier)
{
    unsigned char* w = (unsigned char*)weapon;
    int* clip2 = (int*)(w + 0x168);
    if (*clip2 > 0)
        (*clip2)--;
    if (g_sendWeaponAnim)
        g_sendWeaponAnim(weapon, nullptr, 8 /* shootC_end */, 0);
    *(float*)(w + WPN_NEXT_PRIMARY) = 1.0f;
    *(float*)(w + WPN_NEXT_SECONDARY) = 1.0f;
    *(float*)(w + WPN_IDLE) = 1.0f;
    SfSound(player, "weapons/gnomepistol6_spin.wav");

    if (tier >= 6)
    {
        float invuln = SfPropMode(weapon, 0x2324, 0x235c, 0x2394, 0.0f, 1.5f, 1.5f);
        int idx = SfIndex(player);
        if (idx && invuln > 0.0f)
            g_sf[idx].invulnUntil = (std::max)(g_sf[idx].invulnUntil, Now() + invuln);
    }

    float dmg = SfPropMode(weapon, 0x1724, 0x175c, 0x1794, 18.0f, 3334.0f, 6433.0f);
    float speed = SfProp(weapon, 0x1804, 950.0f);
    float life = SfProp(weapon, 0x1874, 3.0f);
    float radius = SfPropMode(weapon, 0x18e4, 0x191c, 0x1954, 5.0f, 5.0f, 5.0f) * SF_METER;
    float pullDur = SfPropMode(weapon, 0x1c9c, 0x1cd4, 0x1d0c, 1.0f, 1.0f, 1.0f);
    V3 aim = SfAim(player);
    V3 start = Eye(player) + aim * 24.0f;

    const char* trail = tier >= 6 ? "models/ef_gnomepistol6C_trail.mdl" : "models/ef_gnomepistolC_trail.mdl";
    void* edict = nullptr;
    void* priv = nullptr;
    if (SfLsgFxReady() && GameFileExists(trail))
    {
        float o[3] = { start.x, start.y, start.z }, zero[3] = { 0, 0, 0 };
        void* obj = ((SfCreate5Fn)(MP_ENTITY_CREATE5 + g_mpDelta))("info_target", o, zero, nullptr, 0);
        unsigned char* ppev = obj && Readable((unsigned char*)obj, 12) ? *(unsigned char**)((unsigned char*)obj + 8) : nullptr;
        edict = ppev ? *(void**)(ppev + EV_CONTAINING_ENTITY) : nullptr;
        priv = edict ? PrivateOf(edict) : nullptr;
        if (priv)
        {
            (*(SfSetModelFn*)(MP_SET_MODEL + g_mpDelta))(edict, trail);
            F<int>(ppev, LSG_EV_MOVETYPE) = LSG_MOVETYPE_NOCLIP;
            F<int>(ppev, EV_SOLID_OFS) = 0;
            ((SfUtilSetOriginFn)(MP_UTIL_SET_ORIGIN + g_mpDelta))(ppev, o);
        }
        else
            edict = nullptr;
    }
    g_sfGnomeProjs.push_back(
        { edict, priv, start, aim * speed, player, Now() + life, dmg, radius, pullDur, tier >= 6, g_nav.level });
}

static void SfGnomeFrame(void* player, SfPlayer& s, void* weapon, const char* cls, int buttons, float now, float dt)
{
    int tier = SfGnomeTier(cls);
    if (!weapon || tier < 2)
    {
        s.gnomeCharging = false;
        return;
    }
    unsigned char* w = (unsigned char*)weapon;
    int* clip2 = (int*)(w + 0x168);
    int maxClip = (int)SfPropMode(weapon, 0xa44, 0xa7c, 0xab4, 2.0f, 2.0f, 2.0f);
    if (s.gnomeWeapon != weapon)
    {
        s.gnomeWeapon = weapon;
        s.gnomeCharge = 0.0f;
        s.gnomePrevClip2 = *clip2;
        s.gnomeCharging = false;
    }
    if (*clip2 > s.gnomePrevClip2)
        s.gnomeCharge = 0.0f;
    else if (*clip2 < maxClip)
    {
        float interval = (std::max)(1.0f, SfPropMode(weapon, 0xb94, 0xbcc, 0xc04, 30.0f, 15.0f, 15.0f));
        s.gnomeCharge += dt / interval;
        if (s.gnomeCharge >= 1.0f)
        {
            s.gnomeCharge -= 1.0f;
            (*clip2)++;
        }
    }
    else
        s.gnomeCharge = 0.0f;
    s.gnomePrevClip2 = *clip2;

    if (!s.gnomeCharging || tier < 4)
        return;

    float held = now - s.gnomeStart;
    float holdNeed = SfPropMode(weapon, 0x167c, 0x16b4, 0x16ec, 1.5f, 1.5f, 1.5f);
    if (buttons & SF_IN_ATTACK2)
    {
        if (s.gnomeStage == 1 && held >= 0.83f)
        {
            s.gnomeStage = 2;
            if (g_sendWeaponAnim)
                g_sendWeaponAnim(weapon, nullptr, 6 /* shootC_loop_ready */, 0);
        }
        if (s.gnomeStage == 2 && held >= holdNeed)
        {
            s.gnomeStage = 3;
            if (g_sendWeaponAnim)
                g_sendWeaponAnim(weapon, nullptr, 7 /* shootC_loop_available */, 0);
            SfSound(player, "weapons/gnomepistol6_charging.wav");
        }
        *(float*)(w + WPN_IDLE) = 1.0f;
    }
    else
    {
        int stage = s.gnomeStage;
        s.gnomeCharging = false;
        s.gnomeStage = 0;
        *(float*)(w + 0x22c) = -1.0f;
        if (stage >= 3)
            SfGnomeLaunchC(player, weapon, tier);
        else
        {
            if (g_sendWeaponAnim)
                g_sendWeaponAnim(weapon, nullptr, 4 /* shootB */, 0);
            *(float*)(w + WPN_NEXT_PRIMARY) = 1.0f;
            *(float*)(w + WPN_NEXT_SECONDARY) = 1.0f;
            *(float*)(w + WPN_IDLE) = 1.0f;
            SfGnomeFireB(player, weapon);
        }
    }
}

static void SfGnomeProjsFrame(float now)
{
    static float lastAt = 0.0f;
    float dt = lastAt > 0.0f && now > lastAt && now - lastAt < 0.2f ? now - lastAt : 0.01f;
    lastAt = now;
    for (size_t i = 0; i < g_sfGnomeProjs.size();)
    {
        SfGnomeProj& p = g_sfGnomeProjs[i];
        if (p.level != g_nav.level || !p.owner || *(int*)p.owner != 0)
        {
            if (p.edict && *(int*)p.edict == 0 && PrivateOf(p.edict) == p.priv)
                F<int>(Vars(p.edict), EV_FLAGS) |= SF_FL_KILLME;
            g_sfGnomeProjs.erase(g_sfGnomeProjs.begin() + i);
            continue;
        }
        V3 nextPos = p.pos + p.vel * dt;
        TraceResult tr;
        bool hit = !Trace(p.pos, nextPos, p.owner, 0, tr) || tr.flFraction < 1.0f;
        if (hit || now >= p.until)
        {
            float len = Len(p.vel);
            V3 dir = len > 1.0f ? p.vel * (1.0f / len) : V3{ 1, 0, 0 };
            V3 impact = hit ? Vec(tr.vecEndPos) - dir * 8.0f : nextPos;
            if (p.edict && *(int*)p.edict == 0 && PrivateOf(p.edict) == p.priv)
                F<int>(Vars(p.edict), EV_FLAGS) |= SF_FL_KILLME;
            const char* absorb = p.tier6 ? "models/ef_gnomepistol6C_absorb.mdl" : "models/ef_gnomepistolC_absorb.mdl";
            SfFxSpawn(impact, GameFileExists(absorb) ? absorb : nullptr, "weapons/gnomepistol6_exp2.wav", 1.2f);
            float a[3] = { impact.x, impact.y, impact.z };
            GunExplosion(a, 28);
            SfLsgBlast(impact, p.owner, p.dmg, p.radius, 0.0f, 0.0f, 0);
            SfDamageObjectAt(impact, dir, p.owner, p.dmg);
            g_sfPulls.push_back({ impact, p.owner, now + p.pullDur, p.radius });
            g_sfGnomeProjs.erase(g_sfGnomeProjs.begin() + i);
            continue;
        }
        p.pos = nextPos;
        if (p.edict && *(int*)p.edict == 0 && PrivateOf(p.edict) == p.priv)
        {
            float pt[3] = { p.pos.x, p.pos.y, p.pos.z };
            ((SfUtilSetOriginFn)(MP_UTIL_SET_ORIGIN + g_mpDelta))(Vars(p.edict), pt);
        }
        i++;
    }
}

// ---------------------------------------------------------------- Thunder Flash (CHuntGrenade*)
// Note: models/v_huntgrenade1.mdl (referenced by mp.dll for huntgrenade1..3) is missing from the game packs and skipped.
static void SfHuntPrecache(PrecacheFn model, PrecacheFn sound)
{
    static const char* kMdls[] = {
        "models/ef_huntgrenade6_MissileB.mdl",
        "models/ef_huntgrenade_MissileB.mdl",
        "sprites/ef_huntgrenade6_MissileA.spr",
        "sprites/ef_huntgrenade_MissileA.spr",
    };
    static const char* kSnds[] = {
        "weapons/huntgrenade-1.wav",
        "weapons/huntgrenade-2.wav",
        "weapons/huntgrenade_charge_loop1.wav",
        "weapons/huntgrenade_charge_loop2.wav",
        "weapons/huntgrenade_shootA_exp.wav",
        "weapons/huntgrenade_shootB_exp.wav",
    };
    for (const char* m : kMdls)
        if (GameFileExists(m))
            model(m);
    const char* expSpr[2][2] = {
        { "sprites/ef_huntgrenade_expA.spr", "sprites/ef_huntgrenade_expB.spr" },
        { "sprites/ef_huntgrenade6_expA.spr", "sprites/ef_huntgrenade6_expB.spr" },
    };
    for (int t = 0; t < 2; t++)
        for (int b = 0; b < 2; b++)
            g_huntExpSpr[t][b] = GameFileExists(expSpr[t][b]) ? model(expSpr[t][b]) : 0;
    for (const char* s : kSnds)
    {
        char full[128];
        snprintf(full, sizeof(full), "sound/%s", s);
        if (GameFileExists(full))
            sound(s);
    }
}

static void SfHuntThrow(void* weapon, bool bMode, int stage)
{
    unsigned char* pev = WeaponOwnerPev(weapon);
    void* player = pev ? *(void**)(pev + EV_CONTAINING_ENTITY) : nullptr;
    if (!player)
        return;
    const char* cls = ClassName(*(void**)(*(unsigned char**)((unsigned char*)weapon + 8) + EV_CONTAINING_ENTITY));
    bool tier6 = cls && !strcmp(cls, "weapon_huntgrenade6");

    float speed = 0.0f, life = 0.0f, dmg = 0.0f, radius = 0.0f, grav = 0.0f;
    if (!bMode)
    {
        speed = SfProp(weapon, 0x188, 800.0f);
        life = SfProp(weapon, 0x1c0, 3.0f);
        dmg = SfPropMode(weapon, 0x1f8, 0x230, 0x268, 60.0f, 22858.0f, 6200.0f);
        radius = (std::max)(2.0f, SfPropMode(weapon, 0x7e0, 0x818, 0x850, 2.0f, 4.0f, 2.0f)) * SF_METER;
        grav = 400.0f;
        SfSound(player, "weapons/huntgrenade-1.wav");
    }
    else
    {
        speed = SfProp(weapon, 0xd20, 1400.0f);
        life = 2.5f;
        float baseDmg = SfPropMode(weapon, 0xd58, 0xd90, 0xdc8, 25.0f, 21800.0f, 4400.0f);
        float mult = stage >= 3 ? 1.25f : (stage == 2 ? 1.0f : 0.75f);
        dmg = baseDmg * mult;
        radius = (std::max)(2.0f, SfProp(weapon, 0xea8, 3.0f)) * SF_METER;
        grav = 0.0f;
    }

    V3 aim = SfAim(player);
    V3 start = Eye(player) + aim * 22.0f;
    const char* mdl = bMode ? (tier6 ? "models/ef_huntgrenade6_MissileB.mdl" : "models/ef_huntgrenade_MissileB.mdl")
                            : (tier6 ? "sprites/ef_huntgrenade6_MissileA.spr" : "sprites/ef_huntgrenade_MissileA.spr");
    void* edict = nullptr;
    void* priv = nullptr;
    if (SfLsgFxReady() && GameFileExists(mdl))
    {
        float o[3] = { start.x, start.y, start.z }, zero[3] = { 0, 0, 0 };
        void* obj = ((SfCreate5Fn)(MP_ENTITY_CREATE5 + g_mpDelta))("info_target", o, zero, nullptr, 0);
        unsigned char* ppev = obj && Readable((unsigned char*)obj, 12) ? *(unsigned char**)((unsigned char*)obj + 8) : nullptr;
        edict = ppev ? *(void**)(ppev + EV_CONTAINING_ENTITY) : nullptr;
        priv = edict ? PrivateOf(edict) : nullptr;
        if (priv)
        {
            (*(SfSetModelFn*)(MP_SET_MODEL + g_mpDelta))(edict, mdl);
            F<int>(ppev, LSG_EV_MOVETYPE) = LSG_MOVETYPE_NOCLIP;
            F<int>(ppev, EV_SOLID_OFS) = 0;
            ((SfUtilSetOriginFn)(MP_UTIL_SET_ORIGIN + g_mpDelta))(ppev, o);
        }
        else
            edict = nullptr;
    }
    g_sfHuntProjs.push_back(
        { edict, priv, start, aim * speed, player, Now() + life, grav, dmg, radius, bMode, tier6, g_nav.level });
}

static void SfHuntFrame(void* player, SfPlayer& s, void* weapon, const char* cls, int buttons, float dt)
{
    if (!weapon || strncmp(cls, "weapon_huntgrenade", 18))
        return;
    unsigned char* w = (unsigned char*)weapon;
    int* clip = (int*)(w + WPN_CLIP);
    int* gauge = (int*)(w + 0x168);
    int maxClip = (int)SfProp(weapon, 0x150, 3.0f);
    if (s.huntWeapon != weapon)
    {
        s.huntWeapon = weapon;
        s.huntGauge = (float)*gauge;
        s.huntPrevClip = *clip;
        s.huntPrevGauge = *gauge;
        s.huntLastStage = 0;
    }

    if (*clip > s.huntPrevClip || *gauge > s.huntPrevGauge)
        s.huntGauge = (float)*gauge;
    else if (*clip < maxClip)
    {
        float rate = SfPropMode(weapon, 0x070, 0x0a8, 0x0e0, 0.0f, 2.5f, 2.5f);
        if (rate > 0.0f)
        {
            s.huntGauge += rate * dt;
            if (s.huntGauge >= 100.0f)
            {
                s.huntGauge -= 100.0f;
                (*clip)++;
                *gauge = 0;
            }
            else
                *gauge = (int)s.huntGauge;
        }
    }
    else
    {
        s.huntGauge = 0.0f;
        *gauge = 0;
    }
    s.huntPrevClip = *clip;
    s.huntPrevGauge = *gauge;

    int* stage = (int*)(w + 0x218);
    if (*stage != s.huntLastStage)
    {
        if (*stage == 2)
            SfSound(player, "weapons/huntgrenade_charge_loop1.wav");
        else if (*stage == 3)
            SfSound(player, "weapons/huntgrenade_charge_loop2.wav");
        s.huntLastStage = *stage;
    }
    if (*stage > 0 && !(buttons & SF_IN_ATTACK2) && *clip > 0)
    {
        int st = *stage;
        (*clip)--;
        *stage = 0;
        s.huntLastStage = 0;
        if (g_sendWeaponAnim)
            g_sendWeaponAnim(weapon, nullptr, st >= 3 ? 7 : (st == 2 ? 5 : 2), 0);
        SfSound(player, "weapons/huntgrenade-2.wav");
        float cycle = SfProp(weapon, 0xb28, 1.5f);
        *(float*)(w + WPN_NEXT_PRIMARY) = cycle;
        *(float*)(w + WPN_NEXT_SECONDARY) = cycle;
        *(float*)(w + WPN_IDLE) = cycle;
        SfHuntThrow(weapon, true, st);
    }
}

static void SfHuntProjsFrame(float now)
{
    static float lastAt = 0.0f;
    float dt = lastAt > 0.0f && now > lastAt && now - lastAt < 0.2f ? now - lastAt : 0.01f;
    lastAt = now;
    for (size_t i = 0; i < g_sfHuntProjs.size();)
    {
        SfHuntProj& p = g_sfHuntProjs[i];
        if (p.level != g_nav.level || !p.owner || *(int*)p.owner != 0)
        {
            if (p.edict && *(int*)p.edict == 0 && PrivateOf(p.edict) == p.priv)
                F<int>(Vars(p.edict), EV_FLAGS) |= SF_FL_KILLME;
            g_sfHuntProjs.erase(g_sfHuntProjs.begin() + i);
            continue;
        }
        p.vel.z -= p.grav * dt;
        V3 nextPos = p.pos + p.vel * dt;
        TraceResult tr;
        bool hit = !Trace(p.pos, nextPos, p.owner, 0, tr) || tr.flFraction < 1.0f;
        if (hit || now >= p.until)
        {
            float len = Len(p.vel);
            V3 dir = len > 1.0f ? p.vel * (1.0f / len) : V3{ 1, 0, 0 };
            V3 impact = hit ? Vec(tr.vecEndPos) - dir * 8.0f : nextPos;
            if (p.edict && *(int*)p.edict == 0 && PrivateOf(p.edict) == p.priv)
                F<int>(Vars(p.edict), EV_FLAGS) |= SF_FL_KILLME;
            const char* snd = p.bMode ? "weapons/huntgrenade_shootB_exp.wav" : "weapons/huntgrenade_shootA_exp.wav";
            SfFxSpawn(impact, nullptr, snd, 1.0f);
            int spr = g_huntExpSpr[p.tier6 ? 1 : 0][p.bMode ? 1 : 0];
            if (spr && SfLsgFxReady() && g_MessageBegin && g_WriteByte && g_WriteShort && g_WriteCoord && g_MessageEnd)
            {
                g_MessageBegin(4, 23, &impact.x, nullptr);
                g_WriteByte(3);
                g_WriteCoord(impact.x);
                g_WriteCoord(impact.y);
                g_WriteCoord(impact.z);
                g_WriteShort(spr);
                g_WriteByte(22);
                g_WriteByte(20);
                g_WriteByte(2 | 4 | 8);
                g_WriteByte(0);
                g_MessageEnd();
            }
            else
            {
                float a[3] = { impact.x, impact.y, impact.z };
                GunExplosion(a, 24);
            }
            SfLsgBlast(impact, p.owner, p.dmg, p.radius, 350.0f, 140.0f, 0);
            SfDamageObjectAt(impact, dir, p.owner, p.dmg);
            g_sfHuntProjs.erase(g_sfHuntProjs.begin() + i);
            continue;
        }
        p.pos = nextPos;
        if (p.edict && *(int*)p.edict == 0 && PrivateOf(p.edict) == p.priv)
        {
            float pt[3] = { p.pos.x, p.pos.y, p.pos.z };
            ((SfUtilSetOriginFn)(MP_UTIL_SET_ORIGIN + g_mpDelta))(Vars(p.edict), pt);
        }
        i++;
    }
}

// ---------------------------------------------------------------- every frame
// The shared ItemPostFrame: at its entry pev->button still holds the buttons the engine delivered for this
// frame — its own body is what clears IN_ATTACK2 on the skill-check path (0x11528ec6). Stash the raw value
// for the frame tick, then run the original. The stash is aligned with what SfFrame reads: StartFrame(N)
// sees what ItemPostFrame(N-1) left in pev->button, and the stash is that same frame's pre-clear value.
// One ItemPostFrame per player per frame (the active weapon only), so SfFrame consumes it once.
static void __fastcall HookedSfItemPostFrame(void* weapon, void* edx)
{
    __try
    {
        unsigned char* w = (unsigned char*)weapon;
        unsigned char* player = Readable(w + WPN_PLAYER, 4) ? *(unsigned char**)(w + WPN_PLAYER) : nullptr;
        unsigned char* pev = player && Readable(player + 8, 4) ? *(unsigned char**)(player + 8) : nullptr;
        if (pev && Readable(pev + SF_EV_BUTTON + 4, 4) && Readable(pev + EV_CONTAINING_ENTITY, 4))
        {
            int idx = SfIndex(*(void**)(pev + EV_CONTAINING_ENTITY));
            if (idx)
                g_sf[idx].rawButtons = *(int*)(pev + SF_EV_BUTTON);
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
    g_itemPostFrame(weapon, edx);
}

// installs the ItemPostFrame stash; re-runnable for a new mp.dll instance (fresh bytes -> a new trampoline
// replaces any stale one; this instance already hooked -> nothing to do)
static void SfInstallButtonHook()
{
    unsigned char* fn = (unsigned char*)(MP_ITEMPOSTFRAME + g_mpDelta);
    if (!Readable(fn, MP_ITEMPOSTFRAME_LEN) || fn[0] == 0xe9)
        return;
    if (memcmp(fn, MP_ITEMPOSTFRAME_SIG, sizeof(MP_ITEMPOSTFRAME_SIG)))
    {
        Log("mp.dll's ItemPostFrame isn't the expected one; right clicks stay as they are");
        return;
    }
    SfPostFrameFn tramp = (SfPostFrameFn)DetourCdecl(fn, MP_ITEMPOSTFRAME_LEN, (void*)HookedSfItemPostFrame);
    if (!tramp)
        return;
    g_itemPostFrame = tramp;
    Log("ItemPostFrame hooked: the frame tick sees the raw buttons (a right click the server clears)");
}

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
        void* e = SfEdictOf(i);
        if (!e || *(int*)e != 0 || !PrivateOf(e) || !(F<int>(Vars(e), EV_FLAGS) & FL_CLIENT))
        {
            if (s.droneEdict)
                SfDroneRemove(s); // (the player left)
            continue;
        }
        float dt = s.lastFrame > 0 && now > s.lastFrame && now - s.lastFrame < 1.0f ? now - s.lastFrame : 0.0f;
        s.lastFrame = now;
        if (!Alive(e))
        {
            if (s.phase >= 2 || s.lsgLowGravity) // (leaping, hovering or falling: the gravity back; v0.61
                F<float>(Vars(e), SF_EV_GRAVITY) = s.lsgOldGravity > 0.0f ? s.lsgOldGravity : 1.0f; // the leap set it too)
            s.lsgLowGravity = false;
            s.phase = 0;
            s.rawButtons = 0; // (no ItemPostFrame while dead: drop the stash, not a click of the next life)
            s.blastWeapon = nullptr;
            SfBgCrashAbort(e, s);
            SfDroneRemove(s);
            if (s.lsgAtt)
                SfLsgAttachOff(s);
            continue;
        }
        int buttons = F<int>(Vars(e), SF_EV_BUTTON);
        // The ItemPostFrame hook's stash: this frame's buttons as the engine delivered them, before the shared
        // ItemPostFrame cleared IN_ATTACK2 on the skill-check path. Consume it (one ItemPostFrame per frame).
        int raw = s.rawButtons;
        s.rawButtons = 0;
        if ((raw & SF_IN_ATTACK2) && !(buttons & SF_IN_ATTACK2))
        {
            buttons |= SF_IN_ATTACK2; // the server cleared the bit; see the right click anyway
            if (!g_rawClickTold)
            {
                g_rawClickTold = true;
                Log("repulsor: a right click the server cleared is seen anyway now (raw buttons %04x)", raw);
            }
        }
        int pressed = buttons & ~s.buttons;
        s.buttons = buttons;
        void* weapon = nullptr;
        const char* cls = SfActiveClass(e, &weapon);
        __try
        {
            SfLsgFrame(e, s, weapon, SfIsLsg(cls), pressed, now, dt);
            SfBgFrame(e, s, weapon, SfIsGb(cls), pressed, now, dt);
            SfDroneFrame(e, s, SfIsGb(cls) && SfWingmanMode(), !strcmp(cls, "weapon_beamgunle"));
            SfHuntFrame(e, s, weapon, cls, buttons, dt);
            SfGnomeFrame(e, s, weapon, cls, buttons, now, dt);
            SfSatFrame(s, weapon, cls, dt);
            SfAsusasFrame(e, s, weapon, cls, dt);
            SfBdFrame(e, s, weapon, cls, now, dt);
            if (weapon)
                SfIgniteFrame(e, s, weapon, !strcmp(cls, "weapon_hegrenade"), pressed, now);
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            static int faults = 0;
            if (faults++ < 5)
                Log("sci-fi weapons: exception 0x%08lX", GetExceptionCode());
        }
    }
    __try
    {
        SfHuntProjsFrame(now);
        SfGnomeProjsFrame(now);
        SfMinesFrame(now);
        SfSatStrikesFrame(now);
        SfFxFrame(now);
        SfAsusasBallsFrame(now);
        SfLsgRoundsFrame(now);
        SfBdMissilesFrame(now);
        for (size_t k = 0; k < g_sfPulls.size();)
        {
            SfPull& p = g_sfPulls[k];
            if (now >= p.until || !p.owner || *(int*)p.owner != 0)
            {
                g_sfPulls.erase(g_sfPulls.begin() + k);
                continue;
            }
            ForEntitiesNear(p.at, p.radius, [&](void* e) {
                if (!SfEnemy(e, p.owner))
                    return;
                V3 d = p.at - Origin(e);
                float l = Len(d);
                if (l < 24.0f)
                    return;
                float* v = (float*)(Vars(e) + EV_VELOCITY);
                // the launcher's own hold (trace 2026-12-02): "radius 197, pull 800, lifted to the centre" - the
                // z part is the lift that makes it read as a hole rather than a flat pull
                v[0] = d.x / l * 800.0f;
                v[1] = d.y / l * 800.0f;
                v[2] = d.z / l * 800.0f;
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
        if (s.shieldReady && damage >= F<float>(vpev, EV_HEALTH))
        {
            s.shieldReady = false;
            s.shieldBack = now + 60.0f;
            s.hits = 0;
            s.heldSecs = 0;
            SfArea(Origin(victim), victim, ByMode(60, 1000, 1500), 250.0f, 900.0f, 250.0f, 0); // (the shield's own effect: event 7)
            void* w = nullptr;
            if (SfIsGb(SfActiveClass(victim, &w)))
                SfGbEvent(victim, w, GBEV_SHIELD, 0, 0, 0, 0, 0);
            SfSay(victim, "Giga Break: Overflow Shield!");
            return 0;
        }
    }
    void* attacker = attackerPev ? *(void**)((unsigned char*)attackerPev + EV_CONTAINING_ENTITY) : nullptr;
    int ai = attacker && (F<int>((unsigned char*)attackerPev, EV_FLAGS) & FL_CLIENT) ? SfIndex(attacker) : 0;
    if (ai && attacker != victim && damage > 0 && SfIsGb(SfActiveClass(attacker, nullptr)))
        g_sf[ai].hits++;
    return damage;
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
