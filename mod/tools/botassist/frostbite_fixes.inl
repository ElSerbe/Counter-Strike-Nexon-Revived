// Frost Viper (base weapon_frostbite), and the Demonic Viper and its LE, which are played on it (viper_looks.inl).
// mp.dll CFrostbite vtable 0x11844474: primary 0x10c84190 already fires
// FireBullets3; secondary 0x10c84660 consumes energy and starts the shield
// timer, but creates no frostbiteB_projectile. The remaining server effects
// are restored here. Values are FROSTBITE_prop's 154 registrations at
// 0x10c84b20. Trial profile (2026-11-27) follows the supplied video notes
// with native property values where the video cannot isolate a coefficient.
// Native recharge: 2 energy / 0.6 s in zombie/scenario, capped at 100.
// Beam cost is CModeCost (30); native secondary rejects primary-button input,
// so combined input does not also invoke the 10-energy native orb attack.
// Included by scifi_weapons.inl, after its entity/effect/property helpers.
static FvIdentity TmWeaponId(void* weapon);
#include "viper_looks.inl"
static int FvLookOf(void* weapon); // custom_guns_game.inl: 1 the Demonic Viper, 2 its LE

static bool FvIsWeapon(void* weapon)
{
    unsigned char* w = (unsigned char*)weapon;
    unsigned char* v = w && Readable(w, 12) ? *(unsigned char**)(w + 8) : nullptr;
    return v && Readable(v, EV_CONTAINING_ENTITY + 4) && !strcmp(String(*(int*)v), "weapon_frostbite");
}

static FvIdentity FvWeaponId(void* weapon)
{
    return FvIsWeapon(weapon) ? FvId(*(void**)(*(unsigned char**)((unsigned char*)weapon + 8) + EV_CONTAINING_ENTITY))
                              : FvIdentity();
}

struct FvPlayer
{
    FvIdentity owner, weapon, shieldFx;
    float last = 0, held = 0, cooldown = 0, immune = 0, nextSpecial = 0, nextShield = 0;
    float shieldUntil = 0;
    int hits = 0;
    bool ready = false, armorBlast = false, shieldAnnounced = false, armorGlow = false;
};
struct FvSpike { FvIdentity target, owner, effect; float until; };
struct FvSlow { FvIdentity target; float start, until, speed, gravity, oldSpeed, oldGravity; };
struct FvOrb
{
    FvIdentity owner, weapon, effect;
    V3 at, direction;
    float last, until, speed, radius, height;
    int look;
    bool refunded;
    std::vector<FvIdentity> hits;
};
static FvPlayer g_fv[33];
static std::vector<FvSpike> g_fvSpikes;
static std::vector<FvSlow> g_fvSlows;
static std::vector<FvOrb> g_fvOrbs;
static std::vector<FvIdentity> g_fvBulletHits;
static void* g_fvShooting = nullptr;
static bool g_fvApplying = false;
static bool g_fvRefunded = false; // this attack has given special ammo back
static WeaponFn g_fvPrimary, g_fvSecondary;
static TakeDamageFn g_fvFinalDamage;
static int g_fvLevel = -1;
static std::string g_fvMap;

static void FvTrialTexts(std::map<std::string, std::wstring>& texts)
{
    char ini[MAX_PATH];
    snprintf(ini, sizeof(ini), "%sbotassist.ini", g_dir);
    if (!GetPrivateProfileIntA("BotAssist", "SciFiGunFixes", 1, ini))
        return;
    texts["cso_combo_9214_name"] = L"Frost Orb";
    texts["cso_combo_9214_name2"] = L"Frost Beam";
    texts["cso_combo_9214_name3"] = L"Frost Spike / Frost Shield / Frost Armor";
    texts["cso_combo_9214_desc"] = L"Launch a freezing orb (10 energy).";
    texts["cso_combo_9214_desc2"] = L"Fire a freezing beam (30 energy). Each hit applies Frost Spike.";
    texts["cso_combo_9214_desc3"] =
        L"Spikes last 7 s; applying or consuming one recovers energy.\n"
        L"Shield: 4 s; attacks nearby enemies periodically.\n"
        L"Armor: 20 hits plus 80 s Zombie / 60 s Scenario with the weapon held.";
    // the Demonic Viper's (item 9950) and its LE's: the panel of the weapon in hand asks for those of the one it's made on (#395, FvGuideToken)
    texts["cso_combo_9950_name"] = L"Demon Orb";
    texts["cso_combo_9950_name2"] = L"Demon Beam";
    texts["cso_combo_9950_name3"] = L"Demon Spike / Demon Shield / Demon Armor";
    texts["cso_combo_9950_desc"] = L"Launch a stunning orb of fire (10 energy).";
    texts["cso_combo_9950_desc2"] = L"Fire a burning beam (30 energy). Each hit applies Demon Spike.";
    texts["cso_combo_9950_desc3"] = texts["cso_combo_9214_desc3"];
    texts["cso_item_desc2_frostbite"] = texts["cso_combo_9214_desc"] + std::wstring(L"\n\n") +
        texts["cso_combo_9214_desc2"] + std::wstring(L"\n\n") + texts["cso_combo_9214_desc3"];
}

// The native Frostbite zombie-mode test at 0x106688c0 includes Training
// (55). The shared bot helper excludes it, so restore the weapon's selection
// here as well: training zombie targets use zombie damage/slow coefficients.
static bool FvZombieMode()
{
    return ZombieMode(GameMode()) || GameMode() == MODE_TRAINING;
}

static float FvPropMode(void* weapon, int pvp, int zombie, int scenario, float p, float z, float s)
{
    return CoopMode() ? SfProp(weapon, scenario, s)
                     : FvZombieMode() ? SfProp(weapon, zombie, z) : SfProp(weapon, pvp, p);
}

static float FvMode(void* w, int offset, float p, float z, float s)
{
    return FvPropMode(w, offset, offset + 56, offset + 112, p, z, s);
}

static void FvPrecache(PrecacheFn model, PrecacheFn sound)
{
    if (!g_fvPrimary)
        return;
    static const char* assets[] = { "models/ef_frostbite_projectile.mdl", "models/ef_frostbite_Amode.mdl",
        "models/ef_frostbite_skill.mdl", "models/ef_frostbite_shoot_c.mdl", "models/ef_frostbite_shoot_c02.mdl",
        "models/ef_frostbite_shield.mdl", "models/ef_frostbite_shield02.mdl", "sprites/ef_frostbite_debuff_exp.spr" };
    for (const char* asset : assets)
        model(asset);
    sound("weapons/frostbite-2.wav");
    sound("weapons/frostbite-3.wav");
    sound("weapons/frostbite-2_exp.wav");
    sound("weapons/frostbite_fx_exp.wav");
    FvLooksPrecache(model, sound);
    g_fvMap = String(*(int*)((DWORD)*g_pGlobals + GV_MAPNAME));
}

static void FvReset()
{
    if (g_fvLevel == g_nav.level)
        return;
    g_fvLevel = g_nav.level;
    for (FvPlayer& s : g_fv)
        s = FvPlayer();
    g_fvSpikes.clear();
    g_fvSlows.clear();
    g_fvOrbs.clear();
    g_fvBulletHits.clear();
    g_fvShooting = nullptr;
}

