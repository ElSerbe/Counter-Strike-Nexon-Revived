// Both Prism Swords share the surviving primary animation routine.
static const DWORD PRISM_TABLES[] = {0x11862e98, 0x11862d00};
static constexpr float PRISM_EFFECT_SCALE = .60f;
static const char* const PRISM_SPRITES[] = {
    "sprites/ef_mgknife_start.spr", "sprites/ef_mgknife_loop.spr", "sprites/ef_mgknife_end.spr",
    "sprites/ef_mgknife_exp01.spr", "sprites/ef_mgknife_exp02.spr"
};
static const char* const PRISM_SWINGS[] = {
    "weapons/magicknife_slash1.wav", "weapons/magicknife_slash2.wav",
    "weapons/magicknife_slash3.wav", "weapons/magicknife_slash4.wav"
};
static bool g_prismInstalled;
static thread_local bool g_prismReferenceDamage;
using PrismPostFn = int(__fastcall*)(void*, void*);
static PrismPostFn g_prismPost, g_prismClientPost;
static DWORD g_prismClientDelta;
struct PrismMark { FvIdentity target, effect; float started; };
struct PrismBurst { FvIdentity owner, effect; V3 center, halfSize; float expires; };
static std::vector<PrismBurst> g_prismBursts;
struct PrismUser {
    FvIdentity owner, weapon;
    void* helper = nullptr;
    int sequence = 0;
    bool charging = false, ready = false, chargedSlash = false, rightHeld = false;
    float start = 0, nextScan = 0, hitAt = 0, idleAt = 0, nextAttack = 0;
    std::vector<PrismMark> marks;
};
static PrismUser g_prismUsers[33];

static bool PrismSelected(const PrismUser& s)
{
    if (!FvValid(s.owner) || !FvValid(s.weapon) || !Alive(s.owner.edict)) return false;
    if (CustomActiveItem((unsigned char*)s.owner.priv) != s.weapon.priv) return false;
    const int index = DhIndex(s.weapon.priv);
    return index == 70 || index == 127;
}

static void PrismClear(PrismUser& s)
{
    for (const auto& mark : s.marks) FvKillFx(mark.effect);
    s = PrismUser();
}

static PrismUser* PrismState(void* helper, void* weapon)
{
    auto owner = TmOwner(weapon);
    const int index = owner ? SfIndex(owner) : 0;
    if (index < 1 || index > 32 || !Alive(owner)) return nullptr;
    auto& s = g_prismUsers[index];
    if (s.weapon.priv != weapon || s.helper != helper || s.owner.edict != owner || !FvValid(s.weapon) || !FvValid(s.owner)) {
        PrismClear(s);
        s.owner = FvId(owner);
        s.weapon = TmWeaponId(weapon);
        s.helper = helper;
    }
    return &s;
}

static void PrismAnim(PrismUser& s, int sequence, float length)
{
    s.sequence = sequence;
    s.idleAt = Now() + length;
    ImTimer(s.weapon.priv, 0x144, length);
    if (g_sendWeaponAnim) g_sendWeaponAnim(s.weapon.priv, nullptr, sequence, 0);
}

static int __fastcall PrismDeploy(void* helper, void*, void* weapon)
{
    using Deploy = int(__fastcall*)(void*, void*, const char*, const char*, int, const char*, int, float, float);
    KnifeRunSpeed(helper, weapon, 784);
    // This archive contains the regular model only. Use it for the alternate
    // item too, so a missing Silver Black file cannot disconnect the client.
    const int result = ((Deploy)(0x11524130 + g_mpDelta))(weapon, nullptr,
        "models/v_magicknife.mdl", "models/p_magicknife.mdl", 6, "knife", 0, .5f, 1.f);
    if (result) {
        F<int>((unsigned char*)weapon, 0x64) = 0;
        F<int>((unsigned char*)weapon, 0x21c) = 0;
        if (auto s = PrismState(helper, weapon)) { s->sequence = 6; s->idleAt = Now() + 1.f; s->nextAttack = Now() + .5f; }
    }
    return result;
}

