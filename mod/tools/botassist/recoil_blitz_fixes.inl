static const DWORD BLITZ_SERVER[3][2] = {
    {0x117f97e8, 0x117f8eb4}, {0x117f9b3c, 0x117f8b60}, {0x117f9e90, 0x117f880c}
};
static const DWORD BLITZ_CLIENT[3][2] = {
    {0x2fba964, 0x2fb9b40}, {0x2fbacb8, 0x2fb97ec}, {0x2fbb00c, 0x2fb9498}
};
static const char* const BLITZ_MODELS[2][5] = {
    {"models/ef_backfliphg_reloadA.mdl", "models/ef_backfliphg_shootAex.mdl",
     "models/ef_backfliphg_shootB2.mdl", "models/ef_backfliphg_shootB2a.mdl",
     "sprites/ef_backfliphg_shtAex_hit.spr"},
    {"models/ef_backfliphg3_reloadA.mdl", "models/ef_backfliphg3_shootAex.mdl",
     "models/ef_backfliphg3_shootB2.mdl", "models/ef_backfliphg3_shootB2a.mdl",
     "sprites/ef_backfliphg3_shtAex_hit.spr"}
};
static const char* const BLITZ_CAST[] = {
    "weapons/backfliphg_shootB_2a.wav", "weapons/backfliphg_shootB_2b.wav",
    "weapons/backfliphg_shootB_2c.wav", "weapons/backfliphg_shootB_2d.wav", "weapons/backfliphg_shootB_2e.wav"
};
static constexpr int BLITZ_CLIP = 0x160, BLITZ_ENERGY = 0x168, BLITZ_RELOAD = 0x174;
static constexpr int BLITZ_QUEUE_MAX = 128;
static WeaponFn g_blitzPost, g_blitzClientPost;
static DWORD g_blitzClientDelta;
static unsigned int g_blitzMagazineVersion;
static unsigned int g_blitzAnimationVersion;

struct BlitzUser {
    FvIdentity owner, weapon;
    int tier = 0, animation = -1;
    bool pressed = false, charging = false, readyCue = false, ejectionLocked = false;
    float rechargeAt = 0, chargeAt = 0, end = 0, pulseAt = 0, immuneUntil = 0;
    float animationUntil = 0;
    unsigned int magazine = 0, presentation = 0;
};
static BlitzUser g_blitzUsers[33];

static int BlitzTier(void* weapon)
{
    if (!weapon || !Readable(weapon, 0x278)) return -1;
    DWORD table = F<DWORD>((unsigned char*)weapon, 0);
    for (int i = 0; i < 3; ++i)
        for (DWORD address : BLITZ_SERVER[i])
            if (table == address + g_mpDelta) return i;
    return -1;
}

static bool BlitzOwns(const BlitzUser& s)
{
    return FvValid(s.owner) && Alive(s.owner.edict) && FvValid(s.weapon) && TmOwner(s.weapon.priv) == s.owner.edict;
}

static bool BlitzSelected(const BlitzUser& s)
{
    return BlitzOwns(s) && CustomActiveItem((unsigned char*)s.owner.priv) == s.weapon.priv;
}

static float BlitzMode(const BlitzUser& s, int property, float normal, float zombie, float scenario)
{
    if (CoopMode()) return KraProp(s.weapon.priv, property + 112, scenario);
    auto mode = GameMode();
    if (ZombieMode(mode) || mode == MODE_TRAINING) return KraProp(s.weapon.priv, property + 56, zombie);
    return KraProp(s.weapon.priv, property, normal);
}

static float BlitzInterval(const BlitzUser& s)
{
    return (std::max)(.1f, BlitzMode(s, 0x1148, 30.f, s.tier ? 12.f : 15.f, s.tier ? 12.f : 15.f));
}

static BlitzUser* BlitzState(void* weapon)
{
    int tier = BlitzTier(weapon);
    if (tier < 0) return nullptr;
    void* owner = TmOwner(weapon);
    int index = owner ? SfIndex(owner) : 0;
    if (!index || !Alive(owner)) return nullptr;
    auto& s = g_blitzUsers[index];
    if (!BlitzOwns(s) || s.owner.edict != owner || s.weapon.priv != weapon) {
        s = {};
        s.owner = FvId(owner);
        s.weapon = TmWeaponId(weapon);
        s.tier = tier;
        s.rechargeAt = Now() + BlitzInterval(s);
    }
    return &s;
}

