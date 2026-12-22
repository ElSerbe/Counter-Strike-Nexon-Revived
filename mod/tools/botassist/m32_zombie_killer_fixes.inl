// Restore missing M32 launch and Chain callbacks while retaining the native
// primary event, individual grenade reloads, and rocket/mine state machines.
static const DWORD M32_TABLES[] = {0x11939bd8, 0x11939790};
static const DWORD M32_CLIENT_TABLES[] = {0x30a5f00, 0x30a5adc};
static const char* const M32_BEAM = "sprites/ef_y26s1m32_xbeam.spr";
static const char* const M32_BEAM_HIT = "sprites/ef_y26s1m32_xbeam_hit.spr";
static const char* const M32_IMPACT = "sprites/ef_y26s1m32_shootA_hit.spr";
static const char* const M32_FIRE_SOUND = "weapons/y26s1m32-1.wav";
static const int M32_SPECIAL = 0x168;
static const int M32_CHANNEL = 0x224;
static const int M32_LINKS = 3; // The native client renderer only accepts slots 0 through 2.
static const int M32_VIEW_BEAM = 156; // Attachment 1, M32 effect 5, local attachment mode 6.
static const int M32_WORLD_BEAM = 53; // M32 effect 5, world-space source mode 3.
using M32PostFn = int(__fastcall*)(void*, void*);
using M32CreateFn = void*(__cdecl*)(const char*, const V3*, const V3*, void*, int);
using M32TouchFn = void(__fastcall*)(void*, void*, void*);
static M32PostFn g_m32Post;
static WeaponFn g_m32Secondary;
static int g_m32ImpactIndex;

struct M32Link {
    FvIdentity target, effect;
};
struct M32Charge {
    FvIdentity owner, weapon;
    float next = 0;
    M32Link links[M32_LINKS];
};
static M32Charge g_m32Charge[33];

static void M32ClearLink(M32Link& link)
{
    FvKillFx(link.effect);
    link = {};
}

static void M32ClearLinks(M32Charge& charge)
{
    for (auto& link : charge.links) M32ClearLink(link);
}

static bool M32Weapon(void* weapon)
{
    if (!weapon || !Readable(weapon, 0x230)) return false;
    DWORD table = F<DWORD>((unsigned char*)weapon, 0);
    return table == M32_TABLES[0] + g_mpDelta || table == M32_TABLES[1] + g_mpDelta;
}

static bool M32Owned(const M32Charge& charge)
{
    return FvValid(charge.owner) && Alive(charge.owner.edict) && FvValid(charge.weapon)
        && M32Weapon(charge.weapon.priv) && TmOwner(charge.weapon.priv) == charge.owner.edict;
}

static bool M32Selected(const M32Charge& charge)
{
    return M32Owned(charge) && CustomActiveItem((unsigned char*)charge.owner.priv) == charge.weapon.priv;
}

static float M32Mode(void* weapon, int field, float normal, float zombie, float scenario)
{
    int mode = GameMode();
    if (CoopMode()) return KraProp(weapon, field + 112, scenario);
    if (ZombieMode(mode) || mode == MODE_TRAINING) return KraProp(weapon, field + 56, zombie);
    return KraProp(weapon, field, normal);
}

static float M32Interval(void* weapon)
{
    return (std::max)(.05f, M32Mode(weapon, 1792, 1, 1, 1));
}

static M32Charge* M32Remember(void* weapon)
{
    if (!M32Weapon(weapon)) return nullptr;
    void* owner = TmOwner(weapon);
    int index = owner ? SfIndex(owner) : 0;
    if (index < 1 || index > 32 || !Alive(owner)) return nullptr;
    auto& charge = g_m32Charge[index];
    if (charge.owner.edict != owner || charge.weapon.priv != weapon || !M32Owned(charge)) {
        M32ClearLinks(charge);
        charge = {FvId(owner), TmWeaponId(weapon), Now() + M32Interval(weapon)};
    }
    return &charge;
}

