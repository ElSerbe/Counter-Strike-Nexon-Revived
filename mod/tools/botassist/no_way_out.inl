// ---------------------------------------------------------------- No Way Out (zs_nowayout1-3): Adamant, Adamant-Z and the silos
// Nexon's last Zombie Scenario maps, from after this client. Their first boss fights are of bosses it has (Cronobotics, zbs93,
// zbs74, Agent J), but Adamant's (zbs94) and Adamant-Z's (zbs94z) came with an update of mp.dll nobody has. What there is of them:
// their models with every animation and its sounds, the effects, a table of attacks (maps/ZBS_SK: type, how often, damage, reach)
// and, in the maps, the scripts their fight starts: mm_adamant_hp_30 (map 2); mm_adamz_1end, mm_adamz_2end, mm_adamant_hp_80 and
// _hp_20 (map 3: it falls twice and rises, and the last life tells the end). So this fight is OURS, made to go with all that; how
// each attack aims, how wide it is and how long its loops last is a guess.
// The game's own boss of its first maps (CZombiBossImprov) walks, chooses the attack (its ratio, cooldown, distance, health) and
// stands still for its aniTime; an attack type it doesn't know does nothing there. What it does is here, on the animation's time.
// The look comes through custom_enemies.inl, as an enemy of ours.
// trigger_hold_area (map 3, the missile silos), a class this mp.dll hasn't: somebody inside for `time` seconds fires its target.
static const DWORD MP_BOSS_IMPROV_VT = 0x117cb00c, MP_MONSTER_SEQUENCE = 0x11360920, MP_FIRE_TARGETS = 0x11502d20, MP_MASTER_ON = 0x11517240,
                   MP_CLIENT_PRINT = 0x115136d0;
static const int NW_MAXHEALTH = 0x1dc, NW_SKILL = 0x1328, NW_STOP = 0x1322, NW_ROW = 0x12ec;
enum { NW_SPAWN = 600, NW_GUN, NW_SPIN, NW_DASH, NW_BLADE, NW_PILE, NW_QUICKPILE, NW_BEAM, NW_DROP };
static const float NW_METER = 39.37f;
struct NwStep { const char* label; float seconds; };
struct NwPlan { int type; float reach; NwStep steps[3]; }; // reach: from how far it's chosen, meters (0: the table's)
static const NwPlan g_nwPlans[] = {
    { NW_SPAWN, 0, { { "idle", 3.0f } } },
    { NW_GUN, 0, { { "gun", 6.0f } } }, // (2 s, three times)
    { NW_SPIN, 0, { { "gunspin_start", 1.0f }, { "gunspin_loop", 2.8f }, { "gunspin_end", 1.97f } } },
    { NW_DASH, 0, { { "quick_start", 1.13f }, { "quick_loop", 0.9f }, { "quick_end", 2.43f } } },
    { NW_BLADE, 0, { { "blade1_start", 1.7f }, { "blade23", 2.77f } } },
    { NW_PILE, 12, { { "pilebunker_start", 2.63f }, { "pilebunker_atk", 0.53f }, { "pilebunker_end", 3.1f } } },
    { NW_QUICKPILE, 20, { { "quickpile_start", 1.4f }, { "quickpile_loop", 0.6f }, { "quickpile_end", 2.0f } } },
    { NW_BEAM, 0, { { "beam_start", 2.07f }, { "beam_loop", 3.0f }, { "beam_end", 2.93f } } },
    { NW_DROP, 0, { { "beamdrop_start", 1.57f }, { "beamdrop_loop", 5.0f }, { "beamdrop_end", 2.9f } } },
};

struct NwBoss
{
    void* edict; void* priv; int def;
    bool z = false, ready = false;
    const NwPlan* plan = nullptr;
    unsigned char* row = nullptr;
    float since = 0, last = 0, turn = 0, hitAt[33] = {};
    int step = -1, lives = 0;
    V3 way = { 0, 0, 0 };
    float koAt = 0; // (0: on its feet)
    bool rose = false, told[3] = {};
};
static std::vector<NwBoss> g_nwBosses;
struct NwDrop { void* boss; void* priv; V3 at; float when, damage; bool z; };
static std::vector<NwDrop> g_nwDrops;
struct NwHold { V3 lo, hi; std::string master, target, label; float seconds, held; bool done; };
static std::vector<NwHold> g_nwHolds;
static int g_nwLevel = -1, g_nwBeamSprite[2] = {}, g_nwFireSprite[2] = {};