// MPToCL2 case 37, armor type 6 is the native frostbite_loop.webm overlay.
static bool FvArmorGlow(FvPlayer& s, bool enable)
{
    int message=*(int*)(0x121d298c+g_mpDelta);
    if(!FvValid(s.owner)||!message||!g_MessageBegin||!g_WriteByte||!g_WriteShort||!g_MessageEnd)return false;
    g_MessageBegin(1,message,nullptr,s.owner.edict);
    g_WriteByte(37);g_WriteShort(SfIndex(s.owner.edict));g_WriteByte(enable?1:0);g_WriteShort(6);
    g_MessageEnd();
    s.armorGlow=enable;
    return true;
}
static void FvClearShield(FvPlayer& s);

static FvPlayer* FvState(void* player, void* weapon)
{
    FvReset();
    int i = SfIndex(player);
    if (!i || !FvIsWeapon(weapon))
        return nullptr;
    FvPlayer& s = g_fv[i];
    if (!FvValid(s.owner) || s.owner.edict != player ||
        (s.weapon.priv && (!FvValid(s.weapon) || s.weapon.priv != weapon)))
    {
        if (s.armorGlow) FvArmorGlow(s,false);
        FvClearShield(s);
        s = FvPlayer();
        s.owner = FvId(player);
    }
    s.weapon = FvWeaponId(weapon);
    return &s;
}

static bool FvSight(V3 from, void* enemy, void* owner)
{
    TraceResult tr;
    if(SfObstacle(enemy,owner))return Trace(from,Center(enemy),owner,0,tr)||tr.pHit==enemy;
    return Trace(from, Center(enemy), owner, 1, tr);
}

// No second bullet: direct additional effects use the victim's real TakeDamage
// vfunc. Suppress passive recursion while the damage/balance hooks run.
static void FvDeal(void* enemy, void* owner, float damage, bool hideOverhead, void* sourceWeapon = nullptr,
                   bool reportOverkill = false)
{
    if (damage <= 0) return;
    if (SfObstacle(enemy,owner)) { SfHurt(enemy,owner,damage,2); return; }
    if (!SfEnemy(enemy, owner)) return;
    void* priv = PrivateOf(enemy);
    if (!priv || !Readable(*(void***)priv + 17, 4))
        return;
    // Native RadiusDamage (0x114040c0) builds this mandatory 32-byte
    // options block and passes its address as TakeDamage's fifth stack arg.
    // Player::TakeDamage reads options+0x1e at 0x114d70bb unconditionally.
    // A zero argument was therefore aborting every special hit on a player.
    DWORD damageOptions[8] = { 0, 1, 0, 0, 0x01010000, 0x00000100, 0, 0 };
    // Report applied damage, including native parts and morale, using the
    // game-rules damage-number sender. Suppress its automatic pre-bonus value.
    auto target = FvId(enemy), shooter = FvId(owner);
    void* rules = *(void**)(0x121cac30 + g_mpDelta);
    auto table = rules && Readable(rules, 4) ? *(void***)rules : nullptr;
    const int slot = 0x3f0 / 4;
    bool report = !hideOverhead && target.priv && shooter.priv && table &&
        Readable(table + slot, 4) && table[slot];
    float before = report ? F<float>(Vars(enemy), EV_HEALTH) : 0.f;
    if (hideOverhead || report) damageOptions[7] = 1;
    auto previousSource = g_partDamageSource;
    if (sourceWeapon && Readable((unsigned char*)sourceWeapon + 0xd0, 4) &&
        F<void*>((unsigned char*)sourceWeapon, 0xd0) == PrivateOf(owner))
        g_partDamageSource = { PrivateOf(owner), sourceWeapon };
    bool applying = g_fvApplying;
    g_fvApplying = true;
    g_sfSkillDamage++;
    __try
    {
        ((TakeDamageFn)(*(void***)priv)[17])(priv, nullptr, Vars(owner), Vars(owner), damage, 0x1000000, (int)damageOptions);
    }
    __finally
    {
        g_sfSkillDamage--;
        g_fvApplying = applying;
        g_partDamageSource = previousSource;
    }
    if (report && FvValid(target) && FvValid(shooter))
    {
        float after = F<float>(Vars(enemy), EV_HEALTH);
        // Frost Ray reports the full applied hit, including damage below zero HP.
        float dealt = before - (reportOverkill ? after : (std::max)(0.f, after));
        if (dealt > 0.f)
        {
            SfDmgInfo info; SfFillDmgInfo(info);
            int bits = 0x1000000;
            using SendDamage = void(__fastcall*)(void*, void*, void*, void*, float, int*, SfDmgInfo*);
            ((SendDamage)table[slot])(rules, nullptr, shooter.priv, target.priv, dealt, &bits, &info);
        }
    }
}

static void FvDeal(void* enemy, void* owner, float damage)
{
    FvDeal(enemy, owner, damage, false);
}

static void FvSlowEnemy(void* enemy, float duration, float speed, float gravity = 0, float delay = 0)
{
    if (duration <= 0 || speed <= 0 || !SfActor(enemy) || SfBoss(enemy))
        return;
    for (FvSlow& slow : g_fvSlows)
        if (FvValid(slow.target) && slow.target.edict == enemy)
        {
            slow.until = (std::max)(slow.until, Now() + duration);
            slow.speed = (std::min)(slow.speed, speed);
            slow.gravity = (std::max)(slow.gravity, gravity);
            return;
        }
    unsigned char* v = Vars(enemy);
    g_fvSlows.push_back({ FvId(enemy), Now() + delay, Now() + delay + duration, speed, gravity,
                         F<float>(v, EV_MAXSPEED), F<float>(v, SF_EV_GRAVITY) });
}

static void FvKillFx(const FvIdentity& effect)
{
    if (!FvValid(effect))
        return;
    F<int>(Vars(effect.edict), EV_FLAGS) |= SF_FL_KILLME;
    for (SfFx& fx : g_sfFx)
        if (fx.edict == effect.edict && fx.priv == effect.priv && fx.level == effect.level)
            fx.until = 0;
}

static void FvFx(V3 at, const char* model, float life, void* follow = nullptr, V3* direction = nullptr, float scale = 0)
{
    if (g_fvMap != String(*(int*)((DWORD)*g_pGlobals + GV_MAPNAME)))
        return;
    size_t before = g_sfFx.size();
    SfFxSpawn(at, model, nullptr, life);
    if (g_sfFx.size() == before)
        return;
    unsigned char* v = Vars(g_sfFx.back().edict);
    // These effect meshes contain black-backed luminous texture planes.
    // Match the original temporary-entity additive blending rather than
    // drawing those planes as opaque rectangles around the projectile.
    F<int>(v, SF_EV_RENDERMODE) = 5;
    F<float>(v, SF_EV_RENDERAMT) = 255.0f;
    if (scale > 0) F<V3>(v,SF_EV_SCALE)={scale,scale,scale};
    if (follow)
    {
        F<int>(v, LSG_EV_MOVETYPE) = SF_MOVETYPE_FOLLOW;
        F<void*>(v, SF_EV_AIMENT) = follow;
    }
    if (direction)
    {
        F<float>(v, EV_ANGLES) = -asinf(direction->z) * RAD;
        F<float>(v, EV_ANGLES + 4) = atan2f(direction->y, direction->x) * RAD;
    }
}

