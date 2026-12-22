// Gold Dragon Chimera. Keep the native deploy, reload, primary ammo consumption,
// and Golden Strike charge sequence. Supply the omitted projectile and skill paths.
static const DWORD COIN_TABLES[] = {0x11838b64, 0x11838750};
static const DWORD COIN_CLIENT_TABLES[] = {0x2ffbd98, 0x2ffb9c4};
static WeaponFn g_coinPrimary, g_coinPost;
static const char* const COIN_EFFECTS[] = {
    // Despite the filename, this is the square-holed gold coin model.
    "models/ef_coindart_trail.mdl",
    "models/ef_coindart_shockwave01.mdl", "models/ef_coindart_shockwave02.mdl"
};
static int g_coinTracerSprite;
static constexpr float COIN_SPECIAL_KNOCKBACK_SCALE = 1.5f;
struct CoinState {
    FvIdentity owner, weapon;
    bool active = false, comboHeld = false;
    float rechargeAt = 0, specialAt = 0;
};
struct CoinProjectile {
    FvIdentity owner, weapon, target, model;
    V3 position, direction, trailStart;
    float speed, last, expires, nextTrail, distance = 0;
    int mode;
};
static std::vector<CoinState> g_coinStates;
static std::vector<CoinProjectile> g_coinProjectiles;
static float g_coinScanAt;

static bool CoinWeapon(void* weapon)
{
    return weapon && Readable(weapon, 0x258) &&
        (*(DWORD*)weapon == COIN_TABLES[0] + g_mpDelta || *(DWORD*)weapon == COIN_TABLES[1] + g_mpDelta);
}

static bool CoinOwned(const FvIdentity& owner, const FvIdentity& weapon)
{
    return FvValid(owner) && Alive(owner.edict) && FvValid(weapon) && CoinWeapon(weapon.priv)
        && TmOwner(weapon.priv) == owner.edict;
}

static CoinState* CoinGetState(void* weapon)
{
    if (!CoinWeapon(weapon)) return nullptr;
    for (auto& state : g_coinStates) {
        if (state.weapon.priv == weapon && CoinOwned(state.owner, state.weapon)) return &state;
    }
    void* owner = TmOwner(weapon);
    if (!owner || !Alive(owner)) return nullptr;
    CoinState state;
    state.owner = FvId(owner);
    state.weapon = TmWeaponId(weapon);
    if (!FvValid(state.owner) || !FvValid(state.weapon)) return nullptr;
    state.rechargeAt = Now() + KraProp(weapon, 1792, 12.f);
    g_coinStates.push_back(state);
    return &g_coinStates.back();
}

static bool CoinActive(const CoinState& state)
{
    return CoinOwned(state.owner, state.weapon)
        && CustomActiveItem((unsigned char*)state.owner.priv) == state.weapon.priv;
}

static float CoinMode(void* weapon, int prop, float normal, float zombie, float scenario)
{
    if (CoopMode()) return KraProp(weapon, prop + 112, scenario);
    if (ZombieMode(GameMode()) || GameMode() == MODE_TRAINING) return KraProp(weapon, prop + 56, zombie);
    return KraProp(weapon, prop, normal);
}

static void CoinAttackEvent(CoinState& state, int mode)
{
    auto w = (unsigned char*)state.weapon.priv;
    const auto event = F<unsigned short>(w, 0x218);
    const int sp = F<int>(w, 0x168);
    const int seq = mode == 2 ? 19 : mode == 1 ? 17 + (sp > 0) : 9 + (sp > 0);
    // The original event selects animations and audio via iparam2 and bparam1.
    auto play = *(PlaybackEventFn*)(MP_PLAYBACK_EVENT + g_mpDelta);
    const V3 at = Origin(state.owner.edict);
    const V3 angles = F<V3>(Vars(state.owner.edict), EV_VANGLE);
    F<int>(Vars(state.owner.edict), EV_WEAPONANIM) = seq;
    F<int>(w, 0x254) = seq;
    if (play && event) play(0, state.owner.edict, event, 0, &at.x, &angles.x, 0, 0, 0, mode, sp, 0);
    else {
        if (g_sendWeaponAnim) g_sendWeaponAnim(w, nullptr, seq, 0);
        SfSound(state.owner.edict, mode == 2 ? "weapons/coindart-2.wav" :
            mode == 1 ? "weapons/coindart-1_1.wav" : "weapons/coindart-1.wav");
    }
}

