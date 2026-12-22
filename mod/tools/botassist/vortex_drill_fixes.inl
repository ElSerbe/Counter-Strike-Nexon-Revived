// Vortex Drill (weapon_sgdrillvortex, 656 / item 9384).
// Idle 0x10f581b0 fully charged branch sets animation 7, sound and cooldown,
// but creates no sgdrillvortex_drill (no server entity exists in this mp.dll).
// Preserve the native charge/release/slash and restore the missing projectile.
// Values: SGDRILLVORTEX_prop ctor 0x10f58910; description in local English data.
static ThisFn g_vdIdle;
static std::string g_vdMap;
struct VdShot
{
    FvIdentity owner, weapon, head, tail;
    V3 at, direction, damageFrom;
    float last, until, nextDamage, speed, damage, bombDamage, radius, bombRadius;
    float side, up, bombSide, bombUp, headOffset, tailOffset, damageOffset, bombScale;
    bool stopped = false;
};
static std::vector<VdShot> g_vdShots;

static bool VdWeapon(void* weapon)
{
    unsigned char* w = (unsigned char*)weapon;
    unsigned char* v = w && Readable(w, 12) ? *(unsigned char**)(w + 8) : nullptr;
    return v && Readable(v, 4) && !strcmp(String(*(int*)v), "weapon_sgdrillvortex");
}

static void VdPrecache(PrecacheFn model, PrecacheFn sound)
{
    if (!g_vdIdle)
        return;
    model("models/ef_sgdrillvortex_drill.mdl");
    model("models/ef_sgdrillvortex_drill_fx.mdl");
    model("sprites/ef_sgdrillvortex_explo.spr");
    g_vdMap = String(*(int*)((DWORD)*g_pGlobals + GV_MAPNAME));
}

static FvIdentity VdEffect(V3 at, const char* asset, float life, float scale, V3 direction, bool additive)
{
    size_t before = g_sfFx.size();
    SfFxSpawn(at, asset, nullptr, life);
    if (g_sfFx.size() == before)
        return {};
    SfFx& fx = g_sfFx.back();
    unsigned char* v = Vars(fx.edict);
    F<float>(v, SF_EV_SCALE) = scale;
    // Studio models render pitch with the opposite sign to view angles.
    F<float>(v, EV_ANGLES) = asinf(direction.z) * RAD;
    F<float>(v, EV_ANGLES + 4) = atan2f(direction.y, direction.x) * RAD;
    F<int>(v, SF_EV_RENDERMODE) = additive ? 5 : 0;
    F<float>(v, SF_EV_RENDERAMT) = 255;
    return FvId(fx.edict);
}

static void VdMoveEffect(const FvIdentity& effect, V3 at)
{
    if (!FvValid(effect))
        return;
    typedef void(__cdecl* SetOriginFn)(void*, const V3*);
    ((SetOriginFn)(0x11519ec0 + g_mpDelta))(Vars(effect.edict), &at);
}

static V3 VdClosest(V3 from, V3 to, V3 point)
{
    V3 d = to - from;
    float length2 = d.x*d.x + d.y*d.y + d.z*d.z;
    V3 p = point - from;
    float t = length2 > 0.0001f ? (p.x*d.x + p.y*d.y + p.z*d.z) / length2 : 0;
    return from + d * (std::max)(0.0f, (std::min)(1.0f, t));
}

