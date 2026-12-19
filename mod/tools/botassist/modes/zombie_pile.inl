// botassist: the zombies' human ladder in the PvP zombie modes, the game side (the moves themselves: human_ladder.inl).
// Included by botassist.cpp at this point (one translation unit: it uses the shared helpers defined before it).
//
// A human who stays on a ledge the zombies don't get to (the recordings of zm_abyss3 and ze_bloodcastle have zombies
// standing under one for minutes) is watched: with PILE_CROWD zombie bots under him for PILE_WAIT s, and nobody at his
// height, a place for the ladder is looked for: the floor next to his ledge, 50 to 200 below it, with room all the way up
// and for a second column beside it. Zombie bots nearby take the roles in the order of PilePiece::crew: BASE, then (high
// ledges) UPPER and LIFT, the rest go up one at a time. Whoever gets up is the game AI's again, like everyone once the
// human is dead, gone or within reach. A ladder that gets nobody higher for PILE_GIVE_UP s is dropped, its place left
// alone for a minute.
#include "../human_ladder.inl"
static const int PILE_CROWD = 2, PILE_MAX = 2, PILE_CREW = 8;
static const float PILE_WAIT = 5.0f, PILE_WAIT_PATH = 12.0f, PILE_UNDER = 260.0f, PILE_CALL = 600.0f, PILE_GIVE_UP = 30.0f;
static const float PILE_MIN = 56.0f, PILE_TURN = 12.0f, PILE_STILL = 80.0f;

struct PileWatch
{
    V3 at{};
    float since = -1, tryAt = 0, seen = 0;
};
struct PileMember
{
    HlClimb climb;
    float jumpAt = -100, best = -1e9f, bestAt = 0;
};
struct Pile
{
    HlSite site;
    void* human;
    V3 humanAt;
    float startAt, gainAt, best;
    std::vector<void*> crew;
    std::map<void*, PileMember> members;
    void* active = nullptr;
    int ups = 0;
};
static std::vector<Pile> g_piles;
static std::map<void*, PileWatch> g_pileWatch;
static std::map<void*, float> g_pileDone; // got up, or let go: not taken again until
static std::vector<std::pair<V3, float>> g_pileBad;
static int g_pileLevel = -1;
static float g_pileNext = 0;

static bool PileMode()
{
    // (not Zombie Union and Zombie Touchdown, whose zombies have a goal of their own, nor Hide-Out's range and boss)
    static const int not_[] = { 11, 13, 41, 46, 47, 48, 55 };
    int m = GameMode();
    for (int x : not_)
        if (m == x)
            return false;
    return ZombieSkillsMode(m);
}

static V3 PileFeet(void* e)
{
    V3 o = Origin(e);
    o.z -= (F<int>(Vars(e), EV_FLAGS) & FL_DUCKING) ? 18.0f : 36.0f;
    return o;
}
static bool PileGrounded(void* e) { return (F<int>(Vars(e), EV_FLAGS) & FL_ONGROUND) != 0; }
static bool PileBot(void* e, unsigned char* q)
{
    unsigned char* v = Vars(e);
    return (F<int>(v, EV_FLAGS) & FL_FAKECLIENT) && Alive(e) && q[ZS_ZOMBIE] && !HeldStill(e) &&
           F<int>(v, NAV_EV_MOVETYPE) != NAV_MOVETYPE_FLY && !BotStopped(e);
}

// straight down from `from` (the middle of a crouched body) with nobody counted: the floor under it
static bool PileDrop(void* bot, V3 from, float depth, float& floorZ)
{
    TraceResult tr;
    HullLine(from, from - V3{ 0, 0, depth }, 1, bot, tr);
    if (tr.fStartSolid || tr.fAllSolid || tr.flFraction >= 1.0f)
        return false;
    floorZ = tr.vecEndPos[2] - 18.0f;
    return true;
}
static bool PileFree(void* bot, V3 from, V3 to)
{
    TraceResult tr;
    HullLine(from, to, 1, bot, tr);
    return !tr.fStartSolid && !tr.fAllSolid && tr.flFraction >= 0.99f;
}

