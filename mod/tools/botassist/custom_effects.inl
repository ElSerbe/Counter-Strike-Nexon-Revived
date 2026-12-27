// ---------------------------------------------------------------- custom effects (mods)
// The rest of what a mod's weapon does around its shots (custom_shots.inl, custom_powers.inl):
//   - "aura": while it's in hand, everyone near is hit every "rate" seconds; its "model" lies on the ground around the player;
//   - "wait": the shot leaves that long after the button, when the animation gets there;
//   - "ground" and "delay": the shot is a model that lies on the ground and goes off after a moment, still seen until its "fuse";
//   - "start" and "endAnimation": a button that is held: what is seen before the first shot and after the last; "after": the
//     animations that follow one shot;
//   - "again": for some seconds after a shot, the next special one costs less;
//   - "slow": "icon": over the head of whoever can't move well;
//   - "gauges": bars, an arc or two strokes by the crosshair, with what's left of the ammunition, of a power or until a script's
//     next extra shot. Only on the PC hosting the match, which knows them.
// Written for Nexon's last weapons (mods/nexon_weapons): the times and sizes there are those of its models and videos.
// Untested in game (2026-12-23).

// ---- models that go with somebody
struct CfFollow
{
    void *edict, *priv, *who, *whoPriv;
    const void* key; // what it's for: one of each
    float until;
    int level;
    int where; // 0 on the ground, 1 at the body, 2 over the head
};
static std::vector<CfFollow> g_cfFollows;

static V3 CfGround(V3 at, void* skip)
{
    TraceResult tr;
    Trace(at, at - V3{ 0, 0, 4096 }, skip, 1, tr);
    return tr.flFraction < 1.0f ? Vec(tr.vecEndPos) : at;
}

static V3 CfPlace(const CfFollow& f)
{
    V3 o = Origin(f.who);
    return f.where == 2 ? Eye(f.who) + V3{ 0, 0, 26 } : f.where == 1 ? o : CfGround(o, f.who) + V3{ 0, 0, 1 };
}

// seen until `seconds` from now; one that is there already lasts longer. turned: it looks where they do
static void CfShow(void* who, const void* key, const std::string& model, float seconds, int where, float scale, bool turned)
{
    if (model.empty() || !PrivateOf(who))
        return;
    float now = Now();
    for (auto& f : g_cfFollows)
        if (f.who == who && f.key == key && f.level == g_nav.level && *(int*)f.edict == 0 && PrivateOf(f.edict) == f.priv)
        {
            f.until = now + seconds;
            return;
        }
    if (g_cfFollows.size() >= 96)
        return;
    CfFollow f = { nullptr, nullptr, who, PrivateOf(who), key, now + seconds, g_nav.level, where };
    V3 at = CfPlace(f);
    bool sprite = model.size() > 4 && !_stricmp(model.c_str() + model.size() - 4, ".spr");
    f.edict = sprite ? CsSpriteTarget(at, CwIntern(model)) : SgSpawnTarget(at, CwIntern(model));
    if (!f.edict)
        return;
    f.priv = PrivateOf(f.edict);
    unsigned char* v = Vars(f.edict);
    F<int>(v, EV_SOLID_OFS) = SG_SOLID_NOT;
    F<int>(v, SG_EV_MOVETYPE) = SG_MOVETYPE_NOCLIP;
    F<int>(v, SF_EV_SEQUENCE) = 0;
    F<float>(v, SF_EV_FRAME) = 0;
    F<float>(v, SF_EV_ANIMTIME) = now;
    F<float>(v, SF_EV_FRAMERATE) = sprite ? 0.0f : 1.0f;
    F<float>(v, SF_EV_SCALE) = scale;
    if (sprite)
    {
        F<int>(v, SF_EV_RENDERMODE) = 5; // additive
        F<float>(v, SF_EV_RENDERAMT) = 255;
    }
    if (turned)
        ((float*)(v + EV_ANGLES))[1] = ((float*)(Vars(who) + EV_VANGLE))[1];
    g_cfFollows.push_back(f);
}