// ---- as enemies of ours (custom_enemies.inl)
static void NwDefine()
{
    static const char kOurs[] = R"({"enemies":[
{"id":"zbs94","name":"Adamant","base":"zbs93","model":"models/boss/zbs94/zbs94_boss.mdl","hull":[200,320],
 "animations":{"idle":["idle"],"walk":["walk"],"run":["walk"],"attack":["blade1_end"],"die":["death"],"flinch":["idle"]}},
{"id":"zbs94z","name":"Adamant-Z","base":"zbs93","model":"models/boss/zbs94/zbs94_boss_z.mdl","hull":[200,320],
 "animations":{"idle":["idle"],"walk":["walk"],"run":["walk"],"attack":["blade1_end"],"die":["death"],"flinch":["idle"]}}]})";
    Jv root;
    const char* p = kOurs;
    if (!JvParse(p, kOurs + sizeof(kOurs) - 1, root, 0))
        return;
    g_ceReadingOurs = true;
    CeRead(root, "No Way Out");
    g_ceReadingOurs = false;
}

static std::string NwFile(const char* name, bool z, const char* ext)
{
    return std::string("models/boss/zbs94/ef_zbs94") + (z ? "z_" : "_") + name + ext;
}

static void NwPrecache(const CeDef& d, PrecacheFn model, PrecacheFn sound)
{
    bool z = d.id == "zbs94z";
    for (const char* n : { "Beamdrop1", "Beamdrop_hit", "Exblade_trail", "Exdash_range", "pilebunker_atk", "pilebunker_start" })
        if (GameFileExists(NwFile(n, z, ".mdl").c_str()))
            model(CwIntern(NwFile(n, z, ".mdl")));
    std::string beam = std::string("sprites/zbs94/ef_zbs94") + (z ? "z_beam.spr" : "_beam.spr"), fire = std::string("sprites/zbs94/ef_zbs94") + (z ? "z_Exdash_fire.spr" : "_Exdash_fire.spr");
    g_nwBeamSprite[z] = GameFileExists(beam.c_str()) ? (int)model(CwIntern(beam)) : 0;
    g_nwFireSprite[z] = GameFileExists(fire.c_str()) ? (int)model(CwIntern(fire)) : 0;
    for (const char* s : { "beam_exp1", "beam_exp2", "beam_exp3", "beam_exp4", "beamdrop_shoot", "dash_exp", "pilebunker_exp", "ko", "rise" })
        if (GameFileExists((std::string("sound/zombi/zbs94z/") + s + ".wav").c_str()))
            sound(CwIntern(std::string("zombi/zbs94z/") + s + ".wav"));
}

static void NwBorn(void* edict, void* priv, int def)
{
    g_nwBosses.erase(std::remove_if(g_nwBosses.begin(), g_nwBosses.end(), [&](const NwBoss& b) { return b.edict == edict; }), g_nwBosses.end());
    NwBoss b;
    b.edict = edict;
    b.priv = priv;
    b.def = def;
    b.z = g_ceDefs[def].id == "zbs94z";
    b.last = Now();
    g_nwBosses.push_back(b);
}

// ---- what the map and the game do for it
static void NwFireTargets(const char* name, void* who)
{
    typedef void(__cdecl * FireFn)(const char*, void*, void*, int, float);
    void* p = who ? PrivateOf(who) : nullptr;
    __try
    {
        ((FireFn)(MP_FIRE_TARGETS + g_mpDelta))(name, p, p, 3 /* USE_TOGGLE */, 0);
        Log("no way out: '%s' starts", name);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        Log("no way out: exception 0x%08lX starting '%s'", GetExceptionCode(), name);
    }
}

