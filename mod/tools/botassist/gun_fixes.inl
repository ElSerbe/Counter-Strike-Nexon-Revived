// Shared native gun-position/bullet signatures for the gun repairs below.
// Arcana I-VI now use arcana_fixes.inl: native guided damage and properties,
// without the former ordinary-bullet detour or guessed damage.
static const DWORD MP_FIREBULLETS3 = 0x113fc970;
static const float BD_DISTANCE = 8192.0f, BD_RANGE_MOD = 0.98f;
static const int WPN_PLAYER = 0xd0, WPN_CLIP = 0x160, PL_SHARED_RAND = 0xc54, PL_VT_GUNPOS = 0x210 / 4;

typedef float*(__fastcall* GunPositionFn)(void* player, void* edx, float* out);
typedef float*(__fastcall* FireBullets3Fn)(void* player, void* edx, float* out, float sx, float sy, float sz, float dx,
                                           float dy, float dz, float spread, float distance, int penetration,
                                           int bulletType, int damage, float rangeMod, void* pevAttacker, int pistol,
                                           int sharedRand, int zero1, int zero2);

// ---------------------------------------------------------------- more guns whose shots did nothing
// The same missing piece in two more sci-fi guns (the user, 2026-11-20: "it plays the animation and fires nothing"):
//  - Gravity Repulsor (weapon_leapstrikegun, the shop's "Leap Strike Gun"): its PrimaryAttack (0x10e660c0, thiscall)
//    takes a round, plays shoot1/shoot2 and the kick (vfunc 0x2f4 = KickBack 0x11529eb0) and nothing else. Its
//    projectile (leapstrikegun_proj, "-1_exp" sound) has no server code. Each shot now fires a bullet and a small
//    blast where it lands.
//  - Giga Break (weapon_beamgun, the shop's "Beam Gun"): its shot (0x10bab520, called by PrimaryAttack 0x10ba0a40)
//    takes a round, sets the flash and kicks, no bullet; the right click (0x10ba0ff0: shootB1/shootB2 = anims 2/3, or
//    0xb in its charged mode) and the charged left click (anims 9/10) only play animations. Now: bullets, and the right
//    click / charged shots blast where you aim.
// A blast is the game's own: TE_EXPLOSION with its fireball sprite and RadiusDamage (0x114040c0, cdecl x, y, z,
// inflictor, attacker, damage, radius, class to ignore, damage bits), the shooter left out of it.
// Damage per mode, from the game's own numbers (Item data, web/shop/iteminfo.json): Gravity Repulsor 16 / 176 zombie /
// 430 scenario, Giga Break 32 / 680 / 2400 a bullet; the blasts are scaled the same way.
static const DWORD MP_LSG_PRIMARY = 0x10e660c0, MP_BG_PRIMARY = 0x10ba0a40, MP_BG_SECONDARY = 0x10ba0ff0;
static const DWORD MP_RADIUS_DAMAGE = 0x114040c0, MP_FIREBALL_SPRITE = 0x122070c4;
static const int WPN_NEXT_PRIMARY = 0x134, WPN_NEXT_SECONDARY = 0x13c, PL_EV_WEAPONANIM = 0x248;
static const int BULLET_50AE = 13, BULLET_762 = 0xb;
typedef void(__fastcall* WeaponFn)(void* weapon, void* edx);
typedef void (*RadiusDamageFn)(float x, float y, float z, void* inflictor, void* attacker, float damage, float radius,
                               int ignoreClass, int bits);
static WeaponFn g_lsgPrimary, g_bgPrimary, g_bgSecondary;
// scifi_weapons.inl: what the shots do besides the bullet (pulses, swings, Overflow...)
static void SfLsgShot(void* player, void* weapon, const float* hit, void* directTarget);
static bool SfLsgWatchClick();
static void SfBgPrimary(void* player, void* weapon, bool normalShot, int anim, bool burst);
static void SfBgSecondary(void* player, void* weapon, int anim);
static bool ZombieMode(int mode);
static bool CoopMode();

// the weapon's number for the mode being played: scenario (co-op) modes, zombie modes, the others
static float ByMode(float pvp, float zombie, float scenario)
{
    return CoopMode() ? scenario : ZombieMode(GameMode()) ? zombie : pvp;
}

// the first shots of each fixed gun are logged step by step (2026-11-20: the server closed on the Gravity Repulsor's
// first shot and the log said nothing), so the next test shows the step it stops at
static int g_gunSteps = 0;
static void GunStep(const char* what, const char* step)
{
    if (g_gunSteps < 60)
    {
        g_gunSteps++;
        Log("gun fix step: %s: %s", what, step);
    }
    CrashWatchArm(); // crash_watch.inl: the exceptions of the next seconds go to the log
}

static void AimVectors(unsigned char* pev, float* fwd)
{
    float p = (*(float*)(pev + EV_VANGLE) + *(float*)(pev + EV_PUNCHANGLE)) / RAD;
    float y = (*(float*)(pev + EV_VANGLE + 4) + *(float*)(pev + EV_PUNCHANGLE + 4)) / RAD;
    fwd[0] = cosf(p) * cosf(y);
    fwd[1] = cosf(p) * sinf(y);
    fwd[2] = -sinf(p);
}