// client.dll (base 0x01900000): Frostbite event dispatcher 0x025caf30
// dispatches bparam1 1/7=bullet, 2/8=orb, 3/9=beam. Beam 0x025cbac0
// takes radius in fparam1 and distance in fparam2, both in engine units,
// creates the original laser plus rings spaced two radii apart, and uses
// the local viewmodel muzzle attachment. iparam1/2 add punch angles / 100.
// Do not call the bullet event here: it would also draw another bullet trace.
// Special beam follows the crosshair view, without carrying the primary
// attack's lingering punch into a separate upward-tilted effect/damage ray.
static V3 FvBeamAim(void* owner)
{
    unsigned char* v = Vars(owner);
    float pitch = F<float>(v, EV_VANGLE) / RAD;
    float yaw = F<float>(v, EV_VANGLE + 4) / RAD;
    return { cosf(pitch) * cosf(yaw), cosf(pitch) * sinf(yaw), -sinf(pitch) };
}

static bool FvEvent(void* owner, void* weapon, int animation, float radius = 0, float distance = 0)
{
    PlaybackEventFn fn = *(PlaybackEventFn*)(MP_PLAYBACK_EVENT + g_mpDelta);
    unsigned short ev = *(unsigned short*)((unsigned char*)weapon + WPN_EVENT);
    if (!fn || !ev)
        return false;
    unsigned char* v = Vars(owner);
    const float* origin = (const float*)(v + EV_ORIGIN);
    // hw.dll decodes PLAYER event pitch by multiplying it by -3 before
    // dispatch: 0x023c5549 / 0x023c56cd (unreliable), 0x023c5d5c
    // (reliable), constant double -3.0 at 0x02bcd548. Send studio pitch,
    // not raw view pitch; recoil is added later by the weapon event.
    float angles[3] = { -F<float>(v, EV_VANGLE) / 3.0f,
                        F<float>(v, EV_VANGLE + 4), F<float>(v, EV_VANGLE + 8) };
    bool beam = animation == 3 || animation == 9;
    fn(0 /* include the shooter */, owner, ev, 0.0f, origin, angles, radius, distance,
       beam ? 0 : (int)(F<float>(v, EV_PUNCHANGLE) * 100),
       beam ? 0 : (int)(F<float>(v, EV_PUNCHANGLE + 4) * 100), animation, 0);
    return true;
}

// Original Frostbite user message registered by mp.dll 0x1146c67c,
// stored at 0x121d2a8c. client 0x025cb420 dispatches:
// 0/1: add/remove snake marker (short target entity),
// 2: refresh shield (byte player, raw IEEE float seconds remaining),
// 3/4: start/stop shield (byte player). Start creates the foot-following
// ef_frostbite_shield02 model and initializes the original crosshair gauge.
static bool FvMessage(void* owner, int opcode, int target = 0, float remaining = 0)
{
    int message = *(int*)(0x121d2a8c + g_mpDelta);
    int player = SfIndex(owner);
    if (!message || !player || !g_MessageBegin || !g_WriteByte || !g_WriteShort || !g_MessageEnd)
        return false;
    g_MessageBegin(opcode < 2 ? 1 /* MSG_ONE: this owner's marker */ : 2 /* MSG_ALL */, message, nullptr,
                   opcode < 2 ? owner : nullptr);
    g_WriteByte(opcode);
    if (opcode < 2)
        g_WriteShort(target);
    else
        g_WriteByte(player);
    if (opcode == 2)
    {
        unsigned char bytes[4];
        memcpy(bytes, &remaining, sizeof(bytes));
        for (unsigned char byte : bytes)
            g_WriteByte(byte);
    }
    g_MessageEnd();
    return true;
}

static void FvClearShield(FvPlayer& s)
{
    if (s.shieldAnnounced && FvValid(s.owner))
        FvMessage(s.owner.edict, 4);
    s.shieldAnnounced = false;
    s.shieldUntil = 0;
    FvKillFx(s.shieldFx);
    s.shieldFx = FvIdentity();
}

// The shield pulse is the radial wind/ice ring, not the tall skill spikes.
// Its origin belongs on the supporting floor, not at
// a victim's center. Trace world geometry below the hit point; omit the
// visual over a void or inside solid geometry instead of leaving it floating.
static void FvShieldBurst(V3 hit, void* target, int look)
{
    TraceResult floor;
    Trace(hit, hit - V3{ 0, 0, 1024 }, target, 1, floor);
    if (floor.fStartSolid || floor.fAllSolid || floor.flFraction >= 1.0f || floor.vecPlaneNormal[2] < 0.5f)
        return;
    FvFx(Vec(floor.vecEndPos) + V3{ 0, 0, 1 }, FvArt(look, "models/ef_frostbite_shield.mdl"), 0.7f);
}

// This 30-frame sprite is the circular shard burst from the reference,
// unlike ef_frostbite_skill.mdl, which is the raised ground ice attack.
// (the Demonic Viper has one for the orb and another for the coil)
static void FvOrbImpact(V3 at, int look, bool orb)
{
    size_t before = g_sfFx.size();
    FvFx(at, FvArt(look, look && orb ? "sprites/ef_frostbite_bmode_exp.spr" : "sprites/ef_frostbite_debuff_exp.spr"), 1.0f);
    if (g_sfFx.size() == before)
        return;
    SfFx& fx = g_sfFx.back();
    unsigned char* v = Vars(fx.edict);
    F<float>(v, SF_EV_SCALE) = 0.5f;
    F<int>(v, SF_EV_RENDERMODE) = 5; // additive, camera-facing sprite
    F<float>(v, SF_EV_RENDERAMT) = 255;
    F<float>(v, SF_EV_FRAMERATE) = 0; // SfFxFrame advances sprite frames
    fx.start = Now();
    fx.fps = 30;
    fx.frames = !look ? 30 : orb ? 25 : 28;
    SfSound(fx.edict, "weapons/frostbite-2_exp.wav");
}

static void FvCharge(void* weapon, float amount)
{
    // Once an attack. Given for every enemy in the way, a ray through a horde (30 of special ammo) gave back 26 to 52: it could be
    // fired without end.
    if (g_fvRefunded)
        return;
    g_fvRefunded = true;
    int& energy = *(int*)((unsigned char*)weapon + 0x168);
    energy = (std::min)((int)SfProp(weapon, 0xd90, 100), energy + (int)amount);
}

static void FvBlast(void* owner, void* weapon, V3 at, float damage, float radius, float knock = 0, float up = 0)
{
    ForEntitiesNear(at, radius, [&](void* e) {
        if (SfDamageTarget(e, owner) && FvSight(at, e, owner))
        {
            FvIdentity target=FvId(e);
            FvDeal(e, owner, damage*1.5f, false, weapon);
            if (knock > 0 && FvValid(target) && Alive(e))
                SfKnock(e, at, knock, up);
        }
    });
}

