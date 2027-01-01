// ---------------------------------------------------------------- the scenario modes: what the bots fetch and pay for
// Zombie Scenario (15) and Disaster Zone (59). The AI players only fought: the supply boxes that fell for them (each box is for
// one player, pev+0x174) lay there with their icon on everybody's screen until their time was over (#438), nobody but people paid
// for the barrier of Double Gate (#439), and the stations with health and armor of some maps (zs_supply) were only for people.
// With nothing close to them and no order, now they go to, the first that applies:
//   - a health station with less than half of their health and the $5000 it costs, one with armor ($1000) with hardly any
//   - a box of their own within ER_BOX
//   - the barrier's machine (zs_wallupmachine, $5000 a level, 28 the most): one bot at a time, with its own gun already bought
//     and money left for ammunition. Who's saving for a better gun goes when it's rich: the machine is where guns are bought, too
static const float ER_BOX = 900.0f, ER_STATION = 1600.0f, ER_MACHINE = 2500.0f;
static const float ER_CLOSE = 320.0f;    // a monster this close: first that
static const float ER_TIME = 18.0f;      // seconds an errand may take
static const float ER_OFF = 40.0f;       // and how long it's forgotten when it didn't work
static const int ER_RICH = 12000;        // with this much it also goes to the barrier's machine while the others fight
static const int ER_COST = 5000, ER_KEEP = 2000, ER_ARMOR = 1000, ER_WALL_MOST = 28;
static const DWORD ER_RULES = 0x121d3ec4; // +0xc: the scenario's own, in it +0x12c9 the barrier's level, +0x12ca whether the map has one

static const int ER_USE = 32; // IN_USE

enum ErKind { ER_NONE, ER_TAKE, ER_HEALTH, ER_VEST, ER_WALL };
struct ErThing
{
    void* e;
    V3 at;
    int kind;
    int owner;
};
struct ErBot
{
    int kind = ER_NONE;
    void* what = nullptr;
    V3 at{};
    float since = 0, look = 0, usedAt = 0;
    int money = 0, level = 0, paid = 0;
    std::map<void*, float> off; // what didn't work, until when
};
static std::vector<ErThing> g_erThings;
static std::map<void*, ErBot> g_erBots;

static int ErWallLevel()
{
    unsigned char* rules = *(unsigned char**)(ER_RULES + g_mpDelta);
    unsigned char* zs = Readable(rules, 0x10) ? *(unsigned char**)(rules + 0xc) : nullptr;
    return Readable(zs + 0x12c9, 2) && zs && zs[0x12ca] ? zs[0x12c9] : ER_WALL_MOST;
}

static void ErLook(float now)
{
    static float next = 0;
    static int level = -1;
    if (level != g_nav.level)
        level = g_nav.level, next = 0, g_erBots.clear();
    if (now < next && next < now + 5.0f)
        return;
    next = now + 0.7f;
    g_erThings.clear();
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        const char* cls = ClassName(e);
        if (!cls || cls[0] != 'z')
            return;
        unsigned char* v = Vars(e);
        if (!strcmp(cls, "zbsitem"))
        {
            // (it floats where the monster fell: the floor under it, unless that's too far down to touch it from there)
            TraceResult tr;
            const V3 at = Origin(e);
            if (!Trace(at, V3{ at.x, at.y, at.z - 90.0f }, e, 1, tr) && !tr.fStartSolid)
                g_erThings.push_back({ e, Vec(tr.vecEndPos) + V3{ 0, 0, 36.0f }, ER_TAKE, F<int>(v, 0x174) });
        }
        else if (!strcmp(cls, "zs_wallupmachine"))
            g_erThings.push_back({ e, Center(e), ER_WALL, 0 });
        else if (!strcmp(cls, "zs_supply"))
        {
            unsigned char* p = (unsigned char*)PrivateOf(e);
            const int kind = Readable(p, 0xe0) ? *(int*)(p + 0xd0) : 0;
            if (kind == 1 || kind == 2)
                g_erThings.push_back({ e, Center(e), kind == 1 ? ER_HEALTH : ER_VEST, 0 });
        }
    });
}

// it took its share from that station already
static bool ErUsed(void* station, int number)
{
    unsigned char* p = (unsigned char*)PrivateOf(station);
    if (!Readable(p, 0xe0) || *(int*)(p + 0xd4) <= 0)
        return false;
    unsigned* bits = *(unsigned**)(p + 0xdc);
    return number > 0 && Readable(bits + ((number - 1) >> 5), 4) && (bits[(number - 1) >> 5] & (1u << ((number - 1) & 31)));
}

