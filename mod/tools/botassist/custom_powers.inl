// ---------------------------------------------------------------- custom powers (mods)
// What a shot of mod.json (custom_shots.inl) does besides hitting:
//   - "self": to whoever fires it: a moment in which nothing hurts, a leap, being hardly seen, speed, bullets back, a rage
//     (faster shots and less recoil);
//   - "guard": the shot is a guardian that goes around its owner (or stays where it was called, "stay") and attacks by itself;
//   - "rainSeconds": a bombardment that goes on, stronger with time. Called again it lasts longer and keeps what it had grown;
//   - "recharge": a thrown grenade that comes back with time;
//   - the "special" of a knife (the reload key) and its "power", which grows with each hit.
// Written for Nexon's last weapons (mods/nexon_weapons), whose code never reached this version: what each one does is in the
// game's own texts of them (CSO_Combo_<item>_desc). Any mod can use it: mods/README.md.
// Untested in game (2026-12-23).
struct CpPlayer
{
    void* who = nullptr;
    float safe = 0, hide = 0, rage = 0, rageRate = 1, rageRecoil = 1, rageZoomRate = 0;
    bool hidden = false;
    int mode = 0;
    float amount = 0;
};
static CpPlayer g_cp[65];
static void CfShow(void* who, const void* key, const std::string& model, float seconds, int where, float scale, bool turned); // custom_effects.inl
static void CfFire(void* e, const CsShotPtr& s);

static bool CpUntil(float t)
{
    return t > Now() && t < Now() + 120; // (the clock starts again with each map)
}

static CpPlayer* CpOf(void* e)
{
    int i = e ? CwIndex(e) : 0;
    return i && g_cp[i].who && g_cp[i].who == PrivateOf(e) ? &g_cp[i] : nullptr;
}