static int BlitzReadQueue(unsigned char* queue, unsigned char* rounds)
{
    int size = F<int>(queue, 8), count = F<int>(queue, 16);
    auto blocks = F<unsigned char**>(queue, 4);
    if (count < 0 || count > BLITZ_QUEUE_MAX || size <= 0 || size > 1024 || !blocks) return 0;
    unsigned int head = F<unsigned int>(queue, 12);
    for (int i = 0; i < count; ++i) {
        unsigned int pos = head + i;
        auto block = blocks[(pos >> 4) & (size - 1)];
        if (!block) return 0;
        rounds[i] = block[pos & 15];
    }
    return count;
}

using BlitzPushRound = void(__fastcall*)(void*, void*, const unsigned char*);
static void BlitzSetQueue(unsigned char* queue, const unsigned char* rounds, int count, BlitzPushRound push)
{
    F<int>(queue, 12) = 0;
    F<int>(queue, 16) = 0;
    for (int i = 0; i < count; ++i) push(queue, nullptr, rounds + i);
}

static void BlitzHudAmmo(const BlitzUser& s)
{
    auto weapon = (unsigned char*)s.weapon.priv;
    const auto event = F<unsigned short>(weapon, 0x21a);
    if (!event) return;
    const int bullets = ((int(__fastcall*)(void*, void*))(0x10ac5d90 + g_mpDelta))(weapon, nullptr);
    using PlayEvent = void(__cdecl*)(int, void*, unsigned short, float, const float*, const float*,
        float, float, int, int, int, int);
    const V3 zero = {};
    (*(PlayEvent*)(0x121d3c5c + g_mpDelta))(0x22, s.owner.edict, event, 0, &zero.x, &zero.x, 0, 0, 0, bullets, 0, 0);
}

static void BlitzLoadIncendiary(BlitzUser& s)
{
    auto weapon = (unsigned char*)s.weapon.priv;
    auto table = *(void***)weapon;
    int clip = ((int(__fastcall*)(void*, void*))table[185])(weapon, nullptr);
    if (clip <= 0 || clip > 100) clip = s.tier == 2 ? 50 : 40;
    int bonus = int(BlitzMode(s, 0x1538, 20, 20, 20));
    bonus = (std::max)(1, (std::min)(bonus, clip));
    unsigned char old[BLITZ_QUEUE_MAX], rounds[BLITZ_QUEUE_MAX];
    int oldCount = BlitzReadQueue(weapon + 0x21c, old);
    int count = bonus;
    memset(rounds, 2, bonus);
    for (int i = 0; i < oldCount && count < BLITZ_QUEUE_MAX; ++i)
        if (old[i] < 2) rounds[count++] = old[i];
    if (count == bonus) rounds[count++] = 0;
    BlitzSetQueue(weapon + 0x21c, rounds, count, (BlitzPushRound)(0x10ac60d0 + g_mpDelta));
    F<int>(weapon, BLITZ_CLIP) = clip;
    s.magazine = ++g_blitzMagazineVersion;
    BlitzHudAmmo(s);
}

static void BlitzAnimation(BlitzUser& s, int sequence)
{
    s.animation = sequence;
    s.presentation = ++g_blitzAnimationVersion;
    auto table = *(void***)s.weapon.priv;
    ((SendWeaponAnimFn)table[165])(s.weapon.priv, nullptr, sequence, 0);
    F<int>(Vars(s.owner.edict), EV_WEAPONANIM) = sequence;
}

static void BlitzRecoverViewmodel(BlitzUser& s, float now)
{
    if (s.charging || s.animation < 0 || now < s.animationUntil) return;
    if (s.animation >= 9) {
        // The charged attack ends with the pistol below the screen.
        BlitzAnimation(s, 7);
        s.animationUntil = now + 1.f;
        ImTimer(s.weapon.priv, 0x144, 1.f);
    } else if (s.animation == 7 || s.animation == 8) {
        BlitzAnimation(s, 0);
        s.animationUntil = now + .15f;
        ImTimer(s.weapon.priv, 0x144, 3.f);
    } else {
        s.animation = -1;
    }
}

