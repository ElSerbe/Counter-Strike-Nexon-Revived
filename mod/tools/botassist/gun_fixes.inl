// ---------------------------------------------------------------- guns with no bullet (every mode)
// Arcana II (weapon_burstdischarge and its ex, adv, 1, 4, 6 versions, one class CBurstDischarge): its fire function
// (0x10c208f0, thiscall weapon, float spread; called by PrimaryAttack 0x10c1b5b0) takes a round, plays the animation,
// the shot event and the kick, and never fires a bullet: the AK-47's (0x10f9ecc0) calls CBaseEntity::FireBullets3
// (0x113fc970) between the event and the kick, this one doesn't. Nexon's dedicated servers must have done the damage;
// here the shots hurt nobody (the user, Gun Deathmatch 2026-11-20: "it shoots, nothing happens"). botassist detours the
// fire function: when it took a round, a bullet goes out the way the AK-47's does (gun position = player vfunc 0x210,
// direction gpGlobals->v_forward that the function has just set, 8192 units, penetration 2, 7.62 bullets), with the
// damage below (the game's numbers for it aren't in this mp.dll). Its special "burst discharge" mode still does nothing.
static const DWORD MP_BD_FIRE = 0x10c208f0, MP_BD_FIREB = 0x10c20c50, MP_FIREBULLETS3 = 0x113fc970;
static const int WPN_PLAYER = 0xd0, WPN_CLIP = 0x160, PL_SHARED_RAND = 0xc54, PL_VT_GUNPOS = 0x210 / 4;
static const int BD_PENETRATION = 2, BD_BULLET = 0xb;
static const float BD_DISTANCE = 8192.0f, BD_RANGE_MOD = 0.98f;

typedef void(__fastcall* BdFireFn)(void* weapon, void* edx, float spread);
typedef void(__fastcall* BdFireBFn)(void* weapon, void* edx);
typedef float*(__fastcall* GunPositionFn)(void* player, void* edx, float* out);
typedef float*(__fastcall* FireBullets3Fn)(void* player, void* edx, float* out, float sx, float sy, float sz, float dx,
                                           float dy, float dz, float spread, float distance, int penetration,
                                           int bulletType, int damage, float rangeMod, void* pevAttacker, int pistol,
                                           int sharedRand, int zero1, int zero2);
static BdFireFn g_bdFire;
static BdFireBFn g_bdFireB;
static void SfBdPrimary(void* weapon, float spread); // scifi_weapons.inl
static void SfBdFireB(void* weapon);                 // scifi_weapons.inl

// damage of one bullet by version (fallback when WeaponProp is absent)
static int BdDamage(void* weapon)
{
    unsigned char* pev = Readable((unsigned char*)weapon + 8, 4) ? *(unsigned char**)((unsigned char*)weapon + 8) : nullptr;
    const char* cls = pev && Readable(pev, 4) ? String(*(int*)pev) : nullptr;
    if (cls && (strstr(cls, "adv") || strstr(cls, "6")))
        return 38;
    if (cls && (strstr(cls, "ex") || strstr(cls, "4")))
        return 35;
    return 32;
}

static void BdBullet(void* weapon, float spread, int damage)
{
    unsigned char* player = *(unsigned char**)((unsigned char*)weapon + WPN_PLAYER);
    if (!player || !Readable(player, PL_SHARED_RAND + 4) || !g_pGlobals || !*g_pGlobals)
        return;
    void** vt = *(void***)player;
    unsigned char* pev = *(unsigned char**)(player + 8);
    if (!vt || !Readable(vt + PL_VT_GUNPOS, 4) || !pev)
        return;
    float src[3] = { 0, 0, 0 }, out[3];
    ((GunPositionFn)vt[PL_VT_GUNPOS])(player, nullptr, src);
    const float* fwd = (const float*)((DWORD)*g_pGlobals + 0x28); // gpGlobals->v_forward
    ((FireBullets3Fn)(MP_FIREBULLETS3 + g_mpDelta))(player, nullptr, out, src[0], src[1], src[2], fwd[0], fwd[1], fwd[2],
                                                   spread, BD_DISTANCE, BD_PENETRATION, BD_BULLET,
                                                   damage > 0 ? damage : BdDamage(weapon),
                                                   BD_RANGE_MOD, pev, 0, *(int*)(player + PL_SHARED_RAND), 0, 0);
}

