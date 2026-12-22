// Impulse Flail uses the native charge clock, ammo recharge, and client action bar.
static const char* const FLAIL_VIEW = "models/v_whipflail.mdl";
static const char* const FLAIL_PLAYER = "models/p_whipflail.mdl";
static const char* const FLAIL_SPIN = "models/ef_whipflail_chargeB.mdl";
static const char* const FLAIL_FINISH[] = {
    "models/ef_whipflail_chargeB_end2.mdl", "models/ef_whipflail_chargeB_end1.mdl"
};
static const char* const FLAIL_BURST = "models/ef_whipflail_SlashC_range.mdl";
static const char* const FLAIL_BURST_HIT = "models/ef_whipflail_slashc_hit.mdl";
static const char* const FLAIL_HIT = "sprites/ef_whipflail_hit.spr";
static const char* const FLAIL_BURST_SPARK = "sprites/ef_whipflail_SlashC_hit.spr";

using FlailAction = void(__fastcall*)(void*, void*, void*);
using FlailDeployFn = int(__fastcall*)(void*, void*, void*);
static FlailDeployFn g_flailDeploy;
static FlailAction g_flailHolster, g_flailIdle, g_flailPrimary, g_flailSecondary, g_flailPost, g_flailReload;

struct FlailState {
    FvIdentity owner, weapon, spin;
    void* helper = nullptr;
    float primaryAt = 0, spinAt = 0, finishAt = 0, busyUntil = 0, immuneUntil = 0;
    int visualSequence = -1;
    bool center = false;
};
struct FlailBuster {
    FvIdentity owner, weapon;
    void* helper;
    V3 origin;
    float yaw, next;
    int wave;
};
static FlailState g_flailUsers[33];
static std::vector<FlailBuster> g_flailBusters;

static float FlailProp(const FlailState& s, int offset, float fallback)
{
    return MraProp(s.helper, s.weapon.priv, offset, fallback);
}

static float FlailMode(const FlailState& s, int offset, float normal, float zombie, float scenario)
{
    int mode = GameMode();
    if (CoopMode()) return FlailProp(s, offset + 112, scenario);
    if (ZombieMode(mode) || mode == MODE_TRAINING) return FlailProp(s, offset + 56, zombie);
    return FlailProp(s, offset, normal);
}

static bool FlailSelected(const FlailState& s)
{
    return FvValid(s.owner) && FvValid(s.weapon) && Alive(s.owner.edict)
        && TmOwner(s.weapon.priv) == s.owner.edict
        && CustomActiveItem((unsigned char*)s.owner.priv) == s.weapon.priv;
}

static void FlailStopSpin(FlailState& s)
{
    if (FvValid(s.spin)) FvKillFx(s.spin);
    s.spin = {};
    s.spinAt = 0;
}

static FlailState* FlailUser(void* h, void* w)
{
    void* owner = TmOwner(w);
    if (!owner || !Alive(owner)) return nullptr;
    int index = SfIndex(owner);
    if (index < 1 || index > 32) return nullptr;
    auto& s = g_flailUsers[index];
    if (!FvValid(s.weapon) || s.weapon.priv != w || !FvValid(s.owner) || s.owner.edict != owner) {
        FlailStopSpin(s);
        s = {};
        s.owner = FvId(owner);
        s.weapon = TmWeaponId(w);
        s.helper = h;
    }
    return &s;
}

static int FlailReady(void* weapon)
{
    return F<int>((unsigned char*)weapon, 0x1c0) != 0;
}

static void FlailAnimate(FlailState& s, int sequence)
{
    if (g_sendWeaponAnim) g_sendWeaponAnim(s.weapon.priv, nullptr, sequence, 0);
    F<int>(Vars(s.owner.edict), EV_WEAPONANIM) = sequence;
    s.visualSequence = sequence;
}

static void FlailHit(const FlailState& s, void* enemy, float damage, bool showSpark, TraceResult* trace = nullptr)
{
    MraDeal(enemy, s.owner.edict, s.weapon.priv, damage, trace);
    if (showSpark && g_sfFx.size() < 384)
        PhFx(trace ? Vec(trace->vecEndPos) : Center(enemy), FLAIL_HIT, 16/30.f, .3f, 17);
}

