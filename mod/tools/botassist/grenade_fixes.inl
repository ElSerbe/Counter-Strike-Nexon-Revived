// ---------------------------------------------------------------- grenades
// All grenades are weapon_hegrenade (CHEGrenade); its type (+0x220, from the player's +0x219c) picks the models
// (table 0x11c781ec, 0x10 bytes a type: 0 HE, 3 Flame Grenade, 0xd Junk Grenade, 0x12 Trinity, 0x13 Timed Bomb,
// 0x15 Ignite Bomb...) and the throw: WeaponIdle 0x11050a10 calls 0x11050670 (cdecl type, thrower pev, start xyz,
// velocity xyz, time, team, event, extra), a switch: 3 the Flame Grenade's 0x1148af90, 0xc the Chain Grenade, 0xe and
// default the HE grenade's 0x1148b520, 0x12 the Trinity's, and 0x15 returns at once.
//  - Ignite Bomb (IGNITE-10, item 8886, ignitebomb, type 0x15): its native throw dispatcher returns zero.
//    Reuse the HE constructor for trajectory/owner/parts metadata, then ignitebomb_fixes.inl installs contact
//    detonation and a bounded fallback lifetime. The original grenade weapon still consumes the thrown round.
//  - Junk Grenade (vxlgrenade, type 0xd): its detonation (CGrenade::DetonateVxlGrenade 0x11482ee0, the think chosen
//    when pev dmg is 769) scatters junk blocks in Studio's voxel world and blows up. The user wanted explosive props
//    around it for a few seconds that go off: botassist puts up to 5 of the game's own explosive drums around the blast
//    (func_barrelbomb, CBarrelBomb, vtable 0x119705dc: the zm_shoreline drums; any hit sets one off (TakeDamage
//    0x1147b7e0, health 0), its blast (0x11479fc0, thiscall drum, attacker pev) hurts around and sets the others off,
//    credited to whoever shot it). The ones nobody shoots go off by themselves 3-5 s later, credited to the thrower.
//    A drum's models must be precached while the map loads: botassist does it after the grenade weapon's own
//    precache (CHEGrenade::Precache 0x110504f0, every map) and only puts drums on a map it precached them for.
static const DWORD MP_GRENADE_THROW = 0x11050670, MP_HEGRENADE_PRECACHE = 0x110504f0, MP_DETONATE_VXL = 0x11482ee0;
static const DWORD MP_CREATE_NAMED = 0x113e6830, MP_VT_BARRELBOMB = 0x119705dc, MP_BARREL_KILLED = 0x11479fc0;
static const DWORD MP_PRECACHE_MODEL = 0x121d3a5c, MP_PRECACHE_SOUND = 0x121d3a60; // mp.dll's engine function pointers
static const int GREN_HE = 0, GREN_FLAME = 3, GREN_EGG = 0xe, GREN_IGNITE = 0x15;
static const int EV_OWNER = 0x1bc, EV_SOLID_OFS = 0x11c;
static const int BARREL_SPAWN_RATIO = 0xbc, BARREL_DAMAGE = 0xc0, BARREL_RANGE = 0xc4, BARREL_BIG_RATIO = 0xc8;
static const int BARRELS_PER_GRENADE = 5, BARRELS_MAX = 25;

typedef DWORD(__cdecl* GrenadeThrowFn)(int type, DWORD pev, DWORD sx, DWORD sy, DWORD sz, DWORD vx, DWORD vy, DWORD vz,
                                       DWORD time, DWORD team, DWORD ev, DWORD extra);
