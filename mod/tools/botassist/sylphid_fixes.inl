// Sylphid / jumpspirit. The surviving weapon owns primary fire, charging,
// energy costs, reload and animations. Restore the two omitted spirit entities.
static WeaponFn g_syPrimary = nullptr, g_syPostFrame = nullptr;

struct SyPlayer {
    FvIdentity owner, weapon, passiveFx;
    float last = 0, recharge = 0, passiveCharge = 0, chargeClock = 0;
    float passiveStart = 0, nextPassive = 0;
    bool active = false;
};
struct SyBird {
    FvIdentity owner, weapon, effect;
    V3 at, direction;
    float last, until;
};
struct SyField {
    FvIdentity owner, weapon, effect;
    V3 at, normal;
    float start, until, lastPulse;
};
struct SyRecipient { FvIdentity target; float next = 0; };
struct SyPush { FvIdentity target; V3 velocity; float until; };
static SyPlayer g_sy[33];
static SyRecipient g_syLifts[33];
static std::vector<SyRecipient> g_syMonsterLifts;
static std::vector<SyBird> g_syBirds;
static std::vector<SyField> g_syFields;
static std::vector<SyPush> g_syPushes;

static bool SyWeapon(void* w) {
    if (!w || !Readable(w, 12)) return false;
    DWORD v = *(DWORD*)w;
    return v == 0x1185abd8 + g_mpDelta || v == 0x1185afe4 + g_mpDelta;
}
static bool SyOwns(const FvIdentity& o, const FvIdentity& w) {
    return FvValid(o) && FvValid(w) && Alive(o.edict) &&
        SyWeapon(w.priv) && TmOwner(w.priv) == o.edict;
}
static bool SyActive(const FvIdentity& o, const FvIdentity& w) {
    if (!SyOwns(o, w)) return false;
    void* a = nullptr; SfActiveClass(o.edict, &a);
    return a == w.priv;
}
static void SyForget(SyPlayer& s) {
    FvKillFx(s.passiveFx); s = SyPlayer();
}
static SyPlayer* SyState(void* w) {
    if (!SyWeapon(w)) return nullptr;
    void* o = TmOwner(w); int i = o ? SfIndex(o) : 0;
    if (i < 1 || i > 32 || !Alive(o)) return nullptr;
    SyPlayer& s = g_sy[i];
    if (!SyOwns(s.owner, s.weapon) || s.owner.edict != o || s.weapon.priv != w) {
        SyForget(s); s.owner = FvId(o); s.weapon = TmWeaponId(w);
        s.last = Now(); s.nextPassive = Now() + SfProp(w, 2744, .5f);
    }
    return &s;
}
static float SyBirdCost(void* w) {
    return SfProp(w, TmVariant(w) == 1 ? 3416 : 3360, TmVariant(w) == 1 ? 45 : 50);
}
static float SyJumpCost(void* w) {
    return SfProp(w, TmVariant(w) == 1 ? 3528 : 3472, TmVariant(w) == 1 ? 35 : 40);
}
static float SyLevel(const FvIdentity& owner, const FvIdentity& weapon) {
    int i = SfIndex(owner.edict);
    return i >= 1 && i <= 32 && g_sy[i].weapon.priv == weapon.priv ? g_sy[i].passiveCharge : 0;
}
static float SyRadius(void* w, float level, bool field = false) {
    // Retained defaults: 7m + four 0.5m steps = 9m, not 3.5m..7m.
    return (SfProp(w, field ? 1456 : 2632, 7) + level * SfProp(w, 2688, .5f)) * SF_METER;
}
static float SyInterval(void* w, float level, bool field = false) {
    float base = (std::max)(.01f, SfProp(w, 2744, .5f));
    float interval = (std::max)(.01f, base - level * SfProp(w, 2800, .1f));
    return field ? SfProp(w, 1512, 2) * interval / base : interval;
}