static void M32Recharge(M32Charge& charge, float now, bool active)
{
    auto weapon = (unsigned char*)charge.weapon.priv;
    int& rounds = F<int>(weapon, M32_SPECIAL);
    const int limit = (std::max)(1, int(KraProp(weapon, 1736, 20)));
    const float interval = M32Interval(weapon);
    rounds = (std::max)(0, (std::min)(rounds, limit));
    if ((active && F<float>(weapon, M32_CHANNEL) > 0) || rounds == limit) {
        charge.next = now + interval;
    } else if (now >= charge.next) {
        int award = 1 + int((now - charge.next) / interval);
        rounds += (std::min)(award, limit - rounds);
        charge.next = rounds == limit ? now + interval : charge.next + award * interval;
    }
}

static void __fastcall M32RocketTouch(void* projectile, void*, void* target)
{
    auto rocket = (unsigned char*)projectile;
    void* owner = F<void*>(rocket, 0xcf0);
    auto identity = owner ? FvId(owner) : FvIdentity{};
    const bool alreadyHit = F<unsigned char>(rocket, 3164) != 0;
    ((M32TouchFn)(0x115476e0 + g_mpDelta))(projectile, nullptr, target);
    if (!alreadyHit && F<unsigned char>(rocket, 3164) && FvValid(identity)) SboNativeHit(owner);
}

static void __fastcall M32Launch(void* weapon, void*, float x, float y, float z)
{
    if (!M32Weapon(weapon) || g_m32ImpactIndex <= 0) return;
    void* owner = TmOwner(weapon);
    if (!owner || !Alive(owner)) return;
    SfSound(owner, M32_FIRE_SOUND);
    const V3 eye = Eye(owner), aim = J1Aim(owner);
    V3 at = {x, y, z};
    TraceResult wall = {};
    Trace(eye, at, owner, 1, wall);
    if (wall.flFraction < 1 || wall.fStartSolid) at = eye;
    V3 angles = {PitchOf(aim), YawOf(aim), 0};
    auto rocket = (unsigned char*)((M32CreateFn)(0x113e6940 + g_mpDelta))(
        "y26s1m32_rocket", &at, &angles, owner, 0);
    if (!rocket) return;
    auto vars = F<unsigned char*>(rocket, 8);
    F<int>(rocket, PLAYER_TEAM) = TeamOf(owner);
    F<int>(vars, EV_TEAM) = F<int>(Vars(owner), EV_TEAM);
    F<void*>(vars, EV_OWNER) = owner;
    F<void*>(rocket, 0xcf0) = owner; // Owner edict passed to the native mine factory.
    F<float>(rocket, 0xcf4) = M32Mode(weapon, 1064, 3, 3.5f, 3.5f); // Native radius in meters.
    F<int>(rocket, 0xcf8) = g_m32ImpactIndex;
    F<float>(vars, EV_DMG) = M32Mode(weapon, 224, 120, 3000, 5000);
    F<V3>(vars, EV_VELOCITY) = aim * M32Mode(weapon, 896, 1200, 1200, 1200);
    F<M32TouchFn>(rocket, 80) = M32RocketTouch;
}

static V3 M32WorldMuzzle(const M32Charge& charge)
{
    V3 at = {}, angles = {}, eye = Eye(charge.owner.edict);
    using Attachment = void(__fastcall*)(void*, void*, int, V3*, V3*, bool);
    ((Attachment)(0x113d5f90 + g_mpDelta))(charge.owner.priv, nullptr, 0, &at, &angles, false);
    const float distance = Len(at - eye);
    if (Len(at) > .01f && distance > 4 && distance < 72) return at;
    const V3 aim = J1Aim(charge.owner.edict);
    return eye + aim * 27 + V3{aim.y, -aim.x, 0} * 7 - V3{0, 0, 9};
}