// a place for the ladder at the human's ledge, the lowest climb first
static bool PileSite(void* bot, V3 ledge, HlSite& out)
{
    float bestH = 1e9f;
    for (int a = 0; a < 16; a++)
        for (float r : { 36.0f, 52.0f, 72.0f, 96.0f, 128.0f })
        {
            V3 dir = YawDir(a * 22.5f);
            V3 top = ledge + dir * r + V3{ 0, 0, 22.0f };
            float z;
            // over the edge, with nothing between him and the place at the ledge's height
            if (!PileFree(bot, ledge + V3{ 0, 0, 22.0f }, top) || !PileDrop(bot, top, HL_TWO + 60.0f, z))
                break;
            float h = ledge.z - z;
            if (h < PILE_MIN)
                continue; // still on the ledge
            if (h > HL_TWO)
                break;
            // up against the wall, if the whole column stays free there
            V3 c0{ top.x, top.y, z };
            TraceResult tr;
            HullLine(c0 + V3{ 0, 0, 20 }, c0 + V3{ 0, 0, 20 } - dir * 60.0f, 1, bot, tr);
            float in = 60.0f * tr.flFraction - 1.0f;
            float z2;
            if (in > 1.0f && PileDrop(bot, V3{ c0.x, c0.y, ledge.z + 22.0f } - dir * in, HL_TWO + 60.0f, z2) && fabsf(z2 - z) < 4.0f)
                c0 = V3{ c0.x - dir.x * in, c0.y - dir.y * in, z2 };
            V3 side{ -dir.y, dir.x, 0 };
            for (V3 d : { dir, side, side * -1.0f })
            {
                V3 c1 = c0 + d * HL_BESIDE;
                float zb;
                if (!PileDrop(bot, V3{ c1.x, c1.y, ledge.z + 22.0f }, HL_TWO + 60.0f, zb) || fabsf(zb - c0.z) > 8.0f)
                    continue;
                c1.z = zb;
                if (InHurtZone(c0 + V3{ 0, 0, 36 }, 0.0f) || InHurtZone(c1 + V3{ 0, 0, 36 }, 0.0f))
                    continue;
                if (h < bestH)
                {
                    bestH = h;
                    out.c0 = c0;
                    out.c1 = c1;
                    out.ledge = ledge;
                    out.two = h > HL_ONE;
                }
                break;
            }
            break; // the first drop on this side is the one under the ledge
        }
    return bestH < 1e8f;
}

static bool PileTaken(void* e)
{
    for (const Pile& p : g_piles)
        if (std::find(p.crew.begin(), p.crew.end(), e) != p.crew.end())
            return true;
    return false;
}
static bool PileAvailable(void* e, float now)
{
    auto d = g_pileDone.find(e);
    return !PileTaken(e) && (d == g_pileDone.end() || now >= d->second);
}