// weapon_balance.inl, before each hit: nothing hurts this one now
static bool CpSafe(void* self)
{
    __try
    {
        void* e = CgVictim(self);
        CpPlayer* c = e && (F<int>(Vars(e), EV_FLAGS) & FL_CLIENT) ? CpOf(e) : nullptr;
        return c && CpUntil(c->safe);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

static float CpRageRate(int i)
{
    if (!CpUntil(g_cp[i].rage))
        return 1.0f;
    float fov = g_cp[i].rageZoomRate > 0 && CgPerson(i) ? F<float>(Vars(CgPerson(i)), CG_EV_FOV) : 0;
    return fov > 0 && fov < 89 ? g_cp[i].rageZoomRate : g_cp[i].rageRate;
}

static float CpRageEnd(int i) // over now: the seconds that were left
{
    float left = CpUntil(g_cp[i].rage) ? g_cp[i].rage - Now() : 0;
    g_cp[i].rage = 0;
    return left;
}

static bool CpRaging(int i)
{
    return CpUntil(g_cp[i].rage);
}

static float CpRageRecoil(int i)
{
    return CpUntil(g_cp[i].rage) ? g_cp[i].rageRecoil : 1.0f;
}

static CpPlayer& CpOf(void* e, int i)
{
    CpPlayer& c = g_cp[i];
    if (c.who != PrivateOf(e))
    {
        c = CpPlayer();
        c.who = PrivateOf(e);
    }
    return c;
}

static void CpKeepSafe(void* e, float seconds)
{
    if (int i = CwIndex(e))
    {
        CpPlayer& c = CpOf(e, i);
        c.safe = (std::max)(CpUntil(c.safe) ? c.safe : 0.0f, Now() + seconds);
    }
}

static void CpSelf(void* e, const CsShot& s)
{
    int i = CwIndex(e);
    if (!i)
        return;
    float now = Now();
    CpPlayer& c = CpOf(e, i);
    if (s.safe > 0)
        CpKeepSafe(e, s.safe);
    if (s.freed)
    {
        unsigned char* p = (unsigned char*)PrivateOf(e);
        if (p && Readable(p + 0xc8c, 4))
            F<float>(p, 0xc8c) = 1; // (what a hit takes from the speed)
        SfSlowPlayer(e, 0.05f, 250); // (the timed one: this takes its place, and is over at once)
    }
    if (s.hide > 0)
        c.hide = now + s.hide;
    if (s.rage > 0)
    {
        c.rage = now + s.rage;
        c.rageRate = s.rageRate;
        c.rageZoomRate = s.rageZoomRate;
        c.rageRecoil = s.rageRecoil;
    }
    if (s.selfSpeed > 0)
        SfSlowPlayer(e, s.selfSeconds, s.selfSpeed);
    if (s.dash > 0)
    {
        V3 d = SfAim(e) * s.dash;
        float* vel = (float*)(Vars(e) + EV_VELOCITY);
        vel[0] = d.x, vel[1] = d.y, vel[2] = (std::max)(d.z, 140.0f); // (off the ground, which would stop it)
    }
}

static void CpHeal(void* e, float amount, float percent, float most)
{
    float top = F<float>(Vars(e), WB_EV_MAX_HEALTH), &hp = F<float>(Vars(e), EV_HEALTH);
    if (top < 1)
        top = 100;
    if (percent > 0)
        amount += top * percent / 100, most = top;
    if (amount > 0 && hp > 0 && hp < most)
        hp = (std::min)(most, hp + amount);
}

// the owner's side within `radius` (and the owner)
static void CpHealAllies(void* owner, V3 at, float radius, float amount, float percent, float safe)
{
    std::vector<void*> near_;
    ForEntitiesNear(at, radius, [&](void* e) {
        if ((F<int>(Vars(e), EV_FLAGS) & FL_CLIENT) && PrivateOf(e) && Alive(e) && (e == owner || !SfEnemy(e, owner)))
            near_.push_back(e);
    });
    for (void* e : near_)
        if (!CgIsZombie(e) || e == owner)
        {
            CpHeal(e, amount, percent, (std::max)(100.0f, F<float>(Vars(e), WB_EV_MAX_HEALTH)));
            if (safe > 0)
                CpKeepSafe(e, safe);
        }
}

// ---- guardians
static bool CpGuardFrame(CsObject& o, float now)
{
    CsShotPtr shot = o.shot;
    const CsShot& s = *shot;
    if (now >= o.fuse || (!s.stay && !Alive(o.owner)))
    {
        SgKill(o.edict);
        return false;
    }
    if (!s.stay)
    {
        float a = 6.2832f * o.slot / (std::max)(1, s.count) + (now - o.born) * 1.5f;
        o.pos = s.count == 1 ? Origin(o.owner) : Eye(o.owner) + V3{ cosf(a) * 55, sinf(a) * 55, 14 }; // (one alone: a model made to go around)
        float at[3] = { o.pos.x, o.pos.y, o.pos.z };
        ((SgSetOriginFn)(SG_UTIL_SETORIGIN + g_mpDelta))(Vars(o.edict), at);
    }
    if (now < o.nextHit)
        return true;
    o.nextHit = now + 0.1f;
    void* best = nullptr;
    float least = s.radius;
    V3 eye = o.pos + V3{ 0, 0, s.stay ? 40.0f : 0.0f };
    ForEntitiesNear(o.pos, s.radius, [&](void* e) {
        if (!SfEnemy(e, o.owner) || !Alive(e))
            return;
        float far_ = Len(Center(e) - o.pos);
        TraceResult tr;
        if (far_ < least && (Trace(eye, Center(e), o.owner, 0, tr) || tr.pHit == e))
            least = far_, best = e;
    });
    if (!best)
        return true;
    o.nextHit = now + s.guard + SgRand(0, 0.1f);
    V3 at = Center(best);
    float p[3] = { at.x, at.y, at.z };
    CsDealing dealing(shot.get());
    bool was = g_cgOwnDamage;
    g_cgOwnDamage = true;
    CsTouch(o.owner, best, s, o.pos);
    CsHurt(o.owner, best, s);
    g_cgOwnDamage = was;
    if (s.visible)
        Beam(eye, at, s.color[0], s.color[1], s.color[2], 2);
    CsBlastSprite(s, p);
    CsBoomSound(at, s.explodeSounds);
    return true;
}

// the ones called before by the same shot go: three are three
static void CpGuardAgain(void* owner, const CsShot* s)
{
    for (size_t k = 0; k < g_csObjects.size();)
        if (g_csObjects[k].owner == owner && g_csObjects[k].shot.get() == s)
        {
            if (CsThere(g_csObjects[k]))
                SgKill(g_csObjects[k].edict);
            g_csObjects.erase(g_csObjects.begin() + k);
        }
        else
            k++;
}

// a big thing that goes through everyone, each one hit once
static void CpThrough(CsObject& o, V3 cur, V3 dir)
{
    CsShotPtr shot = o.shot;
    std::vector<void*> now_;
    ForEntitiesNear(cur, shot->radius, [&](void* e) {
        if (SfEnemy(e, o.owner) && Alive(e) && std::find(o.cut.begin(), o.cut.end(), e) == o.cut.end())
            now_.push_back(e);
    });
    CsDealing dealing(shot.get());
    bool was = g_cgOwnDamage;
    g_cgOwnDamage |= o.own;
    for (void* e : now_)
    {
        o.cut.push_back(e);
        CsTouch(o.owner, e, *shot, cur - dir * 80.0f);
        CsHurt(o.owner, e, *shot);
    }
    g_cgOwnDamage = was;
}

// ---- bombardments
struct CpRain
{
    void* owner;
    void* priv;
    CsShotPtr shot;
    float start, until, next;
    int level;
    bool own;
};
static std::vector<CpRain> g_cpRains;

static void CpRainCall(void* owner, const CsShotPtr& s, bool own)
{
    float now = Now();
    for (auto& r : g_cpRains)
        if (r.owner == owner && r.shot == s)
        {
            r.until = now + s->rainSeconds;
            return;
        }
    if (g_cpRains.size() < 32)
        g_cpRains.push_back({ owner, PrivateOf(owner), s, now, now + s->rainWait + s->rainSeconds, now + s->rainWait, g_nav.level, own });
}

static void CpRainFrame(float now)
{
    for (size_t k = 0; k < g_cpRains.size();)
    {
        CpRain& r = g_cpRains[k];
        if (r.level != g_nav.level || now >= r.until || now < r.start - 1 || *(int*)r.owner || PrivateOf(r.owner) != r.priv || !Alive(r.owner))
        {
            g_cpRains.erase(g_cpRains.begin() + k);
            continue;
        }
        CfShow(r.owner, r.shot.get(), r.shot->rainModel, 0.4f, 0, r.shot->rainScale, false);
        if (now >= r.next)
        {
            r.next = now + r.shot->rainEvery;
            float more = (std::min)(3.0f, 1 + r.shot->rainGrow * (now - r.start));
            auto drop = std::make_shared<CsShot>(*r.shot);
            drop->rainSeconds = 0;
            drop->damage *= more;
            if (drop->zombieDamage > 0)
                drop->zombieDamage *= more;
            if (drop->balancedDamage > 0)
                drop->balancedDamage *= more;
            CsFire(r.owner, drop, Eye(r.owner), SfAim(r.owner), r.own);
        }
        k++;
    }
}

static void CpFrame()
{
    float now = Now();
    CpRainFrame(now);
    for (int i = 1; i < 65; i++)
    {
        CpPlayer& c = g_cp[i];
        if (!c.who)
            continue;
        void* e = CgPerson(i);
        if (!e || PrivateOf(e) != c.who)
        {
            c = CpPlayer();
            continue;
        }
        bool hide = CpUntil(c.hide) && Alive(e);
        unsigned char* v = Vars(e);
        if (hide && !c.hidden)
        {
            c.mode = F<int>(v, SF_EV_RENDERMODE);
            c.amount = F<float>(v, SF_EV_RENDERAMT);
            F<int>(v, SF_EV_RENDERMODE) = 2; // translucent
            F<float>(v, SF_EV_RENDERAMT) = 25;
        }
        else if (!hide && c.hidden)
        {
            F<int>(v, SF_EV_RENDERMODE) = c.mode;
            F<float>(v, SF_EV_RENDERAMT) = c.amount;
        }
        c.hidden = hide;
    }
}

// ---- grenades that come back ("gun": "recharge" seconds each, "carry" the most)
// each kill with it brings the next one nearer ("killRecharge" seconds)
static void CpGrenadeKill(int i, int d)
{
    CgPlayer& s = g_cgPlayers[i];
    if (d == s.grenade && s.grenadeAt > 0)
        s.grenadeAt -= g_cgDefs[d].killRecharge;
}

// how near the next grenade is, 0 to 1 (1: as many as can be carried); -1 without one that comes back
static float CpGrenadePart(int i)
{
    const CgPlayer& s = g_cgPlayers[i];
    if (s.grenade < 0 || s.grenade >= (int)g_cgDefs.size() || g_cgDefs[s.grenade].recharge <= 0)
        return -1;
    return s.grenadeAt <= 0 ? 1.0f : (std::max)(0.0f, (std::min)(0.99f, 1 - (s.grenadeAt - Now()) / g_cgDefs[s.grenade].recharge));
}

// With none left the game destroys a grenade as it's put away (CHEGrenade::Holster, 0x11050450), and one that comes back was gone from
// the inventory until then (#326). It stays at 0, as the game's own that come back do: it can't be drawn (CanDeploy asks for one).
static const int CP_VT_HOLSTER = 0x1b0 / 4, CP_VT_DEPLOY = 0x1a0 / 4;
typedef void(__fastcall* CpHolsterFn)(void* weapon, void* edx, int skipLocal);
static std::unordered_map<void**, CpHolsterFn> g_cpHolster; // by the class's vtable

// where its player's count of it is, if it's one that has to stay (null: put away as always)
static int* CpKeptGrenade(void* weapon)
{
    __try
    {
        unsigned char* p = *(unsigned char**)((unsigned char*)weapon + WPN_PLAYER);
        void* e = p && Readable(p, 0x2170) ? CgEdict(p) : nullptr;
        int d = e && Alive(e) && !p[0x2166] ? CgDefOf(CwIndex(e), (unsigned char*)weapon) : -1;
        int kind = d >= 0 && g_cgDefs[d].recharge > 0 ? *(int*)((unsigned char*)weapon + WPN_AMMO_TYPE) : 0;
        int* has = kind > 0 && kind < 0x100 ? (int*)(p + PL_AMMO + kind * 4) : nullptr;
        return has && !*has ? has : nullptr;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return nullptr;
    }
}

static void __fastcall CpHolster(void* weapon, void* edx, int skipLocal)
{
    CpHolsterFn own = g_cpHolster[*(void***)weapon];
    int* has = CpKeptGrenade(weapon);
    if (has)
        *has = 1;
    own(weapon, edx, skipLocal);
    if (has)
        *has = 0;
}

static void CpKeepAtNone(unsigned char* weapon)
{
    void** vt = *(void***)weapon;
    if (g_cpHolster.count(vt) || !WbInMp(vt) || !Readable(vt + CP_VT_HOLSTER, 4) || !WbInMp(vt[CP_VT_HOLSTER]))
        return;
    g_cpHolster[vt] = (CpHolsterFn)vt[CP_VT_HOLSTER];
    DWORD old;
    VirtualProtect(vt + CP_VT_HOLSTER, 4, PAGE_READWRITE, &old);
    vt[CP_VT_HOLSTER] = (void*)CpHolster;
    VirtualProtect(vt + CP_VT_HOLSTER, 4, old, &old);
}

static void CpDrawAgain(unsigned char* weapon)
{
    void** vt = *(void***)weapon;
    if (!WbInMp(vt) || !Readable(vt + CP_VT_DEPLOY, 4) || !WbInMp(vt[CP_VT_DEPLOY]))
        return;
    __try
    {
        ((int(__fastcall*)(void*, void*))vt[CP_VT_DEPLOY])(weapon, nullptr);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

// The HE grenade's pin comes out once and the hand waits on the last picture of it; a model with a "hold" plays it over and over while the
// button is down (the Cluster Bomb goes round the finger, #381)
static void CpHoldFrame(CgPlayer& s, const CgDef& g, unsigned char* w)
{
    if (F<float>(w, WPN_START_THROW) == 0 || F<float>(w, WPN_RELEASE_THROW) > 0)
    {
        s.holdAt = 0;
        s.holding = false;
        return;
    }
    if (s.holding && g.shot[0] && !g.shot[0]->startSounds.empty())
    {
        s.holdWant = CwIntern(g.shot[0]->startSounds[0]);
        s.holdSeconds = g.shot[0]->startTime;
    }
    float now = Now();
    if (s.holdAt > now + 10)
        s.holdAt = 0; // (another map)
    if (s.holdAt <= 0)
        s.holdAt = now + (g.base.seqTime.size() > 1 ? g.base.seqTime[1] : 1.0f); // (its second animation is the pin's, as the HE's)
    if (now < s.holdAt || !g_sendWeaponAnim)
        return;
    for (size_t k = 2; k < g.base.seqName.size() && k < g.base.seqTime.size(); k++)
        if (!_stricmp(g.base.seqName[k].c_str(), "hold"))
        {
            g_sendWeaponAnim(w, nullptr, (int)k, 0);
            s.holding = true;
            s.holdAt = now + (std::max)(0.2f, g.base.seqTime[k]);
            return;
        }
    s.holdAt = now + 5;
}

// The sound of a grenade held with its pin out (the "start" of its shot): again every "seconds", and it stops as it's thrown, put away or
// its owner dies (then nobody asked for it this frame)
static void CpHoldSound(void* e, CgPlayer& s)
{
    const char* want = s.holdWant;
    s.holdWant = nullptr;
    float now = Now();
    if (want == s.holdLoop && (!want || now < s.holdLoopAt && s.holdLoopAt < now + 10))
        return;
    __try
    {
        EmitSoundFn emit = (EmitSoundFn)(MP_EMIT_SOUND + g_mpDelta);
        if (s.holdLoop && s.holdLoop != want)
            emit(e, 6 /* CHAN_STATIC */, s.holdLoop, 0.0f, 0.0f, 1 << 5 /* SND_STOP */, 100);
        if (want)
            emit(e, 6, want, 0.8f, 0.8f, 0, 100);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
    s.holdLoop = want;
    s.holdLoopAt = now + (std::max)(0.3f, s.holdSeconds);
}

static void CpGrenadeFrame(void* e, int i, unsigned char* p)
{
    CgPlayer& s = g_cgPlayers[i];
    CpHoldSound(e, s);
    if (!Alive(e) || p[0x2166]) // (a zombie has none: whoever had thrown it before the infection went on getting them, #318)
    {
        s.grenade = -1;
        return;
    }
    unsigned char* w = ItemHandle(p + PLAYER_ITEMS + 16 * 4);
    int d = -1;
    bool other = false; // another grenade that does damage, in its place
    for (int n = 0; w && n < 16; n++, w = ItemHandle(w + ITEM_NEXT))
    {
        if ((d = CgDefOf(i, w)) >= 0)
            break;
        const char* cls = SfWeaponClass(w);
        other |= *cls && strcmp(cls, "weapon_flashbang") && strcmp(cls, "weapon_smokegrenade");
    }
    if (d < 0 && other) // (changed for another in the set or the buy menu: once that one was thrown, this one came back, #318)
        s.grenade = -1;
    if (d >= 0 && g_cgDefs[d].recharge > 0 && s.grenade != d)
    {
        s.grenade = d, s.grenadeAt = 0;
        CpKeepAtNone(w);
        int kind = *(int*)(w + WPN_AMMO_TYPE), most = (std::min)(g_cgDefs[d].grenadesAtStart, g_cgDefs[d].carry);
        if (kind > 0 && kind < 0x100)
            *(int*)(p + PL_AMMO + kind * 4) = (std::max)(*(int*)(p + PL_AMMO + kind * 4), most);
    }
    if (s.grenade < 0 || s.grenade >= (int)g_cgDefs.size())
        return;
    const CgDef& g = g_cgDefs[s.grenade];
    if (d >= 0 && d != s.grenade)
        return;
    int type = d >= 0 ? *(int*)(w + WPN_AMMO_TYPE) : 0;
    int* has = type > 0 && type < 0x100 ? (int*)(p + PL_AMMO + type * 4) : nullptr;
    if (d >= 0 && (!has || *has >= g.carry))
    {
        s.grenadeAt = 0;
        return;
    }
    float now = Now();
    if (s.grenadeAt <= 0 || s.grenadeAt > now + g.recharge)
        s.grenadeAt = now + g.recharge;
    if (now < s.grenadeAt)
        return;
    if (has)
    {
        if (!(*has)++ && ItemHandle(p + PLAYER_ACTIVE_ITEM) == w) // (chosen with none left, the hand was empty and stayed so)
            CpDrawAgain(w);
    }
    else if (CgHeld(e, g.carrier)) // (one of the game's in its place)
        return;
    else
    {
        GiveItem(PrivateOf(e), g_cgCarriers[g.carrier].cls);
        unsigned char* got = CgHeld(e, g.carrier);
        if (!got)
        {
            s.grenadeAt = now + 2;
            return;
        }
        CgMark(got, g.base.id);
    }
    s.grenadeAt = 0;
    ShPrint(e, (g.base.name + ": ready").c_str());
}

// ---- knives
static void CpKnifeRead(const Jv& w, CwDef& d)
{
    d.special = CsRead(w.get("special"), d.id, 0);
    if (d.special)
        d.special->group = 0; // (as its cuts: the weapon balance leaves it alone)
    CfReadGauges(w.get("gauges"), d.gauges);
    const Jv* j = w.get("power");
    if (!j || j->t != Jv::OBJ)
        return;
    d.powerHits = (int)CsNum(*j, "hits", 4, 1, 100);
    d.powerStages = (int)CsNum(*j, "stages", 2, 1, 10);
    d.powerSeconds = CsNum(*j, "seconds", 4, 0.5f, 60);
    d.powerDamage = CsNum(*j, "damage", 1.25f, 1, 5);
    d.powerAir = CsNum(*j, "air", 0, 0, 1);
}

static void CpKnifePrecache(CwDef& d, PrecacheFn model, PrecacheFn sound, bool check)
{
    for (CwAttack* a : { &d.primary, &d.secondary })
        for (size_t k = 0; k < a->effects.size();)
            if (!check || GameFileExists(a->effects[k].c_str()))
                model(CwIntern(a->effects[k++]));
            else
            {
                Log("custom weapons: '%s': %s isn't in the game's files", d.id.c_str(), a->effects[k].c_str());
                a->effects.erase(a->effects.begin() + k);
            }
    if (!d.special)
        return;
    if (!CsPrecache(d.special.get(), d.id, model, sound, check))
        d.special = nullptr;
    else if (check)
    {
        d.special->anims.clear();
        for (auto& n : d.special->animations)
            d.special->anims.push_back(CwSequence(d, n));
    }
}

static int CpKnifeStage(const CwDef& d, const CwPlayer& s)
{
    return d.powerHits > 0 && s.power > 0 ? (std::min)(d.powerStages, (int)(s.power / d.powerHits + 0.001f)) : 0;
}

// each cut: its light, as wide as its power ("effects": one for each stage), and how wide it reaches
static void CpKnifeEffect(void* e, const CwDef& d, const CwAttack& a)
{
    int i = CwIndex(e);
    if (!i || a.effects.empty())
        return;
    int stage = (std::min)(CpKnifeStage(d, g_cw[i]), (int)a.effects.size() - 1);
    static int turn = 0;
    CfShow(e, (void*)(size_t)(1 + turn++ % 64), a.effects[stage], a.effectSeconds, 1, 1, true);
}

static float CpKnifeAngle(void* e, const CwDef& d, const CwAttack& a)
{
    int i = CwIndex(e);
    return (std::min)(360.0f, a.angle + (i ? CpKnifeStage(d, g_cw[i]) * a.anglePower : 0));
}

static float CpKnifePower(void* e, const CwDef& d)
{
    int i = CwIndex(e);
    return i ? 1 + CpKnifeStage(d, g_cw[i]) * (d.powerDamage - 1) : 1.0f;
}

// a cut of the left button reached somebody: stronger. One at the air counts as "air" of a hit (#364: on the Korean server the
// Viper Fang gets to its first stage with 8 cuts at nothing, and to the second with 7 more)
static void CpKnifeHit(void* e, const CwDef& d, const CwAttack& a, float counts)
{
    int i = CwIndex(e);
    if (!i || d.powerHits <= 0 || counts <= 0 || &a == &d.secondary)
        return;
    CwPlayer& s = g_cw[i];
    int before = CpKnifeStage(d, s);
    s.power = (std::min)(s.power + counts, (float)(d.powerHits * d.powerStages));
    s.powerAt = Now() + d.powerSeconds;
    if (CpKnifeStage(d, s) > before)
        ShPrint(e, (d.name + ": power " + std::to_string(before + 1)).c_str());
}

// the right button's last cut has been given: it lets the power out, whoever it reached. (Only when it reached somebody until
// 2026-12-24: the user saw the bar stay full)
static void CpKnifeSpent(void* e, const CwDef& d, const CwAttack& a)
{
    int i = CwIndex(e);
    if (i && &a == &d.secondary && !g_cw[i].pending)
        g_cw[i].power = 0;
}

// "barrier": below that much health, points of its own ("percent" of the most health) that are hurt before the health is: once a
// life in the zombie modes, again after "every" seconds in the scenarios. One for each player, whatever weapon gives it.
struct CpShield { void* who = nullptr; float life = -1, at = 0, left = 0; };
static CpShield g_cpShields[65];
static void CpNewMatch() // (CgNewMatch)
{
    g_cpRains.clear();
    for (auto& c : g_cp)
        c = CpPlayer();
    for (auto& s : g_cpShields)
        s = CpShield();
}

// what of a hit gets through (weapon_balance.inl)
static float CpShieldDamage(void* self, float damage)
{
    unsigned char* pev = damage > 0 && Readable((unsigned char*)self + 8, 4) ? *(unsigned char**)((unsigned char*)self + 8) : nullptr;
    if (!pev || !(F<int>(pev, EV_FLAGS) & FL_CLIENT))
        return damage;
    void* e = *(void**)(pev + EV_CONTAINING_ENTITY);
    int i = e ? CwIndex(e) : 0;
    if (!i || g_cpShields[i].left <= 0 || g_cpShields[i].who != self || g_cpShields[i].life != g_cgPlayers[i].aliveAt)
        return damage;
    float taken = (std::min)(g_cpShields[i].left, damage);
    g_cpShields[i].left -= taken;
    ShPrint(e, g_cpShields[i].left > 0 ? ("Barrier: " + std::to_string((int)ceilf(g_cpShields[i].left))).c_str() : "Barrier broken");
    return damage - taken;
}

static void CpBarrier(void* e, const CwDef& d, float now)
{
    bool scenario = SfScenarioCombat();
    if (d.barrier <= 0 || !Alive(e) || (!scenario && !ZombieMode(GameMode())))
        return;
    float life = g_cgPlayers[CwIndex(e)].aliveAt, most = F<float>(Vars(e), WB_EV_MAX_HEALTH), hp = F<float>(Vars(e), EV_HEALTH);
    CpShield& s = g_cpShields[CwIndex(e)];
    if (s.who != PrivateOf(e))
        s = CpShield(), s.who = PrivateOf(e);
    if (most < 1)
        most = 100;
    bool ready = s.life != life || s.at > now + 1000 || (scenario && now >= s.at);
    if (!ready || now < life + 2 || hp > most * d.barrierBelow / 100)
        return;
    s.left = most * d.barrier / 100;
    s.life = life;
    s.at = now + d.barrierEvery;
    ShPrint(e, ("Barrier: " + std::to_string((int)s.left)).c_str());
}

// the reload key. True: it was used now
static bool CpKnifeSpecial(void* e, CwPlayer& s, CwDef& d, unsigned char* w, unsigned char* p, float now)
{
    int buttons = F<int>(Vars(e), CW_EV_BUTTON), pressed = buttons & ~s.buttons;
    s.buttons = buttons;
    CpBarrier(e, d, now);
    if (s.power > 0 && (now >= s.powerAt || s.powerAt > now + 120)) // a while without hitting: a stage less
    {
        s.power = (std::max)(0.0f, s.power - d.powerHits);
        s.powerAt = now + d.powerSeconds;
    }
    CsShotPtr shot = d.special;
    if (!shot)
        return false;
    if (shot->rounds)
    {
        if (s.rounds < 0)
            s.rounds = shot->rounds;
        if (s.rounds < shot->maxRounds && shot->roundEvery > 0)
        {
            if (s.roundAt <= 0 || s.roundAt > now + shot->roundEvery)
                s.roundAt = now + shot->roundEvery;
            else if (now >= s.roundAt)
                s.rounds++, s.roundAt = 0;
        }
    }
    // (held, one after another, unless the mod says "automatic": false; that it has no ammunition is said once a press)
    if (!((shot->automatic && !(shot->rounds && s.rounds < shot->cost) ? buttons : pressed) & CG_IN_RELOAD) || now < s.nextAttack || now < s.nextSpecial || (F<float>(Vars(e), EV_MAXSPEED) <= 1.0f && CgRoundWaits()))
        return false;
    if (shot->rounds && s.rounds < shot->cost)
    {
        CgTellRounds(e, *shot, 0);
        return false;
    }
    if (shot->rounds)
    {
        s.rounds -= shot->cost;
        std::string left = (shot->ammoName.empty() ? "Special" : shot->ammoName) + ": " + std::to_string(s.rounds);
        ShPrint(e, left.c_str());
    }
    int anim = shot->anims.empty() ? -1 : shot->anims[0];
    float time = (std::min)(shot->rate, CwSeqTime(d, anim, shot->rate));
    CwSendAnim(w, anim);
    CwPlayerAnim(p);
    CwSound(e, shot->sounds);
    s.nextSpecial = now + shot->rate;
    s.nextAttack = now + time;
    s.idleAt = now + time;
    s.end = -1;
    CpSelf(e, *shot);
    CfFire(e, shot);
    return true;
}