static void M32RenderLink(const M32Charge& charge, M32Link& link, int slot, V3 from)
{
    const int shooter = SfIndex(charge.owner.edict);
    const int target = g_IndexOfEdict ? g_IndexOfEdict(link.target.edict) : 0;
    if (shooter <= 0 || target <= 0 || target > 4095 || !SfLsgFxReady()) return;
    if (!FvValid(link.effect)) {
        static const char name[] = "stunbeameffect";
        const char* base = *(const char**)((DWORD)*g_pGlobals + GV_STRINGBASE);
        void* edict = ((CreateNamedFn)(MP_CREATE_NAMED + g_mpDelta))((int)(name - base), 0);
        if (!edict || !PrivateOf(edict)) return;
        (*(SfSetModelFn*)(MP_SET_MODEL + g_mpDelta))(edict, M32_BEAM);
        link.effect = FvId(edict);
        auto v = Vars(edict);
        F<int>(v, EV_SOLID_OFS) = 0;
        F<void*>(v, EV_OWNER) = charge.owner.edict;
        F<int>(v, 0x128) |= 0x400;
        F<int>(v, SF_EV_SEQUENCE) = shooter;
        F<int>(v, SF_EV_RENDERMODE) = slot == 0 ? M32_VIEW_BEAM : M32_WORLD_BEAM;
        F<float>(v, SF_EV_RENDERAMT) = float(slot);
        F<int>(v, 0x120) = 255;
        F<unsigned char>(v, 0x14c) = 255;
        F<unsigned char>(v, 0x14d) = 191;
        F<unsigned char>(v, 0x14e) = 82;
        const float width = KraProp(charge.weapon.priv, 2408, 15);
        F<unsigned char>(v, 0x14f) = (unsigned char)(std::max)(1.f, (std::min)(255.f, slot == 0 ? width : width * .6f));
        F<unsigned char>(v, 0x150) = 10;
        const int branches = int(KraProp(charge.weapon.priv, 2184, 3));
        F<unsigned char>(v, 0x151) = (unsigned char)(std::max)(0, (std::min)(4, branches - 1));
        F<V3>(v, 0x168) = {255, 191, 82};
    }
    F<int>(Vars(link.effect.edict), 0x1d4) = target;
    PhMove(link.effect, from);
}

static void M32UpdateLinks(M32Charge& charge)
{
    void* owner = charge.owner.edict;
    V3 from = {};
    for (int slot = 0; slot < M32_LINKS; ++slot) {
        auto& link = charge.links[slot];
        if (FvValid(link.target) && SfDamageTarget(link.target.edict, owner)
            && FvSight(slot == 0 ? Eye(owner) : from, link.target.edict, owner)) {
            if (slot == 0) from = M32WorldMuzzle(charge);
            M32RenderLink(charge, link, slot, from);
            from = Center(link.target.edict);
        } else {
            for (; slot < M32_LINKS; ++slot) M32ClearLink(charge.links[slot]);
            break;
        }
    }
}

static void M32ChainPulse(M32Charge& charge)
{
    void* owner = charge.owner.edict;
    void* weapon = charge.weapon.priv;
    const float range = KraProp(weapon, 2128, 320);
    const int limit = (std::max)(0, (std::min)(M32_LINKS, int(KraProp(weapon, 2240, 3))));
    const float damage = M32Mode(weapon, 2464, 10, 500, 500);
    const V3 eye = Eye(owner);
    V3 from = eye;
    void* targets[M32_LINKS] = {};
    bool hit = false;
    for (int i = 0; i < limit; ++i) {
        void* next = nullptr;
        float best = range + 1;
        ForEntitiesNear(eye, range + 32, [&](void* enemy) {
            if (!SfDamageTarget(enemy, owner)) return;
            for (int j = 0; j < i; ++j) if (targets[j] == enemy) return;
            V3 center = Center(enemy);
            float distance = Len(center - from);
            if(distance>range||Len(center-eye)>range||!FvSight(from,enemy,owner))return;
            if(!SfPreferDamageTarget(enemy,next,distance,best))return;
            next = enemy;
            best = distance;
        });
        if (!next) break;
        targets[i] = next;
        charge.links[i].target = FvId(next);
        V3 end = Center(next);
        float health = F<float>(Vars(next), EV_HEALTH);
        DhBlood(next, owner, damage);
        FvDeal(next, owner, damage, false, charge.weapon.priv);
        if (F<float>(Vars(next), EV_HEALTH) < health) hit = true;
        FvSlowEnemy(next, KraProp(weapon, 2632, 1), KraProp(weapon, 2688, 90));
        from = end;
    }
    for (int i = 0; i < M32_LINKS; ++i) if (!targets[i]) M32ClearLink(charge.links[i]);
    if (hit) SboNativeHit(owner);
}