static void BlitzArea(const BlitzUser& s, V3 at, int field, float radius, float damage,
                      float horizontal, float vertical, float slowTime, float speed)
{
    void* owner = s.owner.edict;
    const float reach = BlitzMode(s, field, radius, radius, radius) * SF_METER;
    const bool incendiary = field == 0x8c0 || field == 0xd58;
    const float power = BlitzMode(s, field + (incendiary ? -168 : 168), damage, damage, damage);
    const int knockback = field + (incendiary ? 168 : 336);
    ForEntitiesNear(at, reach + 48, [&](void* enemy) {
        if (!SfDamageTarget(enemy, owner) || !RvInRadius(enemy, at, reach) || !FvSight(at, enemy, owner)) return;
        float health = F<float>(Vars(enemy), EV_HEALTH);
        DhBlood(enemy, owner, power);
        FvDeal(enemy, owner, power, false, s.weapon.priv);
        if (s.tier > 0 && F<float>(Vars(enemy), EV_HEALTH) < health) SboNativeHit(owner);
        CoinKnock(enemy, Center(enemy) - at, BlitzMode(s, knockback, 0, horizontal, horizontal),
            BlitzMode(s, knockback + 168, 0, vertical, vertical));
        FvSlowEnemy(enemy, BlitzMode(s, knockback + 336, 0, slowTime, slowTime),
            BlitzMode(s, knockback + 504, 0, speed, speed));
    });
}

static void __fastcall BlitzIncendiary(void* weapon, void*)
{
    auto state = BlitzState(weapon);
    if (!state || !BlitzSelected(*state)) return;
    auto& s = *state;
    void* owner = s.owner.edict;
    const char* const* models = BLITZ_MODELS[s.tier == 2];
    const V3 eye = Eye(owner), aim = J1Aim(owner);
    V3 feet = BpFeet(owner);
    KraFx(feet, models[1], BlitzMode(s, 0xc08, 1.1f, 1.1f, 1.1f), .65f, s.tier == 2 ? 16 : 21);
    BlitzArea(s, Origin(owner), 0x8c0, 5, 184, 900, 0, 1.5f, 170);
    TraceResult tr = {};
    KdTrace(eye, eye + aim * KraProp(weapon, 0x2808, 4096), owner, tr);
    if (tr.flFraction >= 1 || tr.fAllSolid) return;
    V3 at = Vec(tr.vecEndPos) - aim * 3;
    if (tr.pHit && SfDamageTarget(tr.pHit, owner)) at = Center(tr.pHit);
    const float scale = BlitzMode(s, 0x10a0, .5f, .5f, .5f);
    if (g_sfFx.size() < 384) PhFx(at, models[4], .65f, scale, 21);
    AsuSound(at, "weapons/backfliphg-1_exp.wav", 3.f);
    BlitzArea(s, at, 0xd58, 2, 184, 900, 0, 1.5f, 170);
}

// Called by the native reload only after its magazine and cooldown checks succeed.
static void __fastcall BlitzEjection(void* weapon, void*, int, int, float, float, float, float, float, float, float)
{
    auto state = BlitzState(weapon);
    if (!state || state->tier == 0 || state->ejectionLocked || !BlitzSelected(*state)) return;
    auto& s = *state;
    s.ejectionLocked = true;
    V3 feet = BpFeet(s.owner.edict);
    KraFx(feet, BLITZ_MODELS[s.tier == 2][0], BlitzMode(s, 0x25a0, .25f, .25f, .25f), 20/30.f, 21);
    SfSound(s.owner.edict, "weapons/backfliphg_reload_exp.wav");
    BlitzArea(s, Origin(s.owner.edict), 0x21b0, 6, 1786, 1200, 200, 1.5f, 150);
}