static bool PrismReferenceMode()
{
    return !CoopMode() && (ZombieMode(GameMode()) || GameMode() == MODE_TRAINING);
}

static void PrismDeal(PrismUser& s, void* enemy, float damage, TraceResult* trace = nullptr)
{
    const bool reference = PrismReferenceMode();
    if (!reference) ((void(__stdcall*)(void*, float*))(0x110b0f40 + g_mpDelta))(s.weapon.priv, &damage);
    if (damage <= 0) return;
    const bool previous = g_prismReferenceDamage;
    g_prismReferenceDamage = reference;
    __try {
        if (trace && !reference) {
            DehTraceDamage(enemy, s.owner.edict, damage, J1Aim(s.owner.edict), *trace, false);
        } else {
            if (reference && trace && trace->iHitgroup == 1) damage *= 4;
            DhBlood(enemy, s.owner.edict, damage);
            FvDeal(enemy, s.owner.edict, damage, false, s.weapon.priv);
        }
    } __finally {
        g_prismReferenceDamage = previous;
    }
}

static void PrismMelee(PrismUser& s, bool secondary, bool full)
{
    void* w = s.weapon.priv;
    void* owner = s.owner.edict;
    float reach = MraProp(s.helper, w, secondary ? 504 : 168, secondary ? 125.f : 115.f);
    ((void(__fastcall*)(void*, void*, float*))(0x110a6f50 + g_mpDelta))(w, nullptr, &reach);
    const float damage = PrismReferenceMode() ? (secondary ? 2550.f : 722.5f)
        : MraProp(s.helper, w, secondary ? 448 : full ? 56 : 112, secondary ? 115.f : 50.f);
    const V3 eye = Eye(owner), aim = J1Aim(owner);
    TraceResult forward = {};
    KdTrace(eye, eye + aim * reach, owner, forward);
    void* first = forward.pHit;
    if (first && SfDamageTarget(first, owner)) PrismDeal(s, first, damage, &forward);
    if (secondary) return;
    ForEntitiesNear(eye, reach + 32, [&](void* enemy) {
        if (enemy == first || !SfDamageTarget(enemy, owner) || !TmInSwing(eye, aim, SfDamagePoint(enemy,eye,owner), reach, 100.f)) return;
        const V3 direction = Center(enemy) - eye;
        const float length = Len(direction);
        if (length < .001f) return;
        TraceResult trace = {};
        KdTrace(eye, eye + direction * (reach / length), owner, trace);
        if (trace.pHit == enemy) PrismDeal(s, enemy, damage, &trace);
    });
}

static bool PrismCanMark(const PrismUser& s, void* enemy)
{
    const V3 eye = Eye(s.owner.edict);
    return SfDamageTarget(enemy, s.owner.edict) && TmInSwing(eye, J1Aim(s.owner.edict), Center(enemy), 20.f * SF_METER, 100.f)
        && FvSight(eye, enemy, s.owner.edict);
}

static V3 PrismHalfSize(void* enemy)
{
    auto vars = Vars(enemy);
    return (F<V3>(vars, EV_ABSMAX) - F<V3>(vars, EV_ABSMIN)) * .5f;
}

static void PrismPlaceEffect(const FvIdentity& effect, V3 center, V3 halfSize, void* caster)
{
    if (!FvValid(effect)) return;
    const V3 direction = center - Eye(caster);
    const float distance = Len(direction);
    if (distance <= .001f) return;
    const V3 forward = direction * (1.f / distance);
    // Offset the whole sprite plane beyond the caster-facing edge of the box.
    const float depth = fabsf(forward.x) * halfSize.x + fabsf(forward.y) * halfSize.y
        + fabsf(forward.z) * halfSize.z;
    const float offset = (std::min)(depth + 6.f, (std::max)(0.f, distance - 4.f));
    PhMove(effect, center - forward * offset);
    const float horizontal = sqrtf(direction.x * direction.x + direction.y * direction.y);
    auto& angles = F<V3>(Vars(effect.edict), EV_ANGLES);
    if (horizontal > .001f) angles.y = YawOf(direction);
    if (horizontal > .001f || fabsf(direction.z) > .001f) angles.x = PitchOf(direction);
    angles.z = 0;
}