static void __fastcall M32Secondary(void* weapon, void* edx)
{
    auto w = (unsigned char*)weapon;
    int before = F<int>(w, M32_SPECIAL);
    g_m32Secondary(weapon, edx);
    if (F<int>(w, M32_SPECIAL) >= before) return;
    auto charge = M32Remember(weapon);
    if (!charge || !M32Selected(*charge)) return;
    charge->next = Now() + M32Interval(weapon);
    // 0x230 is the native target vector, which is destroyed with the weapon.
    M32ChainPulse(*charge);
}

static int __fastcall M32Post(void* weapon, void* edx)
{
    auto charge = M32Remember(weapon);
    const bool held = charge && (F<int>(Vars(charge->owner.edict), SF_EV_BUTTON) & SF_IN_ATTACK2);
    if (charge && M32Selected(*charge) && CoopMode()) {
        int type = F<int>((unsigned char*)weapon, WPN_AMMO_TYPE);
        if (type > 0 && type < 32) {
            int& reserve = F<int>((unsigned char*)charge->owner.priv, PL_AMMO + type * 4);
            reserve = (std::max)(reserve, 36);
        }
    }
    const int result = g_m32Post(weapon, edx);
    if (charge && (!held || F<float>((unsigned char*)weapon, M32_CHANNEL) <= 0)) M32ClearLinks(*charge);
    return result;
}

static void M32Frame()
{
    if (!g_m32Post) return;
    const float now = Now();
    for (auto& charge : g_m32Charge) {
        if (!charge.weapon.priv) continue;
        if (!M32Owned(charge)) {
            M32ClearLinks(charge);
            charge = {};
            continue;
        }
        const bool selected = M32Selected(charge);
        if (selected) M32UpdateLinks(charge);
        else M32ClearLinks(charge);
        M32Recharge(charge, now, selected);
    }
}

static void M32Precache(PrecacheFn model, PrecacheFn sound)
{
    if (!g_m32Post) return;
    for (auto& charge : g_m32Charge) charge = {};
    model(M32_BEAM);
    g_m32ImpactIndex = model(M32_IMPACT);
    model(M32_BEAM_HIT);
    sound(M32_FIRE_SOUND);
}

static void FixM32(DWORD delta)
{
    if (g_m32Post) return;
    int installed = 0;
    for (DWORD address : M32_TABLES) {
        auto table = (void**)(address + delta);
        if (!Readable(table, 210 * sizeof(void*)) || table[111] != (void*)(0x112eb7f0 + delta)
            || table[168] != (void*)(0x112eba90 + delta) || table[209] != (void*)(0x10657450 + delta)) continue;
        DWORD protection;
        if (!VirtualProtect(table, 210 * sizeof(void*), PAGE_READWRITE, &protection)) continue;
        g_m32Post = (M32PostFn)table[111];
        g_m32Secondary = (WeaponFn)table[168];
        table[111] = (void*)M32Post;
        table[168] = (void*)M32Secondary;
        table[209] = (void*)M32Launch;
        VirtualProtect(table, 210 * sizeof(void*), protection, &protection);
        ++installed;
    }
    Log("M32 MGL Zombie Killer revision 2: primary sound and native attached Kronos Chain on %d tables", installed);
}

static DWORD g_m32ClientDelta;
static M32PostFn g_m32ClientPost;
using M32DrawLinksFn = void(__cdecl*)(unsigned char*);
static M32DrawLinksFn g_m32DrawLinks;