static FvIdentity SyEffect(V3 at, const char* asset, float life, float scale = 1) {
    size_t count = g_sfFx.size(); SfFxSpawn(at, asset, nullptr, life);
    if (g_sfFx.size() == count) return FvIdentity();
    void* e = g_sfFx.back().edict;
    // Preserve the model's own materials instead of forcing the entire bird additive.
    F<int>(Vars(e), SF_EV_RENDERMODE) = 0;
    F<float>(Vars(e), SF_EV_RENDERAMT) = 255;
    F<float>(Vars(e), SF_EV_SCALE) = scale;
    return FvId(e);
}
static void SyModelFrame(const FvIdentity& fx, float started, int sequence = 0, bool wind = false) {
    if (!FvValid(fx)) return;
    unsigned char* v = Vars(fx.edict);
    float fps = sequence == 1 ? 40.0f : 30.0f;
    int frames = wind ? 61 : sequence == 1 ? 31 : 51;
    F<int>(v, SF_EV_SEQUENCE) = sequence;
    F<float>(v, SF_EV_FRAME) = fmodf((Now() - started) * fps * 256 / (frames - 1), 256.0f);
    F<float>(v, SF_EV_FRAMERATE) = 0;
    F<float>(v, SF_EV_ANIMTIME) = Now();
}
static void SyWind(V3 at, float life = 61.0f / 30, float scale = 1) {
    SyEffect(at, "models/ef_jumpspirit_jump.mdl", life, scale);
}
static void SySpiritShot(const FvIdentity& owner, const FvIdentity& weapon, V3 from, V3 to) {
    // Client 02593910, bparam2=1, is the bird's tracer/sound event.
    // fparam1 is distance: the client uses speed 2000 and lifetime distance/2000.
    PlaybackEventFn fn = *(PlaybackEventFn*)(MP_PLAYBACK_EVENT + g_mpDelta);
    // CJumpSpirit uses +0x218 for its charge deadline, not an event ID.
    // Its precache function 10d111f0 stores the event at this global instead.
    unsigned short ev = *(unsigned short*)(0x11f9026c + g_mpDelta);
    if (!fn || !ev) return;
    V3 delta = to - from;
    // CSNZ hw.dll 023c5ca0 (reliable event receiver) multiplies pitch
    // by -3 for player invokers. Send model pitch, not the desired view pitch.
    // Otherwise a downward shot is decoded as an upward shot even with FEV_RELIABLE.
    float angles[3] = { -PitchOf(delta) / 3.0f, YawOf(delta), 0 };
    float origin[3] = { from.x, from.y, from.z };
    // FEV_RELIABLE preserves these explicit coordinates/angles. Ordinary player
    // events can substitute the invoker's origin/view angles, sending the ray
    // upward instead of from the bird to this target, for the same short lifetime.
    fn(2, owner.edict, ev, 0, origin, angles, Len(delta), 0, 0, 0, 0, 1);
    static int samples = 0;
    if (samples++ < 3) Log("Sylphid ray: source %.1f %.1f %.1f target %.1f %.1f %.1f pitch wire %.2f decoded %.2f", from.x, from.y, from.z, to.x, to.y, to.z, angles[0], angles[0] * -3);
}
static void SyClearSlow(void* owner) {
    unsigned char* player = (unsigned char*)PrivateOf(owner);
    // Native movement multiplier: damage 114dac3a; recovery 114c68bf..114c6921.
    if (player && Readable(player, 0xc90)) {
        float& modifier = F<float>(player, 0xc8c);
        if (modifier > 0 && modifier < 1) modifier = 1;
    }
    unsigned char* v = Vars(owner);
    for (size_t i = 0; i < g_fvSlows.size();) {
        const auto& slow = g_fvSlows[i];
        if (FvValid(slow.target) && slow.target.edict == owner) {
            if (F<float>(v, EV_MAXSPEED) == slow.speed) F<float>(v, EV_MAXSPEED) = slow.oldSpeed;
            if (slow.gravity > 0 && F<float>(v, SF_EV_GRAVITY) == slow.gravity)
                F<float>(v, SF_EV_GRAVITY) = slow.oldGravity;
            g_fvSlows.erase(g_fvSlows.begin() + i);
        } else ++i;
    }
}
// Both launch attacks use the same base damage and native damage attribution.
static void SyLaunchDamage(const FvIdentity& owner, const FvIdentity& weapon, V3 at, float radius) {
    const float damage = 65.0f;
    ForEntitiesNear(at, radius, [&](void* e) {
        if (!SfDamageTarget(e, owner.edict) || !RvInRadius(e, at, radius) ||
            !FvSight(at, e, owner.edict)) return;
        if (SfActor(e)) DhBlood(e, owner.edict, damage);
        FvDeal(e, owner.edict, damage, false, weapon.priv);
    });
}
static void SyJump(SyPlayer& s, bool field) {
    unsigned char* v = Vars(s.owner.edict);
    if (!field) SyClearSlow(s.owner.edict);
    float boost = ElMode(s.weapon.priv, field ? 1568 : 3080,
        field ? 420 : 194, field ? 700 : 325, field ? 420 : 222);
    // Existing upward momentum contributes. A falling player gets a fresh leap.
    F<float>(v, EV_VELOCITY + 8) = (std::max)(0.0f, F<float>(v, EV_VELOCITY + 8)) + boost;
    F<int>(v, EV_FLAGS) &= ~SF_FL_ONGROUND;
    if (!field) {
        V3 at = Origin(s.owner.edict);
        SyWind(at);
        SyLaunchDamage(s.owner, s.weapon, at, SfProp(s.weapon.priv, 1792, 2.5f) * SF_METER);
    }
    SfSound(s.owner.edict, field ? "weapons/jumpspirit_jump2.wav" : "weapons/jumpspirit_jump1.wav");
    // Air Hop deliberately does not consume the separate Wind Field cooldown.
}
static bool SyImpulseReady(void* target) {
    int i = SfIndex(target);
    if (i >= 1 && i <= 32) {
        const auto& r = g_syLifts[i];
        return !FvValid(r.target) || r.target.edict != target || Now() >= r.next;
    }
    for (const auto& r : g_syMonsterLifts)
        if (FvValid(r.target) && r.target.edict == target) return Now() >= r.next;
    return true;
}
static void SyRememberImpulse(void* target, float until) {
    int i = SfIndex(target);
    if (i >= 1 && i <= 32) { g_syLifts[i] = { FvId(target), until }; return; }
    for (auto& r : g_syMonsterLifts)
        if (FvValid(r.target) && r.target.edict == target) { r.next = until; return; }
    if (g_syMonsterLifts.size() < 512) g_syMonsterLifts.push_back({ FvId(target), until });
}
static void SyPulse(const FvIdentity& owner, const FvIdentity& weapon, V3 at, float radius, float birdHeight = 52) {
    std::vector<std::pair<float, void*>> targets;
    ForEntitiesNear(at, radius, [&](void* e) {
        if (SfDamageTarget(e, owner.edict) && RvInRadius(e, at, radius) && FvSight(at, e, owner.edict))
            targets.push_back({ Len(Center(e) - at), e });
    });
    std::sort(targets.begin(), targets.end(), [](const std::pair<float, void*>& a, const std::pair<float, void*>& b) {
        if(SfActor(a.second)!=SfActor(b.second))return SfActor(a.second);
        return a.first < b.first;
    });
    int cap = (std::max)(0, (std::min)(3, (int)SfProp(weapon.priv, 2856, 3)));
    for (int i = 0; i < cap && i < (int)targets.size(); ++i) {
        void* e = targets[i].second; FvIdentity target = FvId(e);
        SySpiritShot(owner, weapon, at + V3{0, 0, birdHeight}, Center(e));
        float damage = ElMode(weapon.priv, TmVariant(weapon.priv) == 2 ? 2464 : 2296,
            3, TmVariant(weapon.priv) == 2 ? 88 : 80, TmVariant(weapon.priv) == 2 ? 427 : 388);
        DhBlood(e, owner.edict, damage); FvDeal(e, owner.edict, damage, false, weapon.priv);
        if (!FvValid(target) || !Alive(e)) continue;
        unsigned char* v = Vars(e); int flags = F<int>(v, EV_FLAGS);
        int off = (flags & 0x4000) ? 2184 : (flags & SF_FL_ONGROUND) ? 2016 :
            F<float>(v, EV_VELOCITY + 8) > 200 ? 2128 : 2072;
        SfKnock(e, at, SfProp(weapon.priv, off, off == 2184 ? 300 : off == 2016 ? 400 : off == 2128 ? 450 : 350), 0);
        // This property is a movement multiplier, not a permanent maxspeed cap.
        unsigned char* p = (unsigned char*)PrivateOf(e);
        if ((flags & FL_CLIENT) && p && Readable(p, 0xc90))
            F<float>(p, 0xc8c) = SfProp(weapon.priv, 2240, .3f);
    }
}
static void SyKillField(SyField& f) { FvKillFx(f.effect); }
static bool SyFieldTrigger(SyField& f) {
    float radius = SfProp(f.weapon.priv, 1792, 2.5f) * SF_METER;
    std::vector<void*> recipients;
    auto consider = [&](void* e) {
        if (!e || !Alive(e) || !SyImpulseReady(e) || !RvInRadius(e, f.at, radius) ||
            !FvSight(f.at, e, f.owner.edict)) return;
        if (e != f.owner.edict && !SfEnemy(e, f.owner.edict)) return;
        // A boss can't be blown away: it doesn't use the spirit up, which stays next to it and keeps attacking (#291:
        // launched at a boss it was gone at once).
        if (SfBoss(e)) return;
        if (std::find(recipients.begin(), recipients.end(), e) == recipients.end()) recipients.push_back(e);
    };
    consider(f.owner.edict); ForEntitiesNear(f.at, radius, consider);
    if (recipients.empty()) return false;
    for (void* e : recipients) {
        int flags = F<int>(Vars(e), EV_FLAGS);
        bool zombie = (flags & FL_MONSTER) ||
            ((ZombieMode(GameMode()) || GameMode() == MODE_TRAINING) && (flags & FL_CLIENT) && TeamOf(e) == 1);
        if (zombie) {
            SfKnock(e, f.at, SfProp(f.weapon.priv, 1960, 1510), SfProp(f.weapon.priv, 1904, 200));
            V3 velocity = F<V3>(Vars(e), EV_VELOCITY);
            if (g_syPushes.size() < 512)
                g_syPushes.push_back({ FvId(e), velocity, Now() + SfProp(f.weapon.priv, 1848, .5f) });
        } else {
            SyPlayer recipient; recipient.owner = FvId(e); recipient.weapon = f.weapon;
            SyJump(recipient, true);
        }
        SyRememberImpulse(e, Now() + SfProp(f.weapon.priv, 1736, 1.2f));
    }
    SyLaunchDamage(f.owner, f.weapon, f.at, radius);
    // The original field asset includes the bird, wide wind and ground rings.
    // Its hit sequence is 61 frames at 40fps (not the summon's 31-frame jump).
    FvIdentity burst = SyEffect(f.at, "models/ef_jumpspirit_field.mdl", 61.0f / 40);
    if (FvValid(burst)) {
        unsigned char* v = Vars(burst.edict);
        F<int>(v, SF_EV_SEQUENCE) = 1; F<float>(v, SF_EV_FRAME) = 0;
        F<float>(v, SF_EV_FRAMERATE) = 1; F<float>(v, SF_EV_ANIMTIME) = Now();
    }
    return true;
}
static void SyFieldSpawn(const SyBird& b, V3 normal = V3{0, 0, 1}) {
    if (!SyOwns(b.owner, b.weapon)) return;
    size_t oldest = g_syFields.size(); int count = 0;
    for (size_t i = 0; i < g_syFields.size(); ++i)
        if (g_syFields[i].owner.edict == b.owner.edict) {
            ++count;
            if (oldest == g_syFields.size() || g_syFields[i].start < g_syFields[oldest].start) oldest = i;
        }
    if (count >= 2 && oldest < g_syFields.size()) {
        SyKillField(g_syFields[oldest]); g_syFields.erase(g_syFields.begin() + oldest);
    }
    float life = SfProp(b.weapon.priv, CoopMode() && TmVariant(b.weapon.priv) == 1 ? 1400 : 1344,
        CoopMode() && TmVariant(b.weapon.priv) == 1 ? 8 : 7);
    FvIdentity field = SyEffect(b.at, "models/ef_jumpspirit_field.mdl", life);
    if (FvValid(field)) F<V3>(Vars(field.edict), EV_ANGLES) = { 0, 0, 0 };
    g_syFields.push_back({ b.owner, b.weapon, field, b.at, normal, Now(), Now() + life, 0 });
}
static void SyLaunch(SyPlayer& s) {
    int count = 0; for (const auto& b : g_syBirds) if (b.owner.edict == s.owner.edict) ++count;
    if (count >= 4) return;
    V3 direction = FvBeamAim(s.owner.edict); float length = Len(direction);
    if (length < .001f) return;
    direction = direction * (1 / length); V3 at = Eye(s.owner.edict);
    float life = SfProp(s.weapon.priv, 1288, 4);
    // The authored bird is 52 units above its model origin.
    FvIdentity fx = SyEffect(at - V3{0, 0, 52}, "models/ef_jumpspirit_summon.mdl", life);
    if (FvValid(fx)) F<float>(Vars(fx.edict), EV_ANGLES + 4) = YawOf(direction);
    g_syBirds.push_back({ s.owner, s.weapon, fx, at, direction, Now(), Now() + life });
}
static void __fastcall SyPrimary(void* w, void* edx) { g_syPrimary(w, edx); }
static void __fastcall SyPostFrame(void* w, void* edx) {
    SyPlayer* s = SyState(w);
    if (!s) { g_syPostFrame(w, edx); return; }
    float deadline = F<float>((unsigned char*)w, 536);
    int energy = F<int>((unsigned char*)w, 360);
    bool release = deadline > 0 && (F<int>((unsigned char*)PrivateOf(s->owner.edict), 3776) & SF_IN_ATTACK2);
    FvIdentity owner = s->owner, weapon = s->weapon;
    bool charged = release && Now() > deadline && energy >= SyBirdCost(w);
    g_syPostFrame(w, edx);
    if (!release || !SyActive(owner, weapon) || F<float>((unsigned char*)w, 536) > 0 ||
        F<int>((unsigned char*)w, 360) >= energy) return;
    s = SyState(w); if (!s) return;
    if (charged) SyLaunch(*s); else SyJump(*s, false);
}
static void SyUpdateCharge(SyPlayer& s, float dt) {
    void* w = s.weapon.priv;
    // Holding LMB builds charge even with no ammo. Reload preserves it.
    bool reload = F<int>((unsigned char*)w, 0x174) != 0;
    if (s.active && reload) return;
    bool holding = s.active && (F<int>(Vars(s.owner.edict), SF_EV_BUTTON) & IN_ATTACK);
    float cycle = (std::max)(.01f, SfProp(w, 2912, .5f));
    s.chargeClock += dt;
    int steps = (int)(s.chargeClock / cycle);
    if (steps > 0) {
        s.chargeClock -= steps * cycle;
        s.passiveCharge = (std::max)(0.0f, (std::min)(SfProp(w, 2968, 4), s.passiveCharge + (holding ? steps : -steps)));
    }
}
static void SyFrame() {
    if (!g_syPostFrame) return;
    float now = Now();
    for (size_t i = 0; i < g_syMonsterLifts.size();)
        if (!FvValid(g_syMonsterLifts[i].target) || now >= g_syMonsterLifts[i].next)
            g_syMonsterLifts.erase(g_syMonsterLifts.begin() + i); else ++i;
    for (int i = 1; i <= 32; ++i) {
        void* o = SfPlayerAt(i); void* w = nullptr;
        if (o && Alive(o)) SfActiveClass(o, &w);
        if (SyWeapon(w)) SyState(w);
        SyPlayer& s = g_sy[i];
        if (!SyOwns(s.owner, s.weapon)) { SyForget(s); continue; }
        s.active = w == s.weapon.priv;
        float dt = (std::max)(0.0f, now - s.last); s.last = now; w = s.weapon.priv;
        // Recharge belongs to the owned weapon, including while holstered.
        float cycle = (std::max)(.01f, SfProp(w, 3248, .16f));
        s.recharge += dt; int add = (int)(s.recharge / cycle);
        if (add > 0) {
            s.recharge -= add * cycle;
            int& energy = F<int>((unsigned char*)w, 360);
            energy = (std::max)(0, (std::min)((int)SfProp(w, 3304, 100), energy + add));
        }
        SyUpdateCharge(s, dt);
        if (!s.active) { FvKillFx(s.passiveFx); s.passiveFx = {}; continue; }
        // The model already places the bird above the player's origin.
        V3 at = Origin(s.owner.edict);
        if (!FvValid(s.passiveFx)) {
            s.passiveFx = SyEffect(at, "models/ef_jumpspirit_summon.mdl", .3f);
            s.passiveStart = now;
        }
        if (FvValid(s.passiveFx)) {
            PhMove(s.passiveFx, at); SyModelFrame(s.passiveFx, s.passiveStart);
            F<float>(Vars(s.passiveFx.edict), EV_ANGLES + 4) = F<float>(Vars(s.owner.edict), EV_VANGLE + 4);
            for (auto& fx : g_sfFx) if (fx.edict == s.passiveFx.edict) { fx.until = now + .3f; break; }
        }
        if (now >= s.nextPassive) {
            SyPulse(s.owner, s.weapon, at, SyRadius(w, s.passiveCharge));
            s.nextPassive = now + SyInterval(w, s.passiveCharge);
        }
    }
    for (size_t i = 0; i < g_syBirds.size();) {
        SyBird& b = g_syBirds[i]; bool remove = !SyOwns(b.owner, b.weapon);
        if (!remove) {
            float dt = (std::max)(0.0f, (std::min)(now, b.until) - b.last);
            float speed = SfProp(b.weapon.priv, TmVariant(b.weapon.priv) == 2 ? 1232 : 1176,
                TmVariant(b.weapon.priv) == 2 ? 1300 : 900);
            TraceResult tr = {}; Trace(b.at, b.at + b.direction * (speed * dt), b.owner.edict, 0, tr);
            b.at = Vec(tr.vecEndPos); b.last = now;
            PhMove(b.effect, b.at - V3{0, 0, 52}); SyModelFrame(b.effect, b.until - SfProp(b.weapon.priv, 1288, 4));
            if (tr.flFraction < 1 || tr.fStartSolid || tr.fAllSolid) {
                if (!tr.fStartSolid && !tr.fAllSolid) {
                    b.at = b.at - b.direction * 2;
                    SyFieldSpawn(b, Vec(tr.vecPlaneNormal));
                }
                remove = true;
            } else if (now >= b.until) remove = true;
        }
        if (remove) { FvKillFx(b.effect); g_syBirds.erase(g_syBirds.begin() + i); } else ++i;
    }
    for (size_t i = 0; i < g_syFields.size();) {
        SyField& f = g_syFields[i];
        if (!SyOwns(f.owner, f.weapon) || now >= f.until) {
            SyKillField(f); g_syFields.erase(g_syFields.begin() + i); continue;
        }
        // Native field idle: 61 frames, 30fps, looping, authored scale 1.
        SyModelFrame(f.effect, f.start, 0, true);
        if (SyFieldTrigger(f)) { SyKillField(f); g_syFields.erase(g_syFields.begin() + i); continue; }
        float level = SyLevel(f.owner, f.weapon);
        // From the last attack, not to a time set then: holding fire speeds it up at once (#291: up to 2 s late of its 7).
        if (now >= f.lastPulse + SyInterval(f.weapon.priv, level, true)) {
            f.lastPulse = now;
            SyPulse(f.owner, f.weapon, f.at, SyRadius(f.weapon.priv, level, true), 66);
        }
        ++i;
    }
    for (size_t i = 0; i < g_syPushes.size();) {
        SyPush& p = g_syPushes[i];
        if (!FvValid(p.target) || !Alive(p.target.edict) || SfBoss(p.target.edict) || now >= p.until) {
            g_syPushes.erase(g_syPushes.begin() + i); continue;
        }
        unsigned char* v = Vars(p.target.edict);
        F<float>(v, EV_VELOCITY) = p.velocity.x; F<float>(v, EV_VELOCITY + 4) = p.velocity.y;
        ++i;
    }
}
static void SyPrecache(PrecacheFn model, PrecacheFn sound) {
    if (!g_syPostFrame) return;
    model("models/ef_jumpspirit_summon.mdl"); model("models/ef_jumpspirit_jump.mdl");
    model("models/ef_jumpspirit_field.mdl");
    model("sprites/ef_jumpspirit_hit.spr");
    for (const char* s : {"weapons/jumpspirit_jump1.wav", "weapons/jumpspirit_jump2.wav", "weapons/jumpspirit_bird_shoot.wav"}) sound(s);
    for (auto& s : g_sy) s = SyPlayer();
    for (auto& r : g_syLifts) r = SyRecipient();
    g_syMonsterLifts.clear(); g_syPushes.clear(); g_syBirds.clear(); g_syFields.clear();
}
static void FixSylphid(DWORD delta) {
    if (g_syPostFrame) return;
    int installed = 0;
    for (DWORD address : {0x1185abd8UL, 0x1185afe4UL}) {
        void** vt = (void**)(address + delta);
        if (!Readable(vt, 0x2a4) || vt[0x1bc/4] != (void*)(0x10d11e40 + delta) ||
            vt[0x29c/4] != (void*)(0x10d112f0 + delta) || vt[0x2a0/4] != (void*)(0x10d11cc0 + delta)) continue;
        DWORD old; if (!VirtualProtect(vt + 0x1bc/4, 0xe4, PAGE_READWRITE, &old)) continue;
        g_syPrimary = (WeaponFn)vt[0x29c/4]; g_syPostFrame = (WeaponFn)vt[0x1bc/4];
        vt[0x29c/4] = (void*)SyPrimary; vt[0x1bc/4] = (void*)SyPostFrame;
        VirtualProtect(vt + 0x1bc/4, 0xe4, old, &old); ++installed;
    }
    Log("Sylphid revision 5: original field model with native idle/hit sequences on %d tables", installed);
}