static void CfFollowFrame(float now)
{
    for (size_t k = 0; k < g_cfFollows.size();)
    {
        CfFollow& f = g_cfFollows[k];
        bool there = f.level == g_nav.level && *(int*)f.edict == 0 && PrivateOf(f.edict) == f.priv;
        if (!there || now >= f.until || f.until > now + 120 || *(int*)f.who || PrivateOf(f.who) != f.whoPriv || !Alive(f.who))
        {
            if (there)
                SgKill(f.edict);
            g_cfFollows.erase(g_cfFollows.begin() + k);
            continue;
        }
        V3 at = CfPlace(f);
        float o[3] = { at.x, at.y, at.z };
        ((SgSetOriginFn)(SG_UTIL_SETORIGIN + g_mpDelta))(Vars(f.edict), o);
        k++;
    }
}

// ---- models that stay where a shot went off
struct CfPlaced
{
    void *edict, *priv;
    float until;
    int level;
};
static std::vector<CfPlaced> g_cfPlaced;

static void CfPlaceAt(V3 at, const std::string& model, float seconds, float scale, float yaw)
{
    if (model.empty() || g_cfPlaced.size() >= 48)
        return;
    V3 floor_ = CfGround(at + V3{ 0, 0, 4 }, nullptr); // (a model made to stand on it)
    if (at.z - floor_.z < 96)
        at = floor_ + V3{ 0, 0, 1 };
    void* e = SgSpawnTarget(at, CwIntern(model));
    if (!e)
        return;
    unsigned char* v = Vars(e);
    F<int>(v, EV_SOLID_OFS) = SG_SOLID_NOT;
    F<int>(v, SG_EV_MOVETYPE) = SG_MOVETYPE_NOCLIP;
    F<int>(v, SF_EV_SEQUENCE) = 0;
    F<float>(v, SF_EV_FRAME) = 0;
    F<float>(v, SF_EV_ANIMTIME) = Now();
    F<float>(v, SF_EV_FRAMERATE) = 1.0f;
    F<float>(v, SF_EV_SCALE) = scale;
    ((float*)(v + EV_ANGLES))[1] = yaw;
    g_cfPlaced.push_back({ e, PrivateOf(e), Now() + seconds, g_nav.level });
}

static void CfPlacedFrame(float now)
{
    for (size_t k = 0; k < g_cfPlaced.size();)
    {
        CfPlaced& p = g_cfPlaced[k];
        bool there = p.level == g_nav.level && *(int*)p.edict == 0 && PrivateOf(p.edict) == p.priv;
        if (there && now < p.until && p.until < now + 60)
        {
            k++;
            continue;
        }
        if (there)
            SgKill(p.edict);
        g_cfPlaced.erase(g_cfPlaced.begin() + k);
    }
}

static void CfIcon(void* e, const CsShot& s)
{
    if (!s.slowIcon.empty() && s.slowSeconds > 0)
        CfShow(e, "icon", s.slowIcon, s.slowSeconds, 2, 0.35f, false);
}

// ---- shots that leave later
struct CfLater
{
    void *who, *priv;
    CsShotPtr shot;
    float at;
    int level;
};
static std::vector<CfLater> g_cfLater;

static void CfFire(void* e, const CsShotPtr& s)
{
    if (s->wait <= 0)
        CsFire(e, s, Eye(e), SfAim(e), false);
    else if (g_cfLater.size() < 64)
        g_cfLater.push_back({ e, PrivateOf(e), s, Now() + s->wait, g_nav.level });
}

static void CfLaterFrame(float now)
{
    for (size_t k = 0; k < g_cfLater.size();)
    {
        CfLater l = g_cfLater[k];
        bool gone = l.level != g_nav.level || l.at > now + 60 || *(int*)l.who || PrivateOf(l.who) != l.priv || !Alive(l.who);
        if (!gone && now < l.at)
        {
            k++;
            continue;
        }
        g_cfLater.erase(g_cfLater.begin() + k);
        if (!gone)
        {
            CsFire(l.who, l.shot, Eye(l.who), SfAim(l.who), false);
            static int told = 0;
            if (IsHuman(l.who) && told++ < 30)
                Log("custom effects: '%s' lets go a shot of %.2f s of wait: radius %.0f, its picture %s (%d, %d frames)", String(F<int>(Vars(l.who), EV_NETNAME)), l.shot->wait,
                    l.shot->radius, l.shot->blast.c_str(), l.shot->blastSprite, l.shot->blastFrames);
        }
    }
}