static bool ErGoal(void* bot, BotState& st, V3 pos, V3& goal, float& arrive, bool& wantMove)
{
    if (!SsmActive() || !g_nav.ok)
        return false;
    const float now = Now();
    ErLook(now);
    ErBot& b = g_erBots[bot];
    const bool busy = st.threat && Len(Center(st.threat) - pos) < ER_CLOSE;
    unsigned char* v = Vars(bot);
    int* purse = ScMoney(bot);
    const int money = purse ? *purse : 0;
    if (b.kind != ER_NONE)
    {
        if (b.kind == ER_WALL && b.usedAt) // another level while it's there, as long as the money lasts
        {
            const int level = ErWallLevel();
            if (level > b.level)
                b.paid += level - b.level, b.usedAt = now;
            b.level = level;
        }
        bool there = false;
        for (auto& t : g_erThings)
            there |= t.e == b.what && Len(t.at - b.at) < 200.0f;
        const bool done = !there || (b.kind == ER_WALL && (money < (ScSaving(bot) ? ER_RICH : ER_COST + ER_KEEP) || b.level >= ER_WALL_MOST)) ||
                          (b.kind == ER_HEALTH && F<float>(v, EV_HEALTH) >= F<float>(v, 0x1dc) * 0.95f) ||
                          (b.kind == ER_VEST && money <= b.money - ER_ARMOR);
        const bool late = now > b.since + ER_TIME || now < b.since || (b.usedAt && now > b.usedAt + 2.0f);
        const bool paying = b.kind == ER_WALL && b.usedAt && (!st.threat || Len(Center(st.threat) - pos) > 130.0f); // it's there: it pays first
        if (done || late || (busy && !paying))
        {
            static int reports = 0;
            if (b.paid > 0 && reports++ < 30)
                Log("errands: '%s' paid for %d of the barrier's levels: now %d", String(F<int>(v, EV_NETNAME)), b.paid, b.level);
            else if (b.kind != ER_WALL && done && reports++ < 30)
                Log("errands: '%s' %s", String(F<int>(v, EV_NETNAME)),
                    b.kind == ER_TAKE ? "has its supply box" : b.kind == ER_HEALTH ? "took health from a station" : "took armor from a station");
            if (!busy)
                b.off[b.what] = now + (late && !done ? ER_OFF : b.kind == ER_WALL ? 4.0f : 1.0f);
            b.kind = ER_NONE;
            b.look = now + 0.5f;
        }
    }
    if (b.kind == ER_NONE)
    {
        if (busy || (now < b.look && b.look < now + 5.0f))
            return false;
        b.look = now + 0.6f + (rand() % 40) / 100.0f;
        const int number = g_IndexOfEdict(bot);
        const float health = F<float>(v, EV_HEALTH), most = F<float>(v, 0x1dc);
        bool wallTaken = false;
        for (auto& o : g_erBots)
            wallTaken |= o.first != bot && o.second.kind == ER_WALL;
        float best = 1e30f;
        for (auto& t : g_erThings)
        {
            const float far3 = Len(t.at - pos);
            auto off = b.off.find(t.e);
            if (off != b.off.end() && now < off->second && off->second < now + 60.0f)
                continue;
            float cost;
            if (t.kind == ER_HEALTH)
            {
                if (health > most * 0.5f || money < ER_COST || far3 > ER_STATION || ErUsed(t.e, number))
                    continue;
                cost = far3;
            }
            else if (t.kind == ER_VEST)
            {
                if (F<float>(v, 0x1e8) > 20.0f || money < ER_ARMOR + ER_KEEP || far3 > ER_STATION || ErUsed(t.e, number))
                    continue;
                cost = 3000.0f + far3;
            }
            else if (t.kind == ER_TAKE)
            {
                if (t.owner != number || far3 > ER_BOX)
                    continue;
                cost = 2000.0f + far3;
            }
            else
            {
                if (wallTaken || (st.target && money < ER_RICH) || money < (ScSaving(bot) ? ER_RICH : ER_COST + ER_KEEP) || far3 > ER_MACHINE || ErWallLevel() >= ER_WALL_MOST)
                    continue;
                cost = 6000.0f + far3;
            }
            if (cost < best)
            {
                best = cost;
                b.kind = t.kind, b.what = t.e, b.at = t.at;
            }
        }
        if (b.kind == ER_NONE)
            return false;
        b.since = now;
        b.usedAt = 0;
        b.money = money;
        b.level = ErWallLevel();
        b.paid = 0;
    }
    goal = b.at;
    arrive = b.kind == ER_TAKE ? 12.0f : 44.0f;
    wantMove = true;
    return true;
}

// at a machine or a station: it looks at it and presses use
static void ErStep(void* bot, float* aim, float& fwd, float& side, unsigned short& buttons, float now)
{
    if (!SsmActive())
        return;
    auto it = g_erBots.find(bot);
    if (it == g_erBots.end() || it->second.kind == ER_NONE || it->second.kind == ER_TAKE || !Alive(bot))
        return;
    ErBot& b = it->second;
    const V3 to = b.at - Eye(bot);
    if (Len2D(to) > 62.0f || fabsf(to.z) > 70.0f)
        return;
    aim[0] = PitchOf(to);
    aim[1] = YawOf(to);
    fwd = side = 0;
    buttons &= ~(IN_ATTACK | IN_ATTACK2 | IN_JUMP | ER_USE);
    if (!b.usedAt)
        b.usedAt = now;
    if (fmodf(now - b.usedAt, 0.5f) > 0.2f)
        buttons |= ER_USE;
}