// one bullet from the player holding `weapon` where it aims; `hit` gets where the aim line ends (for a blast)
static bool GunBullet(void* weapon, float spread, int damage, int penetration, int bullet, float* hit, void** directTarget = nullptr)
{
    unsigned char* player = *(unsigned char**)((unsigned char*)weapon + WPN_PLAYER);
    if (!player || !Readable(player, PL_SHARED_RAND + 4))
        return false;
    void** vt = *(void***)player;
    unsigned char* pev = *(unsigned char**)(player + 8);
    if (!vt || !Readable(vt + PL_VT_GUNPOS, 4) || !pev)
        return false;
    float src[3] = { 0, 0, 0 }, out[3], fwd[3];
    GunStep("bullet", "gun position");
    ((GunPositionFn)vt[PL_VT_GUNPOS])(player, nullptr, src);
    AimVectors(pev, fwd);
    GunStep("bullet", "FireBullets3");
    if (damage > 0) // (0: only where the aim lands, for a weapon whose round is its explosion)
        ((FireBullets3Fn)(MP_FIREBULLETS3 + g_mpDelta))(player, nullptr, out, src[0], src[1], src[2], fwd[0], fwd[1],
                                                       fwd[2], spread, BD_DISTANCE, penetration, bullet, damage,
                                                       BD_RANGE_MOD, pev, 0, *(int*)(player + PL_SHARED_RAND), 0, 0);
    GunStep("bullet", "fired");
    if (hit)
    {
        GunStep("bullet", "trace for the blast");
        TraceResult tr;
        V3 from = Vec(src), dir = Vec(fwd);
        Trace(from, from + dir * BD_DISTANCE, *(void**)(pev + EV_CONTAINING_ENTITY), 0, tr);
        if (directTarget)
            *directTarget = tr.pHit;
        V3 end = Vec(tr.vecEndPos) - dir * 12.0f; // a little off the wall, so the blast isn't inside it
        hit[0] = end.x, hit[1] = end.y, hit[2] = end.z;
    }
    return true;
}

// the explosion sprite alone: the launcher weapons' own area damage is SfBlast (scifi_weapons.inl), which
// does not fall off with distance the way RadiusDamage does
static void GunExplosion(const float* at, int scale)
{
    GunStep("blast", "explosion message");
    if (scale > 0 && g_MessageBegin && g_WriteByte && g_WriteShort && g_WriteCoord && g_MessageEnd) // 0: no sprite
    {
        g_MessageBegin(4 /* MSG_PVS */, 23 /* SVC_TEMPENTITY */, at, nullptr);
        g_WriteByte(3); // TE_EXPLOSION
        g_WriteCoord(at[0]);
        g_WriteCoord(at[1]);
        g_WriteCoord(at[2]);
        g_WriteShort(*(int*)(MP_FIREBALL_SPRITE + g_mpDelta));
        g_WriteByte(scale);
        g_WriteByte(15);
        g_WriteByte(0);
        g_WriteByte(0); // CSO's TE_EXPLOSION has one more byte than Half-Life's (the drums' blast 0x11479fc0 writes 4
                        // after the sprite). Without it the client dropped the match: "CL_ParseServerMessage: Bad
                        // server message" (2026-11-20, the Gravity Repulsor's first shot, twice)
        g_MessageEnd();
    }
}

// the game's explosion at `at`: sprite, sound, damage around; the shooter (attackerPev) isn't hurt by his own blast
// Both the native post-frame button cache and entvars can dispatch attacks.
// Mask the same bits in both, then restore the original inputs after native
// processing so simultaneous fire cannot bypass the repaired priority.
struct RepairInputMask { int* pev; int* cached; int bits,pevBits,cachedBits; };
static RepairInputMask RepairMaskButtons(void* player,bool client,int bits)
{
    RepairInputMask m={};m.bits=bits;
    auto p=(unsigned char*)player;
    if(!p||!Readable(p+8,4))return m;
    auto v=F<unsigned char*>(p,8);int off=client?0x470:0xec4;
    if(v&&Readable(v+0x1a4,4)){m.pev=(int*)(v+0x1a4);m.pevBits=*m.pev&bits;*m.pev&=~bits;}
    if(Readable(p+off,4)){m.cached=(int*)(p+off);m.cachedBits=*m.cached&bits;*m.cached&=~bits;}
    return m;
}
static void RepairRestoreButtons(const RepairInputMask& m)
{
    if(m.pev)*m.pev=(*m.pev&~m.bits)|m.pevBits;
    if(m.cached)*m.cached=(*m.cached&~m.bits)|m.cachedBits;
}
static int RepairPredictedButtons(void* weapon)
{
    auto p=F<unsigned char*>((unsigned char*)weapon,0xd0);
    if(!p||!Readable(p+0x470,4))return 0;
    auto v=F<unsigned char*>(p,8);
    return F<int>(p,0x470)|(v&&Readable(v+0x1a4,4)?F<int>(v,0x1a4):0);
}

static void GunBlast(const float* at, unsigned char* attackerPev, float damage, float radius, int scale,
                     unsigned char* excludedPev = nullptr)
{
    GunExplosion(at, scale);
    if (damage <= 0.0f) return;
    GunStep("blast", "RadiusDamage");
    float take = *(float*)(attackerPev + EV_TAKEDAMAGE);
    const float excludedTake = excludedPev ? F<float>(excludedPev, EV_TAKEDAMAGE) : 0.0f;
    F<float>(attackerPev, EV_TAKEDAMAGE) = 0;
    if (excludedPev)
        F<float>(excludedPev, EV_TAKEDAMAGE) = 0;
    __try
    {
        ((RadiusDamageFn)(MP_RADIUS_DAMAGE + g_mpDelta))(at[0], at[1], at[2], attackerPev, attackerPev, damage, radius, 0,
                                                         0x1000000 /* the barrels' and grenades' blast bit */);
    }
    __finally
    {
        F<float>(attackerPev, EV_TAKEDAMAGE) = take;
        if (excludedPev)
            F<float>(excludedPev, EV_TAKEDAMAGE) = excludedTake;
    }
    GunStep("blast", "done");
}