static void PileLook(float now)
{
    const std::vector<ZfPlayer>& all = ZfPlayers();
    for (const ZfPlayer& h : all)
    {
        if (h.zombie || (int)g_piles.size() >= PILE_MAX)
            continue;
        bool has = false;
        for (const Pile& p : g_piles)
            has |= p.human == h.e || Len(p.humanAt - PileFeet(h.e)) < 200.0f;
        PileWatch& w = g_pileWatch[h.e];
        V3 feet = PileFeet(h.e);
        if (has || !PileGrounded(h.e) || Len(feet - w.at) > PILE_STILL || now - w.seen > 3.0f || now < w.seen)
        {
            w.at = feet;
            w.since = -1;
            w.seen = now;
            continue;
        }
        w.seen = now;
        int under = 0;
        bool reached = false;
        void* nearest = nullptr;
        float nearD = 1e9f;
        std::vector<std::pair<float, void*>> crew;
        for (const ZfPlayer& z : all)
        {
            if (!z.zombie)
                continue;
            V3 zf = PileFeet(z.e);
            float flat = Len2D(zf - feet), up = feet.z - zf.z;
            reached |= fabsf(up) < 40.0f && flat < 150.0f;
            if (!PileBot(z.e, z.q) || !PileAvailable(z.e, now) || up < PILE_MIN - 6.0f || up > HL_TWO + 20.0f)
                continue;
            under += flat < PILE_UNDER;
            if (flat < PILE_CALL)
                crew.push_back({ flat, z.e });
            if (flat < nearD)
            {
                nearD = flat;
                nearest = z.e;
            }
        }
        if (reached || under < PILE_CROWD)
        {
            w.since = -1;
            continue;
        }
        if (w.since < 0 || now < w.since)
            w.since = now;
        if (now - w.since < PILE_WAIT || (now < w.tryAt && w.tryAt - now < 30.0f))
            continue;
        w.tryAt = now + 4.0f;
        // a way up in the mesh: the zombies get longer to take it
        if (now - w.since < PILE_WAIT_PATH)
        {
            std::vector<V3> way;
            if (FindPath(Origin(nearest), Origin(h.e), way) && way.size() > 1 && fabsf(way.back().z - feet.z) < 60.0f)
                continue;
        }
        Pile p;
        static int reports = 0;
        if (!PileSite(nearest, feet, p.site))
        {
            w.tryAt = now + 15.0f;
            if (reports++ < 40)
                Log("human ladder: no place for one under '%s' at (%.0f %.0f %.0f), %d zombies below", String(F<int>(Vars(h.e), EV_NETNAME)),
                    feet.x, feet.y, feet.z, under);
            continue;
        }
        bool bad = false;
        for (auto& b : g_pileBad)
            bad |= now < b.second && Len(b.first - p.site.c0) < 100.0f;
        size_t need = p.site.two ? 4 : 2;
        std::vector<V3> way;
        if (bad || crew.size() < need || (Len2D(Origin(nearest) - p.site.c1) > 100.0f &&
                                          !FindPath(Origin(nearest), p.site.c1 + V3{ 0, 0, 36 }, way)))
        {
            w.tryAt = now + 6.0f;
            continue;
        }
        std::sort(crew.begin(), crew.end());
        for (auto& c : crew)
            if (p.crew.size() < (size_t)PILE_CREW)
                p.crew.push_back(c.second);
        p.human = h.e;
        p.humanAt = feet;
        p.startAt = p.gainAt = now;
        p.best = -1e9f;
        if (reports++ < 40)
            Log("human ladder: %d zombies build one at (%.0f %.0f %.0f), %s, for '%s' %.0f u up", (int)p.crew.size(), p.site.c0.x,
                p.site.c0.y, p.site.c0.z, p.site.two ? "two high" : "one high", String(F<int>(Vars(h.e), EV_NETNAME)),
                feet.z - p.site.c0.z);
        g_piles.push_back(p);
        w.since = -1;
    }
}

// the ladders themselves: who is still in, whether it goes on
static void PileKeep(float now)
{
    for (size_t i = 0; i < g_piles.size();)
    {
        Pile& p = g_piles[i];
        const char* over = nullptr;
        unsigned char* hq = (unsigned char*)PrivateOf(p.human);
        if (!hq || !Readable(hq, 0x2200) || !Alive(p.human) || hq[ZS_ZOMBIE])
            over = "the human is down";
        else if (Len(PileFeet(p.human) - p.humanAt) > 130.0f && PileGrounded(p.human))
            over = "the human left";
        for (size_t k = 0; k < p.crew.size();)
        {
            void* e = p.crew[k];
            unsigned char* q = (unsigned char*)PrivateOf(e);
            if (!q || !Readable(q, 0x2200) || !PileBot(e, q) || Len2D(Origin(e) - p.site.c0) > PILE_CALL * 1.5f)
            {
                if (p.active == e)
                    p.active = nullptr;
                p.members.erase(e);
                p.crew.erase(p.crew.begin() + k);
            }
            else
                k++;
        }
        size_t need = p.site.two ? 4 : 2;
        // more of them come while it stands
        if (!over && p.crew.size() < (size_t)PILE_CREW)
            for (const ZfPlayer& z : ZfPlayers())
                if (z.zombie && p.crew.size() < (size_t)PILE_CREW && PileBot(z.e, z.q) && PileAvailable(z.e, now) &&
                    Len2D(z.at - p.site.c0) < PILE_CALL && fabsf(PileFeet(z.e).z - p.site.c0.z) < 40.0f)
                    p.crew.push_back(z.e);
        if (!over && p.crew.size() < need)
            over = "not enough zombies left";
        if (!over && now - p.gainAt > PILE_GIVE_UP)
        {
            over = "nobody gets any higher";
            g_pileBad.push_back({ p.site.c0, now + 60.0f });
        }
        if (over)
        {
            static int reports = 0;
            if (reports++ < 60)
                Log("human ladder: the one at (%.0f %.0f %.0f) ends after %.0f s, %d got up: %s", p.site.c0.x, p.site.c0.y, p.site.c0.z,
                    now - p.startAt, p.ups, over);
            g_piles.erase(g_piles.begin() + i);
            continue;
        }
        i++;
    }
}