static void VdPulse(VdShot& shot, bool bomb)
{
    V3 to = bomb ? shot.at : shot.at + shot.direction * shot.damageOffset;
    V3 from = bomb ? to : shot.damageFrom;
    float radius = bomb ? shot.bombRadius : shot.radius;
    V3 middle = (from + to) * 0.5f;
    ForEntitiesNear(middle, radius + Len(to-from)*0.5f, [&](void* enemy) {
        if (!SfDamageTarget(enemy, shot.owner.edict))
            return;
        V3 contact = VdClosest(from, to, Center(enemy));
        if (Len(SfDamagePoint(enemy,contact,shot.owner.edict)-contact) > radius || !FvSight(contact, enemy, shot.owner.edict))
            return;
        FvDeal(enemy, shot.owner.edict, bomb ? shot.bombDamage : shot.damage, false, FvValid(shot.weapon)?shot.weapon.priv:nullptr);
        float side = bomb ? shot.bombSide : shot.side;
        float up = bomb ? shot.bombUp : shot.up;
        if (side > 0 || up > 0)
            SfKnock(enemy, contact - shot.direction, side, up);
    });
    shot.damageFrom = to;
}

static void VdExplode(VdShot& shot)
{
    FvKillFx(shot.head);
    FvKillFx(shot.tail);
    FvIdentity effect = VdEffect(shot.at, "sprites/ef_sgdrillvortex_explo.spr", 1.5f,
                                 shot.bombScale, shot.direction, true);
    if (FvValid(effect))
    {
        SfFx& fx = g_sfFx.back();
        F<float>(Vars(effect.edict), SF_EV_FRAMERATE) = 0;
        fx.start = Now();
        fx.fps = 30;
        fx.frames = 45;
    }
    VdPulse(shot, true);
}

static void VdStep(VdShot& shot, float now)
{
    // Clip to the end of its lifetime so a slow frame cannot extend range.
    float dt = (std::max)(0.0f, (std::min)(now, shot.until) - shot.last);
    shot.last = (std::min)(now, shot.until);
    if (!shot.stopped && dt > 0)
    {
        V3 destination = shot.at + shot.direction * (shot.speed * dt);
        TraceResult tr;
        Trace(shot.at, destination, shot.owner.edict, 1 /* world: pierce enemies */, tr);
        if (tr.fStartSolid || tr.fAllSolid)
            shot.stopped = true;
        else if (tr.flFraction < 1)
        {
            shot.at = Vec(tr.vecEndPos) + Vec(tr.vecPlaneNormal) * 2.0f;
            shot.stopped = true;
        }
        else
            shot.at = destination;
    }
    VdMoveEffect(shot.head, shot.at + shot.direction * shot.headOffset);
    VdMoveEffect(shot.tail, shot.at + shot.direction * shot.tailOffset);
    if (now >= shot.nextDamage && now < shot.until)
    {
        // The missing server think interval cannot be recovered. Use a
        // 0.1 s pulse with native per-hit damage; never burst missed ticks.
        shot.nextDamage = now + 0.1f;
        VdPulse(shot, false);
    }
}

static void VdFrame()
{
    for (size_t k = 0; k < g_vdShots.size();)
    {
        VdShot& shot = g_vdShots[k];
        if (!FvValid(shot.owner))
        {
            FvKillFx(shot.head);
            FvKillFx(shot.tail);
            g_vdShots.erase(g_vdShots.begin()+k);
            continue;
        }
        VdStep(shot, Now());
        if (Now() >= shot.until)
        {
            VdExplode(shot);
            g_vdShots.erase(g_vdShots.begin()+k);
            continue;
        }
        ++k;
    }
}