static unsigned char* WeaponOwnerPev(void* weapon)
{
    unsigned char* player = *(unsigned char**)((unsigned char*)weapon + WPN_PLAYER);
    return player && Readable(player + 8, 4) ? *(unsigned char**)(player + 8) : nullptr;
}

static void GunFixFault(const char* what, DWORD code)
{
    static int faults = 0;
    if (faults++ < 5)
        Log("%s: exception 0x%08lX firing its shot", what, code);
}

static void __fastcall HookedLsgPrimary(void* weapon, void* edx)
{
    int clip = Readable((unsigned char*)weapon + WPN_CLIP, 4) ? *(int*)((unsigned char*)weapon + WPN_CLIP) : 0;
    GunStep("Gravity Repulsor", "the game's PrimaryAttack");
    g_lsgPrimary(weapon, edx);
    GunStep("Gravity Repulsor", "back from it");
    __try
    {
        float hit[3];
        void* directTarget = nullptr;
        unsigned char* pev = WeaponOwnerPev(weapon);
        void* player = pev ? *(void**)(pev + EV_CONTAINING_ENTITY) : nullptr;
        if (pev && *(int*)((unsigned char*)weapon + WPN_CLIP) < clip && GunBullet(weapon, 0.012f, 0, 0, BULLET_50AE, hit, &directTarget))
            SfLsgShot(player, weapon, hit, directTarget); // the anti-gravity round: its explosion, with the game's own numbers
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        GunFixFault("Gravity Repulsor", GetExceptionCode());
    }
}

// The native Beta routine polls +0xec4 every frame. Keep a successful
// activation latched until either button is released, even if Beta expires.
static WeaponFn g_gbActivateBeta;
static void* g_gbHeldBeta[33];
static constexpr int GB_ATTACK_CHORD = 0x801, GB_PLAYER_BUTTONS = 0xec4, GB_PEV_BUTTONS = 0x1a4;
static constexpr int GB_SPECIAL_AMMO = 0x168, GB_OVERFLOW_STATE = 0x1c0, GB_OVERFLOW_BETA = 2;
static constexpr int GB_BETA_COST = 100;
static constexpr float GB_BETA_DURATION = 7.0f;

static int GbHeldChordOwner(void* weapon)
{
    auto owner = F<unsigned char*>(static_cast<unsigned char*>(weapon), WPN_PLAYER);
    if (!owner || !g_IndexOfEdict)
        return 0;
    auto pev = F<unsigned char*>(owner, 8);
    if (!pev)
        return 0;
    const int index = g_IndexOfEdict(F<void*>(pev, EV_CONTAINING_ENTITY));
    if (index <= 0 || index >= 33)
        return 0;
    const int rawButtons = F<int>(pev, GB_PEV_BUTTONS);
    const int attackButtons = F<int>(owner, GB_PLAYER_BUTTONS);
    if ((rawButtons & GB_ATTACK_CHORD) == GB_ATTACK_CHORD ||
        (attackButtons & GB_ATTACK_CHORD) == GB_ATTACK_CHORD)
        return index;
    g_gbHeldBeta[index] = nullptr;
    return 0;
}

static bool GbBetaConsumesInput(void* weapon)
{
    if (!g_gbActivateBeta)
        return false;
    return GbHeldChordOwner(weapon) != 0;
}

static void __fastcall HookedGbActivateBeta(void* weapon, void* edx)
{
    const int index = GbHeldChordOwner(weapon);
    if (index && g_gbHeldBeta[index] == weapon)
        return;

    auto w = static_cast<unsigned char*>(weapon);
    const int charge = F<int>(w, GB_SPECIAL_AMMO);
    const int state = F<int>(w, GB_OVERFLOW_STATE);
    if (index && charge >= GB_BETA_COST)
    {
        // The item dispatcher can filter one attack bit before native PostFrame.
        // The entity button field still contains the complete input.
        auto owner = F<unsigned char*>(w, WPN_PLAYER);
        int& buttons = F<int>(owner, GB_PLAYER_BUTTONS);
        const int savedChord = buttons & GB_ATTACK_CHORD;
        buttons |= GB_ATTACK_CHORD;
        g_gbActivateBeta(weapon, edx);
        buttons = (buttons & ~GB_ATTACK_CHORD) | savedChord;
    }
    else
        g_gbActivateBeta(weapon, edx);

    if (index && state != GB_OVERFLOW_BETA && F<int>(w, GB_OVERFLOW_STATE) == GB_OVERFLOW_BETA)
    {
        g_gbHeldBeta[index] = weapon;
        Log("Giga Break: Overflow-Beta activated, charge %d -> %d", charge, F<int>(w, GB_SPECIAL_AMMO));
    }
}

// The game looks at the two buttons only when an attack is due (its attacks and its WeaponIdle), so pressing both while the last
// swing or shot was recovering did nothing: spamming them, Overflow-Beta hardly ever came (#326). Here it's every frame.
static void GbChordFrame(void* weapon)
{
    auto w = static_cast<unsigned char*>(weapon);
    if (!g_gbActivateBeta || F<int>(w, GB_SPECIAL_AMMO) < GB_BETA_COST || F<int>(w, GB_OVERFLOW_STATE) || F<int>(w, 0x11c) /* reloading */)
        return;
    if (GbHeldChordOwner(weapon))
        HookedGbActivateBeta(weapon, nullptr);
}