static void CoinKnock(void* enemy, V3 direction, float horizontal, float vertical)
{
    if (!SfActor(enemy) || !Alive(enemy) || SfBoss(enemy)) return;
    auto& velocity = F<V3>(Vars(enemy), EV_VELOCITY);
    const float length = sqrtf(direction.x * direction.x + direction.y * direction.y);
    if (horizontal > 0 && length > .01f) {
        velocity.x = direction.x * horizontal / length;
        velocity.y = direction.y * horizontal / length;
    }
    if (vertical > 0) velocity.z = vertical;
}

static void CoinImpact(const CoinProjectile& shot, TraceResult& hit)
{
    void* enemy = hit.pHit;
    void* owner = shot.owner.edict;
    void* weapon = shot.weapon.priv;
    if (!enemy || !SfDamageTarget(enemy, owner)) return;
    if (shot.mode == 1) {
        const float damage = CoinMode(weapon, 1120, 59, 3060, 9100);
        DehTraceDamage(enemy, owner, damage, shot.direction, hit, false, weapon);
        CoinKnock(enemy, shot.direction, CoinMode(weapon, 1400, 0, 1200, 600), CoinMode(weapon, 1568, 0, 200, 100));
    } else if (shot.mode == 0) {
        const float damage = CoinMode(weapon, 56, 38, 1112, 2236)
            * powf(KraProp(weapon, 224, .98f), shot.distance / 500.f);
        DehTraceDamage(enemy, owner, damage, shot.direction, hit, false, weapon);
    }
}

static void CoinTracer(V3 from, V3 to, void* weapon)
{
    if (g_coinTracerSprite <= 0 || Len(to - from) < 1 || !g_MessageBegin || !g_MessageEnd
        || !g_WriteByte || !g_WriteShort || !g_WriteCoord) return;
    const int width = (std::max)(1, (std::min)(12, (int)KraProp(weapon, 952, 3)));
    g_MessageBegin(4, 23, &from.x, nullptr);
    g_WriteByte(0); // TE_BEAMPOINTS
    for (float component : {from.x, from.y, from.z, to.x, to.y, to.z}) g_WriteCoord(component);
    g_WriteShort(g_coinTracerSprite);
    for (int value : {0, 0, 2, width, 0, 255, 255, 255, 90, 0}) g_WriteByte(value);
    g_MessageEnd();
}

static void CoinSpin(const CoinProjectile& shot)
{
    if (!FvValid(shot.model)) return;
    const float spin = fmodf(shot.distance * 1.8f, 360.f);
    F<V3>(Vars(shot.model.edict), EV_ANGLES) = {PitchOf(shot.direction) + spin, YawOf(shot.direction), 20.f};
}

static void CoinLaunch(CoinState& state, int mode)
{
    CoinAttackEvent(state, mode);
    void* owner = state.owner.edict;
    void* weapon = state.weapon.priv;
    const V3 eye = Eye(owner);
    V3 aim = J1Aim(owner);
    FvIdentity target;
    if (mode == 1) {
        const float range = KraProp(weapon, 1344, 35) * SF_METER;
        float best = cosf(KraProp(weapon, 1288, 15) / RAD);
        ForEntitiesNear(eye, range, [&](void* enemy) {
            if (!SfEnemy(enemy, owner) || !FvSight(eye, enemy, owner)) return;
            const V3 difference = Center(enemy) - eye;
            const float distance = Len(difference);
            if (distance < .01f || distance > range) return;
            const float dot = KraDot(aim, difference) / distance;
            if (dot > best) { best = dot; target = FvId(enemy); }
        });
    } else if (mode == 0) {
        const int flags = F<int>(Vars(owner), EV_FLAGS);
        const V3 velocity = F<V3>(Vars(owner), EV_VELOCITY);
        int spreadOffset = 784;
        if (!(flags & SF_FL_ONGROUND)) spreadOffset = 616;
        else if (velocity.x * velocity.x + velocity.y * velocity.y > 1) spreadOffset = 672;
        else if (flags & 0x4000) spreadOffset = 728;
        const float accuracy = F<float>((unsigned char*)weapon, 0x198);
        const float spread = KraProp(weapon, spreadOffset, .12f) * (1.f - accuracy);
        const V3 right = KraTangent({-aim.y, aim.x, 0}, aim);
        const V3 up = KraCross(aim, right);
        const float x = float(rand()) / RAND_MAX - .5f, y = float(rand()) / RAND_MAX - .5f;
        aim = aim + right * (x * spread) + up * (y * spread);
        aim = aim * (1.f / Len(aim));
    }
    TraceResult trace = {};
    Trace(eye, eye + aim * 20.f, owner, 0, trace);
    const V3 at = Vec(trace.vecEndPos);
    const float life = mode == 2 ? .60f : 2.50f;
    const float now = Now();
    CoinProjectile shot = {state.owner, state.weapon, target, {}, at, aim, at,
        KraProp(weapon, 280, 1800), now, now + life, now + .035f, 0, mode};
    if (trace.flFraction < 1 || trace.fStartSolid || trace.fAllSolid) {
        CoinTracer(eye, at, weapon);
        CoinImpact(shot, trace);
        return;
    }
    shot.model = KraFx(at, COIN_EFFECTS[0], mode == 2 ? 1.5f : 1.f, life, 11, true);
    if (FvValid(shot.model)) F<int>(Vars(shot.model.edict), SF_EV_RENDERMODE) = 0;
    CoinSpin(shot);
    g_coinProjectiles.push_back(shot);
}