static void PrismScan(PrismUser& s, float now)
{
    for (auto it = s.marks.begin(); it != s.marks.end();) {
        if (!FvValid(it->target) || !PrismCanMark(s, it->target.edict)) {
            FvKillFx(it->effect);
            it = s.marks.erase(it);
        } else ++it;
    }
    ForEntitiesNear(Eye(s.owner.edict), 20.f * SF_METER, [&](void* enemy) {
        if (s.marks.size() >= 12 || !PrismCanMark(s, enemy)) return;
        for (const auto& m : s.marks) if (m.target.edict == enemy) return;
        const V3 at = Center(enemy);
        auto effect = PhFx(at, PRISM_SPRITES[0], 1.5f, PRISM_EFFECT_SCALE, 45);
        PrismPlaceEffect(effect, at, PrismHalfSize(enemy), s.owner.edict);
        s.marks.push_back({FvId(enemy), effect, now});
        AsuSound(at, "weapons/magicknife_magic_start.wav", 1.3f);
    });
}

static void PrismRelease(PrismUser& s)
{
    const float elapsed = Now() - s.start;
    s.charging = false;
    s.chargedSlash = true;
    F<int>((unsigned char*)s.weapon.priv, 0x21c) = 0;
    const int animation = elapsed < .33f ? 13 : s.ready ? 12 : 11;
    PrismAnim(s, animation, animation == 13 ? 2.6f : 2.f);
    s.nextAttack = s.idleAt;
    s.hitAt = Now() + (animation == 13 ? .18f : .2f);
    ImTimer(s.weapon.priv, 0x134, s.nextAttack - Now());
    ImTimer(s.weapon.priv, 0x13c, s.nextAttack - Now());
    if (s.ready) {
        SfSound(s.owner.edict, "weapons/magicknife_charge_attack2.wav");
        using Radio = void(__fastcall*)(void*, void*, const char*);
        ((Radio)(0x114e50b0 + g_mpDelta))(s.owner.priv, nullptr, "%!MRAD_MAGICKNIFE2");
    }
}

static void __fastcall PrismPrimary(void* helper, void* edx, void* weapon)
{
    auto s = PrismState(helper, weapon);
    if (!s || Now() < s->nextAttack) return;
    if (s->charging) { PrismRelease(*s); return; }
    F<int>((unsigned char*)weapon, 0x21c) = 0;
    ((TmHelperFn)(0x10d85d60 + g_mpDelta))(helper, edx, weapon);
    s->sequence = ((F<unsigned>((unsigned char*)weapon, 0x64) - 1) & 3) + 1;
    s->chargedSlash = false;
    s->hitAt = Now() + .12f;
    s->nextAttack = Now() + .35f;
    s->idleAt = Now() + .5f;
    ImTimer(weapon, 0x144, .52f);
    SfSound(s->owner.edict, PRISM_SWINGS[s->sequence - 1]);
}

static void __fastcall PrismSecondary(void* helper, void*, void* weapon)
{
    auto s = PrismState(helper, weapon);
    if (!s || s->charging || Now() < s->nextAttack) return;
    s->charging = true;
    s->rightHeld = true;
    s->ready = false;
    s->start = Now();
    s->nextScan = Now();
    PrismAnim(*s, 7, .33f);
}

static int __fastcall PrismPost(void* weapon, void* edx)
{
    const auto owner = TmOwner(weapon);
    const int index = owner ? SfIndex(owner) : 0;
    if (index > 0 && index <= 32) {
        auto& s = g_prismUsers[index];
        // The generic knife code consumes RMB after dispatching SecondaryAttack.
        if (s.weapon.priv == weapon && PrismSelected(s))
            s.rightHeld = (F<int>(Vars(owner), SF_EV_BUTTON) & SF_IN_ATTACK2) != 0;
    }
    return g_prismPost(weapon, edx);
}