static void BlitzCast(BlitzUser& s, float now)
{
    auto weapon = (unsigned char*)s.weapon.priv;
    const float hold = BlitzMode(s, 0x13e8, .5f, .5f, .5f);
    const bool flip = now - s.chargeAt >= hold;
    s.charging = false;
    if (F<int>(weapon, BLITZ_ENERGY) <= 0) { s.animation = -1; return; }
    const int cap = (std::max)(1, int(BlitzMode(s, 0x11f0, 1, s.tier ? 2 : 1, s.tier ? 2 : 1)));
    if (F<int>(weapon, BLITZ_ENERGY) >= cap) s.rechargeAt = now + BlitzInterval(s);
    --F<int>(weapon, BLITZ_ENERGY);
    BlitzLoadIncendiary(s);
    const float duration = flip ? BlitzMode(s, 0x1688, 1.05f, 1.05f, 1.05f) : BlitzMode(s, 0x15e0, .6f, .6f, .6f);
    s.end = now + duration;
    s.pulseAt = now;
    if (s.tier == 2) s.immuneUntil = now + BlitzMode(s, 0x1298, 1.5f, 1.5f, 1.5f);
    const int variant = flip ? rand() % 5 : 0;
    BlitzAnimation(s, flip ? 9 + variant : 8);
    const float animationLength = flip ? 25/30.f : 39/30.f;
    s.animationUntil = now + animationLength;
    if (flip) SfSound(s.owner.edict, BLITZ_CAST[variant]);
    ImTimer(weapon, 0x134, duration);
    ImTimer(weapon, 0x13c, duration);
    ImTimer(weapon, 0x144, (std::max)(duration, animationLength) + .1f);

    V3 aim = J1Aim(s.owner.edict), at = BpFeet(s.owner.edict);
    auto fx = KraFx(at, BLITZ_MODELS[s.tier == 2][flip ? 2 : 3], 1.f, flip ? 1.f : 29/30.f, flip ? 31 : 30);
    if (FvValid(fx)) F<V3>(Vars(fx.edict), EV_ANGLES) = {0, YawOf(aim), 0};
    if (flip) {
        const float limit = BlitzMode(s, 0x1f10, 80, 80, 80);
        float pitch = PitchOf(aim);
        if (fabsf(pitch) > limit) {
            float corrected = BlitzMode(s, 0x1fb8, 30, 30, 30);
            pitch = pitch < 0 ? -corrected : corrected;
        }
        pitch /= RAD;
        const float horizontal = BlitzMode(s, 0x1dc0, 540, 540, 250);
        const float vertical = BlitzMode(s, 0x1e68, 660, 660, 300);
        float yaw = YawOf(aim) / RAD;
        F<V3>(Vars(s.owner.edict), EV_VELOCITY) = {-cosf(yaw)*cosf(pitch)*horizontal,
            -sinf(yaw)*cosf(pitch)*horizontal, (std::max)(100.f, vertical + sinf(pitch)*horizontal)};
        F<int>(Vars(s.owner.edict), EV_FLAGS) &= ~SF_FL_ONGROUND;
    }
}

static void __fastcall BlitzSecondary(void*, void*) {}

static void __fastcall BlitzPost(void* weapon, void* edx)
{
    auto s = BlitzState(weapon);
    if (!s || !BlitzSelected(*s)) { g_blitzPost(weapon, edx); return; }
    auto w = (unsigned char*)weapon;
    const float now = Now();
    const bool wasReloading = F<int>(w, BLITZ_RELOAD) != 0;
    const int clip = F<int>(w, BLITZ_CLIP);
    int& buttons = F<int>(Vars(s->owner.edict), SF_EV_BUTTON);
    const bool pressed = (buttons & SF_IN_ATTACK2) != 0;
    const bool reloadRequested = (buttons & 8192) != 0;
    if ((wasReloading || reloadRequested) && s->charging) {
        s->charging=false;s->readyCue=false;s->animation=-1;
        for(auto sample:{"weapons/backfliphg_charge_start.wav","weapons/backfliphg_charge_idle2.wav"})
            ((EmitSoundFn)(MP_EMIT_SOUND+g_mpDelta))(s->owner.edict,1,sample,0,0,32,100);
    }
    const float weaponTime = ((float(__cdecl*)())(0x10657cf0 + g_mpDelta))();
    if (pressed && !s->pressed && !wasReloading && !reloadRequested && now >= s->end && F<int>(w, BLITZ_ENERGY) > 0
        && F<float>(w, 0x13c) <= weaponTime) {
        s->charging = true;
        s->readyCue = false;
        s->chargeAt = now;
        BlitzAnimation(*s, 3);
        SfSound(s->owner.edict, "weapons/backfliphg_charge_start.wav");
    }
    if (s->charging && !pressed) BlitzCast(*s, now);
    else if (s->charging && !s->readyCue && now - s->chargeAt >= BlitzMode(*s, 0x13e8, .5f, .5f, .5f)) {
        BlitzAnimation(*s, 4);
        s->readyCue = true;
    }
    s->pressed = pressed;
    if (s->tier > 0 && CoopMode()) {
        int type = F<int>(w, WPN_AMMO_TYPE);
        if (type > 0 && type < 32) {
            int& reserve = F<int>((unsigned char*)s->owner.priv, PL_AMMO + type*4);
            reserve = (std::max)(reserve, 200);
        }
    }
    const int mask = SF_IN_ATTACK2 | ((s->charging || now < s->end) ? 1 | 8192 : 0);
    const int beforePost = F<int>(w, BLITZ_CLIP);
    if (s->charging) ImTimer(w, 0x144, .2f);
    auto masked=RepairMaskButtons(s->owner.priv,false,mask);
    __try { g_blitzPost(weapon, edx); }
    __finally { RepairRestoreButtons(masked); }
    if (!s->charging && (F<int>(w, BLITZ_CLIP) < beforePost || F<int>(w, BLITZ_RELOAD))) s->animation = -1;
    if (wasReloading && !F<int>(w, BLITZ_RELOAD) && F<int>(w, BLITZ_CLIP) > clip) s->ejectionLocked = false;
}