static bool NwMasterOn(const std::string& name)
{
    if (name.empty())
        return true;
    const char* base = *(const char**)((DWORD)*g_pGlobals + GV_STRINGBASE);
    __try
    {
        return ((int(__cdecl*)(int, void*))(MP_MASTER_ON + g_mpDelta))((int)(CwIntern(name) - base), nullptr) != 0;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

static void NwPrint(void* player, const char* text, const char* one)
{
    typedef void(__cdecl * PrintFn)(void*, int, const char*, const char*, const char*, const char*, const char*, int, int, int, int);
    __try
    {
        ((PrintFn)(MP_CLIENT_PRINT + g_mpDelta))(Vars(player), 4 /* HUD_PRINTCENTER */, text, one, nullptr, nullptr, nullptr, 1, 0, 0, 0);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

static void NwPlay(NwBoss& b, const char* label)
{
    auto it = g_ceDefs[b.def].labels.find(label);
    if (it != g_ceDefs[b.def].labels.end())
        ((void(__fastcall*)(void*, void*, int, char))(MP_MONSTER_SEQUENCE + g_mpDelta))(b.priv, nullptr, it->second, 1);
}

static unsigned char* NwImprov(NwBoss& b)
{
    unsigned char* m = (unsigned char*)b.priv;
    unsigned char* imp = Readable(m + MONSTER_IMPROV, 4) ? *(unsigned char**)(m + MONSTER_IMPROV) : nullptr;
    return imp && Readable(imp, 0x1e48) && *(DWORD*)imp == MP_BOSS_IMPROV_VT + g_mpDelta && *(void**)(imp + 0x1c) == m ? imp : nullptr;
}

// ---- the players
template <class Fn> static void NwPlayers(NwBoss& b, Fn fn)
{
    int most = (std::min)(32, *(int*)((DWORD)*g_pGlobals + GV_MAXCLIENTS));
    for (int i = 1; i <= most; i++)
    {
        void* e = SfPlayerAt(i);
        if (e && !*(int*)e && PrivateOf(e) && (F<int>(Vars(e), EV_FLAGS) & FL_CLIENT) && !(F<int>(Vars(e), EV_FLAGS) & FL_NOTARGET) && SfEnemy(e, b.edict))
            fn(e, i);
    }
}

static bool NwSees(NwBoss& b, V3 from, void* e)
{
    TraceResult tr;
    return Trace(from, Center(e), b.edict, 0, tr) || tr.pHit == e;
}

static void NwHurt(NwBoss& b, void* e, V3 from, float damage, float push, float up)
{
    CwTakeDamage(PrivateOf(e), Vars(b.edict), damage);
    if (push > 0 && SfLive(e))
        SfKnock(e, from, push, up);
}

static V3 NwChest(NwBoss& b, float up = 200)
{
    V3 o = Origin(b.edict);
    return { o.x, o.y, o.z + up };
}

// the one it goes for: the game's choice while it's there, or the nearest it sees
static void* NwTarget(NwBoss& b, unsigned char* imp)
{
    void* target = nullptr;
    void* priv = *(void**)(imp + IMPROV_TARGET);
    float best = 1e9f;
    NwPlayers(b, [&](void* e, int) {
        float far_ = PrivateOf(e) == priv ? 0 : Len(Center(e) - NwChest(b)) + (NwSees(b, NwChest(b), e) ? 0 : 5000);
        if (far_ < best)
        {
            best = far_;
            target = e;
        }
    });
    return target;
}

static float NwYaw(V3 d) { return atan2f(d.y, d.x) * 57.29578f; }
static float NwTurnTo(NwBoss& b, V3 at, float most) // most: degrees this frame
{
    float& yaw = *(float*)(Vars(b.edict) + EV_ANGLES + 4);
    float off = remainderf(NwYaw(at - Origin(b.edict)) - yaw, 360.0f);
    yaw = remainderf(yaw + (std::max)(-most, (std::min)(most, off)), 360.0f);
    return fabsf(off);
}
static V3 NwFront(NwBoss& b, float turned = 0)
{
    float a = (*(float*)(Vars(b.edict) + EV_ANGLES + 4) + turned) / 57.29578f;
    return { cosf(a), sinf(a), 0 };
}

// a blow in front of it (cone: the cosine of half of it) or all around (-1)
static void NwBlow(NwBoss& b, float reach, float cone, float damage, float push, float up)
{
    V3 o = Origin(b.edict), front = NwFront(b);
    NwPlayers(b, [&](void* e, int) {
        V3 d = Origin(e) - o;
        float far_ = Len2D(d);
        if (far_ > reach || fabsf(Center(e).z - o.z - 40) > 170 || (far_ > 110 && (d.x * front.x + d.y * front.y) / far_ < cone) || !NwSees(b, NwChest(b, 120), e))
            return;
        NwHurt(b, e, o, damage, push, up);
    });
}

static void NwEffect(NwBoss& b, const char* name, V3 at, float life, float scale, int frames, bool loop = false)
{
    std::string file = NwFile(name, b.z, ".mdl");
    if (!GameFileExists(file.c_str()))
        return;
    FvIdentity fx = PhFx(at, CwIntern(file), life, scale, frames, loop);
    if (FvValid(fx))
        *(float*)(Vars(fx.edict) + EV_ANGLES + 4) = *(float*)(Vars(b.edict) + EV_ANGLES + 4);
}

static void NwBeam(V3 a, V3 to, int sprite, int width, int life)
{
    if (sprite <= 0 || !g_MessageBegin)
        return;
    g_MessageBegin(0, 23 /* SVC_TEMPENTITY */, nullptr, nullptr);
    g_WriteByte(0); // TE_BEAMPOINTS
    for (float v : { a.x, a.y, a.z, to.x, to.y, to.z })
        g_WriteCoord(v);
    g_WriteShort(sprite);
    for (int v : { 0, 10, life, width, 0, 255, 255, 255, 255, 0 }) // frame, rate, life, width, noise, colour, brightness, speed
        g_WriteByte(v);
    g_MessageEnd();
}

static void NwShot(NwBoss& b, V3 from, V3 dir, float damage) // one of its cannons: a round that bursts where it hits
{
    TraceResult tr;
    V3 end = from + dir * 4000.0f;
    Trace(from, end, b.edict, 0, tr);
    end = from + dir * (4000.0f * tr.flFraction);
    Beam(from, end, 255, 200, 90, 1);
    float p[3] = { end.x, end.y, end.z };
    GunExplosion(p, 8);
    NwPlayers(b, [&](void* e, int) {
        float far_ = Len(Center(e) - end);
        if (far_ < 90 && NwSees(b, end - dir * 8.0f, e))
            NwHurt(b, e, end, damage * (1 - far_ / 180), 120, 60);
    });
}

static V3 NwGun(NwBoss& b, int n) // the four on its shoulders (its model's attachments, measured in "gun")
{
    static const float side[4] = { -72, 30, -28, 76 };
    V3 o = Origin(b.edict), f = NwFront(b);
    return { o.x + f.x * 90 - f.y * side[n & 3], o.y + f.y * 90 + f.x * side[n & 3], o.z + 300 };
}

// ---- an attack, from one frame to the next
static void NwAttack(NwBoss& b, unsigned char* imp, float now, float dt)
{
    float t = now - b.since, was = b.last - b.since, begins = 0, damage = *(float*)(b.row + 0x10);
    int step = 0;
    while (step < 2 && b.plan->steps[step + 1].label && t >= begins + b.plan->steps[step].seconds)
        begins += b.plan->steps[step++].seconds;
    V3 o = Origin(b.edict);
    void* target = NwTarget(b, imp);
    bool enters = step != b.step;
    if (enters)
    {
        b.step = step;
        NwPlay(b, b.plan->steps[step].label);
    }
    float in = t - begins, inWas = was - begins; // of this step
    auto at = [&](float when) { return inWas < when && in >= when; };
    float ends = b.plan->steps[step].seconds;
    unsigned char* v = Vars(b.edict);
    auto rush = [&](float speed) { // (the game leaves its position alone while this timer runs)
        F<float>(imp, 0x75e * 4) = now + 0.25f;
        *(float*)(v + EV_VELOCITY) = b.way.x * speed;
        *(float*)(v + EV_VELOCITY + 4) = b.way.y * speed;
    };
    auto runInto = [&](float speed, float reach, float hurts) {
        bool near_ = target && Len2D(Origin(target) - o) < 170;
        rush(near_ ? 0.0f : speed);
        NwPlayers(b, [&](void* e, int i) {
            if (now - b.hitAt[i] > 1.5f && Len2D(Origin(e) - o) < reach && fabsf(Center(e).z - o.z - 40) < 170)
            {
                b.hitAt[i] = now;
                NwHurt(b, e, o, hurts, 500, 220);
            }
        });
    };
    auto aimWay = [&]() {
        V3 d = target ? Origin(target) - o : NwFront(b);
        d.z = 0;
        float far_ = Len2D(d);
        b.way = far_ > 1 ? d * (1 / far_) : NwFront(b);
    };
    switch (b.plan->type)
    {
    case NW_GUN:
    {
        if (target)
            NwTurnTo(b, Origin(target), 70 * dt);
        float loop = floorf(t / 2) * 2;
        if (loop > 0 && was < loop && loop < 5.9f)
            NwPlay(b, "gun");
        static const float shots[] = { 0.67f, 1.0f, 1.33f, 1.53f, 1.73f, 1.93f }; // when its shoulders kick back
        for (int k = 0; k < 6; k++)
            if (t >= loop + shots[k] && was < loop + shots[k] && target)
            {
                V3 from = NwGun(b, k), d = Center(target) - from;
                d = d * (1 / (std::max)(1.0f, Len(d)));
                NwShot(b, from, CsSpread(d, 2.5f), damage / 3);
            }
        break;
    }
    case NW_SPIN: // it turns with both cannons firing outwards
        if (step == 1 && (b.turn += dt) >= 0.08f)
        {
            b.turn = 0;
            float a = in / 0.93f * 360;
            for (int k = 0; k < 2; k++)
            {
                V3 dir = NwFront(b, a + k * 180), from = NwChest(b, 95) + dir * 130.0f;
                TraceResult tr;
                Trace(from, from + dir * 2500.0f, b.edict, 0, tr);
                Beam(from, from + dir * (2500 * tr.flFraction), 255, 160, 60, 1);
            }
            // (a line that turns is missed between two frames: everyone it passes in that time)
            float swept = 0.08f / 0.93f * 360 / 2 + 3;
            NwPlayers(b, [&](void* e, int i) {
                float off = remainderf(NwYaw(Origin(e) - o) - (*(float*)(v + EV_ANGLES + 4) + a), 180.0f);
                if (fabsf(off) < swept && now - b.hitAt[i] > 0.4f && Len2D(Origin(e) - o) < 2500 && fabsf(Center(e).z - o.z - 40) < 110 && NwSees(b, NwChest(b, 95), e))
                {
                    b.hitAt[i] = now;
                    NwHurt(b, e, o, damage / 2, 150, 0);
                }
            });
        }
        break;
    case NW_DASH:
        if (step == 0)
        {
            if (target)
                NwTurnTo(b, Origin(target), 120 * dt);
            if (at(0.4f) && target)
                NwEffect(b, "Exdash_range", Origin(target) + V3{ 0, 0, -30 }, 1.4f, 1, 31); // where it goes
            if (in >= ends - 0.15f || enters)
                aimWay();
        }
        else if (step == 1)
            runInto(1500, 190, damage);
        else if (enters)
        {
            rush(0);
            SfSound(b.edict, "zombi/zbs94z/dash_exp.wav");
            NwEffect(b, "Exdash_range", o, 1, 1.4f, 31);
            NwBlow(b, 330, -1, damage * 0.6f, 450, 260);
            if (g_nwFireSprite[b.z])
            {
                CsShot fire;
                fire.blastSprite = g_nwFireSprite[b.z];
                fire.blastFrames = b.z ? 20 : 24;
                fire.blastSize = 25;
                float p[3] = { o.x, o.y, o.z + 60 };
                CsBlastSprite(fire, p);
            }
        }
        break;
    case NW_BLADE: // three cuts, when the blade passes in its animations
    {
        if (target && (step == 0 ? in < 1.4f : in < 0.8f))
            NwTurnTo(b, Origin(target), 90 * dt);
        bool cut = step == 0 ? at(1.5f) : at(0.87f) || at(1.43f);
        if (cut)
        {
            NwEffect(b, "Exblade_trail", NwChest(b, 110), 0.7f, 1, 21);
            NwBlow(b, 400, 0.35f, damage * (step == 0 ? 1.0f : 0.6f), 500, 180);
        }
        break;
    }
    case NW_PILE: // the stake into the floor: jump, or be away
    {
        V3 spot = o + NwFront(b) * 130.0f;
        if (step == 0 && target && in < 1.8f)
            NwTurnTo(b, Origin(target), 90 * dt);
        if (step == 0 && at(1.6f))
            NwEffect(b, "pilebunker_start", spot + V3{ 0, 0, 3 }, 1.5f, 1, 21);
        if (step == 1 && at(0.05f))
        {
            SfSound(b.edict, "zombi/zbs94z/pilebunker_exp.wav");
            NwEffect(b, "pilebunker_atk", spot, 0.9f, 2, b.z ? 25 : 21);
            NwPlayers(b, [&](void* e, int) {
                float far_ = Len2D(Origin(e) - spot);
                if (far_ < 480 && (F<int>(Vars(e), EV_FLAGS) & (1 << 9) /* on the ground */) && fabsf(Origin(e).z - o.z) < 120)
                    NwHurt(b, e, spot, damage * (far_ < 200 ? 2.0f : 1.0f), 350, 330);
            });
        }
        break;
    }
    case NW_QUICKPILE:
        if (step == 0)
        {
            if (target)
                NwTurnTo(b, Origin(target), 120 * dt);
            if (in >= ends - 0.15f || enters)
                aimWay();
        }
        else if (step == 1)
            runInto(1300, 0, 0);
        else
        {
            if (enters)
                rush(0);
            if (at(0.45f))
            {
                NwEffect(b, "pilebunker_atk", o + NwFront(b) * 200.0f + V3{ 0, 0, 90 }, 0.8f, 1, b.z ? 25 : 21);
                NwBlow(b, 380, 0.5f, damage, 700, 260);
            }
        }
        break;
    case NW_BEAM: // from its chest, following somebody slowly
        if (target && step < 2)
            NwTurnTo(b, Origin(target), (step == 0 ? 90 : 28) * dt);
        if (step == 1 && (b.turn += dt) >= 0.1f)
        {
            b.turn = 0;
            V3 from = NwChest(b, 190) + NwFront(b) * 90.0f, dir = NwFront(b);
            if (target)
            {
                V3 d = Center(target) - from;
                dir.z = (std::max)(-0.8f, (std::min)(0.5f, d.z / (std::max)(60.0f, Len2D(d))));
            }
            dir = dir * (1 / Len(dir));
            TraceResult tr;
            Trace(from, from + dir * 4000.0f, b.edict, 1 /* through the players */, tr);
            V3 end = from + dir * (4000 * tr.flFraction);
            NwBeam(from, end, g_nwBeamSprite[b.z] ? g_nwBeamSprite[b.z] : *(short*)(MP_BEAM_SPRITE + g_mpDelta), 200, 2);
            if (fmodf(in, 0.4f) < 0.1f)
            {
                static const char* const kBurst[] = { "zombi/zbs94z/beam_exp1.wav", "zombi/zbs94z/beam_exp2.wav", "zombi/zbs94z/beam_exp3.wav", "zombi/zbs94z/beam_exp4.wav" };
                float p[3] = { end.x, end.y, end.z };
                GunExplosion(p, 12);
                SfSound(b.edict, kBurst[rand() % 4]);
            }
            NwPlayers(b, [&](void* e, int i) {
                V3 d = Center(e) - from;
                float along = d.x * dir.x + d.y * dir.y + d.z * dir.z;
                bool inIt = along > 0 && along < Len(end - from) + 40 && Len(d - dir * along) < 48;
                if ((inIt || Len(Center(e) - end) < 100) && now - b.hitAt[i] > 0.45f)
                {
                    b.hitAt[i] = now;
                    NwHurt(b, e, from, damage / 2, 120, 0);
                }
            });
        }
        break;
    case NW_DROP: // beams from above where people are: a mark, and a second later the beam
        if (step == 1 && (b.turn += dt) >= 0.8f)
        {
            b.turn = 0;
            NwPlayers(b, [&](void* e, int) {
                if (g_nwDrops.size() >= 24 || rand() % 100 >= 65)
                    return;
                TraceResult tr;
                V3 c = Center(e);
                Trace(c, c + V3{ 0, 0, -400 }, e, 1, tr);
                V3 spot = c + V3{ 0, 0, -400 * tr.flFraction + 4 };
                NwEffect(b, "Beamdrop1", spot, 1.1f, 0.45f, 13);
                g_nwDrops.push_back({ b.edict, b.priv, spot, now + 1.0f, damage, b.z });
            });
            SfSound(b.edict, "zombi/zbs94z/beamdrop_shoot.wav");
        }
        break;
    }
}

static void NwDropsFrame(float now)
{
    for (size_t i = 0; i < g_nwDrops.size();)
    {
        NwDrop d = g_nwDrops[i];
        bool there = !*(int*)d.boss && PrivateOf(d.boss) == d.priv && Alive(d.boss) && now > d.when - 60;
        if (there && now < d.when)
        {
            i++;
            continue;
        }
        g_nwDrops.erase(g_nwDrops.begin() + i);
        if (!there)
            continue;
        NwBoss b;
        b.edict = d.boss;
        b.priv = d.priv;
        b.z = d.z;
        NwEffect(b, "Beamdrop_hit", d.at, 0.5f, 1, 15);
        NwPlayers(b, [&](void* e, int) {
            float far_ = Len2D(Origin(e) - d.at);
            if (far_ < 125 && fabsf(Center(e).z - d.at.z) < 200)
                NwHurt(b, e, d.at, d.damage * (far_ < 60 ? 1.0f : 0.5f), 200, 200);
        });
    }
}

// ---- a boss
static void NwPrepare(NwBoss& b) // its attacks: how long each lasts (the table says 0) and from how far
{
    b.ready = true;
    unsigned char* row = *(unsigned char**)((char*)b.priv + NW_ROW);
    int** list = Readable(row, 0xf4) ? *(int***)(row + 0xf0) : nullptr;
    unsigned char *from = nullptr, *to = nullptr;
    if (list && Readable(list, 8))
        from = (unsigned char*)list[0], to = (unsigned char*)list[1];
    int n = 0;
    for (; from && from < to && n < 64 && Readable(from, 0x68); from += 0x68)
        for (auto& p : g_nwPlans)
            if (*(short*)from == p.type)
            {
                float all = 0;
                for (auto& s : p.steps)
                    all += s.label ? s.seconds : 0;
                *(float*)(from + 8) = all;
                if (p.reach > 0)
                    *(float*)(from + 0x28) = p.reach * p.reach * NW_METER * NW_METER;
                n++;
            }
    Log("no way out: %s is here, health %.0f, %d attacks%s", g_ceDefs[b.def].name.c_str(), F<float>(Vars(b.edict), EV_HEALTH), n,
        NwImprov(b) ? "" : " (the game gave it another mind: it'll only walk)");
}

static void NwBossFrame(NwBoss& b, float now, float dt)
{
    unsigned char* imp = NwImprov(b);
    unsigned char *v = Vars(b.edict), *m = (unsigned char*)b.priv;
    if (!b.ready)
        NwPrepare(b);
    if (!imp)
        return;
    float most = F<float>(v, NW_MAXHEALTH), left = most > 0 ? F<float>(v, EV_HEALTH) / most * 100 : 100;
    if (b.koAt > 0) // on the floor
    {
        float t = now - b.koAt;
        for (int k : { 0x75e, 0x765, 0x768, 0x771, 0x773 }) // it neither moves, nor aims, nor hits, nor chooses
            F<float>(imp, k * 4) = now + 0.3f;
        F<float>(v, EV_TAKEDAMAGE) = 0;
        if (t > 2.67f && !b.rose)
        {
            b.rose = true;
            NwPlay(b, "rise");
        }
        if (b.rose) // its health comes back while it rises
            F<float>(v, EV_HEALTH) = most * (std::min)(1.0f, 0.02f + (t - 2.67f) / 1.33f);
        if (t > 4.0f)
        {
            b.koAt = 0;
            F<float>(v, EV_HEALTH) = most;
            F<float>(v, EV_TAKEDAMAGE) = 2;
            NwPlay(b, "idle");
        }
        return;
    }
    if (b.z && b.lives < 2 && left <= 1.5f)
    {
        b.koAt = now;
        b.rose = false;
        b.plan = nullptr;
        b.lives++;
        F<float>(v, EV_HEALTH) = most * 0.02f;
        F<float>(v, EV_TAKEDAMAGE) = 0;
        *(float*)(v + EV_VELOCITY) = *(float*)(v + EV_VELOCITY + 4) = 0;
        if (*(void**)(m + NW_SKILL))
            *(short*)(m + NW_STOP) = -1; // the game's own way of cutting an attack
        NwPlay(b, "ko");
        NwFireTargets(b.lives == 1 ? "mm_adamz_1end" : "mm_adamz_2end", b.edict);
        return;
    }
    auto tell = [&](int k, float under, const char* name) {
        if (!b.told[k] && left <= under)
        {
            b.told[k] = true;
            NwFireTargets(name, b.edict);
        }
    };
    if (!b.z)
        tell(0, 30, "mm_adamant_hp_30");
    else if (b.lives >= 2)
    {
        tell(1, 80, "mm_adamant_hp_80");
        tell(2, 20, "mm_adamant_hp_20");
    }
    unsigned char* row = *(unsigned char**)(m + NW_SKILL);
    bool going = row && Readable(row, 0x68) && F<float>(imp, 0x779 * 4) > now + 1000; // chosen and begun (it walks up to them first)
    if (!going)
    {
        b.plan = nullptr;
        b.row = nullptr;
        return;
    }
    if (b.row != row)
    {
        b.row = row;
        b.plan = nullptr;
        for (auto& p : g_nwPlans)
            if (p.type == *(short*)row)
                b.plan = &p;
        b.since = b.last = now;
        b.step = -1;
        b.turn = 0;
        memset(b.hitAt, 0, sizeof(b.hitAt));
    }
    if (b.plan)
        NwAttack(b, imp, now, dt);
}

// ---- the silos (trigger_hold_area)
static void NwReadHolds()
{
    g_nwHolds.clear();
    const char* map = CeMapName();
    if (_strnicmp(map, "zs_", 3)) // (Zombie Scenario's)
        return;
    int len = 0;
    unsigned char* d = g_LoadFile ? g_LoadFile((std::string("maps/") + map + ".bsp").c_str(), &len) : nullptr;
    if (!d)
        return;
    int* lumps = (int*)(d + 4);
    if (len > 124 && *(int*)d == 30 && lumps[0] >= 0 && lumps[1] >= 0 && lumps[0] + lumps[1] <= len && lumps[28] >= 0 && lumps[29] >= 0 && lumps[28] + lumps[29] <= len)
        for (auto& e : ZeEntities((const char*)d + lumps[0], lumps[1]))
        {
            if (e["classname"] != "trigger_hold_area" || e["model"].size() < 2)
                continue;
            int model = atoi(e["model"].c_str() + 1);
            if (model <= 0 || model >= lumps[29] / 64)
                continue;
            const float* box = (const float*)(d + lumps[28] + model * 64);
            NwHold h = { { box[0], box[1], box[2] }, { box[3], box[4], box[5] }, e["master"], e["target"], e["label"], (float)atof(e["time"].c_str()), 0, false };
            h.seconds = (std::max)(1.0f, h.seconds);
            g_nwHolds.push_back(h);
        }
    g_FreeFile(d);
    if (!g_nwHolds.empty())
        Log("no way out: %d areas to hold on %s", (int)g_nwHolds.size(), map);
}

static void NwHoldsFrame(float dt)
{
    static float wait = 0;
    if (g_nwHolds.empty() || (wait += dt) < 0.25f)
        return;
    float passed = wait;
    wait = 0;
    int most = (std::min)(32, *(int*)((DWORD)*g_pGlobals + GV_MAXCLIENTS));
    for (auto& h : g_nwHolds)
    {
        if (h.done || !NwMasterOn(h.master))
            continue;
        std::vector<void*> in;
        for (int i = 1; i <= most; i++)
        {
            void* e = SfPlayerAt(i);
            if (!e || *(int*)e || !PrivateOf(e) || !(F<int>(Vars(e), EV_FLAGS) & FL_CLIENT) || !Alive(e))
                continue;
            V3 lo = Vec((float*)(Vars(e) + EV_ABSMIN)), hi = Vec((float*)(Vars(e) + EV_ABSMAX));
            if (lo.x < h.hi.x && hi.x > h.lo.x && lo.y < h.hi.y && hi.y > h.lo.y && lo.z < h.hi.z && hi.z > h.lo.z)
                in.push_back(e);
        }
        int before = (int)h.held;
        h.held = in.empty() ? (std::max)(0.0f, h.held - passed) : h.held + passed; // (left alone, it goes back)
        if (h.held >= h.seconds)
        {
            h.done = true;
            NwFireTargets(CwIntern(h.target), in[0]);
        }
        else if (!in.empty() && (int)h.held != before)
            for (void* e : in)
                NwPrint(e, CwIntern("#" + h.label), nullptr);
    }
}

// ---- Dominus's arena (zbs93, map 1)
// Its attacks (skills 1, 3 and 4 jump over the roof; 3 and 4 bomb the room, 8 has the tentacles) are written for the room of its own map,
// zs_chaser2: the room's middle and corner are fixed points of mp.dll, and how high it jumps before it comes down are fixed heights of
// that map. No Way Out's room is 3552 lower, elsewhere: it went up, met the top of the world before the height it waited for, and stayed
// there for the rest of the match, and the bombs and tentacles fell where nobody was (#336). So the points move to the map's own room
// (its boss_action points) while it's played, and go back after.
static const DWORD NW_DOM_ARENA = 0x11baff94; // the middle, then the corner: 3 floats each
struct NwDomHeight { DWORD at; float own, here; }; // pointers to its settings
static const NwDomHeight g_nwDomHeights[] = {
    { 0x11e7d4a0, 500, -3052 },  // skill 1: goes for the player from here
    { 0x11e7e000, 3200, -352 },  // skills 3 and 4: out of sight
    { 0x11e7d988, 1500, -2600 }, // coming down: solid again (under this room's roof, which isn't as high)
};
static const float NW_DOM_OWN[6] = { -1536, 2048, 224, -2036, 1548, 224 }, NW_DOM_HERE[6] = { 2080, -896, -3328, 1580, -1396, -3328 };

static void NwDominusArena()
{
    bool here = !_stricmp(CeMapName(), "zs_nowayout1");
    float* arena = (float*)(NW_DOM_ARENA + g_mpDelta);
    const float *from = here ? NW_DOM_OWN : NW_DOM_HERE, *to = here ? NW_DOM_HERE : NW_DOM_OWN;
    if (!Readable(arena, sizeof(NW_DOM_OWN)) || memcmp(arena, from, sizeof(NW_DOM_OWN))) // (there already, or another mp.dll)
        return;
    float* heights[3];
    for (int i = 0; i < 3; i++)
    {
        const NwDomHeight& h = g_nwDomHeights[i];
        heights[i] = *(float**)(h.at + g_mpDelta);
        if (!Readable(heights[i], 4) || *heights[i] != (here ? h.own : h.here))
        {
            Log("no way out: Dominus's height %d isn't the known one, its arena is left alone", i);
            return;
        }
    }
    memcpy(arena, to, sizeof(NW_DOM_OWN));
    for (int i = 0; i < 3; i++)
        *heights[i] = here ? g_nwDomHeights[i].here : g_nwDomHeights[i].own;
    Log("no way out: Dominus fights %s", here ? "in this map's room" : "in its own map's room again");
}

static void NwFrame()
{
    if (!g_pGlobals || !*g_pGlobals)
        return;
    float now = Now();
    static float last = 0;
    if (g_nwLevel != g_nav.level || now < last - 1)
    {
        g_nwLevel = g_nav.level;
        NwDominusArena();
        g_nwBosses.erase(std::remove_if(g_nwBosses.begin(), g_nwBosses.end(), [&](const NwBoss& b) { return *(int*)b.edict || PrivateOf(b.edict) != b.priv; }), g_nwBosses.end());
        g_nwDrops.clear();
        NwReadHolds();
        last = now;
    }
    float dt = (std::min)(0.1f, now - last);
    last = now;
    if (dt <= 0)
        return;
    NwHoldsFrame(dt);
    for (size_t i = 0; i < g_nwBosses.size();)
    {
        NwBoss& b = g_nwBosses[i];
        if (b.def >= (int)g_ceDefs.size() || *(int*)b.edict || PrivateOf(b.edict) != b.priv || !Alive(b.edict))
        {
            g_nwBosses.erase(g_nwBosses.begin() + i);
            continue;
        }
        NwBossFrame(b, now, dt);
        b.last = now;
        i++;
    }
    NwDropsFrame(now);
}

static void SafeNwFrame()
{
    static int faults = 0;
    if (faults > 20)
        return;
    __try
    {
        NwFrame();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        if (faults++ < 5)
            Log("no way out: exception 0x%08lX (ignored)", GetExceptionCode());
    }
}