static void FlailPrimaryHit(const FlailState& s)
{
    void* owner = s.owner.edict;
    V3 eye = Eye(owner), aim = J1Aim(owner);
    float range = FlailProp(s, 392, 182), angle = FlailProp(s, 448, 240);
    float damage = FlailMode(s, 168, 44, 2080, 7084);
    TraceResult forward = {};
    KdTrace(eye, eye + aim * range, owner, forward);
    void* direct = forward.flFraction < 1 && SfDamageTarget(forward.pHit, owner) ? forward.pHit : nullptr;
    auto hit = [&](void* enemy, TraceResult* trace) {
        V3 target = Center(enemy), direction = target - eye;
        float yaw = F<float>(Vars(enemy), ((F<int>(Vars(enemy), EV_FLAGS) & FL_CLIENT) ? EV_VANGLE : EV_ANGLES) + 4) / RAD;
        float power = damage;
        if (SfActor(enemy) && direction.x * cosf(yaw) + direction.y * sinf(yaw) > .8f * Len(direction))
            power *= FlailProp(s, 336, 3);
        FlailHit(s, enemy, power, true, trace);
    };
    if (direct) hit(direct, &forward);
    ForEntitiesNear(eye, range + 48, [&](void* enemy) {
        if (enemy == direct || !SfDamageTarget(enemy, owner) || !TmInSwing(eye, aim, SfDamagePoint(enemy,eye,owner), range, angle)
            || !FvSight(eye, enemy, owner)) return;
        hit(enemy, nullptr);
    });
}

static void FlailSpinHit(const FlailState& s)
{
    void* owner = s.owner.edict;
    V3 origin = Origin(owner);
    float radius = FlailProp(s, 2240, 236);
    ForEntitiesNear(origin, radius + 48, [&](void* enemy) {
        if (!SfDamageTarget(enemy, owner) || !RvInRadius(enemy, origin, radius) || !FvSight(Eye(owner), enemy, owner)) return;
        FlailHit(s, enemy, FlailMode(s, 2072, 7, 1092, 1880), true);
        FvSlowEnemy(enemy, FlailMode(s, 2352, 0, 1.5f, 1.5f), FlailMode(s, 2520, 0, 100, 100));
    });
}

static void FlailFinisher(const FlailState& s)
{
    void* owner = s.owner.edict;
    V3 eye = Eye(owner), aim = J1Aim(owner);
    float reach = FlailProp(s, 3920, 7.6f) * SF_METER;
    float width = FlailProp(s, 3976, 3.f) * SF_METER;
    TraceResult wall = {};
    Trace(eye, eye + aim * reach, owner, 1, wall);
    V3 end = Vec(wall.vecEndPos);
    V3 effect = eye + (end - eye) * .65f;
    TraceResult ground = {};
    Trace(effect, effect - V3{0,0,120}, owner, 1, ground);
    if (ground.flFraction < 1) effect = Vec(ground.vecEndPos);
    const int frames = s.center ? 51 : 31;
    auto fx = KraFx(effect, FLAIL_FINISH[s.center], 1.f, (frames - 1) / 30.f, frames);
    if (FvValid(fx)) F<V3>(Vars(fx.edict), EV_ANGLES) = {0, atan2f(aim.y, aim.x) * RAD, 0};
    AsuSound(effect, s.center ? "weapons/whipflail_skill1_exp1.wav" : "weapons/whipflail_skill1_exp2.wav", 2.f);
    ForEntitiesNear((eye + end) * .5f, reach * .5f + width, [&](void* enemy) {
        V3 target = Center(enemy), offset = target - eye;
        if (!SfDamageTarget(enemy, owner) || offset.x*aim.x + offset.y*aim.y + offset.z*aim.z <= 0
            || HgDistance(target, eye, end) > width || !FvSight(eye, enemy, owner)) return;
        FlailHit(s, enemy, FlailMode(s, 3752, 56, 5990, 13980), true);
        if (s.center) {
            FvSlowEnemy(enemy, FlailMode(s, 4536, 0, 1.5f, 1.5f), FlailMode(s, 4704, 0, 90, 90));
        } else {
            CoinKnock(enemy, offset, FlailMode(s, 4200, 0, 1200, 600), FlailMode(s, 4368, 0, 200, 100));
        }
    });
}