static void PrismFrame()
{
    const float now = Now();
    for (auto it = g_prismBursts.begin(); it != g_prismBursts.end();) {
        if (now >= it->expires || !FvValid(it->owner) || !FvValid(it->effect)) {
            it = g_prismBursts.erase(it);
        } else {
            PrismPlaceEffect(it->effect, it->center, it->halfSize, it->owner.edict);
            ++it;
        }
    }
    for (auto& s : g_prismUsers) {
        if (!s.owner.edict) continue;
        if (!PrismSelected(s)) { PrismClear(s); continue; }
        void* owner = s.owner.edict;
        if (s.charging) {
            const float elapsed = now - s.start;
            if (elapsed >= 1.5f && !s.ready) {
                s.ready = true;
                PrismAnim(s, 8, .33f);
                SfSound(owner, "weapons/magicknife_charge_finish.wav");
            } else if (now >= s.idleAt && (s.sequence == 7 || s.sequence == 8)) {
                PrismAnim(s, s.ready ? 10 : 9, 1.f);
            }
            ImTimer(s.weapon.priv, 0x144, 1.f);
            if (s.ready && now >= s.nextScan && (ZombieMode(GameMode()) || CoopMode() || GameMode() == MODE_TRAINING)) {
                s.nextScan = now + .1f;
                PrismScan(s, now);
            }
            if (!s.rightHeld) PrismRelease(s);
        }
        for (auto& mark : s.marks) {
            if (!FvValid(mark.target) || !Alive(mark.target.edict)) continue;
            const V3 at = Center(mark.target.edict);
            if (!FvValid(mark.effect) || now >= mark.started + 1.4f) {
                FvKillFx(mark.effect);
                mark.effect = PhFx(at, PRISM_SPRITES[1], .6f, PRISM_EFFECT_SCALE, 15, true);
                mark.started = now - 1.f;
            }
            PrismPlaceEffect(mark.effect, at, PrismHalfSize(mark.target.edict), owner);
            if (s.charging) FvSlowEnemy(mark.target.edict, .20f, 80.f);
        }
        if (s.hitAt && now >= s.hitAt) {
            s.hitAt = 0;
            bool hitMarked = false;
            if (s.chargedSlash) {
                for (const auto& mark : s.marks) {
                    if (!FvValid(mark.target) || !PrismCanMark(s, mark.target.edict)) continue;
                    const V3 at = Center(mark.target.edict);
                    const V3 halfSize = PrismHalfSize(mark.target.edict);
                    const V3 eye = Eye(owner);
                    const V3 aim = J1Aim(owner);
                    const V3 offset = at - eye;
                    const float horizontal = sqrtf(offset.x * offset.x + offset.y * offset.y);
                    const float aimHorizontal = sqrtf(aim.x * aim.x + aim.y * aim.y);
                    TraceResult aimTrace = {};
                    if (aimHorizontal > .01f) {
                        const V3 sweepAt = {at.x, at.y, eye.z + aim.z * horizontal / aimHorizontal};
                        KdTrace(eye, sweepAt, owner, aimTrace);
                    }
                    const float damage = PrismReferenceMode() ? 2550.f : MraProp(s.helper, s.weapon.priv, 448, 115.f);
                    PrismDeal(s, mark.target.edict, damage, aimTrace.pHit == mark.target.edict ? &aimTrace : nullptr);
                    FvSlowEnemy(mark.target.edict, .7f, 80.f);
                    constexpr float burstLife = 35/30.f;
                    for (int sprite : {3, 4}) {
                        auto effect = PhFx(at, PRISM_SPRITES[sprite], burstLife, PRISM_EFFECT_SCALE, 35);
                        PrismPlaceEffect(effect, at, halfSize, owner);
                        if (FvValid(effect)) g_prismBursts.push_back({s.owner, effect, at, halfSize, now + burstLife});
                    }
                    AsuSound(at, "weapons/magicknife_magic_exp.wav", 4.4f);
                    hitMarked = true;
                }
                for (const auto& mark : s.marks) FvKillFx(mark.effect);
                s.marks.clear();
            }
            if (!hitMarked) PrismMelee(s, s.chargedSlash, s.sequence == 4);
        }
        if (!s.charging && s.sequence && now >= s.idleAt) {
            const bool slash = s.sequence >= 1 && s.sequence <= 4;
            PrismAnim(s, slash ? 5 : 0, slash ? 25/30.f : 4.f);
        }
    }
}