static void __fastcall HookedBgPrimary(void* weapon, void* edx)
{
    if (GbBetaConsumesInput(weapon))
    {
        HookedGbActivateBeta(weapon, edx);
        return;
    }
    unsigned char* w = (unsigned char*)weapon;
    int clip = Readable(w + WPN_CLIP, 4) ? *(int*)(w + WPN_CLIP) : 0;
    float next = Readable(w + WPN_NEXT_PRIMARY, 4) ? *(float*)(w + WPN_NEXT_PRIMARY) : 0;
    GunStep("Giga Break", "the game's PrimaryAttack");
    g_bgPrimary(weapon, edx);
    GunStep("Giga Break", "back from it");
    __try
    {
        unsigned char* pev = WeaponOwnerPev(weapon);
        if (!pev)
            return;
        int anim = *(int*)(pev + PL_EV_WEAPONANIM);
        bool shot = *(int*)(w + WPN_CLIP) < clip;
        bool burst = !shot && *(float*)(w + WPN_NEXT_PRIMARY) != next && (anim == 9 || anim == 10);
        if (shot || burst)
            SfBgPrimary(*(void**)(pev + EV_CONTAINING_ENTITY), weapon, shot, anim, burst);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        GunFixFault("Giga Break", GetExceptionCode());
    }
}

static void __fastcall HookedBgSecondary(void* weapon, void* edx)
{
    if (GbBetaConsumesInput(weapon))
    {
        HookedGbActivateBeta(weapon, edx);
        return;
    }
    unsigned char* w = (unsigned char*)weapon;
    const float next = F<float>(w, WPN_NEXT_SECONDARY);
    const int crashPhase = F<int>(w, 0x178);
    g_bgSecondary(weapon, edx);
    __try
    {
        unsigned char* pev = WeaponOwnerPev(weapon);
        if (!pev)
            return;
        if (crashPhase == 0 && F<int>(w, 0x178) == 1)
            SfBgSecondary(F<void*>(pev, EV_CONTAINING_ENTITY), weapon, 0xb);
        else if (F<float>(w, WPN_NEXT_SECONDARY) != next)
            SfBgSecondary(F<void*>(pev, EV_CONTAINING_ENTITY), weapon, F<int>(pev, PL_EV_WEAPONANIM));
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        GunFixFault("Giga Break (right click)", GetExceptionCode());
    }
}

static void* DetourChecked(DWORD addr, const unsigned char* code, int len, void* hook, const char* what)
{
    unsigned char* fn = (unsigned char*)(addr + g_mpDelta);
    if (!Readable(fn, len) || fn[0] == 0xe9)
        return nullptr;
    if (memcmp(fn, code, len))
    {
        Log("%s: mp.dll isn't the expected one, left as it is", what);
        return nullptr;
    }
    return DetourCdecl(fn, len, hook);
}

static const unsigned char GB_PROP_GET_PROLOGUE[] = { 0x55, 0x8b, 0xec, 0x6a, 0xff };
using GbPropGet = float(__fastcall*)(const unsigned char* property, void* edx, int index);
static GbPropGet g_gbServerProp, g_gbClientProp;
static DWORD g_gbClientDelta;

// Both modules register an active value vector at +0x1c and keep a separate
// copy of the constructor defaults at +0x28. Offline entries can lose the active vector.
static const float* GbRegisteredDefault(const unsigned char* property, int index)
{
    if (index < 0)
        return nullptr;
    const auto vectors = reinterpret_cast<const DWORD*>(property);
    if (vectors[0x1c / 4] != vectors[0x20 / 4])
        return nullptr;
    const DWORD begin = vectors[0x28 / 4], end = vectors[0x2c / 4];
    if (!begin || end <= begin || static_cast<DWORD>(index) >= (end - begin) / sizeof(float))
        return nullptr;
    return reinterpret_cast<const float*>(begin) + index;
}

// A weapon that borrows another's code but has a smaller property table of its own reads past its end: Dual Uzi W
// (CDualUziW loads its own table in vfunc 0x2d4 and fires with CDualUzi's 0x10c7d130) closed the game in the zombie
// modes. A property that isn't there is 0, the getter's own answer to a wrong index.
static float PropOrZero(GbPropGet get, const unsigned char* property, void* edx, int index, const char* where)
{
    __try
    {
        return get(property, edx, index);
    }
    __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH)
    {
        static int faults = 0;
        if (faults++ < 5)
            Log("weapon properties: one that doesn't exist was read (%s), taken as 0", where);
        return 0.0f;
    }
}

static float __fastcall HookedGbServerProp(const unsigned char* property, void* edx, int index)
{
    const DWORD caller = reinterpret_cast<DWORD>(_ReturnAddress()) - g_mpDelta;
    // Beta's readiness check and debit use the same full-gauge cost.
    if (caller == 0x10bab880 || caller == 0x10baba42)
        return GB_BETA_COST;
    if (caller == 0x10bab9be)
        return GB_BETA_DURATION;
    // Shared Primary/Secondary/PostFrame and their shot, charge and Crash helpers.
    const bool giga = (caller >= 0x10ba0a40 && caller < 0x10ba1cd0) ||
                      (caller >= 0x10bab520 && caller < 0x10babd00);
    const float* registered = giga ? GbRegisteredDefault(property, index) : nullptr;
    const float value = registered ? *registered : PropOrZero(g_gbServerProp, property, edx, index, "mp.dll");
    if (!(value > 0.0f))
    {
        switch (caller)
        {
        case 0x10ba15e0: return 2.5f; // Alpha duration
        case 0x10ba1316: case 0x10ba13b1: case 0x10ba1486: case 0x10babc74: return 0.4f; // Crash descent time
        case 0x10ba14c7: return 0.2f; // Crash minimum airtime
        case 0x10babc35: return 500.0f; // Crash descent speed
        case 0x10babab3: return 0.8f; // Crash landing recovery
        }
    }
    return value;
}