typedef void(__fastcall* ThisFn)(void* self, void* edx);
typedef void(__fastcall* BarrelKilledFn)(void* self, void* edx, void* attackerPev);
typedef void* (*CreateNamedFn)(int name, int flag);
typedef int (*PrecacheFn)(const char* name);
static void GibPrecache(PrecacheFn model);
static void SfLsgPrecache(PrecacheFn model, PrecacheFn sound);
static void FvPrecache(PrecacheFn model, PrecacheFn sound);
static void VdPrecache(PrecacheFn model, PrecacheFn sound);
static void AgPrecache(PrecacheFn model, PrecacheFn sound);
static void TmPrecache(PrecacheFn model, PrecacheFn sound);
static void DhPrecache(PrecacheFn model, PrecacheFn sound);
static void ImPrecache(PrecacheFn model, PrecacheFn sound);
static void MdPrecache(PrecacheFn model, PrecacheFn sound);
static void IbPrecache(PrecacheFn model, PrecacheFn sound);
static void PhPrecache(PrecacheFn model, PrecacheFn sound);
static void ElPrecache(PrecacheFn model, PrecacheFn sound);
static void E11Precache(PrecacheFn model, PrecacheFn sound);
static void MgPrecache(PrecacheFn model, PrecacheFn sound);
static void IcPrecache(PrecacheFn model, PrecacheFn sound);
static void GhPrecache(PrecacheFn model, PrecacheFn sound);
static void RvPrecache(PrecacheFn model, PrecacheFn sound);
static void UmPrecache(PrecacheFn model, PrecacheFn sound);
static void NbPrecache(PrecacheFn model, PrecacheFn sound);
static void SyPrecache(PrecacheFn model, PrecacheFn sound);
static void CqPrecache(PrecacheFn model, PrecacheFn sound);
static void WwPrecache(PrecacheFn model, PrecacheFn sound);
static void BpPrecache(PrecacheFn model, PrecacheFn sound);
static void HfPrecache(PrecacheFn model, PrecacheFn sound);
static void TrPrecache(PrecacheFn model, PrecacheFn sound);
static void AcPrecache(PrecacheFn model, PrecacheFn sound);
static void HgPrecache(PrecacheFn model, PrecacheFn sound);
static void DrPrecache(PrecacheFn model, PrecacheFn sound);
static void FgPrecache(PrecacheFn model, PrecacheFn sound);
static void FfPrecache(PrecacheFn model, PrecacheFn sound);
static void SboPrecache(PrecacheFn model, PrecacheFn sound);
static void PmPrecache(PrecacheFn model, PrecacheFn sound);
static void GncPrecache(PrecacheFn model, PrecacheFn sound);
static void WpPrecache(PrecacheFn model, PrecacheFn sound);
static void AsuPrecache(PrecacheFn model, PrecacheFn sound);
static void InkPrecache(PrecacheFn model, PrecacheFn sound);
static void MraPrecache(PrecacheFn model, PrecacheFn sound);
static void GnoPrecache(PrecacheFn model, PrecacheFn sound);
static void KraPrecache(PrecacheFn model, PrecacheFn sound);
static void El7Precache(PrecacheFn model, PrecacheFn sound);
static void PrismPrecache(PrecacheFn model, PrecacheFn sound);
static void CoinPrecache(PrecacheFn model, PrecacheFn sound);
static void WhipFlailPrecache(PrecacheFn model, PrecacheFn sound);
static void M32Precache(PrecacheFn model, PrecacheFn sound);
static void BlitzPrecache(PrecacheFn model, PrecacheFn sound);
static void SgPrecache(PrecacheFn model, PrecacheFn sound);    // studio_guns.inl
static void CwPrecache(PrecacheFn model, PrecacheFn sound); // custom_weapons.inl
static void DcPrecache(PrecacheFn sound); // dice.inl
static void NchPrecache(PrecacheFn model); // new_characters.inl
static void MaPrecache(PrecacheFn sound); // modes/metal_arena.inl: the robots' sounds
static void SdPrecache(PrecacheFn model); // modes/sudden_death.inl: the C4
static void AsPrecache(PrecacheFn model); // modes/all_star.inl: the egg
static void AsEggLaid(DWORD grenade, DWORD ownerPev);
static void ZtdPrecache(PrecacheFn model); // modes/zombie_touchdown.inl: the goal
static GrenadeThrowFn g_grenadeThrow;
static ThisFn g_heGrenadePrecache, g_detonateVxl;

struct DrumBarrel
{
    void* edict;
    void* priv;
    void* owner; // the thrower's edict
    float at;    // goes off by itself then
    int level;
};
static std::vector<DrumBarrel> g_drums;
static std::string g_drumsMap; // the map the drums were precached for