static void VdLaunch(void* weapon)
{
    if (g_vdMap.empty() || g_vdMap != String(*(int*)((DWORD)*g_pGlobals + GV_MAPNAME)))
        return;
    unsigned char* player = *(unsigned char**)((unsigned char*)weapon + WPN_PLAYER);
    unsigned char* pev = player ? *(unsigned char**)(player+8) : nullptr;
    void* owner = pev ? *(void**)(pev+EV_CONTAINING_ENTITY) : nullptr;
    if (!owner || !Alive(owner))
        return;
    VdShot shot;
    shot.owner = FvId(owner);
    shot.weapon = TmWeaponId(weapon);
    shot.direction = J1Aim(owner); // raw crosshair direction, no lingering punch
    shot.at = Eye(owner);
    shot.last = Now();
    shot.until = shot.last + SfProp(weapon, 2404, 1.2f);
    shot.nextDamage = shot.last;
    shot.speed = SfProp(weapon, 2460, 900);
    shot.damage = J1Mode(weapon, 2964, 3020, 3076, 7, 1200, 3062);
    shot.bombDamage = J1Mode(weapon, 3468, 3524, 3580, 10, 2000, 3062);
    shot.radius = SfProp(weapon, 2740, 2) * SF_METER;
    shot.bombRadius = SfProp(weapon, 2852, 3) * SF_METER;
    shot.side = J1Mode(weapon, 3132, 3244, 3188, 0, 800, 200);
    shot.up = J1Mode(weapon, 3300, 3412, 3356, 0, 200, 120);
    shot.bombSide = J1Mode(weapon, 3636, 3748, 3692, 0, 1200, 500);
    shot.bombUp = J1Mode(weapon, 3804, 3916, 3860, 0, 200, 180);
    shot.headOffset = SfProp(weapon, 2572, -10);
    shot.tailOffset = SfProp(weapon, 2684, -75);
    shot.damageOffset = SfProp(weapon, 2796, -40);
    shot.bombScale = SfProp(weapon, 2908, 1.5f);
    shot.damageFrom = shot.at + shot.direction * shot.damageOffset;
    shot.head = VdEffect(shot.at + shot.direction * shot.headOffset,
        "models/ef_sgdrillvortex_drill.mdl", shot.until-shot.last+0.1f,
        SfProp(weapon, 2516, 2), shot.direction, false);
    shot.tail = VdEffect(shot.at + shot.direction * shot.tailOffset,
        "models/ef_sgdrillvortex_drill_fx.mdl", shot.until-shot.last+0.1f,
        SfProp(weapon, 2628, 2), shot.direction, true);
    g_vdShots.push_back(shot);
}

static bool VdCharged(void* weapon, float now)
{
    unsigned char* w = (unsigned char*)weapon;
    return VdWeapon(weapon) && F<int>(w, 0x230) == 2 && now > F<float>(w, 0x234) &&
           now >= F<float>(w, 0x238);
}

static void __fastcall HookedVdIdle(void* weapon, void* edx)
{
    bool charged = VdCharged(weapon, Now());
    g_vdIdle(weapon, edx);
    __try
    {
        unsigned char* w = (unsigned char*)weapon;
        // Only after native idle commits the full-charge release: state 2
        // resets to 0 and installs its 2.2 s cooldown. Holding RMB, an early
        // slash, deploy, holster and an idle call during cooldown do not fire.
        if (charged && F<int>(w, 0x230) == 0 && F<float>(w, 0x238) > Now())
            VdLaunch(weapon);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        Log("Vortex Drill: exception 0x%08lX on charged release", GetExceptionCode());
    }
}

static void FixVortexDrill(DWORD delta)
{
    if (g_vdIdle)
        return;
    char ini[MAX_PATH];
    snprintf(ini, sizeof(ini), "%sbotassist.ini", g_dir);
    if (!GetPrivateProfileIntA("BotAssist", "SciFiGunFixes", 1, ini))
        return;
    const unsigned char expected[] = {0x55,0x8b,0xec,0x83,0xec,0x24};
    unsigned char* idle = (unsigned char*)(0x10f581b0 + delta);
    if (!Readable(idle, sizeof(expected)) || memcmp(idle, expected, sizeof(expected)) ||
        *(DWORD*)(0x118a0604 + 0x2a8 + delta) != 0x10f581b0 + delta ||
        *(DWORD*)(0x118a018c + 0x2a8 + delta) != 0x10f581b0 + delta)
    {
        Log("Vortex Drill: unexpected binary; charged projectile hook skipped");
        return;
    }
    g_vdIdle = (ThisFn)DetourCdecl(idle, sizeof(expected), (void*)HookedVdIdle);
    Log("Vortex Drill: charged release projectile, repeated damage and timed explosion restored");
}