static float __fastcall HookedGbClientProp(const unsigned char* property, void* edx, int index)
{
    const DWORD caller = reinterpret_cast<DWORD>(_ReturnAddress()) - g_gbClientDelta;
    switch (caller)
    {
    case 0x1f7e840: case 0x1f7ea1b: return GB_BETA_COST;
    case 0x1f7e97e: case 0x1f7e9c9: case 0x1f72aeb: return GB_BETA_DURATION;
    }

    // The client has separate native routines for predicting the weapon and drawing its effects.
    const bool giga = (caller >= 0x1f71b00 && caller < 0x1f72f00) ||
                      (caller >= 0x1f7e810 && caller < 0x1f7ecde) ||
                      (caller >= 0x2564420 && caller <= 0x2565083);
    const float* registered = giga ? GbRegisteredDefault(property, index) : nullptr;
    const float value = registered ? *registered : PropOrZero(g_gbClientProp, property, edx, index, "client.dll");
    if (!(value > 0.0f))
    {
        switch (caller)
        {
        case 0x1f7e942: case 0x1f7e960: return 0.3f;
        case 0x1f726d4: case 0x1f72b06: return 2.5f;
        case 0x1f7ea83: return 0.8f;
        case 0x1f7ec05: return 500.0f;
        case 0x1f7ec44: return 0.4f;
        }
    }
    return value;
}

static WeaponFn g_gbClientPrimary, g_gbClientSecondary;

static bool GbClientHoldingChord(void* weapon)
{
    auto owner = F<unsigned char*>(static_cast<unsigned char*>(weapon), WPN_PLAYER);
    return owner && (F<int>(owner, 0x470) & GB_ATTACK_CHORD) == GB_ATTACK_CHORD;
}

static void __fastcall HookedGbClientPrimary(void* weapon, void* edx)
{
    if (!GbClientHoldingChord(weapon))
        g_gbClientPrimary(weapon, edx);
}

static void __fastcall HookedGbClientSecondary(void* weapon, void* edx)
{
    if (!GbClientHoldingChord(weapon))
        g_gbClientSecondary(weapon, edx);
}

using GbClientEvent = void(__cdecl*)(const unsigned char* args, int weaponId);
static GbClientEvent g_gbClientEvent;
static constexpr int GB_EVENT_BETA = 6;
static constexpr int GB_EVENT_PLAYER_LIMIT = 64;
static constexpr DWORD GB_BETA_EFFECT_REPLAY_MS = 2500;

struct GbBetaEffectReplay
{
    DWORD timestamp = 0;
    bool received = false;

    bool FirstEvent(DWORD now)
    {
        if (received && now - timestamp < GB_BETA_EFFECT_REPLAY_MS)
            return false;
        timestamp = now;
        received = true;
        return true;
    }
};
static GbBetaEffectReplay g_gbBetaEffects[GB_EVENT_PLAYER_LIMIT];
static GbBetaEffectReplay g_gbBetaAnimation;
using GbClientAnim = void(__fastcall*)(void*, void*, int, int);
static GbClientAnim g_gbClientAnim;

static void __fastcall HookedGbClientAnim(void* weapon, void* edx, int sequence, int body)
{
    // Sequence 6 has frame-zero sprite and sound events. Prediction can replay
    // this call for the same Beta command even after the world effect is filtered.
    if (sequence == 6 && !g_gbBetaAnimation.FirstEvent(GetTickCount()))
    {
        static unsigned reports = 0;
        if (reports++ < 4)
            Log("Giga Break: duplicate Beta activation animation suppressed");
        return;
    }
    g_gbClientAnim(weapon, edx, sequence, body);
}

// Native event 5 uses the target's current render origin and rejects stale
// entity message numbers. Scenario brush targets can have neither an updated
// studio origin nor a fresh message, so supply the confirmed surface hit for
// the duration of the original renderer only.
static void GbClientObstacleEvent(int weaponId, int shooter, int target, V3 origin, V3 angles, V3 point)
{
    if (!g_gbClientEvent || (weaponId != 725 && weaponId != 726) ||
        shooter < 1 || shooter > 32 || target <= 0 ||
        !std::isfinite(point.x) || !std::isfinite(point.y) || !std::isfinite(point.z))
        return;
    using GetEntity = unsigned char*(__cdecl*)(int);
    auto get = *(GetEntity*)(0x3a83a70 + g_gbClientDelta);
    auto context = *(void**)(0x3b45a3c + g_gbClientDelta);
    if (!get || !context || !Readable(context, 4)) return;
    auto table = *(void***)context;
    if (!Readable(table + 0x1a4/4, 4) || !table[0x1a4/4]) return;
    auto entity = get(target);
    if (!entity || !Readable(entity, 0xc88)) {
        // A brush may be absent from the client entity list. The renderer
        // only reads the target's message stamp and endpoint; use the
        // shooter's temporary render origin if necessary.
        target = shooter;
        entity = get(target);
    }
    if (!entity || !Readable(entity, 0xc88)) return;
    struct EventArgs {
        int flags, entindex;
        V3 origin, angles, velocity;
        int ducking;
        float fparam1, fparam2;
        int iparam1, iparam2, bparam1, bparam2;
    };
    static_assert(sizeof(EventArgs)==0x48,"native event argument layout");
    EventArgs event = {};
    event.entindex=shooter; event.origin=origin; event.angles=angles;
    event.iparam1=target; event.bparam2=5;
    int savedMessage=F<int>(entity,0x2e0);
    V3 savedOrigin=F<V3>(entity,0xc7c);
    using MessageNumber = int(__fastcall*)(void*,void*);
    __try {
        F<int>(entity,0x2e0)=((MessageNumber)table[0x1a4/4])(context,nullptr);
        F<V3>(entity,0xc7c)=point;
        g_gbClientEvent((const unsigned char*)&event,weaponId);
    } __finally {
        F<int>(entity,0x2e0)=savedMessage;
        F<V3>(entity,0xc7c)=savedOrigin;
    }
}