static bool BlitzBlocksDamage(void* victim)
{
    __try {
        for (const auto& s : g_blitzUsers)
            if (s.owner.priv == victim && s.immuneUntil > Now() && FvValid(s.owner) && Alive(s.owner.edict)) return true;
    } __except(EXCEPTION_EXECUTE_HANDLER) {}
    return false;
}

static void BlitzFrame()
{
    if (!g_blitzPost) return;
    const float now = Now();
    for (auto& s : g_blitzUsers) {
        if (!s.weapon.priv) continue;
        if (!BlitzOwns(s)) { s = {}; continue; }
        auto weapon = (unsigned char*)s.weapon.priv;
        auto& energy = F<int>(weapon, BLITZ_ENERGY);
        const int cap = (std::max)(1, int(BlitzMode(s, 0x11f0, 1, s.tier ? 2 : 1, s.tier ? 2 : 1)));
        const float interval = BlitzInterval(s);
        if (energy >= cap) { energy = cap; s.rechargeAt = now + interval; }
        else if (now >= s.rechargeAt) {
            int add = (std::max)(1, int(BlitzMode(s, 0x1340, 1, 1, 1)));
            energy = (std::min)(cap, energy + add);
            s.rechargeAt = now + interval;
        }
        if (!BlitzSelected(s)) {
            s.charging = s.pressed = false;
            s.animation = -1;
            s.end = s.pulseAt = 0;
        } else {
            if (now < s.end && now >= s.pulseAt) {
                BlitzArea(s, Origin(s.owner.edict), 0x17d8, 4, 266, 600, 0, 1.5f, 150);
                s.pulseAt = now + (std::max)(.05f, BlitzMode(s, 0x1730, .15f, .15f, .15f));
            }
            BlitzRecoverViewmodel(s, now);
        }
    }
}

static void BlitzPrecache(PrecacheFn model, PrecacheFn sound)
{
    if (!g_blitzPost) return;
    for (auto& s : g_blitzUsers) s = {};
    for (const auto& tier : BLITZ_MODELS) for (auto path : tier) model(path);
    for (auto sample : BLITZ_CAST) sound(sample);
    for (auto sample : {"weapons/backfliphg_charge_start.wav", "weapons/backfliphg_charge_idle2.wav",
        "weapons/backfliphg-1_exp.wav", "weapons/backfliphg_reload_exp.wav"}) sound(sample);
}

static void FixRecoilBlitz(DWORD delta)
{
    if (g_blitzPost) return;
    int count = 0;
    for (const auto& tier : BLITZ_SERVER) for (DWORD address : tier) {
        auto table = (void**)(address + delta);
        if (!Readable(table, 212 * sizeof(void*)) || table[111] != (void*)(0x10abb600 + delta)
            || table[168] != (void*)(0x10abb3c0 + delta) || table[210] != (void*)(0x10657440 + delta)
            || table[211] != (void*)(0x10abbd80 + delta)) continue;
        DWORD old;
        if (!VirtualProtect(table, 212 * sizeof(void*), PAGE_READWRITE, &old)) continue;
        g_blitzPost = (WeaponFn)table[111];
        table[111] = (void*)BlitzPost;
        table[168] = (void*)BlitzSecondary;
        table[210] = (void*)BlitzIncendiary;
        table[211] = (void*)BlitzEjection;
        VirtualProtect(table, 212 * sizeof(void*), old, &old);
        ++count;
    }
    Log("Recoil Blitz T1-T3 revision 2: native charge-ready effect and Air Raid viewmodel recovery on %d tables", count);
}