// ---- the aura of what a player holds
static void CfAura(void* e, const CsShotPtr& s, float& next)
{
    float now = Now();
    CfShow(e, s.get(), s->model, 0.4f, 0, s->scale, false);
    if (now < next && next < now + 60)
        return;
    next = now + s->rate;
    V3 from = Center(e);
    std::vector<void*> near_;
    ForEntitiesNear(from, s->radius, [&](void* o) {
        TraceResult tr;
        if (o != e && PrivateOf(o) && Alive(o) && SfEnemy(o, e) && (Trace(from, Center(o), e, 1, tr) || tr.pHit == o))
            near_.push_back(o);
    });
    CsDealing dealing(s.get());
    bool was = g_cgOwnDamage;
    g_cgOwnDamage = true;
    for (void* o : near_)
        if (*(int*)o == 0 && PrivateOf(o))
        {
            CsTouch(e, o, *s, from);
            CsHurt(e, o, *s);
        }
    g_cgOwnDamage = was;
}

static void CfFrame(float now)
{
    CfFollowFrame(now);
    CfPlacedFrame(now);
    CfLaterFrame(now);
}

// ---- by the crosshair (view_options.inl draws them, with the game's crosshair)
struct CfDrawn
{
    int style = 0;
    int color[3] = {};
    float part = 0;
};
static std::vector<CfDrawn> g_cfGauges; // of this PC's player, now
struct CfLight { char part[64] = {}; bool on = false; };
static CfLight g_cfLight; // the part of the model in hand that a gauge lights

static void CfLit(const CfGauge& x, float part)
{
    if (x.lights.empty() || g_cfLight.on)
        return;
    strncpy_s(g_cfLight.part, x.lights.c_str(), _TRUNCATE);
    g_cfLight.on = part >= x.from - 0.001f;
}

// a model in hand is about to be drawn (view_weapon.inl): its part, lit or not. The "body" of an entity holds which shape of each part
// is seen, one digit a part (mstudiobodyparts_t: name 64, how many, what one of its is worth)
static void CfLightView(unsigned char* e, const unsigned char* h)
{
    static const unsigned char* of = nullptr;
    static int worth = 0, count = 0;
    static char part[64] = {};
    if (!g_cfLight.part[0] || !h)
        return;
    if (h != of || strcmp(part, g_cfLight.part))
    {
        of = h;
        strcpy_s(part, g_cfLight.part);
        worth = count = 0;
        const unsigned char* p = h + *(const int*)(h + 0xd0);
        for (int i = 0; i < *(const int*)(h + 0xcc) && i < 32; i++, p += 76)
            if (!_stricmp((const char*)p, part))
                count = *(const int*)(p + 64), worth = *(const int*)(p + 68);
    }
    int& body = *(int*)(e + 0x344); // curstate.body
    if (count > 1 && worth > 0 && body >= 0)
        body += ((g_cfLight.on ? 1 : 0) - body / worth % count) * worth;
}

static void CfReadGauges(const Jv* list, std::vector<CfGauge>& out)
{
    static const char* const of[] = { "rounds", "special", "time", "left", "right", "bullets", "power", "next" };
    static const char* const styles[] = { "bar", "bar2", "arc", "strokeLeft", "strokeRight" };
    if (!list || list->t != Jv::ARR)
        return;
    for (auto& j : list->a)
    {
        CfGauge g;
        g.of = g.style = -1;
        for (int k = 0; k < 8; k++)
            if (!_stricmp(j.str("of").c_str(), of[k]))
                g.of = k;
        for (int k = 0; k < 5; k++)
            if (!_stricmp(j.str("style", "bar").c_str(), styles[k]))
                g.style = k;
        if (const Jv* c = j.get("color"))
            for (size_t k = 0; c->t == Jv::ARR && k < 3 && k < c->a.size(); k++)
                g.color[k] = (std::max)(0, (std::min)(255, (int)c->a[k].n));
        g.lights = j.str("lights");
        g.from = CsNum(j, "from", 1, 0, 1);
        if (g.of >= 0 && g.style >= 0 && out.size() < 6)
            out.push_back(g);
        else
            Log("custom guns: a gauge of \"%s\" as \"%s\" isn't known: left out", j.str("of").c_str(), j.str("style").c_str());
    }
}