static bool CgThrown(unsigned char* pev, V3 start, V3 vel); // custom_guns.inl
static void SfIgniteThrown(void* grenade, void* ownerPev); // custom Ignite Bomb implementation

static void SafeIgniteThrown(DWORD grenade, DWORD pev)
{
    __try
    {
        SfIgniteThrown((void*)grenade, (void*)pev);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        Log("IGNITE-10: exception 0x%08lX making the bomb a mine", GetExceptionCode());
    }
}

static DWORD __cdecl HookedGrenadeThrow(int type, DWORD pev, DWORD sx, DWORD sy, DWORD sz, DWORD vx, DWORD vy, DWORD vz,
                                        DWORD time, DWORD team, DWORD ev, DWORD extra)
{
    if (type == GREN_HE)
    {
        DWORD raw[6] = { sx, sy, sz, vx, vy, vz };
        float f[6];
        memcpy(f, raw, sizeof(f));
        if (CgThrown((unsigned char*)pev, V3{ f[0], f[1], f[2] }, V3{ f[3], f[4], f[5] })) // a mod's grenade
            return 0; // (the caller doesn't look at it)
    }
    if (type != GREN_IGNITE)
    {
        DWORD made = g_grenadeThrow(type, pev, sx, sy, sz, vx, vy, vz, time, team, ev, extra);
        if (type == GREN_EGG)
            AsEggLaid(made, pev);
        return made;
    }
    // Preserve native throw physics; replace only Ignite-10's missing callbacks.
    DWORD grenade = g_grenadeThrow(GREN_HE, pev, sx, sy, sz, vx, vy, vz, time, team, ev, extra);
    if (grenade)
        SafeIgniteThrown(grenade, pev);
    return grenade;
}

static void __fastcall HookedHeGrenadePrecache(void* self, void* edx)
{
    g_heGrenadePrecache(self, edx);
    __try
    {
        PrecacheFn model = *(PrecacheFn*)(MP_PRECACHE_MODEL + g_mpDelta);
        PrecacheFn sound = *(PrecacheFn*)(MP_PRECACHE_SOUND + g_mpDelta);
        if (!model || !sound)
            return;
        // CBarrelBomb::Precache's list (0x1147adc0)
        model("models/zm_shoreline/drum_01.mdl");
        model("models/zm_shoreline/drum_02.mdl");
        model("models/metalplategibs.mdl");
        sound("debris/bustmetal1.wav");
        sound("debris/bustmetal2.wav");
        GibPrecache(model); // gibs.inl
        model("models/w_ignitebomb.mdl"); // the IGNITE-10 lying on the ground (scifi_weapons.inl)
        model("models/ef_beamgun_wingman.mdl"); // the Giga Break's Wingman (scifi_weapons.inl)
        model("models/ef_beamgunle_wingman.mdl"); // the Giga Break LE's
        SfLsgPrecache(model, sound); // the Gravity Repulsor's effects (scifi_weapons.inl)
        FvPrecache(model, sound);
        VdPrecache(model, sound);
        AgPrecache(model, sound);
        TmPrecache(model, sound);
        DhPrecache(model, sound);
        ImPrecache(model, sound);
        MdPrecache(model, sound);
        IbPrecache(model, sound);
        PhPrecache(model, sound);
        ElPrecache(model, sound);
        E11Precache(model, sound);
        MgPrecache(model, sound);
        IcPrecache(model, sound);
        GhPrecache(model, sound);
        RvPrecache(model, sound);
        UmPrecache(model, sound);
        NbPrecache(model, sound);
        SyPrecache(model, sound);
        CqPrecache(model, sound);
        WwPrecache(model, sound);
        BpPrecache(model, sound);
        HfPrecache(model, sound);
        TrPrecache(model, sound);
        AcPrecache(model, sound);
        HgPrecache(model, sound);
        DrPrecache(model, sound);
        FgPrecache(model, sound);
        FfPrecache(model, sound);
        SboPrecache(model, sound);
        PmPrecache(model, sound);
        GncPrecache(model, sound);
        WpPrecache(model, sound);
        AsuPrecache(model, sound);
        InkPrecache(model, sound);
        MraPrecache(model, sound);
        GnoPrecache(model, sound);
        KraPrecache(model, sound);
        El7Precache(model, sound);
        PrismPrecache(model, sound);
        CoinPrecache(model, sound);
        WhipFlailPrecache(model, sound);
        M32Precache(model, sound);
        BlitzPrecache(model, sound);
        DtexMapPrecache(model, sound);
        HexMapPrecache(model, sound);
        SgPrecache(model, sound);    // the Studio guns' objects and blocks (studio_guns.inl)
        CwPrecache(model, sound);    // the custom weapons of this map (custom_weapons.inl: mods' mod.json)
        MaPrecache(sound);           // Metal Arena's robots' sounds (modes/metal_arena.inl)
        DcPrecache(sound);           // the dice's (dice.inl)
        SdPrecache(model);           // Sudden Death's C4 (modes/sudden_death.inl)
        NchPrecache(model);          // Nexon's last characters' marks (new_characters.inl)
        AsPrecache(model);           // All Star's egg (modes/all_star_kit.inl)
        ZtdPrecache(model);          // Zombie Touchdown's goal (modes/zombie_touchdown.inl)
        g_drumsMap = String(*(int*)((DWORD)*g_pGlobals + GV_MAPNAME));
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        Log("Junk Grenade: exception 0x%08lX precaching the drums", GetExceptionCode());
    }
}