static void __fastcall BlitzClientPost(void* weapon, void* edx)
{
    auto getLocal = *(CqcEntityFn*)(0x3a83a68 + g_blitzClientDelta);
    auto local = getLocal ? getLocal() : nullptr;
    const int index = local && Readable(local, 4) ? F<int>(local, 0) : 0;
    auto s = index >= 1 && index <= 32 && BlitzSelected(g_blitzUsers[index]) ? &g_blitzUsers[index] : nullptr;
    static unsigned int copiedMagazine;
    static void* copiedWeapon;
    static unsigned int playedPresentation;
    static void* presentedWeapon;
    auto w = (unsigned char*)weapon;
    int& mode = F<int>(w, 0x1c0);
    // The native client observer starts the persistent charge-ready effect in mode 4.
    const int predictedButtons=RepairPredictedButtons(weapon);
    const bool reloading=F<int>(w,BLITZ_RELOAD)!=0||(predictedButtons&8192);
    static void* reloadWeapon=nullptr;static bool reloadHeld=false;
    if(reloadWeapon!=weapon){reloadWeapon=weapon;reloadHeld=false;}
    if(!(predictedButtons&SF_IN_ATTACK2))reloadHeld=false;
    else if(reloading)reloadHeld=true;
    if (s && s->charging && s->readyCue && !reloading && !reloadHeld) mode = 4;
    else if (mode == 4) mode = 0;
    if (s) {
        auto authority = (unsigned char*)s->weapon.priv;
        F<int>(w, BLITZ_ENERGY) = F<int>(authority, BLITZ_ENERGY);
        if (s->magazine && (s->magazine != copiedMagazine || weapon != copiedWeapon)) {
            unsigned char rounds[BLITZ_QUEUE_MAX];
            int count = BlitzReadQueue(authority + 0x21c, rounds);
            if (count > 0) {
                BlitzSetQueue(w + 0x224, rounds, count, (BlitzPushRound)(0x1e8d660 + g_blitzClientDelta));
                F<int>(w, BLITZ_CLIP) = F<int>(authority, BLITZ_CLIP);
                copiedMagazine = s->magazine;
                copiedWeapon = weapon;
            }
        }
    }
    auto masked=RepairMaskButtons(F<unsigned char*>(w,0xd0),true,(reloading||reloadHeld)?SF_IN_ATTACK2:0);
    __try{g_blitzClientPost(weapon,edx);}__finally{RepairRestoreButtons(masked);}
    if (s && BlitzSelected(*s) && s->animation >= 0 && *(int*)(0x3b636f4 + g_blitzClientDelta)
        && (playedPresentation != s->presentation || presentedWeapon != weapon)) {
        if (*(int*)(0x3b6371c + g_blitzClientDelta) != s->animation)
            ((SendWeaponAnimFn)(*(void***)weapon)[165])(weapon, nullptr, s->animation, 1);
        playedPresentation = s->presentation;
        presentedWeapon = weapon;
    }
}

// Both Recoil Blitz viewmodels start ChargeB already tilted. Use the studio
// renderer's own sequence blend to move into it from the last displayed pose.
static WeaponFn g_blitzSetupBones;
static constexpr float BLITZ_WINDUP_BLEND = 0.20f;

struct BlitzViewPose {
    const unsigned char* header = nullptr;
    double lastDraw = 0.0;
    int sequence = -1;
    float frame = 0.0f;
    unsigned short blending = 0;
    int fromSequence = -1;
    float start = 0.0f;
};