static bool ZombiePileStep(void* bot, BotState& st, unsigned char* v, float* aim, float& fwd, float& side, unsigned short& buttons)
{
    if (!PileMode() || !g_TraceHull || !g_nav.ok)
    {
        g_piles.clear();
        return false;
    }
    float now = Now();
    if (g_pileLevel != g_nav.level || now < g_pileNext - 5.0f)
    {
        g_pileLevel = g_nav.level;
        g_pileNext = now;
        g_piles.clear();
        g_pileWatch.clear();
        g_pileDone.clear();
        g_pileBad.clear();
    }
    if (now >= g_pileNext)
    {
        g_pileNext = now + 0.5f;
        PileKeep(now);
        PileLook(now);
    }
    Pile* p = nullptr;
    int at = -1;
    for (Pile& x : g_piles)
        for (int k = 0; k < (int)x.crew.size(); k++)
            if (x.crew[k] == bot)
            {
                p = &x;
                at = k;
            }
    if (!p || !Alive(bot) || (st.ordered && st.order != ORDER_INDEPENDENT))
        return false;
    const HlSite& s = p->site;
    V3 pos = Origin(bot), feet = PileFeet(bot);
    auto body = [&](void* e) {
        auto m = p->members.find(e);
        return HlBody{ PileFeet(e), (F<int>(Vars(e), EV_FLAGS) & FL_DUCKING) != 0, PileGrounded(e),
                       m == p->members.end() ? 100.0f : now - m->second.jumpAt };
    };
    PileMember& me = p->members[bot];
    HlBody mine = body(bot);
    // everybody near the columns counts, people's zombies too: they can use it
    std::vector<HlBody> others;
    for (const ZfPlayer& z : ZfPlayers())
        if (z.e != bot && Len2D(z.at - s.c0) < 200.0f)
            others.push_back(body(z.e));
    int carriers = s.two ? 3 : 1;
    HlBody base = body(p->crew[0]), upper = base, lift = base;
    if (s.two)
    {
        upper = body(p->crew[1]);
        lift = body(p->crew[2]);
    }
    bool baseOk = HlInPlace(base, s.c0, s.c0.z), upperOk = !s.two || HlInPlace(upper, s.c0, s.c0.z + HL_STANDING),
         liftOk = !s.two || HlInPlace(lift, s.c1, s.c1.z);

    // up on the ledge: the game's AI takes it from there
    if (at >= carriers && mine.grounded && feet.z > s.ledge.z - 10.0f && HlUnder(mine, others) < 0)
    {
        static int reports = 0;
        p->ups++;
        p->gainAt = now;
        if (reports++ < 60)
            Log("human ladder: zombie bot '%s' is up (%d so far, %.0f s)", String(F<int>(v, EV_NETNAME)), p->ups, now - p->startAt);
        g_pileDone[bot] = now + 8.0f;
        if (p->active == bot)
            p->active = nullptr;
        p->crew.erase(p->crew.begin() + at); // (p->members keeps its entry: `me` stays good)
        return false;
    }
    if (at >= carriers && baseOk && upperOk && liftOk)
    {
        if (std::find(p->crew.begin() + carriers, p->crew.end(), p->active) == p->crew.end())
        {
            p->active = p->crew[carriers];
            p->members[p->active].bestAt = now;
            p->members[p->active].best = -1e9f;
        }
        if (p->active == bot)
        {
            if (mine.grounded && feet.z > me.best + 10.0f)
            {
                me.best = feet.z;
                me.bestAt = now;
            }
            if (now - me.bestAt > PILE_TURN && feet.z < s.c0.z + 20.0f) // it doesn't manage: the next one
            {
                p->crew.erase(p->crew.begin() + at);
                p->crew.push_back(bot);
                at = (int)p->crew.size() - 1;
                p->active = nullptr;
            }
        }
    }
    if (mine.grounded && feet.z > p->best + 10.0f)
    {
        p->best = feet.z;
        p->gainAt = now;
    }

    bool high = feet.z > s.c0.z + 20.0f && Len2D(feet - s.c0) < 80.0f;
    HlMove m{ feet, 0.0f, false, false };
    if (at == 0)
        m = HlCarry(mine, s.c0, others);
    else if (s.two && at == 1 && upperOk)
        m = HlCarry(mine, s.c0, others);
    else if (s.two && at == 2 && upperOk)
        m = HlCarry(mine, s.c1, others);
    else if ((s.two && at == 1 && baseOk) || (at >= carriers && (high || (p->active == bot && baseOk && upperOk && liftOk))))
    {
        bool isUpper = s.two && at == 1;
        m = HlGoUp(mine, me.climb, s, others, isUpper || !s.two ? &base : &lift, isUpper || !s.two ? nullptr : &upper, isUpper, now);
    }
    else
    {
        // waiting: in a half circle on the side away from the wall, out of the way of the one going up
        V3 out = HlDir(s.ledge, s.c0);
        float a = YawOf(out) + (at % 2 ? 1.0f : -1.0f) * (25.0f + 22.0f * (at / 2));
        m.to = s.c0 + YawDir(a) * (110.0f + 12.0f * (at % 3));
        m.to.z = s.c0.z;
        m.speed = 250.0f;
        if (Len2D(m.to - feet) < 50.0f || !BodyClear(bot, pos, V3{ m.to.x, m.to.y, pos.z }))
            m.speed = Len2D(s.c0 - feet) < 260.0f ? 0.0f : 250.0f;
    }
    if (m.jump)
        me.jumpAt = now;

    // from further away: along the mesh, with everything that goes with it (NavTraverse)
    float dist = Len2D(m.to - feet);
    bool far_ = mine.grounded && !high && dist > 120.0f;
    V3 to = m.to;
    if (far_)
    {
        V3 wp;
        if (NextWaypoint(bot, st, pos, V3{ m.to.x, m.to.y, s.c0.z + 36.0f }, 48.0f, wp))
            to = wp;
    }
    else
    {
        st.navLastCall = -100; // (no ladder, gap or ledge jumps of the path's own on top of these moves)
        st.duckUntil = 0;
        st.jumpAt = -100;
        st.path.clear();
    }
    // it looks up at the human, and claws at him once he's near enough
    V3 look = Center(p->human) - Eye(bot);
    float yaw = far_ ? YawOf(to - pos) : YawOf(look);
    aim[0] = far_ ? 0.0f : (std::max)(-80.0f, (std::min)(80.0f, PitchOf(look)));
    aim[1] = AngleDiff(yaw, 0.0f);
    float speed = m.speed;
    if (!far_ && mine.grounded && !m.jump)
        speed = dist < 2.0f ? 0.0f : (std::min)(speed, (std::max)(40.0f, dist * 6.0f));
    float rel = (YawOf(to - pos) - yaw) / RAD;
    fwd = cosf(rel) * speed;
    side = -sinf(rel) * speed;
    unsigned short keep = far_ ? (unsigned short)(buttons & (IN_JUMP | IN_DUCK)) : 0;
    buttons = keep;
    if (m.jump)
        buttons |= IN_JUMP;
    if (m.duck)
        buttons |= IN_DUCK;
    if (!far_ && Len(look) < 90.0f)
        buttons |= IN_ATTACK;
    float* va = (float*)(v + EV_VANGLE); // fixangle: v_angle is where the bot looks
    float* ang = (float*)(v + EV_ANGLES);
    va[0] = aim[0];
    va[1] = aim[1];
    va[2] = 0;
    ang[0] = aim[0] / -3.0f;
    ang[1] = aim[1];
    ang[2] = 0;
    st.driven = true;
    st.pvpControl = true; // (HoldFire keeps off the trigger)
    return true;
}