static bool DrumAlive(const DrumBarrel& d)
{
    return *(int*)d.edict == 0 /* edict_t free */ && PrivateOf(d.edict) == d.priv &&
           F<float>(Vars(d.edict), EV_TAKEDAMAGE) != 0.0f;
}

// a drum standing at `ground` (its bottom); nullptr when it couldn't be made
static void* SpawnDrum(V3 ground, float yaw)
{
    static const char kClass[] = "func_barrelbomb";
    const char* base = *(const char**)((DWORD)*g_pGlobals + GV_STRINGBASE);
    void* edict = ((CreateNamedFn)(MP_CREATE_NAMED + g_mpDelta))((int)(kClass - base), 0);
    if (!edict)
        return nullptr;
    unsigned char* p = (unsigned char*)PrivateOf(edict);
    if (!p || *(DWORD*)p != MP_VT_BARRELBOMB + g_mpDelta)
    {
        Log("Junk Grenade: func_barrelbomb isn't the expected class, no drums");
        return nullptr;
    }
    *(float*)(p + BARREL_SPAWN_RATIO) = 1.0f;
    *(float*)(p + BARREL_DAMAGE) = 110.0f;
    *(float*)(p + BARREL_RANGE) = 180.0f;
    *(float*)(p + BARREL_BIG_RATIO) = 0.25f; // a big one: the other drum model, twice the damage
    unsigned char* v = Vars(edict);
    // its box is (-24 -24 -86, 24 24 -20): the origin stands 86 units above the drum's bottom
    float* o = (float*)(v + EV_ORIGIN);
    o[0] = ground.x, o[1] = ground.y, o[2] = ground.z + 87.0f;
    ((float*)(v + EV_ANGLES))[1] = yaw;
    ((ThisFn)(*(void***)p)[0xc / 4])(p, nullptr); // Spawn: model, size, solid, takes damage
    return edict;
}