// A successful hit can plant a spike; another hit by its owner consumes it.
// Secondary/beam hits consume an old spike, then always plant a new one.
static void FvHit(void* owner, void* weapon, void* enemy, int mode)
{
    FvPlayer* s = FvState(owner, weapon);
    if (!s || !SfActor(enemy))
        return;
    s->hits++;
    if (!SfEnemy(enemy, owner))
        return; // a killing hit still counts toward Frost Armor
    for (size_t k = 0; k < g_fvSpikes.size(); k++)
    {
        FvSpike& spike = g_fvSpikes[k];
        if (FvValid(spike.target) && FvValid(spike.owner) && spike.owner.edict == owner &&
            spike.target.edict == enemy && Now() < spike.until)
        {
            FvMessage(owner, 1, g_IndexOfEdict(enemy));
            FvKillFx(spike.effect);
            g_fvSpikes.erase(g_fvSpikes.begin() + k);
            V3 at = Center(enemy);
            float radius = SfProp(weapon, 0x1ed8, 2.5f) * SF_METER;
            FvBlast(owner, weapon, at, FvMode(weapon, 0x1f10, 8, 8610, 22280), radius);
            ForEntitiesNear(at, radius, [&](void* e) {
                if (SfEnemy(e, owner) && FvSight(at, e, owner))
                    FvSlowEnemy(e, FvPropMode(weapon, 0x1fb8, 0x2060, 0x2108, 0, 1.5f, 1.5f),
                                FvPropMode(weapon, 0x1ff0, 0x2098, 0x2140, 0, 150, 150),
                                FvPropMode(weapon, 0x2028, 0x20d0, 0x2178, 0, 1, 1));
            });
            FvOrbImpact(Center(enemy), FvLookOf(weapon), false);
            FvCharge(weapon, FvMode(weapon, 0x1ce0, 1, 2, 2));
            break;
        }
    }
    // Requested behavior: secondary impacts and beam hits apply the snake
    // marker reliably. Primary fire may consume a marker but never plants one.
    if (mode == 2 || mode == 3)
    {
        float duration = SfProp(weapon, 0x21b0, 7);
        FvMessage(owner, 0, g_IndexOfEdict(enemy));
        g_fvSpikes.push_back({ FvId(enemy), FvId(owner), FvIdentity(), Now() + duration });
        FvCharge(weapon, FvMode(weapon, 0x1ce0, 1, 2, 2));
        FvSlowEnemy(enemy, CoopMode() ? SfProp(weapon, 0x1e68, 1.5f)
                                     : FvZombieMode() ? SfProp(weapon, 0x1df8, 1.5f) : 0,
                    CoopMode() ? SfProp(weapon, 0x1ea0, 120) : SfProp(weapon, 0x1e30, 120));
    }
}

static void FvShield(void* owner, void* weapon)
{
    FvPlayer* s = FvState(owner, weapon);
    if (!s)
        return;
    float duration = SfProp(weapon, 0x16f8, 4);
    bool refresh = s->shieldAnnounced && Now() < s->shieldUntil;
    s->shieldUntil = Now() + duration;
    *(float*)((unsigned char*)weapon + 0x22c) = s->shieldUntil;
    *(int*)((unsigned char*)weapon + 0x1c0) = 1;
    FvKillFx(s->shieldFx);
    s->shieldFx = FvIdentity();
    if (FvMessage(owner, refresh ? 2 : 3, 0, duration))
    {
        s->shieldAnnounced = true;
        return;
    }
    size_t effects = g_sfFx.size();
    FvFx(Origin(owner), FvArt(FvLookOf(weapon), "models/ef_frostbite_shield.mdl"), duration, owner);
    s->shieldFx = effects != g_sfFx.size() ? FvId(g_sfFx.back().edict) : FvIdentity();
}

// One combined-button discharge spends only CModeCost. Keep the native
// recharge path; postpone its next tick just as the native orb attack does.
static bool FvSpendBeam(FvPlayer& s, void* weapon)
{
    if (Now() < s.nextSpecial)
        return false;
    int& energy = *(int*)((unsigned char*)weapon + 0x168);
    int cost = (int)SfProp(weapon, 0xfc0, 30);
    if (cost <= 0 || energy < cost)
        return false;
    energy -= cost;
    float cycle = (std::max)(0.05f, SfProp(weapon, 0xa48, 0.75f));
    s.nextSpecial = Now() + cycle;
    *(float*)((unsigned char*)weapon + WPN_NEXT_PRIMARY) = cycle;
    *(float*)((unsigned char*)weapon + WPN_NEXT_SECONDARY) = cycle;
    *(float*)((unsigned char*)weapon + 0x21c) = Now() + SfProp(weapon, 0xea8, 0.6f);
    return true;
}

// Target failures must not suppress the firing event or interrupt the
// remaining victims. Keep the native module/offset in the log for diagnosis.
static int FvFault(EXCEPTION_POINTERS* ep, const char* stage)
{
    struct Seen { const char* stage; int count; };
    static Seen seen[8] = {};
    int slot = 0;
    for (; slot < 7 && seen[slot].stage && strcmp(seen[slot].stage, stage); slot++) {}
    seen[slot].stage = stage;
    if (seen[slot].count++ < 4)
    {
        DWORD at = (DWORD)ep->ExceptionRecord->ExceptionAddress, offset = 0;
        char module[64] = "?";
        ModuleOf(at, module, sizeof(module), offset);
        DWORD address = ep->ExceptionRecord->NumberParameters >= 2 ?
                        (DWORD)ep->ExceptionRecord->ExceptionInformation[1] : 0;
        Log("Frost Viper fault [%s]: 0x%08lX at %s+0x%lX, memory 0x%08lX, eax %08lX ecx %08lX edx %08lX",
            stage, ep->ExceptionRecord->ExceptionCode, module, offset, address,
            ep->ContextRecord->Eax, ep->ContextRecord->Ecx, ep->ContextRecord->Edx);
    }
    return EXCEPTION_EXECUTE_HANDLER;
}

static bool FvBeamTarget(void* e, void* owner, void* weapon, V3 start, V3 direction, float range, float radius)
{
    const char* stage = "beam target filter";
    bool damaged = false;
    __try
    {
        if (!SfDamageTarget(e, owner))
            return false;
        V3 d = SfDamagePoint(e,start,owner) - start;
        float along = d.x * direction.x + d.y * direction.y + d.z * direction.z;
        if (along < 0 || along > range || Len(d - direction * along) > radius || !FvSight(start, e, owner))
            return false;
        float hpBefore = F<float>(Vars(e), EV_HEALTH);
        FvIdentity victim = FvId(e);
        stage = "beam target damage";
        FvDeal(e, owner, FvMode(weapon, 0xaf0, 35, 16666, 46520) * 1.15f * 1.5f, false, weapon, true); // requested +15% beam damage
        damaged = true;
        if (!FvValid(victim))
            return true;
        static int healthLogs = 0;
        if (healthLogs++ < 16)
            Log("Frost Viper beam: target %s health %.1f -> %.1f", ClassName(e), hpBefore, F<float>(Vars(e), EV_HEALTH));
        stage = "beam target spike";
        if(SfActor(e))FvHit(owner, weapon, e, 3);
        stage = "beam target slow";
        FvSlowEnemy(e, FvPropMode(weapon, 0xb98, 0xc40, 0xce8, 0, 2, 2),
                    FvPropMode(weapon, 0xbd0, 0xc78, 0xd20, 0, 50, 50),
                    FvPropMode(weapon, 0xc08, 0xcb0, 0xd58, 0, 7, 2));
        return true;
    }
    __except (FvFault(GetExceptionInformation(), stage))
    {
        return damaged;
    }
}