static void __cdecl HookedGbClientEvent(const unsigned char* args, int weaponId)
{
    // Event 6 creates an additive floor model. Local prediction and server playback
    // can deliver the same start more than once, so admit one copy per player.
    if ((weaponId == 725 || weaponId == 726) && args &&
        *reinterpret_cast<const int*>(args + 0x44) == GB_EVENT_BETA)
    {
        const unsigned player = static_cast<unsigned>(*reinterpret_cast<const int*>(args + 4)) - 1;
        if (player < GB_EVENT_PLAYER_LIMIT && !g_gbBetaEffects[player].FirstEvent(GetTickCount()))
        {
            static unsigned reports = 0;
            if (reports < 4)
            {
                ++reports;
                Log("Giga Break: duplicate Beta activation effect suppressed for player %u", player + 1);
            }
            return;
        }
    }
    g_gbClientEvent(args, weaponId);
}

static void FixGigaBreakClient(HMODULE client)
{
    char ini[MAX_PATH];
    snprintf(ini, sizeof(ini), "%sbotassist.ini", g_dir);
    if (!GetPrivateProfileIntA("BotAssist", "SciFiGunFixes", 1, ini))
        return;
    const DWORD delta = reinterpret_cast<DWORD>(client) - 0x1900000;
    auto getter = reinterpret_cast<unsigned char*>(0x1e4d290 + delta);
    if (!Readable(getter, sizeof(GB_PROP_GET_PROLOGUE)) ||
        memcmp(getter, GB_PROP_GET_PROLOGUE, sizeof(GB_PROP_GET_PROLOGUE)))
        return;
    g_gbClientDelta = delta;
    g_gbClientProp = reinterpret_cast<GbPropGet>(
        DetourCdecl(getter, sizeof(GB_PROP_GET_PROLOGUE), reinterpret_cast<void*>(HookedGbClientProp)));
    if (!g_gbClientProp)
        return;

    const unsigned char primaryPrologue[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x0c };
    const unsigned char secondaryPrologue[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x08 };
    auto primary = reinterpret_cast<unsigned char*>(0x1f71b00 + delta);
    auto secondary = reinterpret_cast<unsigned char*>(0x1f720e0 + delta);
    if (Readable(primary, sizeof(primaryPrologue)) && !memcmp(primary, primaryPrologue, sizeof(primaryPrologue)))
        g_gbClientPrimary = reinterpret_cast<WeaponFn>(
            DetourCdecl(primary, sizeof(primaryPrologue), reinterpret_cast<void*>(HookedGbClientPrimary)));
    if (Readable(secondary, sizeof(secondaryPrologue)) &&
        !memcmp(secondary, secondaryPrologue, sizeof(secondaryPrologue)))
        g_gbClientSecondary = reinterpret_cast<WeaponFn>(
            DetourCdecl(secondary, sizeof(secondaryPrologue), reinterpret_cast<void*>(HookedGbClientSecondary)));
    const unsigned char eventPrologue[] = { 0x55, 0x8b, 0xec, 0x83, 0xe4, 0xf8 };
    auto event = reinterpret_cast<unsigned char*>(0x2564420 + delta);
    if (Readable(event, sizeof(eventPrologue)) && !memcmp(event, eventPrologue, sizeof(eventPrologue)))
        g_gbClientEvent = reinterpret_cast<GbClientEvent>(
            DetourCdecl(event, sizeof(eventPrologue), reinterpret_cast<void*>(HookedGbClientEvent)));
    if (g_gbClientEvent)
        Log("Giga Break and LE revision 6: one Beta activation effect per player");

    const unsigned char animationPrologue[] = { 0x55, 0x8b, 0xec, 0x56, 0x8b, 0xf1 };
    auto animation = reinterpret_cast<unsigned char*>(0x1f72640 + delta);
    if (Readable(animation, sizeof(animationPrologue)) &&
        !memcmp(animation, animationPrologue, sizeof(animationPrologue)))
        g_gbClientAnim = reinterpret_cast<GbClientAnim>(
            DetourCdecl(animation, sizeof(animationPrologue), reinterpret_cast<void*>(HookedGbClientAnim)));
    if (g_gbClientAnim)
        Log("Giga Break and LE revision 7: single Beta activation animation");
}