static void PutDrumsAround(V3 center, void* owner)
{
    std::string map = String(*(int*)((DWORD)*g_pGlobals + GV_MAPNAME));
    if (g_drumsMap.empty() || map != g_drumsMap)
        return; // not precached on this map
    g_drums.erase(std::remove_if(g_drums.begin(), g_drums.end(),
                                 [](const DrumBarrel& d) { return d.level != g_nav.level || !DrumAlive(d); }),
                  g_drums.end());
    float now = Now(), turn = (float)(rand() % 360) / RAD;
    int made = 0;
    for (int k = 0; k < BARRELS_PER_GRENADE && (int)g_drums.size() < BARRELS_MAX; k++)
    {
        float a = turn + k * (6.2832f / BARRELS_PER_GRENADE), dist = 60.0f + rand() % 40;
        V3 dir = { cosf(a), sinf(a), 0 };
        V3 from = center + V3{ 0, 0, 16 }, spot = from + dir * dist;
        TraceResult tr;
        if (!Trace(from, spot, nullptr, 1, tr))
            spot = Vec(tr.vecEndPos) - dir * 30.0f; // a wall: closer
        if (Len(spot - from) < 30.0f)
            continue;
        Trace(spot + V3{ 0, 0, 24 }, spot - V3{ 0, 0, 256 }, nullptr, 1, tr);
        if (tr.fStartSolid || tr.flFraction >= 1.0f)
            continue;
        V3 ground = Vec(tr.vecEndPos);
        // room for a drum: no wall, player or other drum where it would stand
        float c[3] = { ground.x, ground.y, ground.z + 37.0f };
        TraceResult hull;
        memset(&hull, 0, sizeof(hull));
        if (g_TraceHull)
        {
            g_TraceHull(c, c, 0, 1 /* human hull */, nullptr, &hull);
            if (hull.fStartSolid || hull.fAllSolid)
                continue;
        }
        void* e = SpawnDrum(ground, a * RAD);
        if (!e)
            break;
        g_drums.push_back({ e, PrivateOf(e), owner, now + 3.0f + k * 0.35f + (rand() % 100) / 100.0f, g_nav.level });
        made++;
    }
    static int logs = 0;
    if (made && logs++ < 20)
        Log("Junk Grenade: %d drums around the blast (%d standing)", made, (int)g_drums.size());
}