static void __fastcall HookedBdFire(void* weapon, void* edx, float spread)
{
    int clip = Readable((unsigned char*)weapon + WPN_CLIP, 4) ? *(int*)((unsigned char*)weapon + WPN_CLIP) : 0;
    g_bdFire(weapon, edx, spread);
    __try
    {
        if (*(int*)((unsigned char*)weapon + WPN_CLIP) < clip)
            SfBdPrimary(weapon, spread);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        static int faults = 0;
        if (faults++ < 5)
            Log("Arcana II: exception 0x%08lX firing its bullet", GetExceptionCode());
    }
}

static void __fastcall HookedBdFireB(void* weapon, void* edx)
{
    int left = Readable((unsigned char*)weapon + 0x220, 4) ? *(int*)((unsigned char*)weapon + 0x220) : 0;
    g_bdFireB(weapon, edx);
    __try
    {
        if (*(int*)((unsigned char*)weapon + 0x220) < left)
            SfBdFireB(weapon);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        static int faults = 0;
        if (faults++ < 5)
            Log("Arcana II: exception 0x%08lX firing Burst Discharge missile", GetExceptionCode());
    }
}

static void FixArcanaII(DWORD delta)
{
    unsigned char* fn = (unsigned char*)(MP_BD_FIRE + delta);
    const unsigned char code[] = { 0x55, 0x8b, 0xec, 0x83, 0xe4, 0xf8 }; // push ebp; mov ebp, esp; and esp, -8
    const unsigned char fb[] = { 0x55, 0x8b, 0xec };                      // FireBullets3's start
    unsigned char* fire = (unsigned char*)(MP_FIREBULLETS3 + delta);
    if (Readable(fn, sizeof(code)) && fn[0] != 0xe9)
    {
        if (memcmp(fn, code, sizeof(code)) || !Readable(fire, sizeof(fb)) || memcmp(fire, fb, sizeof(fb)))
            Log("Arcana II: mp.dll isn't the expected one, its shots left as they are (no bullet)");
        else
            g_bdFire = (BdFireFn)DetourCdecl(fn, sizeof(code), (void*)HookedBdFire);
    }
    unsigned char* fnb = (unsigned char*)(MP_BD_FIREB + delta);
    const unsigned char codeb[] = { 0x55, 0x8b, 0xec, 0x51, 0x56 }; // push ebp; mov ebp, esp; push ecx; push esi
    if (!g_bdFireB && Readable(fnb, sizeof(codeb)) && fnb[0] != 0xe9 && !memcmp(fnb, codeb, sizeof(codeb)))
        g_bdFireB = (BdFireBFn)DetourCdecl(fnb, sizeof(codeb), (void*)HookedBdFireB);
    Log("Arcana II (burstdischarge): primary=%s, burst-discharge=%s", g_bdFire ? "on" : "off",
        g_bdFireB ? "on" : "off");
}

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
static const DWORD MP_BG_POSTFRAME = 0x10ba1570, MP_BG_TICK = 0x10ba18c0;
static const DWORD MP_RADIUS_DAMAGE = 0x114040c0, MP_FIREBALL_SPRITE = 0x122070c4;
static const int WPN_NEXT_PRIMARY = 0x134, WPN_NEXT_SECONDARY = 0x13c, PL_EV_WEAPONANIM = 0x248;
static const int BULLET_50AE = 13, BULLET_762 = 0xb;
typedef void(__fastcall* WeaponFn)(void* weapon, void* edx);
typedef void (*RadiusDamageFn)(float x, float y, float z, void* inflictor, void* attacker, float damage, float radius,
                               int ignoreClass, int bits);