static void __cdecl M32ClientDrawLinks(unsigned char* entity)
{
    int& mode = F<int>(entity, 0x328);
    if (mode != M32_VIEW_BEAM) { g_m32DrawLinks(entity); return; }
    auto getLocal = *(CqcEntityFn*)(0x3a83a68 + g_m32ClientDelta);
    auto local = getLocal ? getLocal() : nullptr;
    bool firstPerson = local && F<int>(local, 0) == F<int>(entity, 0x300)
        && !*(int*)(0x3df46d8 + g_m32ClientDelta);
    if (firstPerson) {
        auto getViewmodel = *(CqcEntityFn*)(0x3a83a6c + g_m32ClientDelta);
        firstPerson = getViewmodel && getViewmodel();
    }
    V3 saved=F<V3>(entity,0x2e4);
    if (!firstPerson) {
        mode=M32_WORLD_BEAM;
        // The world weapon has one attachment (index zero). Use its current
        // interpolated studio position when available, and the server muzzle
        // as fallback while the owner is outside the client's render set.
        using GetEntity=unsigned char*(__cdecl*)(int);
        auto get=*(GetEntity*)(0x3a83a70+g_m32ClientDelta);
        auto shooter=get?get(F<int>(entity,0x300)):nullptr;
        if(shooter&&Readable(shooter,0xca0)){
            V3 attachment=F<V3>(shooter,0xc94);
            float distance=Len(attachment-saved);
            if(Len(attachment)>.01f&&distance<64)F<V3>(entity,0x2e4)=attachment;
        }
    }
    g_m32DrawLinks(entity);
    F<V3>(entity,0x2e4)=saved;
    mode=M32_VIEW_BEAM;
}

static int __fastcall M32ClientPost(void* weapon, void* edx)
{
    // Keep native client input, sounds, and animation prediction. Reconcile only
    // the counter, since the local server now owns recharge and damage.
    auto localPlayer = *(CqcEntityFn*)(0x3a83a68 + g_m32ClientDelta);
    auto local = localPlayer ? localPlayer() : nullptr;
    int index = local && Readable(local, 4) ? F<int>(local, 0) : 0;
    M32Charge* charge = index >= 1 && index <= 32 && M32Selected(g_m32Charge[index]) ? &g_m32Charge[index] : nullptr;
    if (charge) F<int>((unsigned char*)weapon, M32_SPECIAL) = F<int>((unsigned char*)charge->weapon.priv, M32_SPECIAL);
    const int result = g_m32ClientPost(weapon, edx);
    if (charge && M32Selected(*charge))
        F<int>((unsigned char*)weapon, M32_SPECIAL) = F<int>((unsigned char*)charge->weapon.priv, M32_SPECIAL);
    return result;
}

static void FixM32Client(HMODULE client)
{
    DWORD delta = (DWORD)client - 0x1900000;
    if (g_m32ClientPost && g_m32ClientDelta == delta) return;
    g_m32ClientDelta = delta;
    g_m32DrawLinks = nullptr;
    auto draw = (unsigned char*)(0x2a31820 + delta);
    const unsigned char prologue[] = {0x55, 0x8b, 0xec, 0x83, 0xe4, 0xf8};
    if (Readable(draw, sizeof(prologue)) && !memcmp(draw, prologue, sizeof(prologue)))
        g_m32DrawLinks = (M32DrawLinksFn)DetourCdecl(draw, sizeof(prologue), (void*)M32ClientDrawLinks);
    for (DWORD address : M32_CLIENT_TABLES) {
        auto slot = (void**)(address + delta) + 111;
        if (!Readable(slot, sizeof(*slot)) || *slot != (void*)(0x250f730 + delta)) continue;
        DWORD protection;
        if (!VirtualProtect(slot, sizeof(*slot), PAGE_READWRITE, &protection)) continue;
        g_m32ClientDelta = delta;
        g_m32ClientPost = (M32PostFn)*slot;
        *slot = (void*)M32ClientPost;
        VirtualProtect(slot, sizeof(*slot), protection, &protection);
    }
}