static void FlailBurstWave(const FlailBuster& burst)
{
    void* owner = burst.owner.edict;
    FlailState s;
    s.owner = burst.owner;
    s.weapon = burst.weapon;
    s.helper = burst.helper;
    const float distance = FlailProp(s, 5936, 150) + burst.wave * FlailProp(s, 5992, 140);
    const float radius = FlailProp(s, 6160, 160);
    const int directions = (std::max)(1, (std::min)(12, int(FlailProp(s, 5768, 6))));
    const float floorTrace = FlailProp(s, 6104, 40);
    std::vector<FvIdentity> hit;
    bool sounded = false;
    for (int i = 0; i < directions; ++i) {
        float angle = burst.yaw + i * 6.2831853f / directions;
        V3 aim = {cosf(angle), sinf(angle), 0};
        V3 start = burst.origin + V3{0,0,FlailProp(s, 6048, 16)};
        V3 at = start + aim * distance;
        TraceResult wall = {};
        Trace(start, at, owner, 1, wall);
        if (wall.flFraction < .99f) {
            if(!SfObstacle(wall.pHit,owner))continue;
            void* object=wall.pHit;bool damaged=false;
            for(const auto& previous:hit)if(FvValid(previous)&&previous.edict==object){damaged=true;break;}
            if(!damaged){hit.push_back(FvId(object));FlailHit(s,object,FlailMode(s,6216,30,7148,8768),false,&wall);}
            at=Vec(wall.vecEndPos)-aim*2;
        }
        TraceResult floor = {};
        Trace(at + V3{0,0,floorTrace}, at - V3{0,0,floorTrace}, owner, 1, floor);
        if (floor.fStartSolid || floor.fAllSolid) continue;
        if (floor.flFraction < 1) at = Vec(floor.vecEndPos);
        KraFx(at, FLAIL_BURST, 1.f, 1.f, 31);
        if (!sounded) {
            AsuSound(burst.origin, "weapons/whipflail_skill2_exp.wav", 4.3f);
            sounded = true;
        }
        ForEntitiesNear(at, radius + 64, [&](void* enemy) {
            if (!SfDamageTarget(enemy, owner) || !RvInRadius(enemy, at, radius)
                || !FvSight(at + V3{0,0,16}, enemy, owner)) return;
            for (const auto& previous : hit) if (previous.edict == enemy && FvValid(previous)) return;
            hit.push_back(FvId(enemy));
            FlailHit(s, enemy, FlailMode(s, 6216, 30, 7148, 8768), false);
            KraFx(BpFeet(enemy), FLAIL_BURST_HIT, 1.f, 1.f, 31);
            if (g_sfFx.size() < 384) PhFx(Center(enemy), FLAIL_BURST_SPARK, 19/30.f, .6f, 20);
            CoinKnock(enemy, Center(enemy) - burst.origin, FlailMode(s, 6384, 0, 800, 400),
                FlailMode(s, 6552, 0, 250, 100));
            FvSlowEnemy(enemy, FlailMode(s, 6888, 0, 1.25f, 1.25f), FlailMode(s, 7056, 0, 100, 100));
        });
    }
}

static int __fastcall FlailDeploy(void* h, void* edx, void* weapon)
{
    KnifeRunSpeed(h, weapon, 112);
    if (!g_flailDeploy(h, edx, weapon)) return 0;
    using Deploy = int(__fastcall*)(void*, void*, const char*, const char*, int, const char*, int, float, float);
    return ((Deploy)(0x11524130 + g_mpDelta))(weapon, nullptr,
        FLAIL_VIEW, FLAIL_PLAYER, 2 + FlailReady(weapon), "knife", 0, MraProp(h, weapon, 56, .3f), 1.03f);
}

static void __fastcall FlailHolster(void* h, void* edx, void* weapon)
{
    if (auto s = FlailUser(h, weapon)) {
        FlailStopSpin(*s);
        s->primaryAt = s->finishAt = s->busyUntil = 0;
        s->visualSequence = -1;
    }
    g_flailHolster(h, edx, weapon);
}