static void __fastcall BlitzSetupBones(void* renderer, void* unused)
{
    auto studio = (unsigned char*)renderer;
    auto entity = F<unsigned char*>(studio, 0x30);
    auto getViewModel = *(CqcEntityFn*)(0x3a83a6c + g_blitzClientDelta);
    if (!entity || !getViewModel || entity != getViewModel()) {
        g_blitzSetupBones(renderer, unused);
        return;
    }

    static BlitzViewPose pose;
    auto header = F<unsigned char*>(studio, 0x44);
    if (!header || (strcmp((const char*)header + 8, "v_backfliphg.mdl")
        && strcmp((const char*)header + 8, "v_backfliphg3.mdl"))) {
        pose = {};
        g_blitzSetupBones(renderer, unused);
        return;
    }

    const double now = F<double>(studio, 8);
    const int sequence = F<int>(entity, 0x300);
    if (pose.header != header || now < pose.lastDraw || now - pose.lastDraw > 0.25)
        pose = {};
    if (sequence != 3) {
        pose.start = 0.0f;
    } else if (pose.sequence >= 0 && pose.sequence < F<int>(header, 0xa4)
        && pose.sequence != 3 && now > 0.0) {
        pose.fromSequence = pose.sequence;
        pose.start = (float)now;
    }
    pose.header = header;
    pose.sequence = sequence;
    pose.lastDraw = now;

    if (pose.start <= 0.0f || now >= (double)(pose.start + BLITZ_WINDUP_BLEND)) {
        g_blitzSetupBones(renderer, unused);
        pose.frame = F<float>(entity, 0xb6c);
        pose.blending = F<unsigned short>(entity, 0x34c);
        return;
    }

    int& interpolate = F<int>(studio, 0x18);
    float& interval = F<float>(studio, 0x40b0);
    float& sequenceTime = F<float>(entity, 0xb48);
    unsigned short& previousBlending = F<unsigned short>(entity, 0xb4c);
    int& previousSequence = F<int>(entity, 0xb68);
    float& previousFrame = F<float>(entity, 0xb6c);
    const int savedInterpolation = interpolate, savedSequence = previousSequence;
    const float savedInterval = interval, savedTime = sequenceTime, savedFrame = previousFrame;
    const unsigned short savedBlending = previousBlending;

    interpolate = 1;
    interval = BLITZ_WINDUP_BLEND;
    sequenceTime = pose.start;
    previousBlending = pose.blending;
    previousSequence = pose.fromSequence;
    previousFrame = pose.frame;
    __try {
        g_blitzSetupBones(renderer, unused);
    } __finally {
        interpolate = savedInterpolation;
        interval = savedInterval;
        sequenceTime = savedTime;
        previousBlending = savedBlending;
        previousSequence = savedSequence;
        previousFrame = savedFrame;
    }
}

static void FixBlitzViewBlend(DWORD delta)
{
    if (g_blitzSetupBones) return;
    auto slot = (WeaponFn*)(0x316ba58 + delta);
    if (!Readable(slot, sizeof(*slot)) || *slot != (WeaponFn)(0x2acf480 + delta)) return;
    DWORD old;
    if (!VirtualProtect(slot, sizeof(*slot), PAGE_READWRITE, &old)) return;
    g_blitzSetupBones = *slot;
    *slot = BlitzSetupBones;
    VirtualProtect(slot, sizeof(*slot), old, &old);
    Log("Recoil Blitz T1-T3 revision 3: blended RMB wind-up");
}

static void FixRecoilBlitzClient(HMODULE client)
{
    DWORD delta = (DWORD)client - 0x1900000;
    if (g_blitzClientPost && g_blitzClientDelta == delta) {
        FixBlitzViewBlend(delta);
        return;
    }
    for (const auto& tier : BLITZ_CLIENT) for (DWORD address : tier) {
        auto table = (void**)(address + delta);
        if (!Readable(table, 169 * sizeof(void*)) || table[111] != (void*)(0x1e7e1a0 + delta)
            || table[168] != (void*)(0x1e7df20 + delta)) continue;
        DWORD old;
        if (!VirtualProtect(table, 169 * sizeof(void*), PAGE_READWRITE, &old)) continue;
        g_blitzClientDelta = delta;
        g_blitzClientPost = (WeaponFn)table[111];
        table[111] = (void*)BlitzClientPost;
        table[168] = (void*)BlitzSecondary;
        VirtualProtect(table, 169 * sizeof(void*), old, &old);
    }
    if (g_blitzClientPost && g_blitzClientDelta == delta) FixBlitzViewBlend(delta);
}