static void FvBeam(void* owner, void* weapon)
{
    FvPlayer* s = FvState(owner, weapon);
    if (!s || !FvSpendBeam(*s, weapon))
        return;
    V3 start = Eye(owner), direction = FvBeamAim(owner);
    float range = SfProp(weapon, 0xa80, 51) * SF_METER;
    TraceResult tr;
    Trace(start, start + direction * range, owner, 1, tr);
    range *= tr.flFraction;
    float radius = SfProp(weapon, 0xab8, 4) * SF_METER;
    // Send the tunnel/laser before any target-dependent damage or passive.
    if (!FvEvent(owner, weapon, 9 /* shootC_charge */, radius, range))
    {
        if (g_sendWeaponAnim)
            g_sendWeaponAnim(weapon, nullptr, 9, 0);
        const int look = FvLookOf(weapon);
        SfSound(owner, FvArt(look, "weapons/frostbite-3.wav"));
        FvFx(start, FvArt(look, "models/ef_frostbite_shoot_c.mdl"), 0.7f, nullptr, &direction);
        FvFx(start + direction * range, FvArt(look, "models/ef_frostbite_shoot_c02.mdl"), 0.7f, nullptr, &direction);
    }
    FvShield(owner, weapon);
    g_fvRefunded = false;
    int hitCount = 0;
    ForEntitiesNear(start, range + radius, [&](void* e) {
        if (FvBeamTarget(e, owner, weapon, start, direction, range, radius))
            hitCount++;
    });
    static int beamLogs = 0;
    if (beamLogs++ < 16)
        Log("Frost Viper beam: %d target(s), range %.1f, direction %.3f %.3f %.3f", hitCount, range, direction.x, direction.y, direction.z);
}

static void FvAimAssist(void* owner, void* weapon)
{
    if (!ZombieMode(GameMode()))
        return;
    V3 start = Eye(owner), forward = SfAim(owner);
    float best = cosf(SfProp(weapon, 0x540, 5) / RAD);
    void* target = nullptr;
    ForEntitiesNear(start, SfProp(weapon, 0x578, 35) * SF_METER, [&](void* e) {
        if (!SfEnemy(e, owner))
            return;
        V3 d = Center(e) - start;
        float distance = Len(d);
        if (distance < 1)
            return;
        float dot = (d.x * forward.x + d.y * forward.y + d.z * forward.z) / distance;
        if (dot > best && FvSight(start, e, owner))
        {
            best = dot;
            target = e;
        }
    });
    if (target)
    {
        V3 d = Center(target) - start;
        unsigned char* v = Vars(owner);
        F<float>(v, EV_VANGLE) = -atan2f(d.z, sqrtf(d.x * d.x + d.y * d.y)) * RAD - F<float>(v, EV_PUNCHANGLE);
        F<float>(v, EV_VANGLE + 4) = atan2f(d.y, d.x) * RAD - F<float>(v, EV_PUNCHANGLE + 4);
    }
}

// Aim assistance changes only this native shot's direction. Always restore the
// player's view, including if native code raises an exception.
static void FvNativePrimary(void* owner, void* weapon, void* edx, V3* direction)
{
    unsigned char* v = Vars(owner);
    float pitch = F<float>(v, EV_VANGLE), yaw = F<float>(v, EV_VANGLE + 4);
    __try
    {
        FvAimAssist(owner, weapon);
        *direction = SfAim(owner);
        g_fvPrimary(weapon, edx);
    }
    __finally
    {
        F<float>(v, EV_VANGLE) = pitch;
        F<float>(v, EV_VANGLE + 4) = yaw;
    }
}

static void FvPrimaryBody(void* weapon, void* edx)
{
    void* pp = *(void**)((unsigned char*)weapon + WPN_PLAYER);
    void* owner = pp ? *(void**)(*(unsigned char**)((unsigned char*)pp + 8) + EV_CONTAINING_ENTITY) : nullptr;
    if (!owner || !FvState(owner, weapon))
    {
        g_fvPrimary(weapon, edx);
        return;
    }
    if ((F<int>(Vars(owner), SF_EV_BUTTON) & (1 | SF_IN_ATTACK2)) == (1 | SF_IN_ATTACK2))
    {
        FvBeam(owner, weapon);
        return;
    }
    g_fvBulletHits.clear();
    g_fvShooting = weapon;
    V3 shotDirection;
    FvNativePrimary(owner, weapon, edx, &shotDirection);
    g_fvShooting = nullptr;
    // Native penetration may report several victims. Each receives its passive;
    // only the first hit is the origin of the fan behind the target.
    if (!g_fvBulletHits.empty() && FvValid(g_fvBulletHits.front()))
    {
        void* first = g_fvBulletHits.front().edict;
        V3 at = Center(first), forward = shotDirection;
        float radius = SfProp(weapon, 0x428, 6) * SF_METER;
        float cosine = cosf(SfProp(weapon, 0x460, 150) * 0.5f / RAD);
        FvFx(at, FvArt(FvLookOf(weapon), "models/ef_frostbite_Amode.mdl"), 0.5f, nullptr, &forward, 1.f);
        ForEntitiesNear(at, radius, [&](void* e) {
            V3 d = Center(e) - at;
            float length = Len(d);
            if (e != first && SfDamageTarget(e, owner) && length > 1 &&
                (d.x * forward.x + d.y * forward.y + d.z * forward.z) / length >= cosine && FvSight(at, e, owner))
                FvDeal(e, owner, FvMode(weapon, 0x498, 8, 519, 2499) * 1.5f, false, weapon);
        });
    }
    g_fvRefunded = false;
    for (const FvIdentity& hit : g_fvBulletHits)
        if (FvValid(hit))
            FvHit(owner, weapon, hit.edict, 1);
}

static void FvSecondaryBody(void* weapon, void* edx)
{
    void* pp = *(void**)((unsigned char*)weapon + WPN_PLAYER);
    void* owner = pp ? *(void**)(*(unsigned char**)((unsigned char*)pp + 8) + EV_CONTAINING_ENTITY) : nullptr;
    FvPlayer* s = owner ? FvState(owner, weapon) : nullptr;
    if (!s)
    {
        g_fvSecondary(weapon, edx);
        return;
    }
    if (F<int>(Vars(owner), SF_EV_BUTTON) & 1)
    {
        FvBeam(owner, weapon);
        return;
    }
    if (Now() < s->nextSpecial)
        return;
    int before = *(int*)((unsigned char*)weapon + 0x168);
    g_fvSecondary(weapon, edx);
    if (*(int*)((unsigned char*)weapon + 0x168) >= before)
        return;
    s->nextSpecial = Now() + (std::max)(0.05f, SfProp(weapon, 0x5b0, 1));
    if (!FvEvent(owner, weapon, 8 /* shootB_charge */))
    {
        if (g_sendWeaponAnim)
            g_sendWeaponAnim(weapon, nullptr, 8, 0);
        SfSound(owner, FvArt(FvLookOf(weapon), "weapons/frostbite-2.wav"));
    }
    FvOrb orb;
    orb.owner = FvId(owner);
    orb.weapon = FvWeaponId(weapon);
    orb.at = Eye(owner);
    orb.direction = SfAim(owner);
    orb.last = Now();
    orb.until = Now() + SfProp(weapon, 0x5e8, 4);
    orb.speed = SfProp(weapon, 0x620, 1800);
    orb.radius = SfProp(weapon, 0x658, 3) * SF_METER;
    orb.height = SfProp(weapon, 0x690, 2.5f) * SF_METER;
    orb.look = FvLookOf(weapon);
    orb.refunded = false;
    size_t effects = g_sfFx.size();
    FvFx(orb.at, FvArt(orb.look, "models/ef_frostbite_projectile.mdl"), orb.until - Now(), nullptr, &orb.direction);
    if (effects != g_sfFx.size())
    {
        orb.effect = FvId(g_sfFx.back().edict);
        unsigned char* v = Vars(orb.effect.edict);
        F<int>(v, LSG_EV_MOVETYPE) = LSG_MOVETYPE_NOCLIP;
        F<float>(v, EV_VELOCITY) = orb.direction.x * orb.speed;
        F<float>(v, EV_VELOCITY + 4) = orb.direction.y * orb.speed;
        F<float>(v, EV_VELOCITY + 8) = orb.direction.z * orb.speed;
    }
    g_fvOrbs.push_back(orb);
    FvShield(owner, weapon);
}