static WeaponFn g_lsgPrimary, g_bgPrimary, g_bgSecondary, g_bgPostFrame, g_bgTick;
// scifi_weapons.inl: what the shots do besides the bullet (pulses, swings, Overflow...)
static void SfLsgShot(void* player, void* weapon, const float* hit);
static void SfBgPrimary(void* player, void* weapon, bool normalShot, int anim, bool burst);
static void SfBgSecondary(void* player, void* weapon, int anim);
static void SfBgBeforePostFrame(void* weapon, int& preAction);
static void SfBgAfterPostFrame(void* weapon, int preAction);
static bool ZombieMode(int mode);
static bool LauncherZombieMode(int mode);
static bool CoopMode();

// the weapon's number for the mode being played: scenario (co-op) modes, zombie modes, the others
static float ByMode(float pvp, float zombie, float scenario)
{
    return CoopMode() ? scenario : LauncherZombieMode(GameMode()) ? zombie : pvp;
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
static bool GunBullet(void* weapon, float spread, int damage, int penetration, int bullet, float* hit)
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
static void GunBlast(const float* at, unsigned char* attackerPev, float damage, float radius, int scale)
{
    GunExplosion(at, scale);
    if (damage <= 0.0f)
        return;
    GunStep("blast", "RadiusDamage");
    float take = *(float*)(attackerPev + EV_TAKEDAMAGE);
    *(float*)(attackerPev + EV_TAKEDAMAGE) = 0;
    ((RadiusDamageFn)(MP_RADIUS_DAMAGE + g_mpDelta))(at[0], at[1], at[2], attackerPev, attackerPev, damage, radius, 0,
                                                     0x1000000 /* the barrels' and grenades' blast bit */);
    *(float*)(attackerPev + EV_TAKEDAMAGE) = take;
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
        unsigned char* pev = WeaponOwnerPev(weapon);
        void* player = pev ? *(void**)(pev + EV_CONTAINING_ENTITY) : nullptr;
        if (pev && *(int*)((unsigned char*)weapon + WPN_CLIP) < clip && GunBullet(weapon, 0.012f, 0, 0, BULLET_50AE, hit))
            SfLsgShot(player, weapon, hit); // the anti-gravity round: its explosion, with the game's own numbers
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        GunFixFault("Gravity Repulsor", GetExceptionCode());
    }
}

static void __fastcall HookedBgPrimary(void* weapon, void* edx)
{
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
    unsigned char* w = (unsigned char*)weapon;
    float next = Readable(w + WPN_NEXT_SECONDARY, 4) ? *(float*)(w + WPN_NEXT_SECONDARY) : 0;
    g_bgSecondary(weapon, edx);
    __try
    {
        unsigned char* pev = WeaponOwnerPev(weapon);
        if (!pev || *(float*)(w + WPN_NEXT_SECONDARY) == next)
            return;
        SfBgSecondary(*(void**)(pev + EV_CONTAINING_ENTITY), weapon, *(int*)(pev + PL_EV_WEAPONANIM));
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        GunFixFault("Giga Break (right click)", GetExceptionCode());
    }
}