static void CoinSpecial(CoinState& state)
{
    auto w = (unsigned char*)state.weapon.priv;
    const int cap = (int)KraProp(w, 1736, 3);
    if (F<int>(w, 0x168) >= cap) state.rechargeAt = Now() + KraProp(w, 1792, 12);
    --F<int>(w, 0x168);
    if (F<int>(w, 0x21c)) ((WeaponFn)(0x10c43350 + g_mpDelta))(w, nullptr);
    const float cooldown = KraProp(w, 1848, .5f);
    state.specialAt = Now() + cooldown;
    ImTimer(w, 0x134, cooldown);
    ImTimer(w, 0x13c, cooldown);
    ImTimer(w, 0x144, 20/30.f);

    void* owner = state.owner.edict;
    const V3 eye = Eye(owner);
    const float yaw = F<float>(Vars(owner), EV_VANGLE + 4);
    const V3 flat = {cosf(yaw / RAD), sinf(yaw / RAD), 0};
    const V3 side = {-flat.y, flat.x, 0};
    V3 ground = BpFeet(owner), floor;
    if (TmFloor(ground, owner, floor)) ground = floor;
    KraFx(ground, COIN_EFFECTS[1], KraProp(w, 2016, 1), 16/30.f, 16);
    const auto wave = KraFx(ground, COIN_EFFECTS[2], KraProp(w, 2576, 1), 21/30.f, 21);
    if (FvValid(wave)) F<V3>(Vars(wave.edict), EV_ANGLES) = {0, yaw, 0};

    const float sphere = KraProp(w, 1960, 3) * SF_METER;
    const float width = KraProp(w, 2464, 3) * SF_METER;
    const float length = KraProp(w, 2520, 12) * SF_METER;
    ForEntitiesNear(eye, (std::max)(sphere, length + width), [&](void* enemy) {
        if (!SfDamageTarget(enemy, owner) || !FvSight(eye, enemy, owner)) return;
        const V3 difference = Center(enemy) - eye;
        const float forward = KraDot(difference, flat);
        if (forward >= 0 && forward <= length && fabsf(KraDot(difference, side)) <= width && fabsf(difference.z) <= width) {
            const float damage = CoinMode(w, 2632, 78, 5100, 14600);
            DhBlood(enemy, owner, damage);
            FvDeal(enemy, owner, damage, false, w);
            CoinKnock(enemy, flat, CoinMode(w, 2800, 0, 1800, 900) * COIN_SPECIAL_KNOCKBACK_SCALE,
                CoinMode(w, 2968, 0, 200, 100) * COIN_SPECIAL_KNOCKBACK_SCALE);
        } else if (Len(difference) <= sphere) {
            CoinKnock(enemy, difference, CoinMode(w, 2128, 0, 1200, 750) * COIN_SPECIAL_KNOCKBACK_SCALE,
                CoinMode(w, 2296, 0, 200, 100) * COIN_SPECIAL_KNOCKBACK_SCALE);
        }
    });
    CoinLaunch(state, 2);
}

static void __fastcall CoinPrimary(void* weapon, void* edx)
{
    const int clip = F<int>((unsigned char*)weapon, 0x160);
    g_coinPrimary(weapon, edx);
    if (F<int>((unsigned char*)weapon, 0x160) < clip) {
        if (auto state = CoinGetState(weapon)) CoinLaunch(*state, 0);
    }
}