static void __fastcall HookedFvPrimary(void* weapon, void* edx)
{
    __try { FvPrimaryBody(weapon, edx); }
    __except (FvFault(GetExceptionInformation(), "primary"))
    {
        g_fvShooting = nullptr;
        Log("Frost Viper: primary exception 0x%08lX", GetExceptionCode());
    }
}
static void __fastcall HookedFvSecondary(void* weapon, void* edx)
{
    __try { FvSecondaryBody(weapon, edx); }
    __except (FvFault(GetExceptionInformation(), "secondary")) { Log("Frost Viper: secondary exception 0x%08lX", GetExceptionCode()); }
}

// CBasePlayer::TakeDamage calls 0x11407280 at these three sites AFTER
// kevlar/mode/module reductions and integer rounding, before health is taken.
// Gate the final damage there instead of mistaking a raw, survivable hit for
// a fatal hit. Other players continue through the unchanged original callee.
static void FvConsumeArmor(FvPlayer& s)
{
    s.ready=false;
    s.held=0;
    s.hits=0;
    float invuln=SfProp(s.weapon.priv,0x11f0,2);
    s.immune=Now()+(invuln>0?invuln:2.f);
    float cooldown=FvMode(s.weapon.priv,0x1148,99999,80,60);
    s.cooldown=Now()+(cooldown>0?cooldown:(CoopMode()?60.f:80.f));
    s.armorBlast=true;
    if(s.armorGlow)FvArmorGlow(s,false);
}

static bool FvArmorEarlyBlocks(void* victimPriv, void* attackerPev, float damage)
{
    if(!g_fvPrimary||damage<=0||!victimPriv)return false;
    auto v=F<unsigned char*>((unsigned char*)victimPriv,8);
    if(!v||!(F<int>(v,EV_FLAGS)&FL_CLIENT))return false;
    void* victim=F<void*>(v,EV_CONTAINING_ENTITY);
    const int index=SfIndex(victim);
    if(index<1||index>32)return false;
    auto& s=g_fv[index];
    if(!FvValid(s.owner)||s.owner.edict!=victim)return false;
    if(Now()<s.immune)return true;
    if(!s.ready||!FvValid(s.weapon)||F<void*>((unsigned char*)s.weapon.priv,WPN_PLAYER)!=victimPriv||
       CoopMode()||!FvZombieMode()||!attackerPev)return false;
    auto av=(unsigned char*)attackerPev;
    if(!Readable(av,EV_CONTAINING_ENTITY+4)||!(F<int>(av,EV_FLAGS)&FL_CLIENT))return false;
    void* attacker=F<void*>(av,EV_CONTAINING_ENTITY);
    auto ap=(unsigned char*)PrivateOf(attacker), vp=(unsigned char*)victimPriv;
    bool zombie=attacker&&attacker!=victim&&((ap&&Readable(ap+0x2166,1)&&ap[0x2166])||
        (TeamOf(attacker)==1&&TeamOf(victim)==2));
    if(!zombie||!Readable(vp+0x2166,1)||vp[0x2166])return false;
    FvConsumeArmor(s); // Zombie infection would bypass the final HP damage call.
    return true;
}
static bool SafeFvArmorEarlyBlocks(void* victim,void* attacker,float damage)
{
    __try { return FvArmorEarlyBlocks(victim,attacker,damage); }
    __except(EXCEPTION_EXECUTE_HANDLER) {return false;}
}

static bool FvArmorBlocks(void* victimPriv, float damage)
{
    if (damage <= 0)
        return false;
    unsigned char* v = victimPriv ? *(unsigned char**)((unsigned char*)victimPriv + 8) : nullptr;
    if (!v || !(F<int>(v, EV_FLAGS) & FL_CLIENT))
        return false;
    void* victim = *(void**)(v + EV_CONTAINING_ENTITY);
    int vi = SfIndex(victim);
    if (vi < 1 || vi > 32 || !FvValid(g_fv[vi].owner) || g_fv[vi].owner.edict != victim)
        return false;
    FvPlayer& s = g_fv[vi];
    if (Now() < s.immune)
        return true;
    if (!s.ready || !(FvZombieMode() || CoopMode()) || !FvValid(s.weapon) ||
        *(void**)((unsigned char*)s.weapon.priv + WPN_PLAYER) != victimPriv || damage < F<float>(v, EV_HEALTH))
        return false;
    FvConsumeArmor(s);
    return true;
}

static bool SafeNbArmorBlocks(void* victim,void* attacker,float damage);
static int __fastcall HookedFvFinalDamage(void* victim, void* edx, void* inflictor, void* attacker,
                                        float damage, int bits, int extra)
{
    bool block = false;
    __try { block = SafeNbArmorBlocks(victim, attacker, damage) || FvArmorBlocks(victim, damage); }
    __except (EXCEPTION_EXECUTE_HANDLER) { Log("Frost Viper: armor check exception 0x%08lX", GetExceptionCode()); }
    return block ? 0 : g_fvFinalDamage(victim, edx, inflictor, attacker, damage, bits, extra);
}