static void __fastcall FlailIdle(void* h, void* edx, void* weapon)
{
    auto s = FlailUser(h, weapon);
    if (!s) { g_flailIdle(h, edx, weapon); return; }
    if (s->spinAt || Now() < s->busyUntil) return;
    float before = F<float>((unsigned char*)weapon, 0x144);
    g_flailIdle(h, edx, weapon);
    if (before != F<float>((unsigned char*)weapon, 0x144)) FlailAnimate(*s, FlailReady(weapon));
}

static void __fastcall FlailPrimary(void* h, void* edx, void* weapon)
{
    auto s = FlailUser(h, weapon);
    if (!s || s->spinAt || Now() < s->busyUntil) return;
    g_flailPrimary(h, edx, weapon);
    s->primaryAt = Now() + FlailProp(*s, 1680, .2f);
}

static void __fastcall FlailSecondary(void* h, void* edx, void* weapon)
{
    auto s = FlailUser(h, weapon);
    if (!s || s->spinAt || Now() < s->busyUntil) return;
    auto w = (unsigned char*)weapon;
    F<float>(w, 0x26c) = 0;
    g_flailSecondary(h, edx, weapon);
    if (F<float>(w, 0x24c) <= 0) return;
    s->spinAt = F<float>(w, 0x264);
    FlailAnimate(*s, 8 + FlailReady(weapon));
    SfSound(s->owner.edict, "weapons/whipflail_charge.wav");
}

static int __fastcall FlailCanContinue(void*, void*, void*)
{
    return 1; // The native post handler applies the RMB and timing-window checks.
}

static void __fastcall FlailPost(void* h, void* edx, void* weapon)
{
    auto w = (unsigned char*)weapon;
    bool wasSpinning = F<float>(w, 0x24c) > 0;
    g_flailPost(h, edx, weapon);
    auto s = FlailUser(h, weapon);
    if (!s || !s->spinAt) return;
    if (wasSpinning && F<float>(w, 0x24c) <= 0) {
        FlailStopSpin(*s);
        s->finishAt = F<float>(w, 0x26c);
        if (s->finishAt <= 0) return;
        s->center = F<int>(w, 0x234) != 0;
        const float now = Now();
        s->busyUntil = (std::max)(now + FlailProp(*s, 4032, .8f), F<float>(w, 0x270));
        ImTimer(weapon, 0x134, s->busyUntil - now);
        ImTimer(weapon, 0x13c, FlailProp(*s, 4088, 1.3f));
        ImTimer(weapon, 0x144, 50/30.f);
        FlailAnimate(*s, (s->center ? 10 : 12) + FlailReady(weapon));
        SfSound(s->owner.edict, "weapons/whipflail_charge_end.wav");
        return;
    }
    if (wasSpinning && s->visualSequence != 8 + FlailReady(weapon)) FlailAnimate(*s, 8 + FlailReady(weapon));
}

static void __fastcall FlailReload(void* h, void* edx, void* weapon)
{
    auto s = FlailUser(h, weapon);
    if (!s || Now() < s->busyUntil) return;
    auto w = (unsigned char*)weapon;
    const int ammo = F<int>(w, 0x160);
    g_flailReload(h, edx, weapon);
    if (F<int>(w, 0x160) >= ammo) return;
    F<float>(w, 0x24c) = 0;
    FlailStopSpin(*s);
    s->primaryAt = s->finishAt = 0;
    s->busyUntil = Now() + FlailProp(*s, 3080, .8f);
    s->immuneUntil = Now() + FlailMode(*s, 7224, 1, 1.5f, 1.5f);
    g_flailBusters.push_back({s->owner, s->weapon, h, BpFeet(s->owner.edict),
        F<float>(Vars(s->owner.edict), EV_VANGLE + 4) / RAD, Now() + FlailProp(*s, 5544, .12f), 0});
}