static void FixSciFiGuns()
{
    char ini[MAX_PATH];
    snprintf(ini, sizeof(ini), "%sbotassist.ini", g_dir);
    if (!GetPrivateProfileIntA("BotAssist", "SciFiGunFixes", 1, ini))
    {
        Log("guns: Gravity Repulsor and Giga Break left as they are (SciFiGunFixes=0 in botassist.ini)");
        return;
    }
    if (!g_gbServerProp)
    {
        g_gbServerProp = reinterpret_cast<GbPropGet>(
            DetourChecked(0x106444d0, GB_PROP_GET_PROLOGUE, sizeof(GB_PROP_GET_PROLOGUE),
                          reinterpret_cast<void*>(HookedGbServerProp), "Giga Break property defaults"));
    }
    if (g_gbServerProp && !g_gbActivateBeta)
    {
        const unsigned char activate[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x08 };
        g_gbActivateBeta = reinterpret_cast<WeaponFn>(
            DetourChecked(0x10bab850, activate, sizeof(activate),
                          reinterpret_cast<void*>(HookedGbActivateBeta), "Giga Break Overflow-Beta"));
        if (g_gbActivateBeta)
            Log("Giga Break and LE revision 4: exclusive Beta input and Crash timing");
    }
    const unsigned char lsg[] = { 0x55, 0x8b, 0xec, 0x83, 0xe4, 0xf8 }; // push ebp; mov ebp, esp; and esp, -8
    const unsigned char bg1[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x0c }; // push ebp; mov ebp, esp; sub esp, 0xc
    const unsigned char bg2[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x08 }; // ... sub esp, 8
    if (!g_lsgPrimary)
        g_lsgPrimary = (WeaponFn)DetourChecked(MP_LSG_PRIMARY, lsg, sizeof(lsg), (void*)HookedLsgPrimary, "Gravity Repulsor");
    if (g_lsgPrimary && !SfLsgWatchClick())
        Log("guns: Gravity Repulsor: its right click isn't watched");
    if (!g_bgPrimary)
        g_bgPrimary = (WeaponFn)DetourChecked(MP_BG_PRIMARY, bg1, sizeof(bg1), (void*)HookedBgPrimary, "Giga Break");
    if (!g_bgSecondary)
        g_bgSecondary = (WeaponFn)DetourChecked(MP_BG_SECONDARY, bg2, sizeof(bg2), (void*)HookedBgSecondary, "Giga Break");
    Log("guns: Gravity Repulsor %s, Giga Break %s (their shots had no bullet)", g_lsgPrimary ? "fires" : "left as it is",
        g_bgPrimary && g_bgSecondary ? "fires (right click: blast)" : "left as it is");
}

// ---------------------------------------------------------------- in-game prices ($)
// A buy asks the game rules for the price: vfunc 0x400, the same function in every mode's rules (0x11414a10,
// thiscall rules, player, InGameID; it returns the engine's price, [0x121d3ce8]() vfunc 0xf0(id)); BuyWeapon 0x113eb3a0
// then compares it with the money (0x114b76d0). The user (2026-11-20): the strongest weapons were too cheap to equip
// in a match. botassist detours 0x11414a10: the weapons of botassist_prices.txt (InGameID = Item.csv's 6th column) cost
// their factor times the game's price, or the dollars given, up to its "cap" (never less than the game's price).
// (The first version wrote the item record's first field: that is the InGameID, not the price. Fixed the same day.)
static const DWORD MP_RULES_ITEM_PRICE = 0x11414a10;
typedef int(__fastcall* ItemPriceFn)(void* rules, void* edx, void* player, int inGameId);
static ItemPriceFn g_itemPrice;
struct GunPrice
{
    float factor; // > 0: times the game's price
    int dollars;  // else this price
};
static std::map<int, GunPrice> g_gunPrices;
static int g_gunPriceCap = 16000;

static void ReadGunPrices()
{
    char path[MAX_PATH];
    snprintf(path, sizeof(path), "%sbotassist_prices.txt", g_dir);
    FILE* f = fopen(path, "r");
    if (!f)
        return;
    char line[256];
    while (fgets(line, sizeof(line), f))
    {
        char* c = strchr(line, ';');
        if (c)
            *c = 0;
        int id = 0;
        char val[64] = "";
        if (sscanf(line, " cap %d", &g_gunPriceCap) == 1)
            continue;
        if (sscanf(line, " %d %63s", &id, val) != 2 || id <= 0)
            continue;
        GunPrice p = { 0, 0 };
        if (val[0] == 'x' || val[0] == 'X')
            p.factor = (float)atof(val + 1);
        else
            p.dollars = atoi(val);
        if (p.factor > 0 || p.dollars > 0)
            g_gunPrices[id] = p;
    }
    fclose(f);
}

// The buy menu (the user, 2026-11-21: "the prices aren't updated in the buy menu"): mp.dll's engine function 163
// ([0x121d3ce8]) returns hw.dll's IGBuyMenuMgr (its instance at hw [0x3f25314]); its vfunc 0xf0 (0x2542f40) is the price
// mp.dll's rules read: Find(id) 0x2542650 gives the record's index, Record(index) 0x2541e90 the record, price at +0x18.
// The buy menu reads the same manager, so botassist writes the new prices into the records themselves (the
// Watcher thread, from the first map on, again if the records are reloaded): the menu shows what the buy charges.
// Then HookedItemPrice leaves those weapons alone (the price it gets is already the new one).
static const DWORD HW_IMAGE_BASE = 0x1d00000, HW_BUYMENU_MGR = 0x3f25314, HW_BUYMENU_PRICE = 0x2542f40,
                   HW_BUYMENU_FIND = 0x2542650, HW_BUYMENU_RECORD = 0x2541e90;