static void __fastcall CoinPost(void* weapon, void* edx)
{
    auto state = CoinGetState(weapon);
    if (!state) { g_coinPost(weapon, edx); return; }
    auto w = (unsigned char*)weapon;
    int& buttons = F<int>(Vars(state->owner.edict), SF_EV_BUTTON);
    const int both = 1 | SF_IN_ATTACK2;
    const bool combo = (buttons & both) == both;
    if (combo) {
        if (!state->comboHeld && F<int>(w, 0x168) > 0 && !F<int>(w, 0x174) && Now() >= state->specialAt
            && Now() >= F<float>(w, 0x248)) {
            CoinSpecial(*state);
            state->comboHeld = true;
        }
        if (F<int>(w, 0x21c)) ((WeaponFn)(0x10c43350 + g_mpDelta))(w, nullptr);
        // Suppress the native both-buttons early exit so reload and idle still run.
        buttons &= ~both;
    } else state->comboHeld = false;
    const int charge = F<int>(w, 0x21c);
    const int clip = F<int>(w, 0x160);
    const bool released = !combo && !(buttons & SF_IN_ATTACK2) && charge == 2;
    __try { g_coinPost(weapon, edx); }
    __finally { if (combo) buttons |= both; }
    if (released && clip > F<int>(w, 0x160)) {
        if (auto current = CoinGetState(weapon)) CoinLaunch(*current, 1);
    }
}

static void CoinUpdateInventory(CoinState& state, float now)
{
    auto w = (unsigned char*)state.weapon.priv;
    const bool active = CoinActive(state);
    if (!active && state.active && F<int>(w, 0x21c)) {
        ((WeaponFn)(0x10c43350 + g_mpDelta))(w, nullptr);
        state.comboHeld = false;
    }
    state.active = active;
    const float interval = KraProp(w, 1792, 12);
    const int cap = (std::max)(0, (int)KraProp(w, 1736, 3));
    int& special = F<int>(w, 0x168);
    if (special >= cap) state.rechargeAt = now + interval;
    else if (now >= state.rechargeAt) {
        ++special;
        state.rechargeAt = now + interval;
        if (active && special == 1 && F<int>(w, 0x254) == 0 && g_sendWeaponAnim) {
            g_sendWeaponAnim(w, nullptr, 1, 0);
            F<int>(w, 0x254) = 1;
        }
    }
    if (CoopMode()) {
        const int type = F<int>(w, WPN_AMMO_TYPE);
        if (type > 0 && type < 32) {
            int& reserve = F<int>((unsigned char*)state.owner.priv, PL_AMMO + type * 4);
            reserve = (std::max)(reserve, 120);
        }
    }
}

static void CoinFrame()
{
    if (!g_coinPost) return;
    const float now = Now();
    if (now >= g_coinScanAt) {
        g_coinScanAt = now + .5f;
        ForEntitiesNear({0,0,0}, 1e6f, [](void* e) {
            auto weapon = PrivateOf(e);
            if (CoinWeapon(weapon)) CoinGetState(weapon);
        });
    }
    for (auto it = g_coinStates.begin(); it != g_coinStates.end();) {
        if (!CoinOwned(it->owner, it->weapon)) it = g_coinStates.erase(it);
        else { CoinUpdateInventory(*it, now); ++it; }
    }
    for (auto it = g_coinProjectiles.begin(); it != g_coinProjectiles.end();) {
        auto& shot = *it;
        bool expired = now >= shot.expires || !CoinOwned(shot.owner, shot.weapon);
        if (!expired) {
            const float dt = (std::max)(0.f, now - shot.last);
            if (FvValid(shot.target) && SfEnemy(shot.target.edict, shot.owner.edict))
                shot.direction = ElTurn(shot.direction, Center(shot.target.edict) - shot.position, 540.f * dt);
            if (dt > 0) {
                TraceResult trace = {};
                Trace(shot.position, shot.position + shot.direction * (shot.speed * dt), shot.owner.edict, 0, trace);
                const V3 next = Vec(trace.vecEndPos);
                shot.distance += Len(next - shot.position);
                shot.position = next;
                shot.last = now;
                expired = trace.flFraction < 1 || trace.fStartSolid || trace.fAllSolid;
                if (expired || now >= shot.nextTrail) {
                    CoinTracer(shot.trailStart, next, shot.weapon.priv);
                    shot.trailStart = next;
                    shot.nextTrail = now + .035f;
                }
                if (expired) CoinImpact(shot, trace);
                else {
                    PhMove(shot.model, next);
                    CoinSpin(shot);
                }
            }
        }
        if (expired) {
            FvKillFx(shot.model);
            it = g_coinProjectiles.erase(it);
        } else ++it;
    }
}