static void __fastcall HookedBgPostFrame(void* weapon, void* edx)
{
    int preAction = 0;
    __try
    {
        SfBgBeforePostFrame(weapon, preAction);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        GunFixFault("Giga Break (tick)", GetExceptionCode());
    }
    g_bgPostFrame(weapon, edx);
    __try
    {
        SfBgAfterPostFrame(weapon, preAction);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        GunFixFault("Giga Break (post frame)", GetExceptionCode());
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

static void FixSciFiGuns()
{
    char ini[MAX_PATH];
    snprintf(ini, sizeof(ini), "%sbotassist.ini", g_dir);
    if (!GetPrivateProfileIntA("BotAssist", "SciFiGunFixes", 1, ini))
    {
        Log("guns: Gravity Repulsor and Giga Break left as they are (SciFiGunFixes=0 in botassist.ini)");
        return;
    }
    const unsigned char lsg[] = { 0x55, 0x8b, 0xec, 0x83, 0xe4, 0xf8 }; // push ebp; mov ebp, esp; and esp, -8
    const unsigned char bg1[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x0c }; // push ebp; mov ebp, esp; sub esp, 0xc
    const unsigned char bg2[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x08 }; // ... sub esp, 8
    if (!g_lsgPrimary)
        g_lsgPrimary = (WeaponFn)DetourChecked(MP_LSG_PRIMARY, lsg, sizeof(lsg), (void*)HookedLsgPrimary, "Gravity Repulsor");
    if (!g_bgPrimary)
        g_bgPrimary = (WeaponFn)DetourChecked(MP_BG_PRIMARY, bg1, sizeof(bg1), (void*)HookedBgPrimary, "Giga Break");
    if (!g_bgSecondary)
        g_bgSecondary = (WeaponFn)DetourChecked(MP_BG_SECONDARY, bg2, sizeof(bg2), (void*)HookedBgSecondary, "Giga Break");
    unsigned char* bgTick = (unsigned char*)(MP_BG_TICK + g_mpDelta);
    if (!g_bgTick && Readable(bgTick, sizeof(bg2)) && !memcmp(bgTick, bg2, sizeof(bg2)))
        g_bgTick = (WeaponFn)bgTick;
    if (!g_bgPostFrame && g_bgTick)
        g_bgPostFrame =
            (WeaponFn)DetourChecked(MP_BG_POSTFRAME, bg2, sizeof(bg2), (void*)HookedBgPostFrame, "Giga Break (post frame)");
    Log("guns: Gravity Repulsor %s, Giga Break %s (their shots had no bullet)", g_lsgPrimary ? "fires" : "left as it is",
        g_bgPrimary && g_bgSecondary ? "fires (right click: blast)" : "left as it is");
}

// ---------------------------------------------------------------- Recoil Blitz T3 (CASUSAS12)
static const DWORD MP_ASUSAS_PRI = 0x10b966f0, MP_ASUSAS_SEC = 0x10b96d30;
static WeaponFn g_asusasPri, g_asusasSec;
static void SfAsusasPrimary(void* weapon);   // scifi_weapons.inl
static void SfAsusasSecondary(void* weapon); // scifi_weapons.inl

static void __fastcall HookedAsusasPri(void* weapon, void* edx)
{
    unsigned char* w = (unsigned char*)weapon;
    int clip = Readable(w + WPN_CLIP, 4) ? *(int*)(w + WPN_CLIP) : 0;
    g_asusasPri(weapon, edx);
    __try
    {
        if (*(int*)(w + WPN_CLIP) < clip)
            SfAsusasPrimary(weapon);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        GunFixFault("Recoil Blitz T3", GetExceptionCode());
    }
}

static void __fastcall HookedAsusasSec(void* weapon, void* edx)
{
    unsigned char* w = (unsigned char*)weapon;
    float next = Readable(w + WPN_NEXT_SECONDARY, 4) ? *(float*)(w + WPN_NEXT_SECONDARY) : 0;
    g_asusasSec(weapon, edx);
    __try
    {
        if (*(float*)(w + WPN_NEXT_SECONDARY) != next)
            SfAsusasSecondary(weapon);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        GunFixFault("Recoil Blitz T3 (right click)", GetExceptionCode());
    }
}

static void FixAsusas12()
{
    const unsigned char pri[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x38 };
    const unsigned char sec[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x08 };
    if (!g_asusasPri)
        g_asusasPri = (WeaponFn)DetourChecked(MP_ASUSAS_PRI, pri, sizeof(pri), (void*)HookedAsusasPri, "Recoil Blitz T3");
    if (!g_asusasSec)
        g_asusasSec = (WeaponFn)DetourChecked(MP_ASUSAS_SEC, sec, sizeof(sec), (void*)HookedAsusasSec, "Recoil Blitz T3 (B)");
    Log("guns: Recoil Blitz T3 pri=%s, sec=%s", g_asusasPri ? "on" : "off", g_asusasSec ? "on" : "off");
}

// ---------------------------------------------------------------- Genocider (CSatelliteMG*)
static const DWORD MP_SAT_FIRE = 0x10f29830, MP_SAT_SEC = 0x10f2a1c0;
static WeaponFn g_satFire, g_satSec;
static void SfSatPrimary(void* weapon);   // scifi_weapons.inl
static void SfSatSecondary(void* weapon); // scifi_weapons.inl

static void __fastcall HookedSatFire(void* weapon, void* edx)
{
    unsigned char* w = (unsigned char*)weapon;
    int clip = Readable(w + WPN_CLIP, 4) ? *(int*)(w + WPN_CLIP) : 0;
    g_satFire(weapon, edx);
    __try
    {
        if (*(int*)(w + WPN_CLIP) < clip)
            SfSatPrimary(weapon);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        GunFixFault("Genocider", GetExceptionCode());
    }
}

static void __fastcall HookedSatSec(void* weapon, void* edx)
{
    unsigned char* w = (unsigned char*)weapon;
    int gauge = Readable(w + 0x168, 4) ? *(int*)(w + 0x168) : 0;
    g_satSec(weapon, edx);
    __try
    {
        if (*(int*)(w + 0x168) < gauge)
            SfSatSecondary(weapon);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        GunFixFault("Genocider (right click)", GetExceptionCode());
    }
}

static void FixSatelliteMG()
{
    const unsigned char fire[] = { 0x55, 0x8b, 0xec, 0x83, 0xe4, 0xf8 };
    const unsigned char sec[] = { 0x55, 0x8b, 0xec, 0x51, 0x56 };
    if (!g_satFire)
        g_satFire = (WeaponFn)DetourChecked(MP_SAT_FIRE, fire, sizeof(fire), (void*)HookedSatFire, "Genocider");
    if (!g_satSec)
        g_satSec = (WeaponFn)DetourChecked(MP_SAT_SEC, sec, sizeof(sec), (void*)HookedSatSec, "Genocider (C)");
    Log("guns: Genocider pri=%s, sec=%s", g_satFire ? "on" : "off", g_satSec ? "on" : "off");
}

// ---------------------------------------------------------------- Gnoass (CGnomePistol1..6)
static const DWORD MP_GNOME_FIREA = 0x10ca8a20, MP_GNOME_SEC23 = 0x10ca90d0, MP_GNOME_SEC46 = 0x10ca94a0;
static WeaponFn g_gnomeFireA, g_gnomeSec23, g_gnomeSec46;
static void SfGnomeFireA(void* weapon); // scifi_weapons.inl
static void SfGnomeSec23(void* weapon); // scifi_weapons.inl
static void SfGnomeSec46(void* weapon); // scifi_weapons.inl

static void __fastcall HookedGnomeFireA(void* weapon, void* edx)
{
    unsigned char* w = (unsigned char*)weapon;
    int clip = Readable(w + WPN_CLIP, 4) ? *(int*)(w + WPN_CLIP) : 0;
    g_gnomeFireA(weapon, edx);
    __try
    {
        if (*(int*)(w + WPN_CLIP) < clip)
            SfGnomeFireA(weapon);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        GunFixFault("Gnoass", GetExceptionCode());
    }
}

static void __fastcall HookedGnomeSec23(void* weapon, void* edx)
{
    unsigned char* w = (unsigned char*)weapon;
    float next = Readable(w + WPN_NEXT_SECONDARY, 4) ? *(float*)(w + WPN_NEXT_SECONDARY) : 0;
    g_gnomeSec23(weapon, edx);
    __try
    {
        if (*(float*)(w + WPN_NEXT_SECONDARY) != next)
            SfGnomeSec23(weapon);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        GunFixFault("Gnoass (right click)", GetExceptionCode());
    }
}

static void __fastcall HookedGnomeSec46(void* weapon, void* edx)
{
    unsigned char* w = (unsigned char*)weapon;
    g_gnomeSec46(weapon, edx);
    __try
    {
        if (Readable(w + 0x22c, 4) && *(int*)(w + 0x168) > 0 && *(float*)(w + 0x22c) > 0.0f)
            SfGnomeSec46(weapon);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        GunFixFault("Gnoass (charge)", GetExceptionCode());
    }
}

static void FixGnomePistol()
{
    const unsigned char fire[] = { 0x55, 0x8b, 0xec, 0x83, 0xe4, 0xf8 };
    const unsigned char sec[] = { 0x55, 0x8b, 0xec, 0x51, 0x57 };
    if (!g_gnomeFireA)
        g_gnomeFireA = (WeaponFn)DetourChecked(MP_GNOME_FIREA, fire, sizeof(fire), (void*)HookedGnomeFireA, "Gnoass");
    if (!g_gnomeSec23)
        g_gnomeSec23 = (WeaponFn)DetourChecked(MP_GNOME_SEC23, sec, sizeof(sec), (void*)HookedGnomeSec23, "Gnoass (2-3)");
    if (!g_gnomeSec46)
        g_gnomeSec46 = (WeaponFn)DetourChecked(MP_GNOME_SEC46, sec, sizeof(sec), (void*)HookedGnomeSec46, "Gnoass (4-6)");
    Log("guns: Gnoass fireA=%s, sec23=%s, sec46=%s", g_gnomeFireA ? "on" : "off", g_gnomeSec23 ? "on" : "off",
        g_gnomeSec46 ? "on" : "off");
}

// ---------------------------------------------------------------- Thunder Flash (CHuntGrenade*)
static const DWORD MP_HUNT_PRI = 0x10cf5100;
static WeaponFn g_huntPri;
static void SfHuntThrow(void* weapon, bool bMode, int stage); // scifi_weapons.inl

static void __fastcall HookedHuntPri(void* weapon, void* edx)
{
    unsigned char* w = (unsigned char*)weapon;
    int clip0 = Readable(w + WPN_CLIP, 4) ? *(int*)(w + WPN_CLIP) : 0;
    int stage0 = Readable(w + 0x218, 4) ? *(int*)(w + 0x218) : 0;
    unsigned char* pev = WeaponOwnerPev(weapon);
    bool rmb = pev && Readable(pev + 0x1a4, 4) ? ((*(int*)(pev + 0x1a4) & 0x800) != 0) : false;
    g_huntPri(weapon, edx);
    __try
    {
        if (*(int*)(w + WPN_CLIP) < clip0)
            SfHuntThrow(weapon, rmb || stage0 > 0, stage0);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        GunFixFault("Thunder Flash", GetExceptionCode());
    }
}

static void FixHuntGrenade()
{
    const unsigned char pri[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x10 };
    if (!g_huntPri)
        g_huntPri = (WeaponFn)DetourChecked(MP_HUNT_PRI, pri, sizeof(pri), (void*)HookedHuntPri, "Thunder Flash");
    Log("guns: Thunder Flash pri=%s", g_huntPri ? "on" : "off");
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
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        static int faults = 0;
        if (faults++ < 3)
            Log("prices: exception 0x%08lX setting the buy menu's prices", GetExceptionCode());
    }
}

static int __fastcall HookedItemPrice(void* rules, void* edx, void* player, int id)
{
    int price = g_itemPrice(rules, edx, player, id);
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
    if (g_gunPrices.empty())
        return;
    g_gunPricesRead = true; // (FixBuyMenuPrices may start)
    const unsigned char code[] = { 0x55, 0x8b, 0xec, 0xff, 0x15, 0, 0, 0, 0 }; // push ebp; mov ebp, esp; call [engine]
    unsigned char want[sizeof(code)];
    memcpy(want, code, sizeof(code));
    *(DWORD*)(want + 5) = 0x121d3ce8 + g_mpDelta;
    g_itemPrice = (ItemPriceFn)DetourChecked(MP_RULES_ITEM_PRICE, want, sizeof(want), (void*)HookedItemPrice, "prices");
    Log("prices: %d weapons from botassist_prices.txt (cap $%d)%s", (int)g_gunPrices.size(), g_gunPriceCap,
        g_itemPrice ? "" : ", not applied");
}