static bool FlailBlocksDamage(void* victim)
{
    __try {
        for (const auto& s : g_flailUsers)
            if (s.owner.priv == victim && s.immuneUntil > Now() && FvValid(s.owner) && Alive(s.owner.edict))
                return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return false;
}

static void WhipFlailFrame()
{
    const float now = Now();
    for (auto& s : g_flailUsers) {
        if (!s.weapon.priv) continue;
        if (!FlailSelected(s)) {
            FlailStopSpin(s);
            s.primaryAt = s.finishAt = 0;
            if (!FvValid(s.owner) || !Alive(s.owner.edict) || now >= s.immuneUntil) s = {};
            continue;
        }
        if (s.primaryAt && now >= s.primaryAt) {
            s.primaryAt = 0;
            FlailPrimaryHit(s);
        }
        if (s.finishAt && now >= s.finishAt) {
            s.finishAt = 0;
            FlailFinisher(s);
        }
        if (!s.spinAt) continue;
        if (!FvValid(s.spin))
            s.spin = KraFx(Origin(s.owner.edict), FLAIL_SPIN, 1.f, 60.f, 21, true);
        if (FvValid(s.spin)) PhMove(s.spin, Origin(s.owner.edict));
        if (now >= s.spinAt) {
            s.spinAt = now + FlailProp(s, 3304, 1.2f);
            FlailSpinHit(s);
        }
    }
    for (size_t i = 0; i < g_flailBusters.size();) {
        auto& burst = g_flailBusters[i];
        if (FvValid(burst.owner) && FvValid(burst.weapon) && Alive(burst.owner.edict)) {
            if (now < burst.next) { ++i; continue; }
            FlailBurstWave(burst);
            FlailState s;
            s.helper = burst.helper;
            s.weapon = burst.weapon;
            if (++burst.wave < int(FlailProp(s, 5824, 3))) {
                burst.next += FlailProp(s, 5880, .34f);
                ++i;
                continue;
            }
        }
        g_flailBusters.erase(g_flailBusters.begin() + i);
    }
}

static void WhipFlailPrecache(PrecacheFn model, PrecacheFn sound)
{
    if (!g_flailDeploy) return;
    for (auto& s : g_flailUsers) s = {};
    g_flailBusters.clear();
    for (auto path : {FLAIL_VIEW, FLAIL_PLAYER, FLAIL_SPIN, FLAIL_FINISH[0], FLAIL_FINISH[1],
        FLAIL_BURST, FLAIL_BURST_HIT, FLAIL_HIT, FLAIL_BURST_SPARK}) model(path);
    for (auto path : {"weapons/whipflail_charge.wav", "weapons/whipflail_charge_end.wav",
        "weapons/whipflail_skill1_exp1.wav", "weapons/whipflail_skill1_exp2.wav",
        "weapons/whipflail_skill2_exp.wav"}) sound(path);
}

static void FixWhipFlail(DWORD delta)
{
    if (g_flailDeploy) return;
    auto table = (void**)(0x1186a66c + delta);
    if (!Readable(table, 37 * sizeof(void*)) || table[2] != (void*)(0x10e033c0 + delta)
        || table[25] != (void*)(0x10e03620 + delta) || table[35] != (void*)(0x10e03c70 + delta)) return;
    DWORD protection;
    if (!VirtualProtect(table, 37 * sizeof(void*), PAGE_READWRITE, &protection)) return;
    g_flailDeploy = (FlailDeployFn)table[2];
    g_flailHolster = (FlailAction)table[4];
    g_flailIdle = (FlailAction)table[6];
    g_flailPrimary = (FlailAction)table[7];
    g_flailSecondary = (FlailAction)table[8];
    g_flailPost = (FlailAction)table[25];
    g_flailReload = (FlailAction)table[35];
    table[2] = (void*)FlailDeploy;
    table[4] = (void*)FlailHolster;
    table[6] = (void*)FlailIdle;
    table[7] = (void*)FlailPrimary;
    table[8] = (void*)FlailSecondary;
    table[11] = (void*)FlailCanContinue;
    table[25] = (void*)FlailPost;
    table[35] = (void*)FlailReload;
    VirtualProtect(table, 37 * sizeof(void*), protection, &protection);
    Log("Impulse Flail revision 1: native models, timed Impulse Swing and radial Impulse Buster");
}