static void CoinPrecache(PrecacheFn model, PrecacheFn sound)
{
    if (!g_coinPost) return;
    for (auto name : COIN_EFFECTS) model(name);
    g_coinTracerSprite = model("sprites/white.spr");
    for (auto name : {"weapons/coindart-1.wav", "weapons/coindart-1_1.wav", "weapons/coindart-2.wav",
        "weapons/coindart_charge_loop.wav"}) sound(name);
    g_coinStates.clear();
    g_coinProjectiles.clear();
    g_coinScanAt = 0;
}

static void FixCoinDart(DWORD delta)
{
    if (g_coinPost) return;
    int count = 0;
    for (auto address : COIN_TABLES) {
        auto table = (void**)(address + delta);
        if (!Readable(table, 169 * sizeof(void*)) || table[111] != (void*)(0x10c3f980 + delta)
            || table[167] != (void*)(0x10c3f4f0 + delta)) continue;
        DWORD protection;
        if (!VirtualProtect(table, 169 * sizeof(void*), PAGE_READWRITE, &protection)) continue;
        g_coinPost = (WeaponFn)table[111];
        g_coinPrimary = (WeaponFn)table[167];
        table[111] = (void*)CoinPost;
        table[167] = (void*)CoinPrimary;
        VirtualProtect(table, 169 * sizeof(void*), protection, &protection);
        ++count;
    }
    Log("Gold Dragon Chimera revision 2: dedicated coin, white tracer and stronger Divine Threat on %d tables", count);
}

static DWORD g_coinClientDelta;
static WeaponFn g_coinClientPost;

static void __fastcall CoinClientPost(void* weapon, void* edx)
{
    auto getLocal = *(CqcEntityFn*)(0x3a83a68 + g_coinClientDelta);
    auto local = getLocal ? getLocal() : nullptr;
    const int index = local && Readable(local, 4) ? F<int>(local, 0) : 0;
    if (index <= 0 || index > 32) { g_coinClientPost(weapon, edx); return; }
    for (const auto& state : g_coinStates) {
        if (!CoinActive(state) || SfIndex(state.owner.edict) != index) continue;
        auto client = (unsigned char*)weapon;
        auto server = (unsigned char*)state.weapon.priv;
        auto player = F<unsigned char*>(client, WPN_PLAYER);
        auto vars = player && Readable(player, 12) ? F<unsigned char*>(player, 8) : nullptr;
        if (!vars || !Readable(vars, SF_EV_BUTTON + 4)) break;
        int& buttons = F<int>(vars, SF_EV_BUTTON);
        constexpr int attacks = 1 | SF_IN_ATTACK2;
        const int saved = buttons & attacks;
        buttons &= ~attacks;
        F<int>(client, 0x168) = F<int>(server, 0x168);
        __try { g_coinClientPost(weapon, edx); }
        __finally { buttons = (buttons & ~attacks) | saved; }
        F<int>(client, 0x160) = F<int>(server, 0x160);
        F<int>(client, 0x168) = F<int>(server, 0x168);
        const int seq = F<int>(server, 0x254);
        if (seq >= 0 && seq <= 19 && *(int*)(0x3b636f4 + g_coinClientDelta)
            && *(int*)(0x3b6371c + g_coinClientDelta) != seq) {
            ((SendWeaponAnimFn)(*(void***)weapon)[165])(weapon, nullptr, seq, 1);
        }
        return;
    }
    g_coinClientPost(weapon, edx);
}

static void FixCoinDartClient(HMODULE client)
{
    const DWORD delta = (DWORD)client - 0x1900000;
    if (g_coinClientPost && g_coinClientDelta == delta) return;
    for (auto address : COIN_CLIENT_TABLES) {
        auto slot = (void**)(address + delta) + 111;
        if (!Readable(slot, sizeof(*slot)) || *slot != (void*)(0x2026950 + delta)) continue;
        DWORD protection;
        if (!VirtualProtect(slot, sizeof(*slot), PAGE_READWRITE, &protection)) continue;
        g_coinClientDelta = delta;
        g_coinClientPost = (WeaponFn)*slot;
        *slot = (void*)CoinClientPost;
        VirtualProtect(slot, sizeof(*slot), protection, &protection);
    }
}