static void CfOwnGauges(void* you)
{
    g_cfGauges.clear();
    g_cfLight = CfLight();
    int i = you && Alive(you) ? CwIndex(you) : 0, d = i ? g_cgPlayers[i].def : -1;
    if (i && g_cw[i].weapon && g_cw[i].def >= 0 && g_cw[i].def < (int)g_cwDefs.size() && !g_cwDefs[g_cw[i].def].gauges.empty())
    {
        const CwDef& k = g_cwDefs[g_cw[i].def]; // a knife's: its power and its special's
        for (auto& x : k.gauges)
        {
            CfDrawn o;
            o.style = x.style;
            memcpy(o.color, x.color, sizeof(o.color));
            if (x.of == 6 && k.powerHits > 0)
                o.part = (float)g_cw[i].power / (std::max)(1, k.powerHits * k.powerStages);
            else if (x.of <= 1 && k.special && k.special->maxRounds > 0)
                o.part = (float)(g_cw[i].rounds < 0 ? k.special->rounds : g_cw[i].rounds) / k.special->maxRounds;
            else
                continue;
            CfLit(x, o.part);
            g_cfGauges.push_back(o);
        }
        return;
    }
    if (d < 0 || d >= (int)g_cgDefs.size() || g_cgDefs[d].gauges.empty())
        return;
    const CgDef& g = g_cgDefs[d];
    CgPlayer& s = g_cgPlayers[i];
    unsigned char* w = (unsigned char*)s.weapon;
    if (!w || !Readable(w + WPN_CLIP, 4))
        return;
    CgTag* tag = CgPool(g) ? CgTagOf(CgEdict(w)) : nullptr;
    float now = Now();
    for (auto& x : g.gauges)
    {
        CfDrawn o;
        o.style = x.style;
        memcpy(o.color, x.color, sizeof(o.color));
        const CsShot* pool = x.of == 1 && CgTwoPools(g) ? g.shot[2].get() : CgPool(g);
        if (x.of <= 1 && tag && pool)
            o.part = (float)CgRounds(g, *tag, x.of ? 2 : 1) / (std::max)(1, pool->maxRounds);
        else if (x.of == 2)
        {
            if (now >= s.again || s.again > now + 60)
                continue; // (only while it lasts)
            o.part = (s.again - now) / (std::max)(0.1f, s.againFor);
        }
        else if (x.of == 7)
            o.part = CpGrenadePart(i);
        else if (x.of == 5)
            o.part = (float)*(int*)(w + WPN_CLIP) / (std::max)(1, CgMagazineSize(g, w));
        else
            for (auto& r : g.rules)
                if (r.on == CG_SHOOT && r.button == x.of - 3 && r.every > 1)
                {
                    auto n = s.count.find(&r);
                    o.part = n == s.count.end() ? 0.0f : (float)(n->second % r.every) / (r.every - 1);
                    break;
                }
        CfLit(x, o.part);
        g_cfGauges.push_back(o);
    }
}

static void CfGauges(int w, int h, void (*fill)(int, int, int, int, int, int, int, int))
{
    float k = h / 768.0f;
    auto box = [&](float x, float y, float bw, float bh, const int* c, int a) {
        fill(w / 2 + (int)(x * k), h / 2 + (int)(y * k), (std::max)(1, (int)(bw * k + 0.5f)), (std::max)(1, (int)(bh * k + 0.5f)), c[0], c[1], c[2], a);
    };
    static const int dark[3] = { 0, 0, 0 };
    for (auto& g : g_cfGauges)
    {
        float part = (std::max)(0.0f, (std::min)(1.0f, g.part));
        if (g.style < 2)
        {
            float y = g.style ? 24.0f : 14.0f, tall = g.style ? 4.0f : 6.0f;
            box(-92, y - 1, 184, tall + 2, dark, 110);
            if (part > 0)
                box(-91, y, 182 * part, tall, g.color, 230);
        }
        else if (g.style == 2) // from the bottom up, on the left
            for (int n = 0; n < 40; n++)
            {
                float a = (-35 + 70 * (n + 0.5f) / 40) / RAD;
                box(-190 * cosf(a), -190 * sinf(a) - 3, 9, 7, n + 0.5f < 40 * part ? g.color : dark, n + 0.5f < 40 * part ? 220 : 90);
            }
        else
            for (int n = 0; n < 16; n++) // over the crosshair, like a roof
            {
                float x = 18 + 3.0f * (15 - n), y = -74 + 3.0f * (15 - n);
                bool on = n + 0.5f < 16 * part;
                box(g.style == 3 ? -x - 5 : x, y, 5, 5, on ? g.color : dark, on ? 230 : 100);
            }
    }
}