static const int BUYREC_PRICE = 0x18;
typedef int(__fastcall* BmFindFn)(void* mgr, void* edx, int id);
typedef unsigned char*(__fastcall* BmRecordFn)(void* mgr, void* edx, int index);
static CRITICAL_SECTION g_menuPriceLock;
static std::map<int, int> g_menuPriceGame, g_menuPriceSet; // InGameID -> the game's price / the price written
static volatile bool g_gunPricesRead = false;

static int GunPriceFor(int id, int gamePrice)
{
    auto it = g_gunPrices.find(id);
    if (it == g_gunPrices.end() || gamePrice <= 0)
        return gamePrice;
    int want = it->second.factor > 0 ? (int)(gamePrice * it->second.factor) : it->second.dollars;
    return (std::max)((std::min)(want, g_gunPriceCap), gamePrice);
}

static void FixBuyMenuPrices() // Watcher thread, every 0.5 s
{
    static bool checked = false, ok = false;
    static DWORD delta = 0;
    if (!g_gunPricesRead)
        return;
    if (!checked)
    {
        HMODULE hw = GetModuleHandleA("hw.dll");
        if (!hw)
            return;
        checked = true;
        delta = (DWORD)hw - HW_IMAGE_BASE;
        static const unsigned char kPrice[] = { 0x55, 0x8b, 0xec, 0x56, 0xff, 0x75, 0x08, 0x8b, 0xf1, 0xe8 };
        unsigned char* f = (unsigned char*)(HW_BUYMENU_PRICE + delta);
        ok = Readable(f, sizeof(kPrice)) && !memcmp(f, kPrice, sizeof(kPrice));
        InitializeCriticalSection(&g_menuPriceLock);
        Log("prices: buy menu %s", ok ? "found (its records get the new prices)" : "not this hw.dll: only the buy is charged them");
    }
    void* mgr = ok ? *(void**)(HW_BUYMENU_MGR + delta) : nullptr;
    if (!mgr || !Readable(mgr, 4))
        return;
    __try
    {
        for (auto& gp : g_gunPrices)
        {
            int id = gp.first;
            int index = ((BmFindFn)(HW_BUYMENU_FIND + delta))(mgr, nullptr, id);
            if (index == -1)
                continue;
            unsigned char* rec = ((BmRecordFn)(HW_BUYMENU_RECORD + delta))(mgr, nullptr, index);
            if (!rec || !Readable(rec + BUYREC_PRICE, 4))
                continue;
            int cur = *(int*)(rec + BUYREC_PRICE);
            EnterCriticalSection(&g_menuPriceLock);
            auto set = g_menuPriceSet.find(id);
            bool mine = set != g_menuPriceSet.end() && set->second == cur;
            if (!mine)
            {
                int want = GunPriceFor(id, cur);
                g_menuPriceGame[id] = cur;
                g_menuPriceSet[id] = want;
                *(int*)(rec + BUYREC_PRICE) = want;
                Log("prices: buy menu, weapon %d $%d (the game's $%d)", id, want, cur);
            }
            LeaveCriticalSection(&g_menuPriceLock);
        }
    }
    __except (ExceptNote(GetExceptionInformation(), "the buy menu's prices", g_faultsPrices))
    {
    }
}

static int g_dealWeapon = 0, g_dealPrice = 0; // a mod's gun is being bought (MiBuy): its in-game number and its own price
static int g_dealItem = 0;                    // and its item (item_prices.inl: Zombie Disaster Zone's price by its grade)

static int __fastcall HookedItemPrice(void* rules, void* edx, void* player, int id)
{
    int price = g_itemPrice(rules, edx, player, id);
    if (g_dealPrice > 0 && id == g_dealWeapon && price > 0)
        return g_dealPrice;
    auto it = g_gunPrices.find(id);
    if (it == g_gunPrices.end() || price <= 0)
        return price;
    bool menuSet = false;
    if (g_gunPricesRead && g_menuPriceSet.size())
    {
        EnterCriticalSection(&g_menuPriceLock);
        auto set = g_menuPriceSet.find(id);
        menuSet = set != g_menuPriceSet.end() && set->second == price;
        LeaveCriticalSection(&g_menuPriceLock);
    }
    if (menuSet)
        return price; // (the record has the new price already)
    int want = it->second.factor > 0 ? (int)(price * it->second.factor) : it->second.dollars;
    want = (std::max)((std::min)(want, g_gunPriceCap), price);
    static int logs = 0;
    if (logs++ < 20)
        Log("prices: weapon %d costs $%d (the game's $%d)", id, want, price);
    return want;
}

static void FixGunPrices()
{
    if (g_itemPrice)
        return;
    ReadGunPrices();
    g_gunPricesRead = true; // (FixBuyMenuPrices may start)
    const unsigned char code[] = { 0x55, 0x8b, 0xec, 0xff, 0x15, 0, 0, 0, 0 }; // push ebp; mov ebp, esp; call [engine]
    unsigned char want[sizeof(code)];
    memcpy(want, code, sizeof(code));
    *(DWORD*)(want + 5) = 0x121d3ce8 + g_mpDelta;
    g_itemPrice = (ItemPriceFn)DetourChecked(MP_RULES_ITEM_PRICE, want, sizeof(want), (void*)HookedItemPrice, "prices");
    Log("prices: %d weapons from botassist_prices.txt (cap $%d)%s", (int)g_gunPrices.size(), g_gunPriceCap,
        g_itemPrice ? "" : ", not applied");
}