// Only this native property read feeds FireBullets3's damage argument.
// Scale before the engine's normal damage, morale and part calculations.
static float __fastcall FvPrimaryDamageProp(void* value,void* edx,int index)
{
    return 1.5f*((SfPropGetFn)(SF_PROP_GET+g_mpDelta))(value,edx,index);
}
static void FvFixPrimaryDamage(DWORD delta)
{
    auto site=(unsigned char*)(0x10c8c2a8+delta);
    if(!Readable(site,5)||site[0]!=0xe8||
       (DWORD)(site+5)+*(DWORD*)(site+1)!=SF_PROP_GET+delta)return;
    DWORD protection;
    if(!VirtualProtect(site,5,PAGE_EXECUTE_READWRITE,&protection))return;
    *(DWORD*)(site+1)=(DWORD)FvPrimaryDamageProp-(DWORD)(site+5);
    FlushInstructionCache(GetCurrentProcess(),site,5);
    VirtualProtect(site,5,protection,&protection);
}
static void FixFrostbite(DWORD delta)
{
    char ini[MAX_PATH];
    snprintf(ini, sizeof(ini), "%sbotassist.ini", g_dir);
    if (!GetPrivateProfileIntA("BotAssist", "SciFiGunFixes", 1, ini))
        return;
    // Check every site before writing any of them. A different build retains
    // normal damage handling and does not enable this weapon repair.
    static const DWORD damageSites[] = { 0x114d8973, 0x114d94e8, 0x114dcf78 };
    for (DWORD address : damageSites)
    {
        unsigned char* site = (unsigned char*)(address + delta);
        if (!Readable(site, 5) || site[0] != 0xe8 ||
            (DWORD)(site + 5) + *(DWORD*)(site + 1) != 0x11407280 + delta)
        {
            Log("Frost Viper: unexpected final-damage call at 0x%08lX; repair not installed", address);
            return;
        }
    }
    DWORD protections[3];
    for (int i = 0; i < 3; i++)
        if (!VirtualProtect((void*)(damageSites[i] + delta), 5, PAGE_EXECUTE_READWRITE, &protections[i]))
        {
            for (int j = 0; j < i; j++)
            {
                DWORD ignored;
                VirtualProtect((void*)(damageSites[j] + delta), 5, protections[j], &ignored);
            }
            Log("Frost Viper: final-damage calls cannot be patched; repair not installed");
            return;
        }
    // Both observed tables share these entries; cover the simple-weapon wrapper
    // as well as the concrete class, and leave other weapon variants untouched.
    int installed = 0;
    for (DWORD address : { 0x11844474UL, 0x11844060UL })
    {
        void** vt = (void**)(address + delta);
        if (!Readable(vt, 0x2a4) || vt[0x29c / 4] != (void*)(0x10c84190 + delta) ||
            vt[0x2a0 / 4] != (void*)(0x10c84660 + delta))
            continue;
        DWORD old;
        if (!VirtualProtect(vt + 0x29c / 4, 8, PAGE_READWRITE, &old))
            continue;
        g_fvPrimary = (WeaponFn)vt[0x29c / 4];
        g_fvSecondary = (WeaponFn)vt[0x2a0 / 4];
        vt[0x29c / 4] = (void*)HookedFvPrimary;
        vt[0x2a0 / 4] = (void*)HookedFvSecondary;
        VirtualProtect(vt + 0x29c / 4, 8, old, &old);
        installed++;
    }
    if (installed) {
        g_fvFinalDamage = (TakeDamageFn)(0x11407280 + delta);
        FvFixPrimaryDamage(delta);
    }
    for (int i = 0; i < 3; i++)
    {
        unsigned char* site = (unsigned char*)(damageSites[i] + delta);
        if (installed)
        {
            *(DWORD*)(site + 1) = (DWORD)HookedFvFinalDamage - (DWORD)(site + 5);
            FlushInstructionCache(GetCurrentProcess(), site, 5);
        }
        DWORD ignored;
        VirtualProtect(site, 5, protections[i], &ignored);
    }
    Log("Frost Viper: %d of 2 class tables hooked (CSNZ1: valid damage context / secondary markers)", installed);
}

static float FvOnDamage(void* victimPriv, void* attackerPev, float damage)
{
    if (!g_fvPrimary || damage <= 0)
        return damage;
    FvReset();
    unsigned char* v = victimPriv ? *(unsigned char**)((unsigned char*)victimPriv + 8) : nullptr;
    if (!v)
        return damage;
    void* victim = *(void**)(v + EV_CONTAINING_ENTITY);
    int vi = (F<int>(v, EV_FLAGS) & FL_CLIENT) ? SfIndex(victim) : 0;
    if (vi && FvValid(g_fv[vi].owner) && g_fv[vi].owner.edict == victim)
    {
        FvPlayer& s = g_fv[vi];
        if (Now() < s.immune)
            return 0;
    }
    if (!g_fvApplying && g_fvShooting && attackerPev)
    {
        void* owner = *(void**)((unsigned char*)attackerPev + EV_CONTAINING_ENTITY);
        if (PrivateOf(owner) == *(void**)((unsigned char*)g_fvShooting + WPN_PLAYER) && SfEnemy(victim, owner))
        {
            bool seen = false;
            for (const FvIdentity& h : g_fvBulletHits)
                if (h.edict == victim)
                    seen = true;
            if (!seen)
                g_fvBulletHits.push_back(FvId(victim));
        }
    }
    return damage;
}