static void PrismPrecache(PrecacheFn model, PrecacheFn sound)
{
    if (!g_prismInstalled) return;
    for (auto name : {"models/v_magicknife.mdl", "models/p_magicknife.mdl"}) model(name);
    for (auto name : PRISM_SPRITES) model(name);
    for (auto name : PRISM_SWINGS) sound(name);
    for (auto name : {"weapons/magicknife_draw.wav", "weapons/magicknife_slash_end.wav",
        "weapons/magicknife_magic_start.wav", "weapons/magicknife_magic_exp.wav",
        "weapons/magicknife_charge_finish.wav", "weapons/magicknife_charge_attack2.wav"}) sound(name);
    for (auto& s : g_prismUsers) s = PrismUser();
    g_prismBursts.clear();
}

static void FixPrismSwords(DWORD delta)
{
    if (g_prismInstalled) return;
    auto post = (void**)(0x118d4dfc + delta) + 111;
    if (!Readable(post, sizeof(*post)) || *post != (void*)(0x110a71f0 + delta)) return;
    DWORD protection;
    if (!VirtualProtect(post, sizeof(*post), PAGE_READWRITE, &protection)) return;
    g_prismPost = (PrismPostFn)*post;
    *post = (void*)PrismPost;
    VirtualProtect(post, sizeof(*post), protection, &protection);
    int count = 0;
    for (DWORD address : PRISM_TABLES) {
        auto table = (void**)(address + delta);
        if (!Readable(table, 9 * sizeof(void*)) || table[2] != (void*)(0x106581d0 + delta)
            || table[7] != (void*)(0x10d85d60 + delta) || table[8] != (void*)(0x10d4a960 + delta)) continue;
        DWORD protection;
        if (!VirtualProtect(table, 9 * sizeof(void*), PAGE_READWRITE, &protection)) continue;
        table[2] = (void*)PrismDeploy;
        table[7] = (void*)PrismPrimary;
        table[8] = (void*)PrismSecondary;
        VirtualProtect(table, 9 * sizeof(void*), protection, &protection);
        ++count;
    }
    g_prismInstalled = count > 0;
    Log("Miracle Prism Sword revision 4: Miracle Slash sprites at 0.60 scale on %d helpers", count);
}

static int __fastcall PrismClientPost(void* weapon, void* edx)
{
    auto getLocal = *(CqcEntityFn*)(0x3a83a68 + g_prismClientDelta);
    auto local = getLocal ? getLocal() : nullptr;
    const int index = local && Readable(local, 4) ? F<int>(local, 0) : 0;
    const int result = g_prismClientPost(weapon, edx);
    if (index < 1 || index > 32) return result;
    const auto& s = g_prismUsers[index];
    if (PrismSelected(s) && *(int*)(0x3b636f4 + g_prismClientDelta)
        && *(int*)(0x3b6371c + g_prismClientDelta) != s.sequence) {
        auto table = *(void***)weapon;
        ((SendWeaponAnimFn)table[165])(weapon, nullptr, s.sequence, 1);
    }
    return result;
}

static void FixPrismClient(HMODULE client)
{
    const DWORD delta = (DWORD)client - 0x1900000;
    if (g_prismClientPost && g_prismClientDelta == delta) return;
    auto post = (void**)(0x30aee80 + delta) + 111;
    if (!Readable(post, sizeof(*post)) || *post != (void*)(0x26bffb0 + delta)) return;
    DWORD protection;
    if (!VirtualProtect(post, sizeof(*post), PAGE_READWRITE, &protection)) return;
    g_prismClientDelta = delta;
    g_prismClientPost = (PrismPostFn)*post;
    *post = (void*)PrismClientPost;
    VirtualProtect(post, sizeof(*post), protection, &protection);
}