static void __fastcall HookedDetonateVxl(void* grenade, void* edx)
{
    V3 center = { 0, 0, 0 };
    void* owner = nullptr;
    bool ok = false;
    __try
    {
        unsigned char* pev = *(unsigned char**)((unsigned char*)grenade + 8);
        center = Vec((float*)(pev + EV_ORIGIN));
        owner = *(void**)(pev + EV_OWNER);
        ok = true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
    g_detonateVxl(grenade, edx);
    if (!ok)
        return;
    __try
    {
        PutDrumsAround(center, owner);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        Log("Junk Grenade: exception 0x%08lX putting drums", GetExceptionCode());
    }
}

// every frame: the drums nobody shot go off by themselves
static void GrenadeFixFrame()
{
    if (g_drums.empty())
        return;
    float now = Now();
    for (size_t i = 0; i < g_drums.size();)
    {
        DrumBarrel d = g_drums[i];
        bool gone = true;
        __try
        {
            gone = d.level != g_nav.level || !DrumAlive(d);
            if (!gone && (now >= d.at || now < d.at - 30.0f))
            {
                unsigned char* v = Vars(d.edict);
                void* attacker = d.owner && *(int*)d.owner == 0 ? (void*)Vars(d.owner) : (void*)v;
                F<float>(v, EV_TAKEDAMAGE) = 0; // as its TakeDamage does before the blast
                F<int>(v, EV_SOLID_OFS) = 0;
                ((BarrelKilledFn)(MP_BARREL_KILLED + g_mpDelta))(d.priv, nullptr, attacker);
                gone = true;
            }
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            gone = true;
        }
        if (gone)
            g_drums.erase(g_drums.begin() + i);
        else
            i++;
    }
}

// A grenade without a type (#261, Gun Deathmatch: its last level is an HE grenade, given also to who has none equipped). The
// player's type is -1 then: the server's Deploy (0x11050190) refuses to draw it, and the client got it in a byte, 255, which
// isn't the -1 it looks for: it took the 256th row of a table of 23 for its model and closed the game (hw.dll+0x57a40a). With
// a grenade to throw and no type, it's an HE grenade.
static const DWORD MP_HEGRENADE_DEPLOY = 0x11050190, CL_GRENADE_TYPE_OF = 0x02a52530, CL_GRENADE_TYPE = 0x03b633ac;
static const int PLAYER_GRENADE_TYPE = 0x219c, WEAPON_OWNER = 0xd0, WEAPON_AMMO_TYPE = 0x158, GREN_TYPES = 23;
typedef int(__fastcall* GrenadeDeployFn)(void* self, void* edx);
static GrenadeDeployFn g_grenadeDeploy;
static DWORD g_grenadeClient = 0;

static void GrenadeTypeCheck(unsigned char* weapon)
{
    __try
    {
        unsigned char* pl = *(unsigned char**)(weapon + WEAPON_OWNER);
        int ammo = *(int*)(weapon + WEAPON_AMMO_TYPE);
        if (!pl || (unsigned)*(int*)(pl + PLAYER_GRENADE_TYPE) < (unsigned)GREN_TYPES || ammo <= 0 || ammo >= 0x102 ||
            *(int*)(pl + PLAYER_AMMO + 4 * ammo) <= 0)
            return;
        Log("grenade without a type (%d): an HE grenade", *(int*)(pl + PLAYER_GRENADE_TYPE));
        *(int*)(pl + PLAYER_GRENADE_TYPE) = GREN_HE;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

static int __fastcall HookedGrenadeDeploy(void* self, void* edx)
{
    GrenadeTypeCheck((unsigned char*)self);
    return g_grenadeDeploy(self, edx);
}

// client.dll: the type its Deploy asks for; also as a guest in somebody else's match
static int ClientGrenadeType()
{
    int type = *(int*)(CL_GRENADE_TYPE + g_grenadeClient);
    return (unsigned)type < (unsigned)GREN_TYPES ? type : GREN_HE;
}

static void FixGrenadesClient(HMODULE client)
{
    IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)((unsigned char*)client + ((IMAGE_DOS_HEADER*)client)->e_lfanew);
    DWORD delta = (DWORD)client - nt->OptionalHeader.ImageBase;
    unsigned char *fn = (unsigned char*)(CL_GRENADE_TYPE_OF + delta), code[] = { 0xa1, 0, 0, 0, 0, 0xc3 }; // mov eax, [type]; ret
    *(DWORD*)(code + 1) = CL_GRENADE_TYPE + delta;
    bool ok = Readable(fn, sizeof(code)) && !memcmp(fn, code, sizeof(code));
    if (ok)
    {
        g_grenadeClient = delta;
        ok = DetourCdecl(fn, sizeof(code), (void*)ClientGrenadeType) != nullptr;
    }
    Log("grenades: one without a type %s", ok ? "is an HE grenade (no crash)" : "left as it is: client.dll isn't the expected one");
}

static void FixGrenades()
{
    const unsigned char dep[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x08 }; // push ebp; mov ebp, esp; sub esp, 8
    if (!g_grenadeDeploy)
        g_grenadeDeploy = (GrenadeDeployFn)DetourChecked(MP_HEGRENADE_DEPLOY, dep, sizeof(dep), (void*)HookedGrenadeDeploy, "grenade without a type");
    const unsigned char thr[] = { 0x55, 0x8b, 0xec, 0x8b, 0x45, 0x08 };       // push ebp; mov ebp, esp; mov eax, [ebp+8]
    unsigned char pre[] = { 0x56, 0x68, 0, 0, 0, 0 };                          // push esi; push "weapons/..." (string)
    *(DWORD*)(pre + 2) = 0x118c7fb0 + g_mpDelta;
    const unsigned char det[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x6c };       // push ebp; mov ebp, esp; sub esp, 0x6c
    if (!g_grenadeThrow)
        g_grenadeThrow = (GrenadeThrowFn)DetourChecked(MP_GRENADE_THROW, thr, sizeof(thr), (void*)HookedGrenadeThrow,
                                                      "Ignite Bomb");
    if (!g_heGrenadePrecache)
        g_heGrenadePrecache = (ThisFn)DetourChecked(MP_HEGRENADE_PRECACHE, pre, sizeof(pre),
                                                    (void*)HookedHeGrenadePrecache, "Junk Grenade drums");
    if (!g_detonateVxl && g_heGrenadePrecache)
        g_detonateVxl = (ThisFn)DetourChecked(MP_DETONATE_VXL, det, sizeof(det), (void*)HookedDetonateVxl, "Junk Grenade");
    Log("grenades: IGNITE-10 %s; Junk Grenade %s", g_grenadeThrow ? "thrown as a mine" : "left as it is",
        g_detonateVxl ? "leaves explosive drums (from the next map loaded)" : "left as it is");
}