static void FvFrame()
{
    if (!g_fvPrimary)
        return;
    FvReset();
    float now = Now();
    for (int i = 1; i <= 32; i++)
    {
        void* e = SfPlayerAt(i);
        if (!e || *(int*)e || !PrivateOf(e) || !(F<int>(Vars(e), EV_FLAGS) & FL_CLIENT))
        {
            if(g_fv[i].armorGlow)FvArmorGlow(g_fv[i],false);
            FvClearShield(g_fv[i]);
            g_fv[i] = FvPlayer();
            continue;
        }
        FvPlayer& s = g_fv[i];
        if (!FvValid(s.owner) || s.owner.edict != e)
        {
            s = FvPlayer();
            s.owner = FvId(e);
        }
        if (!Alive(e))
        {
            if(s.armorGlow)FvArmorGlow(s,false);
            FvClearShield(s);
            s = FvPlayer();
            continue;
        }
        void* owned=SfOwnedWeapon(e,FvIsWeapon);
        if(owned)FvState(e,owned);
        float dt = s.last > 0 && now >= s.last ? now - s.last : 0;
        s.last = now;
        if (!FvValid(s.weapon) || *(void**)((unsigned char*)s.weapon.priv + WPN_PLAYER) != PrivateOf(e))
        {
            if(s.armorGlow)FvArmorGlow(s,false);
            FvClearShield(s);
            s.ready = false;
            s.held = 0;
            s.hits = 0;
            s.shieldUntil = 0;
            continue;
        }
        void* w = s.weapon.priv;
        if (s.shieldAnnounced && now >= s.shieldUntil)
            FvClearShield(s);
        if (FvZombieMode() || CoopMode())
        {
            // Possession time and successful enemy hits both gate Frost Armor.
            s.held += dt;
            float needTime=CoopMode()?60.f:80.f;
            if (!s.ready && now >= s.cooldown && s.held >= needTime && s.hits >= 20)
            {
                s.ready = true;
            }
        }
        if(s.armorGlow!=s.ready)FvArmorGlow(s,s.ready);
        if (s.armorBlast)
        {
            s.armorBlast = false;
            FvBlast(e, w, Origin(e), FvMode(w, 0x1228, 0, 6000, 16000), SfProp(w, 0x12d0, 7) * SF_METER,
                    (std::max)(1700.f,FvMode(w, 0x1308, 0, 1700, 500)),
                    (std::max)(150.f,FvMode(w, 0x13b0, 0, 150, 100)));
            ForEntitiesNear(Origin(e), SfProp(w, 0x12d0, 7) * SF_METER, [&](void* enemy) {
                if (SfEnemy(enemy, e) && FvSight(Eye(e), enemy, e))
                    FvSlowEnemy(enemy, FvPropMode(w, 0x1500, 0x15a8, 0x1650, 0, 2.5f, 2.5f),
                                FvPropMode(w, 0x1538, 0x15e0, 0x1688, 0, 100, 100),
                                FvPropMode(w, 0x1570, 0x1618, 0x16c0, 0, 1, 1), 0.5f);
            });
            V3 at=Origin(e);TraceResult ground={};
            Trace(at,at-V3{0,0,1024},e,1,ground);
            if(ground.flFraction<1&&!ground.fStartSolid&&!ground.fAllSolid)at=Vec(ground.vecEndPos)+V3{0,0,1};
            else at=at-V3{0,0,36};
            FvFx(at,FvArt(FvLookOf(w),"models/ef_frostbite_skill.mdl"),1.2f,nullptr,nullptr,1.f);
            SfSound(e, FvArt(FvLookOf(w), "weapons/frostbite_fx_exp.wav"));
        }
        if (now < s.shieldUntil && now >= s.nextShield)
        {
            void* target = nullptr;
            const float range = SfProp(w, 0x1730, 5.5f) * SF_METER;
            float best = range;
            ForEntitiesNear(Origin(e), range, [&](void* enemy) {
                float distance = Len(Center(enemy) - Center(e));
                if (distance<range && SfDamageTarget(enemy,e) && FvSight(Eye(e),enemy,e) &&
                    SfPreferDamageTarget(enemy,target,distance,best))
                {
                    best = distance;
                    target = enemy;
                }
            });
            s.nextShield = now + SfProp(w, target ? 0x17d8 : 0x17a0, target ? 1.5f : 0.1f);
            if (target)
            {
                V3 at = Center(target);
                FvBlast(e, w, at, FvMode(w, 0x1810, 10, 2410, 6120), SfProp(w, 0x1768, 2.5f) * SF_METER);
                ForEntitiesNear(at, SfProp(w, 0x1768, 2.5f) * SF_METER, [&](void* enemy) {
                    if (SfEnemy(enemy, e) && FvSight(at, enemy, e))
                    {
                        SfKnock(enemy, Origin(e), FvPropMode(w, 0x1a08, 0x1a78, 0x1ae8, 0, 1500, 200), FvPropMode(w, 0x1a40, 0x1ab0, 0x1b20, 0, 100, 100));
                        FvSlowEnemy(enemy, FvPropMode(w, 0x18b8, 0x1928, 0x1998, 0, 1.5f, 1.5f),
                                    FvPropMode(w, 0x18f0, 0x1960, 0x19d0, 0, 140, 140), 0, 0.5f);
                    }
                });
                FvShieldBurst(at, target, FvLookOf(w));
            }
        }
    }
    for (size_t k = 0; k < g_fvOrbs.size();)
    {
        FvOrb& orb = g_fvOrbs[k];
        if (!FvValid(orb.owner) || !Alive(orb.owner.edict) || !FvValid(orb.weapon) ||
            *(void**)((unsigned char*)orb.weapon.priv + WPN_PLAYER) != orb.owner.priv || now >= orb.until)
        {
            FvKillFx(orb.effect);
            g_fvOrbs.erase(g_fvOrbs.begin() + k);
            continue;
        }
        V3 from = orb.at;
        float travel = (std::max)(0.0f, now - orb.last) * orb.speed;
        TraceResult tr;
        Trace(from, from + orb.direction * travel, orb.owner.edict, 1, tr);
        travel *= tr.flFraction;
        orb.at = from + orb.direction * travel;
        orb.last = now;
        ForEntitiesNear((from + orb.at) * 0.5f, travel * 0.5f + orb.radius + orb.height, [&](void* enemy) {
            if (!SfDamageTarget(enemy, orb.owner.edict))
                return;
            for (const FvIdentity& hit : orb.hits)
                if (FvValid(hit) && hit.edict == enemy)
                    return;
            V3 d = Center(enemy) - from;
            float along = (std::max)(0.0f, (std::min)(travel, d.x * orb.direction.x + d.y * orb.direction.y + d.z * orb.direction.z));
            V3 closest = from + orb.direction * along, offset = SfDamagePoint(enemy,closest,orb.owner.edict) - closest;
            if (fabsf(offset.z) > orb.height || sqrtf(offset.x * offset.x + offset.y * offset.y) > orb.radius ||
                !FvSight(closest, enemy, orb.owner.edict))
                return;
            orb.hits.push_back(FvId(enemy));
            FvOrbImpact(Center(enemy), orb.look, true);
            FvDeal(enemy, orb.owner.edict, FvMode(orb.weapon.priv, 0x700, 14, 7718, 9964) * 1.5f, false, orb.weapon.priv);
            g_fvRefunded = orb.refunded;
            FvHit(orb.owner.edict, orb.weapon.priv, enemy, 2);
            orb.refunded = g_fvRefunded;
            FvSlowEnemy(enemy, FvPropMode(orb.weapon.priv, 0x7a8, 0x850, 0x8f8, 0, 1.5f, 1.5f),
                        FvPropMode(orb.weapon.priv, 0x7e0, 0x888, 0x930, 0, 120, 120),
                        FvPropMode(orb.weapon.priv, 0x818, 0x8c0, 0x968, 0, 7, 2));
        });
        if (tr.flFraction < 1)
        {
            FvOrbImpact(orb.at - orb.direction * 2.0f, orb.look, true);
            orb.until = now;
            FvKillFx(orb.effect);
        }
        k++;
    }
    for (size_t k = 0; k < g_fvSpikes.size();)
        if (!FvValid(g_fvSpikes[k].target) || !FvValid(g_fvSpikes[k].owner) ||
            !Alive(g_fvSpikes[k].target.edict) || !Alive(g_fvSpikes[k].owner.edict) || now >= g_fvSpikes[k].until)
        {
            if (FvValid(g_fvSpikes[k].owner) && FvValid(g_fvSpikes[k].target))
                FvMessage(g_fvSpikes[k].owner.edict, 1, g_IndexOfEdict(g_fvSpikes[k].target.edict));
            FvKillFx(g_fvSpikes[k].effect);
            g_fvSpikes.erase(g_fvSpikes.begin() + k);
        }
        else
            k++;
    for (size_t k = 0; k < g_fvSlows.size();)
    {
        FvSlow& slow = g_fvSlows[k];
        if (!FvValid(slow.target))
        {
            g_fvSlows.erase(g_fvSlows.begin() + k);
            continue;
        }
        unsigned char* v = Vars(slow.target.edict);
        if (now >= slow.until || !Alive(slow.target.edict) || SfBoss(slow.target.edict))
        {
            if (F<float>(v, EV_MAXSPEED) == slow.speed)
                F<float>(v, EV_MAXSPEED) = slow.oldSpeed;
            if (slow.gravity > 0 && F<float>(v, SF_EV_GRAVITY) == slow.gravity)
                F<float>(v, SF_EV_GRAVITY) = slow.oldGravity;
            g_fvSlows.erase(g_fvSlows.begin() + k);
            continue;
        }
        if (now < slow.start)
        {
            k++;
            continue;
        }
        if (slow.gravity > 0)
            F<float>(v, SF_EV_GRAVITY) = slow.gravity;
        if (F<float>(v, EV_MAXSPEED) <= 0 || F<float>(v, EV_MAXSPEED) > slow.speed)
            F<float>(v, EV_MAXSPEED) = slow.speed;
        float* vel = (float*)(v + EV_VELOCITY);
        float speed = sqrtf(vel[0] * vel[0] + vel[1] * vel[1]);
        if (speed > slow.speed)
        {
            vel[0] *= slow.speed / speed;
            vel[1] *= slow.speed / speed;
        }
        k++;
    }
}

static void SafeFvFrame()
{
    __try { FvFrame(); }
    __except (FvFault(GetExceptionInformation(), "frame"))
    {
        static int faults = 0;
        if (faults++ < 5)
            Log("Frost Viper: frame exception 0x%08lX", GetExceptionCode());
    }
}
