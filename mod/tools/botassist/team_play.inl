// ---------------------------------------------------------------- the teams play the round together (room option "teamPlay")
// User, 2026-12-29, after a night of Original: "the bots are very scattered. Some of them playing alone is fine, but in a bomb game
// they should go to A and B in a group, and attack them in a group; the counter-terrorists defend A and B in a group, take cover, aim
// at the hot spots; when the bomb is planted most of the CTs don't go to it: one defuses while the others cover him, a perimeter. In
// the VIP mode the ones with him clear the way, the others defend the way out. They move incoherently, not like people do".
// His recordings of that night: 45 s into a round a third of the bots had nobody of their own within 500 u. The game's AI decides for
// each bot alone (hunt, camp, a random site), and it looks at the next point of its path instead of at where somebody could be.
// Here, in the modes with rounds (BombRoundsMode) and only while a bot has nobody to shoot (a fight is weapon_tactics.inl's and the
// game's AI's, as it was):
//  - Bomb: the Ts pick a site each round, sometimes with a second group at the other one, a way there that isn't always the shortest,
//    gather before it, and go in together; the carrier behind the first ones. A person with the bomb is followed. Once planted they
//    hold places around it. The CTs share the sites, each at a place that sees one of the ways in (TpMakeSpots), and move to the
//    other site when it's attacked. The bomb planted: all of them gather near it, go in together, one defuses, the rest around him.
//  - Hostages: the Ts hold where the hostages are, the CTs go there in groups (taking them out stays the game's AI's).
//  - VIP (as_ maps): an AI player is the VIP whenever there's one (the game took the first CT of its list: always the person who made
//    the room). Half of the CTs go ahead of him along his way, the others stay with him, and he waits for them. The Ts hold the way
//    out and a place halfway, and go for him once one of them has seen him.
//  - One in eight plays alone, with the game's AI. And whoever has orders of a person's radio follows those.
//  - The view (TpLook): an eye that speeds up and slows down, on the furthest point of the way it can see, with looks to the sides.
// "team play:" lines in botassist.log: each round's plan, and how it went.
static const int TP_IS_VIP = 0xe21; // CBasePlayer::m_bIsVIP
enum TpKind { TP_NONE, TP_BOMB, TP_HOSTAGE, TP_VIP };
enum TpSaying { TP_SAY_ATTACK, TP_SAY_SPLIT, TP_SAY_DEFEND, TP_SAY_HELP, TP_SAY_ROTATE, TP_SAY_PLANTED, TP_SAY_DEFUSE, TP_SAY_COVER, TP_SAY_VIP, TP_SAY_VIP_SEEN, TP_SAY_BOMB_DOWN, TP_SAYINGS };
static void TpSay(int who, int what, const std::string& place); // bot_chat.inl
static std::string BcPlace(V3 at);
static const float TP_NEAR = 420.0f, TP_RALLY = 850.0f, TP_LATE = 60.0f;

struct TpSpot // a place to hold: chest high, and what it watches
{
    V3 at, watch;
    void* who = nullptr;
};
struct TpPlace // a bomb site, a way out, where the hostages are
{
    V3 at;
    std::vector<V3> inside;        // floor of the bomb site
    std::vector<TpSpot> spots[3];  // by the side that holds it
    bool made[3] = {};
    std::string name;
    std::map<void*, float> seen[3]; // the enemies this side met there, and when
    std::vector<std::pair<float, V3>> byDistance; // floors near its middle, only while the map is read
};
struct TpGroup
{
    int place = -1, stage = 0; // 0 on its way, 1 gathering, 2 in
    bool hasVia = false;
    V3 via{}, rally{};
    float firstAt = -1, readyAt = -1, patience = 11, pushAt = -1;
};
struct TpBot
{
    int team = 0, group = 0, place = -1, idx = 0;
    bool lone = false, given = false, viaDone = false, knifeRun = false, front = false;
    float lastAt = -100, foughtAt = -100, keep = 0, hp = 0, hurtAt = -100;
    V3 enemyAt{}, at{};
    // the place it holds
    TpSpot* spot = nullptr;
    int spotGen = -1;
    V3 stand{}, watch{};
    bool hasStand = false, arrived = false, duck = false;
    float holdUntil = 0, sweepAt = 0, sweep = 0, jigAt = 0, jigUntil = 0;
    int jig = 0;
    // stuck
    V3 movedFrom{};
    float movedAt = 0, awayUntil = 0;
    int fails = 0;
    // the eye
    float restYaw = 0, restPitch = 0, restTurn = 10, restUntil = 0, drift = 0, driftAt = 0;
    V3 likely{}; // a place people fight from, in sight (TpLikely)
    bool hasLikely = false;
    float likelyAt = 0, likelyKeep = 0;
    bool heard = false; // (it's where it hears somebody, not one of those places)
    float yaw = 0, pitch = 0, vy = 0, vp = 0, viewAt = -100, aheadAt = 0, glanceAt = 0, glanceUntil = 0, glance = 0;
    V3 ahead{};
    bool hasAhead = false;
    float drawAt = 0, useAt = -1, plantAt = -1, reactAt = 0, handsAt = -1, wish = 0, wishAt = -1, aside = 0, asideUntil = 0; // handsAt: planting or defusing at this moment
    float left = 0, leftAt = 0;
    GdmBot walk;
};
static struct TpState
{
    int level = -1, kind = TP_NONE, spotGen = 0;
    std::vector<TpPlace> places;
    TpPlace bomb;    // around the planted one
    TpPlace ambush;  // VIP: halfway of his way
    V3 spawn[3]{}, vipStart{};
    bool ready = false;
    float tickAt = 0, start = -1;
    int alive[3] = {}, total[3] = {}, rounds = 0;
    TpGroup groups[3][2];
    TpGroup retake;
    void *carrier = nullptr, *defuser = nullptr, *fetcher = nullptr, *vip = nullptr;
    bool loose = false, planted = false;
    V3 looseAt{}, bombAt{};
    float plantedAt = -1, blowAt = 0;
    // the VIP
    std::vector<V3> vipWay;
    float vipPush = 0, vipWayAt = 0, vipLeft = 0, vipMovedAt = 0, vipSeenAt = -100, vipContactAt = -100;
    int vipZone = 0;
    bool vipGo = false;
    V3 vipAt{}, vipSeen{};
    // for the log
    float aloneSum = 0, aloneCount = 0;
    float endedAt = -1; // the round is over (round_end.inl): the next one starts when they're all put back at their places
    int jumps = 0;
    int defenders = 0;
} g_tp;
static std::map<void*, TpBot> g_tpBots;

static bool TpMode() { return g_roomOpts.teamPlay && BombRoundsMode(GameMode()) && !g_omPlaying; }
static bool TpPerson(void* e) { return !(F<int>(Vars(e), EV_FLAGS) & FL_FAKECLIENT); }
static bool TpIsVip(void* e)
{
    unsigned char* p = (unsigned char*)PrivateOf(e);
    return p && Readable(p + TP_IS_VIP, 1) && p[TP_IS_VIP] == 1;
}
static float TpWayLen(V3 from, const std::vector<V3>& way)
{
    float len = 0;
    for (const V3& q : way)
        len += Len(q - from), from = q;
    return len;
}

template <class Fn> static void TpPlayers(Fn fn) // the living of both sides
{
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        if (!(F<int>(Vars(e), EV_FLAGS) & FL_CLIENT) || !Alive(e))
            return;
        int t = TeamOf(e);
        if (t == 1 || t == 2)
            fn(e, t);
    });
}

// a way every 90 u, chest high
static std::vector<V3> TpSamples(V3 from, const std::vector<V3>& way)
{
    std::vector<V3> out;
    float left = 0;
    for (const V3& q : way)
    {
        V3 to = q + V3{ 0, 0, &q == &way.back() ? 0.0f : 40.0f };
        float len = Len(to - from);
        for (; left < len; left += 90.0f)
            out.push_back(from + (to - from) * (left / max(len, 1.0f)));
        left -= len;
        from = to;
    }
    return out;
}

// Places around `at` from which one of the ways in shows: for each, the first point of the way (from the enemy's side) that can be
// seen from there. A wall beside it, the mesh's own hiding places and where recorded people shot from are better.
static void TpMakeSpots(V3 at, float radius, const std::vector<V3>& enemies, std::vector<TpSpot>& out, int want)
{
    out.clear();
    std::vector<std::vector<V3>> ways;
    std::vector<V3> path;
    for (V3 e : enemies)
        if (Len2D(e - at) > 500.0f && FindPath(e, at, path) && path.size() > 1)
        {
            std::vector<V3> s = TpSamples(e, path);
            if (s.size() > 5)
                ways.push_back(s);
        }
    if (ways.empty())
        return;
    struct Cand { V3 at; float extra; };
    std::vector<Cand> cands, few;
    for (size_t i = 0; i < g_nav.areas.size() && i < g_navBaseAreas; i++)
    {
        const NavArea& a = g_nav.areas[i];
        V3 c = a.center + V3{ 0, 0, 36 };
        if ((a.attr & NAV_CROUCH) || Len2D(c - at) > radius || fabsf(c.z - at.z) > 260.0f || PoiAvoidAt(a.center) || InHurtZone(a.center))
            continue;
        cands.push_back({ c, 0 });
    }
    for (size_t i = cands.size(); i > 1; i--)
        std::swap(cands[i - 1], cands[rand() % i]);
    if (cands.size() > 34)
        cands.resize(34);
    for (auto& h : g_navSpots)
        if (Len2D(h.pos - at) < radius && fabsf(h.pos.z - at.z) < 260.0f && AreaAt(h.pos + V3{ 0, 0, 36 }) >= 0)
            few.push_back({ h.pos + V3{ 0, 0, 36 }, 90.0f });
    for (int i = 0; i < LearnedSpotCount(); i++)
        if (Len2D(LearnedSpotAt(i) - at) < radius && fabsf(LearnedSpotAt(i).z - at.z) < 260.0f)
            few.push_back({ LearnedSpotAt(i) + V3{ 0, 0, 36 }, 140.0f });
    for (size_t i = few.size(); i > 1; i--)
        std::swap(few[i - 1], few[rand() % i]);
    if (few.size() > 22)
        few.resize(22);
    cands.insert(cands.end(), few.begin(), few.end());
    struct Pick { float score; TpSpot s; size_t way; };
    std::vector<Pick> picks;
    TraceResult tr;
    for (const Cand& c : cands)
    {
        V3 eye = c.at + V3{ 0, 0, 17 };
        float walls = 0;
        bool measured = false;
        for (size_t w = 0; w < ways.size(); w++)
        {
            const std::vector<V3>& way = ways[w];
            // (only its last 1800 u: further away it's another place's business)
            size_t from = way.size() > 20 ? way.size() - 20 : 0, step = max((size_t)1, (way.size() - from) / 10);
            for (size_t i = from; i < way.size(); i += step)
            {
                float sight = Len(way[i] - eye);
                if (sight < 260.0f || sight > 1700.0f || !Trace(eye, way[i], nullptr, 1, tr))
                    continue;
                for (size_t j = i; j > from && j + step > i && Trace(eye, way[j - 1], nullptr, 1, tr); j--)
                    i = j - 1; // the corner itself
                if (!measured)
                {
                    measured = true;
                    float yaw = YawOf(way[i] - eye);
                    int n = 0;
                    for (float s : { 90.0f, -90.0f })
                        n += !Trace(c.at, c.at + YawDir(yaw + s) * 58.0f, nullptr, 1, tr);
                    walls = n == 1 ? 130.0f : n == 2 ? -220.0f : 0.0f;
                }
                Pick p;
                p.s.at = c.at;
                p.s.watch = way[i];
                p.way = w;
                p.score = min(sight, 1000.0f) * 0.22f + walls + c.extra - Len2D(c.at - at) * 0.18f + Rnd() * 110.0f;
                picks.push_back(p);
                break;
            }
        }
    }
    std::sort(picks.begin(), picks.end(), [](const Pick& a, const Pick& b) { return a.score > b.score; });
    std::vector<int> each(ways.size(), 0);
    for (int round = 0; round < 2 && (int)out.size() < want; round++)
        for (const Pick& p : picks)
        {
            if ((int)out.size() >= want)
                break;
            if (!round && each[p.way] > (int)out.size() / (int)ways.size()) // each way in has somebody
                continue;
            bool close = false;
            for (const TpSpot& o : out)
                close |= Len(o.at - p.s.at) < 110.0f;
            if (close || !FindPath(p.s.at, at, path))
                continue;
            each[p.way]++;
            out.push_back(p.s);
        }
}

static void TpRead() // once a map: what it's about
{
    g_tp = TpState();
    g_tp.level = g_nav.level;
    g_tpBots.clear();
    if (!g_nav.ok)
        return;
    std::vector<V3> spawns[3], hostages;
    bool vip = false;
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        const char* c = ClassName(e);
        bool zone = !strcmp(c, "func_vip_safetyzone"), site = !strcmp(c, "func_bomb_target");
        if (zone || site)
        {
            V3 lo = Vec((float*)(Vars(e) + EV_ABSMIN)), hi = Vec((float*)(Vars(e) + EV_ABSMAX)), mid = (lo + hi) * 0.5f;
            TpPlace p;
            float best = 1e9f;
            std::vector<std::pair<float, V3>>& all = p.byDistance;
            for (const NavArea& a : g_nav.areas)
            {
                V3 q = a.center;
                bool in = q.x > lo.x && q.x < hi.x && q.y > lo.y && q.y < hi.y && q.z > lo.z - 72.0f && q.z < hi.z + 40.0f;
                if (in)
                    p.inside.push_back(q + V3{ 0, 0, 36 });
                float d = Len2D(q - mid) + fabsf(q.z - mid.z) * 2.0f - (in ? 4000.0f : 0.0f);
                all.push_back({ d, q + V3{ 0, 0, 36 } });
                if (d < best)
                    best = d, p.at = q + V3{ 0, 0, 36 };
            }
            std::sort(all.begin(), all.end(), [](const std::pair<float, V3>& a, const std::pair<float, V3>& b) { return a.first < b.first; });
            all.resize(min(all.size(), (size_t)12));
            if (best < 400.0f)
                g_tp.places.push_back(p), vip |= zone;
        }
        else if (!strcmp(c, "info_bomb_target"))
        {
            TpPlace p;
            p.at = Origin(e);
            p.inside.push_back(p.at);
            g_tp.places.push_back(p);
        }
        else if (!strcmp(c, "info_player_deathmatch"))
            spawns[1].push_back(Origin(e));
        else if (!strcmp(c, "info_player_start"))
            spawns[2].push_back(Origin(e));
        else if (!strcmp(c, "info_vip_start"))
            g_tp.vipStart = Origin(e);
        else if (!strcmp(c, "hostage_entity") || !strcmp(c, "monster_scientist"))
            hostages.push_back(Origin(e));
    });
    if (spawns[1].empty() || spawns[2].empty())
        return;
    for (int t = 1; t <= 2; t++)
        g_tp.spawn[t] = spawns[t][spawns[t].size() / 2];
    if (g_tp.places.empty() && !hostages.empty())
    {
        for (V3 h : hostages)
        {
            bool known = false;
            for (TpPlace& p : g_tp.places)
                known |= Len(p.at - h) < 700.0f;
            int a = AreaAt(h);
            if (known || a < 0)
                continue;
            TpPlace p;
            p.at = g_nav.areas[a].center + V3{ 0, 0, 36 };
            g_tp.places.push_back(p);
        }
        g_tp.kind = g_tp.places.empty() ? TP_NONE : TP_HOSTAGE;
    }
    else if (!g_tp.places.empty())
        g_tp.kind = vip ? TP_VIP : TP_BOMB;
    // only what can be walked to
    std::vector<V3> path;
    for (TpPlace& p : g_tp.places)
    {
        // (Dust 2's A has its middle on top of the crates)
        for (auto& d : p.byDistance)
            if (d.first < 400.0f && FindPath(g_tp.spawn[1], d.second, path) && FindPath(g_tp.spawn[2], d.second, path))
            {
                p.at = d.second;
                break;
            }
        p.byDistance.clear();
        for (size_t i = p.inside.size(); i-- > 0;)
            if (!FindPath(p.at, p.inside[i], path))
                p.inside.erase(p.inside.begin() + i);
    }
    for (size_t i = g_tp.places.size(); i-- > 0;)
        if (!FindPath(g_tp.spawn[2], g_tp.places[i].at, path) || !FindPath(g_tp.spawn[1], g_tp.places[i].at, path))
        {
            Log("team play: the place at (%.0f %.0f %.0f) can't be walked to by both sides: left out", g_tp.places[i].at.x, g_tp.places[i].at.y, g_tp.places[i].at.z);
            g_tp.places.erase(g_tp.places.begin() + i);
        }
    // one site can be several brushes (Prodigy's A is three of them): one place for the players
    for (TpPlace& p : g_tp.places)
        p.name = BcPlace(p.at);
    for (size_t i = 0; i < g_tp.places.size(); i++)
        for (size_t j = g_tp.places.size(); j-- > i + 1;)
        {
            TpPlace &a = g_tp.places[i], &b = g_tp.places[j];
            float apart = Len(a.at - b.at);
            if (apart > 1100.0f || (apart > 350.0f && (a.name.empty() || a.name != b.name)))
                continue;
            if (b.inside.size() > a.inside.size()) // (the widest part is where most of them plant)
                a.at = b.at;
            a.inside.insert(a.inside.end(), b.inside.begin(), b.inside.end());
            g_tp.places.erase(g_tp.places.begin() + j);
        }
    if (g_tp.places.empty())
        g_tp.kind = TP_NONE;
    static const char* const NAMES[] = { "nothing to do", "bomb", "hostages", "VIP" };
    std::string all;
    for (TpPlace& p : g_tp.places)
        all += (all.empty() ? "" : ", ") + (p.name.empty() ? std::string("?") : p.name);
    Log("team play: %s: %s, %d places (%s)", g_nav.map.c_str(), NAMES[g_tp.kind], (int)g_tp.places.size(), all.c_str());
}

// One of the lists still to make, each tick, so that no frame has them all
static void TpMakeNext()
{
    for (size_t i = 0; i < g_tp.places.size(); i++)
        for (int t = 1; t <= 2; t++)
        {
            TpPlace& p = g_tp.places[i];
            if (p.made[t])
                continue;
            p.made[t] = true;
            for (auto& kv : g_tpBots) // (the list is written again: nobody keeps a place of it)
                if (kv.second.team == t && kv.second.spot)
                    kv.second.spot = nullptr, kv.second.hasStand = kv.second.arrived = false;
            std::vector<V3> from = { g_tp.kind == TP_VIP && t == 1 && Len(g_tp.vipStart) > 1 ? g_tp.vipStart : g_tp.spawn[3 - t] };
            for (size_t j = 0; j < g_tp.places.size() && from.size() < 3; j++)
                if (j != i)
                    from.push_back(g_tp.places[j].at);
            from.push_back((g_tp.spawn[1] + g_tp.spawn[2]) * 0.5f);
            int mid = AreaAt(from.back());
            if (mid < 0)
                from.pop_back();
            else
                from.back() = g_nav.areas[mid].center + V3{ 0, 0, 36 };
            double t0 = PerfNow();
            TpMakeSpots(p.at, t == 2 ? 820.0f : 700.0f, from, p.spots[t], 14);
            Log("team play: %s, %s: %d places to hold, %.1f ms", p.name.c_str(), t == 1 ? "T" : "CT", (int)p.spots[t].size(), (PerfNow() - t0) * 1000);
            return;
        }
    g_tp.ready = true;
}

static void TpFree(TpBot& b)
{
    if (b.spot && b.spotGen == g_tp.spotGen)
        b.spot->who = nullptr;
    b.spot = nullptr;
    b.hasStand = b.arrived = false;
}

// a free place of a list, about the nearest. The game's copy of who has it is cleaned here too (the dead leave theirs)
static bool TpClaim(void* bot, TpBot& b, std::vector<TpSpot>& list, float scatter, float now)
{
    TpFree(b);
    TpSpot* best = nullptr;
    float score = 1e9f;
    for (TpSpot& s : list)
    {
        if (s.who)
        {
            auto it = g_tpBots.find(s.who);
            if (it == g_tpBots.end() || now - it->second.lastAt > 1.0f || it->second.spot != &s)
                s.who = nullptr;
        }
        float d = Len(s.at - b.at) + Rnd() * scatter;
        if (!s.who && s.at.z < 1e8f && d < score)
            score = d, best = &s;
    }
    if (!best)
        return false;
    best->who = bot;
    b.spot = best;
    b.spotGen = g_tp.spotGen;
    b.stand = best->at;
    b.watch = best->watch;
    b.hasStand = true;
    b.duck = rand() % 100 < 6; // (people: crouched 3-6 % of the time)
    b.holdUntil = 0;
    b.fails = 0;
    return true;
}

// somewhere on the mesh near a place, to wait or cover
static bool TpAround(TpBot& b, V3 at, float lo, float hi, V3 watch)
{
    TpFree(b);
    for (int k = 0; k < 30; k++)
    {
        const NavArea& a = g_nav.areas[rand() % max((size_t)1, min(g_nav.areas.size(), g_navBaseAreas))];
        float d = Len2D(a.center - at);
        if (d < lo || d > hi || fabsf(a.center.z + 36 - at.z) > 130.0f || (a.attr & NAV_CROUCH) || InHurtZone(a.center))
            continue;
        b.stand = a.center + V3{ 0, 0, 36 };
        b.watch = watch;
        b.hasStand = true;
        b.duck = rand() % 100 < 6;
        b.holdUntil = 0;
        return true;
    }
    b.stand = at;
    b.watch = watch;
    b.hasStand = true;
    b.duck = false;
    return false;
}

// a group's way to its place: now and then around, and where it gathers before going in
static void TpRoute(TpGroup& g, int place, V3 from)
{
    float patience = g.patience;
    g = TpGroup();
    g.place = place;
    g.patience = patience;
    V3 to = g_tp.places[place].at;
    std::vector<V3> path, a, b;
    if (!FindPath(from, to, path))
        return;
    float direct = TpWayLen(from, path), best = 0;
    for (int k = 0; k < 14 && rand() % 100 < 88; k++) // (one round in some, the straight way: the first try decides)
    {
        const NavArea& n = g_nav.areas[rand() % g_nav.areas.size()];
        V3 v = n.center + V3{ 0, 0, 36 };
        if ((n.attr & NAV_CROUCH) || Len2D(v - from) < 700.0f || Len2D(v - to) < 900.0f || InHurtZone(n.center))
            continue;
        float off = 1e9f;
        for (const V3& q : TpSamples(from, path))
            off = min(off, Len(q - v));
        if (off < 450.0f || !FindPath(from, v, a) || !FindPath(v, to, b) || TpWayLen(from, a) + TpWayLen(v, b) > direct * 1.4f)
            continue;
        if (off > best && rand() % 3)
            best = off, g.via = v, g.hasVia = true, path = b;
    }
    // TP_RALLY u of walk before the place
    std::vector<V3> s = TpSamples(g.hasVia ? g.via : from, path);
    size_t back = (size_t)(TP_RALLY / 90.0f);
    g.rally = s.size() > back + 2 ? s[s.size() - 1 - back] : s.empty() ? to : s[s.size() / 3];
    int area = AreaAt(g.rally);
    if (area >= 0)
        g.rally = g_nav.areas[area].center + V3{ 0, 0, 36 };
}

static void TpNewRound(float now)
{
    g_tp.rounds++;
    g_tp.start = -1;
    g_tp.spotGen++;
    g_tp.bomb = TpPlace();
    g_tp.retake = TpGroup();
    g_tp.defuser = g_tp.fetcher = g_tp.carrier = nullptr;
    g_tp.planted = g_tp.loose = false;
    g_tp.plantedAt = -1;
    g_tp.vipSeenAt = g_tp.vipContactAt = -100;
    g_tp.vipGo = false;
    g_tp.vipMovedAt = now;
    g_tp.defenders = 0;
    for (TpPlace& p : g_tp.places)
    {
        for (int t = 1; t <= 2; t++)
        {
            p.seen[t].clear();
            for (TpSpot& s : p.spots[t])
                s.who = nullptr;
        }
        if (g_tp.rounds > 1 && g_tp.rounds % 3 == 1) // other corners every three rounds
            p.made[1] = p.made[2] = false;
    }
    g_tpBots.clear();
    if (g_tp.kind == TP_NONE || g_tp.places.empty())
        return;
    int n = (int)g_tp.places.size(), main = rand() % n;
    int attackers = g_tp.kind == TP_BOMB ? 1 : 2;
    for (int k = 0; k < 2; k++)
    {
        TpGroup& g = g_tp.groups[attackers][k];
        g.patience = 8.0f + Rnd() * 9.0f;
        TpRoute(g, k ? (n > 1 ? (main + 1 + rand() % (n - 1)) % n : main) : main, g_tp.spawn[attackers]);
    }
    std::vector<void*> bots[3];
    TpPlayers([&](void* e, int t) {
        if (!TpPerson(e))
            bots[t].push_back(e);
    });
    std::string plan;
    for (int t = 1; t <= 2; t++)
    {
        for (size_t i = bots[t].size(); i > 1; i--)
            std::swap(bots[t][i - 1], bots[t][rand() % i]);
        int count = (int)bots[t].size(), lone = 0, k = 0, split = t == attackers && n > 1 && count >= 6 && rand() % 100 < 40 ? (count + 1) / 3 : 0;
        if (g_tp.kind == TP_HOSTAGE && t == 2 && count >= 5)
            split = count / 2; // (two ways in)
        for (void* e : bots[t])
        {
            TpBot& b = g_tpBots[e];
            b.team = t;
            b.idx = k++;
            b.given = true;
            b.knifeRun = rand() % 100 < 60;
            bool bombMan = !SlotClass(e, 5).empty() || TpIsVip(e);
            if (count >= 5 && lone < (count + 3) / 8 && !bombMan && rand() % 3 == 0)
            {
                b.lone = true;
                lone++;
                continue;
            }
            if (t == attackers)
                b.group = !bombMan && split > 0 ? (split--, 1) : 0, b.place = g_tp.groups[t][b.group].place;
            else
                b.place = b.idx % n;
            b.front = b.idx % 2 == 0;
        }
        char text[160];
        if (t == attackers)
        {
            int g1 = 0, all = 0;
            for (void* e : bots[t])
                g1 += g_tpBots[e].group, all += !g_tpBots[e].lone;
            snprintf(text, sizeof(text), "%s %d to %s%s%s%s, %d alone; ", t == 1 ? "T" : "CT", all - g1, g_tp.places[main].name.c_str(),
                     g_tp.groups[t][0].hasVia ? " around" : "", g1 ? ", another group to " : "", g1 ? g_tp.places[g_tp.groups[t][1].place].name.c_str() : "", lone);
        }
        else
            snprintf(text, sizeof(text), "%s %d hold %d places, %d alone; ", t == 1 ? "T" : "CT", count - lone, n, lone);
        plan += text;
        if (count > 0)
        {
            void* who = bots[t][rand() % count];
            if (g_tp.kind == TP_BOMB && !g_tpBots[who].lone)
                TpSay(g_IndexOfEdict(who), t == 1 ? (split || g_tpBots[bots[t][count - 1]].group ? TP_SAY_SPLIT : TP_SAY_ATTACK) : TP_SAY_DEFEND, g_tp.places[max(0, g_tpBots[who].place)].name);
            else if (g_tp.kind == TP_VIP && t == 2)
                TpSay(g_IndexOfEdict(who), TP_SAY_VIP, "");
        }
    }
    static int reports = 0;
    if (reports++ < 60)
        Log("team play: round %d: %s", g_tp.rounds, plan.c_str());
}

static void TpRadio(void* bot, const char* what) // the game's own radio, to its team (a bot's repeats are dropped: BotRadioTooSoon)
{
    static float last[3] = { -100, -100, -100 };
    int t = TeamOf(bot);
    float now = Now();
    if (t < 1 || t > 2 || (now - last[t] < 2.5f && now >= last[t]))
        return;
    last[t] = now;
    FakeCommand(bot, what);
}

// somebody of the enemy is in front of this bot: its place is under attack
static void TpMet(void* bot, TpBot& b, void* enemy, V3 at, float now)
{
    b.enemyAt = at;
    b.foughtAt = now;
    if (g_tp.vip && enemy == g_tp.vip)
    {
        if (now - g_tp.vipSeenAt > 12.0f)
            TpSay(g_IndexOfEdict(bot), TP_SAY_VIP_SEEN, BcPlace(at));
        g_tp.vipSeenAt = now;
        g_tp.vipSeen = at;
    }
    if (g_tp.kind == TP_VIP && b.team == 2)
        g_tp.vipContactAt = now;
    for (TpPlace& p : g_tp.places)
        if (Len(p.at - at) < 1300.0f)
        {
            bool fresh = p.seen[b.team].empty();
            p.seen[b.team][enemy] = now;
            if (fresh)
                TpRadio(bot, "enemyspot");
            else if (p.seen[b.team].size() == 3)
            {
                TpRadio(bot, "needbackup");
                TpSay(g_IndexOfEdict(bot), TP_SAY_HELP, p.name);
            }
            break;
        }
}

static void TpGroupTick(TpGroup& g, int team, float now)
{
    if (g.place < 0 || g.stage >= 2)
        return;
    int all = 0, near_ = 0, met = 0;
    for (auto& kv : g_tpBots)
    {
        TpBot& b = kv.second;
        if (b.team != team || b.lone || now - b.lastAt > 1.0f || (&g != &g_tp.retake && &g != &g_tp.groups[team][b.group]))
            continue;
        all++;
        near_ += Len2D(b.at - g.rally) < TP_NEAR || Len2D(b.at - g_tp.places[g.place].at) < 700.0f;
        met += now - b.foughtAt < 3.0f;
    }
    if (!all)
        return;
    if (near_ && g.firstAt < 0)
        g.firstAt = now, g.stage = 1;
    bool ready = near_ * 10 >= all * 7;
    if (ready && g.readyAt < 0)
        g.readyAt = now + 0.8f + Rnd() * 2.0f;
    float age = g_tp.start < 0 ? 0 : now - g_tp.start;
    if ((ready && now >= g.readyAt) || (g.firstAt >= 0 && now - g.firstAt > g.patience) || (met >= 2 && near_ >= 2) || (&g != &g_tp.retake && age > TP_LATE))
    {
        g.stage = 2;
        g.pushAt = now;
        for (auto& kv : g_tpBots)
            if (kv.second.team == team && !kv.second.lone && now - kv.second.lastAt < 1.0f)
            {
                TpRadio(kv.first, all > 2 ? "go" : "stormfront");
                break;
            }
        static int reports = 0;
        if (reports++ < 80)
            Log("team play: %s go in at %s: %d of %d together after %.0f s", team == 1 ? "Ts" : "CTs", g_tp.places[g.place].name.c_str(), near_, all, age);
    }
}

static void TpVipTick(float now)
{
    void* vip = nullptr;
    TpPlayers([&](void* e, int t) {
        if (t == 2 && TpIsVip(e))
            vip = e;
    });
    if (vip != g_tp.vip)
    {
        g_tp.vip = vip;
        g_tp.vipWayAt = 0;
        g_tp.vipZone = g_tp.places.empty() ? 0 : rand() % (int)g_tp.places.size();
        g_tp.ambush.made[1] = false;
        if (vip)
            Log("team play: the VIP is %s", TpPerson(vip) ? "a person" : String(F<int>(Vars(vip), EV_NETNAME)));
    }
    if (!vip)
        return;
    V3 at = Origin(vip);
    if (Len2D(at - g_tp.vipAt) > 60.0f)
        g_tp.vipAt = at, g_tp.vipMovedAt = now;
    if (now >= g_tp.vipWayAt || g_tp.vipWayAt - now > 3.0f)
    {
        g_tp.vipWayAt = now + 0.8f;
        if (TpPerson(vip)) // where he's going is his: the nearest way out, unless he has gone well past it
        {
            std::vector<V3> p;
            float best = 1e9f, mine = 1e9f;
            int zone = g_tp.vipZone;
            for (size_t i = 0; i < g_tp.places.size(); i++)
                if (FindPath(at, g_tp.places[i].at, p))
                {
                    float d = TpWayLen(at, p);
                    if ((int)i == g_tp.vipZone)
                        mine = d;
                    if (d < best)
                        best = d, zone = (int)i;
                }
            if (best + 500.0f < mine)
                g_tp.vipZone = zone;
        }
        std::vector<V3> p;
        if (FindPath(at, g_tp.places[g_tp.vipZone].at, p))
            g_tp.vipWay = TpSamples(at, p), g_tp.vipLeft = TpWayLen(at, p);
    }
    if (!g_tp.ambush.made[1] && g_tp.vipWay.size() > 16)
    {
        // halfway, for a third of the Ts
        g_tp.ambush.made[1] = true;
        g_tp.ambush.at = g_tp.vipWay[g_tp.vipWay.size() * 5 / 10];
        int a = AreaAt(g_tp.ambush.at);
        if (a >= 0)
            g_tp.ambush.at = g_nav.areas[a].center + V3{ 0, 0, 36 };
        for (auto& kv : g_tpBots)
            if (kv.second.team == 1 && kv.second.spot)
                kv.second.spot = nullptr, kv.second.hasStand = kv.second.arrived = false;
        TpMakeSpots(g_tp.ambush.at, 750.0f, { at }, g_tp.ambush.spots[1], 8);
    }
    // does he go on? Somebody is ahead of him, and it's quiet there; or nobody is left to wait for
    int ahead = 0, front = 0;
    for (auto& kv : g_tpBots)
    {
        TpBot& b = kv.second;
        if (b.team != 2 || kv.first == vip || now - b.lastAt > 1.0f || !b.front || b.lone)
            continue;
        front++;
        ahead += b.left > 0 && b.left < g_tp.vipLeft - 260.0f;
    }
    float age = g_tp.start < 0 ? 0 : now - g_tp.start;
    bool quiet = now - g_tp.vipContactAt > 2.5f;
    bool go = !front || (ahead * 3 >= front && quiet) || age > 75.0f;
    if (!go && !g_tp.vipGo && now - g_tp.vipMovedAt > 5.0f) // waited enough: on, for a while
        g_tp.vipPush = now + 4.0f;
    g_tp.vipGo = go || (now < g_tp.vipPush && g_tp.vipPush - now < 5.0f);
}

static void TpBombTick(float now)
{
    // who has it, or where it lies
    g_tp.carrier = nullptr;
    TpPlayers([&](void* e, int t) {
        if (t == 1 && !SlotClass(e, 5).empty())
            g_tp.carrier = e;
    });
    bool was = g_tp.loose;
    g_tp.loose = false;
    if (!g_tp.carrier && g_meBombs.empty())
        ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
            if (strcmp(ClassName(e), "weaponbox"))
                return;
            const char* m = String(F<int>(Vars(e), ME_EV_MODEL));
            if (m && strstr(m, "backpack"))
                g_tp.loose = true, g_tp.looseAt = Origin(e) + V3{ 0, 0, 30 };
        });
    if (g_tp.loose)
    {
        float best = 1e9f;
        void* who = nullptr;
        std::vector<V3> p;
        for (auto& kv : g_tpBots)
            if (kv.second.team == 1 && now - kv.second.lastAt < 1.0f && now >= kv.second.awayUntil && Len(kv.second.at - g_tp.looseAt) < best)
                best = Len(kv.second.at - g_tp.looseAt), who = kv.first;
        if (who && !was)
            TpSay(g_IndexOfEdict(who), TP_SAY_BOMB_DOWN, BcPlace(g_tp.looseAt));
        g_tp.fetcher = who;
    }
    else
        g_tp.fetcher = nullptr;
    // a person carries it: his group is where he is, and goes in where he does
    if (g_tp.carrier && TpPerson(g_tp.carrier))
    {
        V3 him = Origin(g_tp.carrier);
        for (size_t i = 0; i < g_tp.places.size(); i++)
            if (Len(g_tp.places[i].at - him) < 1000.0f && (g_tp.groups[1][0].place != (int)i || g_tp.groups[1][0].stage < 2))
            {
                g_tp.groups[1][0].place = (int)i;
                g_tp.groups[1][0].stage = 2;
                g_tp.groups[1][0].pushAt = now;
                for (auto& kv : g_tpBots)
                    if (kv.second.team == 1 && kv.second.group == 0)
                        kv.second.place = (int)i, TpFree(kv.second);
            }
    }
    bool planted = !g_meBombs.empty();
    if (planted && !g_tp.planted)
    {
        g_tp.plantedAt = now;
        float timer = g_CVarGetFloat ? g_CVarGetFloat("mp_c4timer") : 0;
        g_tp.blowAt = now + (timer > 5 ? timer : 45.0f);
        g_tp.bombAt = g_meBombs[0].at + V3{ 0, 0, 30 };
        int a = AreaAt(g_tp.bombAt);
        if (a < 0)
        {
            float best = 1e9f;
            for (const NavArea& n : g_nav.areas)
                if (Len(n.center - g_meBombs[0].at) < best)
                    best = Len(n.center - g_meBombs[0].at), g_tp.bombAt = n.center + V3{ 0, 0, 36 };
        }
        for (auto& kv : g_tpBots)
        {
            TpFree(kv.second);
            kv.second.reactAt = now + 0.4f + Rnd() * 1.6f; // (they hear it, one after the other)
            if (kv.second.team == 2)
                kv.second.lone = false; // everybody goes
        }
        g_tp.spotGen++;
        std::vector<V3> from = { g_tp.spawn[2], g_tp.spawn[1] };
        for (TpPlace& p : g_tp.places)
            if (Len(p.at - g_tp.bombAt) > 900.0f)
                from.push_back(p.at);
        TpMakeSpots(g_tp.bombAt, 620.0f, from, g_tp.bomb.spots[1], 12);
        TpMakeSpots(g_tp.bombAt, 430.0f, from, g_tp.bomb.spots[2], 12);
        // where the CTs gather: 750 u of their nearest way
        g_tp.retake = TpGroup();
        g_tp.retake.patience = 7.0f;
        V3 mean{};
        int n = 0;
        for (auto& kv : g_tpBots)
            if (kv.second.team == 2 && now - kv.second.lastAt < 1.0f)
                mean = mean + kv.second.at, n++;
        int best = -1;
        for (size_t i = 0; i < g_tp.places.size(); i++)
            if (best < 0 || Len(g_tp.places[i].at - g_tp.bombAt) < Len(g_tp.places[best].at - g_tp.bombAt))
                best = (int)i;
        std::vector<V3> path;
        V3 start = g_tp.spawn[2];
        int area = n ? AreaAt(mean * (1.0f / n)) : -1;
        if (area >= 0 && Len2D(g_nav.areas[area].center - g_tp.bombAt) > 900.0f)
            start = g_nav.areas[area].center + V3{ 0, 0, 36 };
        if (FindPath(start, g_tp.bombAt, path))
        {
            std::vector<V3> s = TpSamples(start, path);
            g_tp.retake.rally = s[s.size() > 9 ? s.size() - 9 : 0];
        }
        g_tp.retake.place = best;
        int t = 0, ct = 0;
        for (auto& kv : g_tpBots)
            if (now - kv.second.lastAt < 1.0f)
                (kv.second.team == 1 ? t : ct)++;
        for (auto& kv : g_tpBots)
            if (kv.second.team == 1 && now - kv.second.lastAt < 1.0f)
            {
                TpSay(g_IndexOfEdict(kv.first), TP_SAY_PLANTED, best >= 0 ? g_tp.places[best].name : "");
                break;
            }
        Log("team play: planted at %s: %d T bots hold around it, %d CT bots go for it, %.0f s to go", best >= 0 ? g_tp.places[best].name.c_str() : "?", t, ct, g_tp.blowAt - now);
    }
    g_tp.planted = planted;
    if (!planted)
        return;
    // who defuses: the nearest of those who can still make it, and he stays it. A person on it does it himself
    TpGroup& r = g_tp.retake;
    float togo = g_tp.blowAt - now;
    if (r.stage < 2 && togo < 21.0f)
        r.stage = 2, r.pushAt = now;
    bool person = false;
    TpPlayers([&](void* e, int t) {
        if (t == 2 && TpPerson(e) && Len(Origin(e) - g_meBombs[0].at) < 110.0f && (F<int>(Vars(e), 0x1a4 /* button */) & 32))
            person = true;
    });
    auto cur = g_tpBots.find(g_tp.defuser);
    if (person)
        g_tp.defuser = nullptr;
    else if (r.stage >= 2 && (cur == g_tpBots.end() || now - cur->second.lastAt > 0.5f || now < cur->second.awayUntil))
    {
        g_tp.defuser = nullptr;
        float best = 1e9f;
        for (auto& kv : g_tpBots)
            if (kv.second.team == 2 && now - kv.second.lastAt < 0.5f && now >= kv.second.awayUntil && Len(kv.second.at - g_tp.bombAt) < best)
                best = Len(kv.second.at - g_tp.bombAt), g_tp.defuser = kv.first;
        if (g_tp.defuser)
        {
            TpFree(g_tpBots[g_tp.defuser]);
            TpSay(g_IndexOfEdict(g_tp.defuser), TP_SAY_DEFUSE, "");
        }
    }
}

static void TpTick(float now)
{
    if (g_tp.level != g_nav.level)
        TpRead();
    if (now < g_tp.tickAt && g_tp.tickAt - now < 1.0f)
        return;
    g_tp.tickAt = now + 0.2f;
    if (g_tp.kind == TP_NONE)
        return;
    int alive[3] = {}, total[3] = {};
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        if (!(F<int>(Vars(e), EV_FLAGS) & FL_CLIENT))
            return;
        int t = TeamOf(e);
        if (t == 1 || t == 2)
            total[t]++, alive[t] += Alive(e);
    });
    int now_ = alive[1] + alive[2], before = g_tp.alive[1] + g_tp.alive[2];
    bool fresh = !g_tp.rounds || (now_ >= before + 2 && now_ >= (total[1] + total[2]) * 3 / 4) || (g_tp.endedAt > 0 && g_tp.jumps >= 2 && now_ == total[1] + total[2]);
    for (int t = 1; t <= 2; t++)
        g_tp.alive[t] = alive[t], g_tp.total[t] = total[t];
    if (fresh && now_ > 1)
        TpNewRound(now), g_tp.endedAt = -1, g_tp.jumps = 0;
    TpMakeNext();
    if (g_tp.start < 0)
        return;
    for (TpPlace& p : g_tp.places)
        for (int t = 1; t <= 2; t++)
            for (auto it = p.seen[t].begin(); it != p.seen[t].end();)
                it = now - it->second > 9.0f || now < it->second ? p.seen[t].erase(it) : std::next(it);
    if (g_tp.kind == TP_BOMB)
        TpBombTick(now);
    if (g_tp.kind == TP_VIP)
        TpVipTick(now);
    int attackers = g_tp.kind == TP_BOMB ? 1 : 2;
    if (g_tp.kind != TP_VIP)
        for (TpGroup& g : g_tp.groups[attackers])
            TpGroupTick(g, attackers, now);
    if (g_tp.planted)
        TpGroupTick(g_tp.retake, 2, now);
    // those who hold the other place come when one is attacked (one or two stay)
    if (!g_tp.planted && g_tp.places.size() > 1)
    {
        int holders = 3 - attackers;
        for (size_t i = 0; i < g_tp.places.size(); i++)
        {
            TpPlace& p = g_tp.places[i];
            size_t seen = p.seen[holders].size();
            if (seen < 2)
                continue;
            int here = 0;
            std::map<int, int> stay;
            for (auto& kv : g_tpBots)
                if (kv.second.team == holders && !kv.second.lone && now - kv.second.lastAt < 1.0f)
                    kv.second.place == (int)i ? here++ : stay[kv.second.place]++;
            for (auto& kv : g_tpBots)
            {
                TpBot& b = kv.second;
                if (here >= (int)seen + 2)
                    break;
                if (b.team != holders || b.lone || b.place == (int)i || now - b.lastAt > 1.0f || stay[b.place] < 2 || now - b.foughtAt < 4.0f || rand() % 4)
                    continue;
                stay[b.place]--;
                here++;
                b.place = (int)i;
                b.reactAt = now + 0.5f + Rnd() * 1.5f;
                TpFree(b);
                TpSay(g_IndexOfEdict(kv.first), TP_SAY_ROTATE, p.name);
                static int reports = 0;
                if (reports++ < 40)
                    Log("team play: '%s' moves to %s: %d of the enemy there", String(F<int>(Vars(kv.first), EV_NETNAME)), p.name.c_str(), (int)seen);
            }
        }
    }
    // how together they are, for the log
    for (auto& kv : g_tpBots)
        if (now - kv.second.lastAt < 0.5f)
        {
            bool alone = true;
            for (auto& o : g_tpBots)
                if (o.first != kv.first && o.second.team == kv.second.team && now - o.second.lastAt < 0.5f && Len(o.second.at - kv.second.at) < 500.0f)
                    alone = false;
            g_tp.aloneSum += alone;
            g_tp.aloneCount += 1;
        }
    static float report = 0;
    if (now >= report || report - now > 100.0f)
    {
        report = now + 60.0f;
        if (g_tp.aloneCount > 0)
            Log("team play: the last minute, %.0f%% of the bots' time with nobody of theirs within 500 u", 100.0f * g_tp.aloneSum / g_tp.aloneCount);
        g_tp.aloneSum = g_tp.aloneCount = 0;
    }
}

// ---- where a bot goes now
struct TpAim // what the bot does this moment
{
    V3 goal{}, look{};
    bool walk = false, hold = false, looking = false, quiet = false, use = false, plant = false, run = false;
    float arrive = 40.0f;
};

static bool TpHold(TpBot& b, TpAim& a) // to its place, and there
{
    a.goal = b.stand;
    a.walk = !b.arrived;
    a.hold = b.arrived;
    a.look = b.watch;
    a.arrive = 26.0f;
    return true;
}

static bool TpTakePlace(void* bot, TpBot& b, std::vector<TpSpot>& list, V3 center, float now, TpAim& a, float scatter = 350.0f)
{
    if (b.hasStand && b.arrived && b.spot && b.holdUntil > 0 && now > b.holdUntil && now - b.foughtAt > 4.0f)
    {
        TpSpot* old = b.spot;
        TpClaim(bot, b, list, 700.0f, now); // another corner of the same place
        if (b.spot == old)
            b.arrived = true, b.holdUntil = now + 10.0f;
    }
    if (!b.hasStand && !TpClaim(bot, b, list, scatter, now))
        TpAround(b, center, 60.0f, 420.0f, center + YawDir(Rnd() * 360.0f) * 500.0f);
    return TpHold(b, a);
}

static bool TpAttack(void* bot, TpBot& b, TpGroup& g, float now, TpAim& a)
{
    TpPlace& p = g_tp.places[g.place];
    if (g.stage < 2)
    {
        if (g.hasVia && !b.viaDone)
        {
            if (Len2D(b.at - g.via) < 260.0f || Len2D(b.at - p.at) < Len2D(g.via - p.at) * 0.8f)
                b.viaDone = true;
            else
            {
                a.goal = g.via;
                a.walk = true;
                return true;
            }
        }
        if (!b.hasStand)
            TpAround(b, g.rally, 0.0f, 240.0f, p.at);
        TpHold(b, a);
        a.quiet = Len2D(b.at - g.rally) < 260.0f && g.stage == 1;
        return true;
    }
    if (b.hasStand && !b.spot) // (its place to wait is over)
        TpFree(b);
    return TpTakePlace(bot, b, p.spots[b.team], p.at, now, a, 250.0f);
}

static bool TpBombMan(void* bot, TpBot& b, float now, TpAim& a) // it has the bomb
{
    TpGroup& g = g_tp.groups[1][0];
    TpPlace& p = g_tp.places[g.place];
    int mates = 0, there = 0;
    for (auto& kv : g_tpBots)
        if (kv.first != bot && kv.second.team == 1 && !kv.second.lone && kv.second.group == 0 && now - kv.second.lastAt < 1.0f)
            mates++, there += Len(kv.second.at - p.at) < 520.0f;
    if (g.stage < 2 || (mates && !there && now - g.pushAt < 7.0f && Len(b.at - p.at) > 600.0f))
    {
        TpGroup wait = g;
        wait.stage = min(g.stage, 1);
        return TpAttack(bot, b, wait, now, a);
    }
    if (b.plantAt < 0 || now - b.plantAt > 14.0f) // where, for a while
    {
        TpFree(b);
        b.plantAt = now;
        V3 best = p.at;
        float score = 1e9f;
        for (V3 q : p.inside)
            if (Len(q - b.at) + Rnd() * 500.0f < score)
                score = Len(q - b.at) + Rnd() * 200.0f, best = q;
        b.stand = best;
    }
    else if (Len2D(b.stand - b.at) < 110.0f && now - b.movedAt > 1.2f) // somebody stands on it: here, then
        b.stand = b.at;
    a.goal = b.stand;
    a.arrive = 22.0f;
    a.walk = Len2D(b.stand - b.at) > 22.0f || fabsf(b.stand.z - b.at.z) > 44.0f;
    a.plant = !a.walk;
    return true;
}

static bool TpAfterPlant(void* bot, TpBot& b, float now, TpAim& a)
{
    float togo = g_tp.blowAt - now;
    if (now < b.reactAt)
        return false;
    if (b.team == 1)
    {
        if (togo < 5.0f + (b.idx % 3) && Len(b.at - g_tp.bombAt) < 1500.0f) // away from it
        {
            a.goal = g_tp.spawn[1];
            a.walk = a.run = true;
            return true;
        }
        void* on = g_tp.defuser;
        auto it = on ? g_tpBots.find(on) : g_tpBots.end();
        if (it != g_tpBots.end() && it->second.useAt > 0 && now - it->second.useAt > 1.0f && b.idx % 3 && Len(b.at - g_tp.bombAt) < 1000.0f)
        {
            a.goal = g_tp.bombAt; // they hear him at it
            a.walk = a.run = true;
            a.arrive = 90.0f;
            a.look = g_meBombs[0].at + V3{ 0, 0, 30 };
            return true;
        }
        return TpTakePlace(bot, b, g_tp.bomb.spots[1], g_tp.bombAt, now, a, 200.0f);
    }
    float walk = Len(b.at - g_tp.bombAt) / 230.0f;
    if (togo < 4.5f + (bot == g_tp.defuser && b.useAt > 0 ? -10.0f : 0.0f) || (togo < walk + 5.0f && walk > 2.0f)) // too late: away
    {
        if (Len(b.at - g_tp.bombAt) > 1700.0f)
            return false;
        a.goal = g_tp.spawn[2];
        a.walk = a.run = true;
        return true;
    }
    if (bot == g_tp.defuser)
    {
        V3 c4 = g_meBombs[0].at;
        float d = Len2D(c4 - b.at);
        a.goal = g_tp.bombAt;
        a.arrive = 20.0f;
        a.look = c4 + V3{ 0, 0, 4 };
        a.looking = d < 260.0f;
        a.walk = d > 44.0f;
        a.use = !a.walk && fabsf(c4.z - b.at.z) < 70.0f;
        a.run = true;
        if (!a.walk && !a.use)
            a.walk = true;
        return true;
    }
    if (g_tp.retake.stage < 2 && Len(b.at - g_tp.bombAt) > 650.0f)
    {
        if (!b.hasStand)
            TpAround(b, g_tp.retake.rally, 0.0f, 260.0f, g_tp.bombAt);
        TpHold(b, a);
        a.run = true;
        return true;
    }
    if (b.hasStand && !b.spot)
        TpFree(b);
    return TpTakePlace(bot, b, g_tp.bomb.spots[2], g_tp.bombAt, now, a, 150.0f);
}

static V3 TpVipPoint(float ahead)
{
    if (g_tp.vipWay.empty())
        return g_tp.vipAt;
    V3 p = g_tp.vipWay[min(g_tp.vipWay.size() - 1, (size_t)(max(ahead, 0.0f) / 90.0f))];
    int a = AreaAt(p);
    return a >= 0 ? g_nav.areas[a].center + V3{ 0, 0, 36 } : p;
}

static bool TpVipRound(void* bot, TpBot& b, float now, TpAim& a)
{
    TpPlace& zone = g_tp.places[g_tp.vipZone];
    if (!g_tp.vip)
        return false;
    if (now >= b.leftAt || b.leftAt - now > 3.0f)
    {
        b.leftAt = now + 0.9f + Rnd() * 0.3f;
        std::vector<V3> p;
        b.left = FindPath(b.at, zone.at, p) ? TpWayLen(b.at, p) : 1e6f;
    }
    if (bot == g_tp.vip)
    {
        a.goal = zone.at;
        a.arrive = 16.0f;
        a.walk = g_tp.vipGo;
        a.hold = !a.walk;
        a.look = TpVipPoint(450.0f) + V3{ 0, 0, 17 };
        b.stand = b.at;
        return true;
    }
    if (b.team == 1)
    {
        if (now - g_tp.vipSeenAt < 9.0f && Len(b.at - g_tp.vipSeen) < 1700.0f)
        {
            TpFree(b);
            a.goal = g_tp.vipSeen;
            a.walk = a.run = true;
            a.arrive = 120.0f;
            return true;
        }
        bool half = b.idx % 3 == 1 && !g_tp.ambush.spots[1].empty() && g_tp.vipLeft > 1500.0f;
        if (b.spot && !half && b.idx % 3 == 1 && b.front)
            b.front = false, TpFree(b); // (he has passed: to the way out)
        TpPlace& at = half ? g_tp.ambush : g_tp.places[max(0, b.place)];
        return TpTakePlace(bot, b, at.spots[1], at.at, now, a);
    }
    if (b.front)
    {
        float ahead = 620.0f + 130.0f * (b.idx % 5);
        V3 to = TpVipPoint(ahead);
        if (Len2D(to - zone.at) < 420.0f)
            return TpTakePlace(bot, b, zone.spots[2], zone.at, now, a, 250.0f);
        if (!b.hasStand || b.spot || Len2D(b.stand - to) > 330.0f)
            TpAround(b, to, 0.0f, 190.0f, TpVipPoint(ahead + 600.0f));
        b.watch = TpVipPoint(ahead + 600.0f) + V3{ 0, 0, 17 };
        TpHold(b, a);
        return true;
    }
    // with him: some a few steps ahead, the rest around
    V3 to = b.idx % 4 == 1 ? TpVipPoint(200.0f) : g_tp.vipAt;
    float d = Len2D(to - b.at);
    b.stand = to;
    b.hasStand = false;
    if (d > (b.arrived ? 260.0f : 130.0f))
        b.arrived = false;
    else
        b.arrived = true;
    a.goal = to;
    a.arrive = 110.0f;
    a.walk = !b.arrived;
    a.hold = b.arrived;
    a.look = b.idx % 4 == 3 ? b.at + (b.at - TpVipPoint(500.0f)) : TpVipPoint(700.0f) + YawDir(YawOf(b.at - g_tp.vipAt)) * 350.0f;
    a.look.z = b.at.z + 17.0f;
    return true;
}

static bool TpDecide(void* bot, TpBot& b, float now, TpAim& a)
{
    if (g_tp.kind == TP_VIP)
        return TpVipRound(bot, b, now, a);
    if (g_tp.planted && !g_meBombs.empty())
        return TpAfterPlant(bot, b, now, a);
    if (b.lone && bot != g_tp.fetcher && bot != g_tp.carrier)
        return false;
    int attackers = g_tp.kind == TP_BOMB ? 1 : 2;
    if (b.team == attackers)
    {
        if (g_tp.kind == TP_BOMB)
        {
            if (bot == g_tp.carrier)
                return TpBombMan(bot, b, now, a);
            if (bot == g_tp.fetcher)
            {
                a.goal = g_tp.looseAt;
                a.walk = a.run = true;
                a.arrive = 4.0f;
                return true;
            }
            if (g_tp.carrier && TpPerson(g_tp.carrier) && b.group == 0 && g_tp.groups[1][0].stage < 2)
            {
                // with the person who carries it
                V3 him = Origin(g_tp.carrier);
                float d = Len2D(him - b.at);
                b.arrived = d < (b.arrived ? 330.0f : 170.0f);
                b.hasStand = false;
                a.goal = him;
                a.arrive = 140.0f;
                a.walk = !b.arrived;
                a.hold = b.arrived;
                a.look = b.at + YawDir(F<float>(Vars(g_tp.carrier), EV_VANGLE + 4) + (b.idx % 5 - 2) * 40.0f) * 500.0f + V3{ 0, 0, 17 };
                return true;
            }
        }
        else if (g_tp.groups[2][b.group].stage >= 2 && b.idx % 2 == 0)
            return false; // (hostages: the game's AI takes them out)
        return TpAttack(bot, b, g_tp.groups[b.team][b.group], now, a);
    }
    if (now < b.reactAt && b.arrived)
        return TpHold(b, a);
    TpPlace& p = g_tp.places[max(0, min(b.place, (int)g_tp.places.size() - 1))];
    return TpTakePlace(bot, b, p.spots[b.team], p.at, now, a, 900.0f);
}

// ---- the eye: it speeds up and slows down on its way (a person's hand), `quick` for something urgent
static void TpLook(TpBot& b, float* aim, float yaw, float pitch, float dt, float now, bool quick)
{
    if (now - b.viewAt > 0.3f || now < b.viewAt)
        b.yaw = aim[1], b.pitch = aim[0], b.vy = b.vp = 0;
    b.viewAt = now;
    // The eye rests on a place and jumps to the next one (play data: half of the time people turn less than 3 degrees a second, a
    // quarter of it more than 40): it goes on to a new one when that's far enough from this one, or after a moment
    if (quick || fabsf(AngleDiff(yaw, b.restYaw)) > b.restTurn || fabsf(pitch - b.restPitch) > 9.0f || now >= b.restUntil || b.restUntil - now > 3.0f)
    {
        b.restYaw = yaw;
        b.restPitch = pitch;
        b.restTurn = 14.0f + Rnd() * 20.0f;
        b.restUntil = now + 0.9f + Rnd() * 1.6f;
    }
    yaw = b.restYaw;
    pitch = b.restPitch;
    float w = quick ? 13.0f : 10.5f, top = quick ? 620.0f : 460.0f;
    dt = min(dt, 0.05f);
    b.vy += (w * w * AngleDiff(yaw, b.yaw) - 2.0f * w * b.vy) * dt;
    b.vp += (w * w * (pitch - b.pitch) - 2.0f * w * b.vp) * dt;
    b.vy = max(-top, min(b.vy, top));
    b.vp = max(-240.0f, min(b.vp, 240.0f));
    b.yaw = AngleDiff(b.yaw + b.vy * dt, 0.0f);
    b.pitch = max(-80.0f, min(b.pitch + b.vp * dt, 80.0f));
    aim[1] = b.yaw;
    aim[0] = b.pitch;
}

// the furthest point of its way it can see, up to 750 u: where somebody would show
static void TpAhead(void* bot, BotState& st, TpBot& b, V3 eye, float now)
{
    if (now < b.aheadAt && b.aheadAt - now < 1.0f)
        return;
    b.aheadAt = now + 0.12f + Rnd() * 0.1f;
    b.hasAhead = false;
    float gone = 0;
    V3 last = eye;
    TraceResult tr;
    for (size_t i = st.pathIndex; i < st.path.size(); i++)
    {
        V3 q = st.path[i];
        q.z += i + 1 == st.path.size() ? 14.0f : 52.0f;
        float len = Len(q - last);
        for (float at = min(len, 160.0f);; at += 160.0f)
        {
            V3 s = last + (q - last) * (min(at, len) / max(len, 1.0f));
            if (gone + min(at, len) > 90.0f)
            {
                if (!Trace(eye, s, bot, 1, tr))
                    return;
                b.ahead = s;
                b.hasAhead = true;
            }
            if (at >= len)
                break;
        }
        gone += len;
        last = q;
        if (gone > 750.0f)
            return;
    }
}

// In a narrow place one who stands, or comes the other way, shuts it for those behind him. Whoever is in the way of a teammate who walks
// goes aside for a moment, or along with him where there's no room at the sides
static bool TpGiveWay(void* bot, TpBot& b, V3 me, float now, bool walks, float myWay, float& way)
{
    if (now < b.asideUntil && b.asideUntil - now < 2.0f)
    {
        way = b.aside;
        return true;
    }
    for (auto& kv : g_tpBots)
    {
        TpBot& o = kv.second;
        if (kv.first == bot || o.team != b.team || now < o.wishAt || now - o.wishAt > 0.25f || Len2D(o.at - me) > 50.0f || fabsf(o.at.z - me.z) > 60.0f)
            continue;
        if (fabsf(AngleDiff(YawOf(me - o.at), o.wish)) > 55.0f) // (not towards me)
            continue;
        if (walks && (fabsf(AngleDiff(myWay, o.wish)) < 100.0f || (uintptr_t)kv.first < (uintptr_t)bot)) // the same way; or he's the one who goes aside
            continue;
        float best = 0;
        for (float turn : { 90.0f, -90.0f, 50.0f, -50.0f, 0.0f })
        {
            float room = BodyRoom(bot, me, o.wish + turn, 70.0f) - (turn ? 0.0f : 25.0f);
            if (room > best + 4.0f)
                best = room, b.aside = o.wish + turn;
        }
        if (best < 20.0f)
            return false;
        b.asideUntil = now + 0.45f + Rnd() * 0.3f;
        way = b.aside;
        return true;
    }
    return false;
}

// The places people fight from (the recordings', learned for each map), ahead and in sight: the gun goes along them as it walks, as one
// who knows the map does. Somebody who showed up was 13 degrees off a person's crosshair and 35 off a bot's, and it had to turn first
static void TpLikely(void* bot, TpBot& b, V3 eye, float way, float now)
{
    if (now < b.likelyAt && b.likelyAt - now < 4.0f)
        return;
    b.likelyAt = now + 0.9f + Rnd() * 1.1f;
    TraceResult tr;
    // steps or shots behind a corner: the gun goes there, more or less (as one who hears them does)
    void* noisy = nullptr;
    float near_ = 1400.0f;
    ForEntitiesNear(eye, near_, [&](void* e) {
        float away = Len(Origin(e) - eye);
        if (away >= near_ || away < 120.0f || !WtEnemies(bot, e, b.team))
            return;
        const float vx = F<float>(Vars(e), 0x20), vy = F<float>(Vars(e), 0x24);
        if ((away < 650.0f && vx * vx + vy * vy > 150.0f * 150.0f) || (F<int>(Vars(e), 0x1a4 /* button */) & IN_ATTACK))
            near_ = away, noisy = e;
    });
    if (noisy && rand() % 100 < 65)
    {
        const float to = YawOf(Origin(noisy) - eye);
        if (fabsf(AngleDiff(to, way)) < 90.0f)
        {
            b.likely = eye + YawDir(to + (Rnd() - 0.5f) * 28.0f) * (std::max)(200.0f, near_);
            b.hasLikely = b.heard = true;
            return;
        }
    }
    // the same one while it's still ahead: an eye that changes places all the time is caught looking elsewhere
    if (b.hasLikely && !b.heard && now < b.likelyKeep && b.likelyKeep - now < 6.0f && Len2D(b.likely - eye) > 200.0f &&
        fabsf(AngleDiff(YawOf(b.likely - eye), way)) < 55.0f && Trace(eye, b.likely, bot, 1, tr))
        return;
    b.hasLikely = b.heard = false;
    b.likelyKeep = now + 2.5f + Rnd() * 2.5f;
    int known = LearnedSpotCount();
    if (!known || rand() % 100 < 15)
        return;
    float best = 1e9f;
    int looked = 0;
    for (int k = 0; k < 40 && looked < 6; k++)
    {
        V3 s = LearnedSpotAt(rand() % known) + V3{ 0, 0, 53 };
        float away = Len2D(s - eye), off = fabsf(AngleDiff(YawOf(s - eye), way));
        if (away < 220.0f || away > 1500.0f || fabsf(s.z - eye.z) > 300.0f || off > 50.0f)
            continue;
        float score = off * 6.0f + away * 0.3f;
        if (score > best)
            continue;
        looked++;
        if (Trace(eye, s, bot, 1, tr))
            best = score, b.likely = s, b.hasLikely = true;
    }
}

// where it looks while it walks: the furthest of its way it can see, with looks to the sides
static void TpWalkView(void* bot, BotState& st, TpBot& b, V3 me, V3 eye, V3 wp, float now, bool run, float& yaw, float& pitch)
{
    TpAhead(bot, st, b, eye, now);
    V3 to = b.hasAhead ? b.ahead : wp + V3{ 0, 0, 40 };
    yaw = b.hasAhead ? YawOf(to - eye) : YawOf(wp - me);
    pitch = b.hasAhead && Len2D(to - eye) > 120.0f ? PitchOf(to - eye) * 0.8f : 0.0f;
    // to the sides, where it's open; the last ones behind them too (people walk with the view 21-25 degrees off their way, half of the
    // time; a quarter of it, more than 48)
    if (now >= b.glanceAt || b.glanceAt - now > 12.0f)
    {
        TraceResult tr;
        b.glanceAt = now + 1.6f + Rnd() * 2.6f;
        b.glance = (rand() % 2 ? 1 : -1) * (25.0f + Rnd() * 50.0f) + (rand() % 9 ? 0.0f : 95.0f);
        Trace(eye, eye + YawDir(yaw + b.glance) * 420.0f, bot, 1, tr);
        b.glanceUntil = tr.flFraction > 0.4f ? now + 0.5f + Rnd() * 0.8f : 0;
    }
    if (now >= b.driftAt || b.driftAt - now > 6.0f) // hardly anybody walks exactly the way he looks
        b.driftAt = now + 2.5f + Rnd() * 3.4f, b.drift = (Rnd() - 0.5f) * 56.0f;
    TpLikely(bot, b, eye, yaw, now);
    if (b.hasLikely && Len2D(b.likely - eye) > 150.0f && fabsf(AngleDiff(YawOf(b.likely - eye), yaw)) < (b.heard ? 100.0f : 65.0f))
        yaw = YawOf(b.likely - eye), pitch = PitchOf(b.likely - eye);
    else if (!run)
        yaw += b.drift;
    if (now < b.glanceUntil && !run && !(b.hasLikely && b.heard))
        yaw += b.glance, pitch = 0;
}

// Over the game's AI, before weapon_tactics.inl. true: the move and the view are this file's
static bool TpStep(void* bot, BotState& st, float* aim, float& fwd, float& side, unsigned short& buttons, unsigned char msec)
{
    if (!TpMode() || !g_nav.ok || !AfThinks(bot) || OmDriven(bot))
        return false;
    float now = Now(), dt = msec ? msec / 1000.0f : 0.016f;
    TpTick(now);
    if (g_tp.kind == TP_NONE || !g_tp.rounds)
        return false;
    unsigned char* p = (unsigned char*)PrivateOf(bot);
    TpBot& b = g_tpBots[bot];
    int team = TeamOf(bot);
    V3 stands = Origin(bot);
    g_tp.jumps += g_tp.endedAt > 0 && now - b.lastAt < 1.0f && Len(stands - b.at) > 250.0f;
    b.at = stands;
    b.lastAt = now;
    auto release = [&]() {
        if (b.viewAt > 0 && now - b.viewAt < 0.3f)
            st.path.clear(); // (the game's AI walks its own)
        b.viewAt = -100;
        b.useAt = -1;
        return false;
    };
    if (!b.given || b.team != team) // it came late
    {
        b.team = team;
        b.given = true;
        b.idx = rand() % 8;
        b.group = 0;
        b.place = team == (g_tp.kind == TP_BOMB ? 1 : 2) ? g_tp.groups[team][0].place : rand() % (int)g_tp.places.size();
        b.front = b.idx % 2 == 0;
    }
    // (planting and defusing take its speed to 1 too: letting go of the key then cancels them)
    bool busy = now >= b.handsAt && now - b.handsAt < 0.6f;
    if (!p || !Readable(p, 0x5aa0) || (F<int>(Vars(bot), EV_FLAGS) & FL_FROZEN) || (F<float>(Vars(bot), EV_MAXSPEED) <= 1.0f && !busy) || (st.ordered && st.order != ORDER_INDEPENDENT) ||
        p[WT_ESCORTS])
        return release();
    if (g_tp.start < 0)
        g_tp.start = now;
    unsigned char* foe = ItemHandle(p + WT_ENEMY);
    unsigned char* foeVars = foe ? *(unsigned char**)(foe + 8) : nullptr;
    void* enemy = foeVars && Readable(foeVars, 0x23c) ? *(void**)(foeVars + 0x238) : nullptr;
    bool fights = p[WT_ATTACKING] && p[WT_ENEMY_SEEN] && enemy && Alive(enemy);
    V3 me = b.at, eye = Eye(bot);
    float hp = F<float>(Vars(bot), EV_HEALTH);
    if (fights)
    {
        if (now - b.foughtAt > 3.0f)
            b.keep = 0.7f + Rnd() * 1.5f;
        TpMet(bot, b, enemy, Origin(enemy), now);
        // close to done, or out of time: it goes on with the bomb
        bool commit = b.useAt > 0 && bot == g_tp.defuser && (now - b.useAt > 6.0f || g_tp.blowAt - now < 7.0f);
        if (!commit)
        {
            b.hp = hp;
            return release();
        }
    }
    TpAim a;
    if (now < b.awayUntil && b.awayUntil - now < 20.0f)
        return release();
    if (!TpDecide(bot, b, now, a))
        return release();
    buttons &= ~(IN_ATTACK | 32 /* IN_USE */ | 2048 /* IN_ATTACK2 */);

    // hit by somebody it doesn't see: it turns to him
    if (hp < b.hp - 1.0f && now - b.hurtAt > 1.5f)
    {
        void* who = nullptr;
        float best = 2500.0f;
        TpPlayers([&](void* e, int t) {
            float d = Len(Origin(e) - me);
            if (t != team && d < best && CanSee(bot, eye, e))
                best = d, who = e;
        });
        b.hurtAt = now;
        if (who)
            b.enemyAt = Origin(who), b.foughtAt = now, b.keep = 1.0f + Rnd();
    }
    b.hp = hp;
    bool recent = now - b.foughtAt < b.keep && now >= b.foughtAt;

    // at its place?
    if (a.walk && Len2D(a.goal - me) < a.arrive && fabsf(a.goal.z - me.z) < 48.0f && b.hasStand && Len(a.goal - b.stand) < 1.0f && !a.plant)
    {
        b.arrived = true;
        a.walk = false;
        a.hold = true;
        if (b.holdUntil <= 0)
            b.holdUntil = now + 7.0f + Rnd() * 10.0f;
    }
    // it doesn't get there (the round over, they stand around)
    if (!a.walk || g_tp.endedAt > 0 || Len2D(me - b.movedFrom) > 48.0f)
        b.movedFrom = me, b.movedAt = now;
    else if (now - b.movedAt > 3.0f)
    {
        b.movedAt = now;
        st.path.clear();
        if (b.spot && b.spotGen == g_tp.spotGen)
            b.spot->at.z = 1e9f; // nobody else tries
        TpFree(b);
        if (++b.fails >= 2)
        {
            b.fails = 0;
            b.awayUntil = now + 6.0f; // the game's AI gets it out of there
            static int reports = 0;
            if (reports++ < 40)
                Log("team play: bot '%s' doesn't get from (%.0f %.0f %.0f) to (%.0f %.0f %.0f): the game's AI for 6 s", String(F<int>(Vars(bot), EV_NETNAME)), me.x, me.y, me.z, a.goal.x, a.goal.y, a.goal.z);
        }
        return release();
    }

    // what it has in its hand
    std::string held;
    if (const char* h = MaHeldClass(bot))
        held = h;
    std::string gun = SlotClass(bot, 1).empty() ? SlotClass(bot, 2) : SlotClass(bot, 1), knife = SlotClass(bot, 3);
    float togo = Len2D(a.goal - me);
    bool calm = b.foughtAt < 0 || now - b.foughtAt > 20.0f;
    bool wantKnife = b.knifeRun && a.walk && calm && togo > 900.0f && now - g_tp.start < 16.0f && !g_tp.planted && bot != g_tp.vip;
    if (!a.plant && !a.use && now >= b.drawAt && !held.empty())
    {
        if (wantKnife && held == gun && !knife.empty())
            b.drawAt = now + 2.0f, FakeCommand(bot, knife.c_str());
        else if (!wantKnife && !gun.empty() && held != SlotClass(bot, 1) && held != SlotClass(bot, 2) && held != SlotClass(bot, 4))
            b.drawAt = now + 1.2f, FakeCommand(bot, gun.c_str());
        else if (held == "weapon_c4" && !gun.empty())
            b.drawAt = now + 1.0f, FakeCommand(bot, gun.c_str());
    }

    WtMove m;
    m.drop = ZCON_FREE_DROP;
    float yaw = aim[1], pitch = 0;
    bool quick = recent || a.run;
    if (a.plant || a.use)
    {
        m.still = true;
        m.duck = a.plant || b.idx % 2;
        if (a.plant)
        {
            if (held != "weapon_c4")
            {
                if (now >= b.drawAt)
                    b.drawAt = now + 0.7f, FakeCommand(bot, "weapon_c4");
            }
            else
                buttons |= IN_ATTACK, b.handsAt = now;
            pitch = 55.0f;
            yaw = b.yaw;
        }
        else
        {
            yaw = YawOf(a.look - eye);
            pitch = PitchOf(a.look - eye);
            if (fabsf(AngleDiff(yaw, aim[1])) < 25.0f)
            {
                if (b.useAt < 0)
                {
                    b.useAt = now;
                    TpRadio(bot, "coverme");
                    Log("team play: '%s' starts to defuse, %.0f s to go", String(F<int>(Vars(bot), EV_NETNAME)), g_tp.blowAt - now);
                }
                buttons |= 32;
                b.handsAt = now;
            }
        }
    }
    else
    {
        b.useAt = -1;
        if (a.walk)
        {
            V3 wp;
            if (!NextWaypoint(bot, st, me, a.goal, min(a.arrive, 24.0f), wp))
                wp = a.goal;
            m.way = m.yaw = YawOf(wp - me);
            if (me.z - 4.0f - wp.z > m.drop)
                m.drop = min(me.z - 4.0f - wp.z, HURT_DROP_MAX);
            TpWalkView(bot, st, b, me, eye, wp, now, a.run, yaw, pitch);
        }
        else
        {
            m.still = true;
            m.duck = b.duck;
            V3 to = a.look - eye;
            if (now >= b.sweepAt || b.sweepAt - now > 6.0f)
            {
                b.sweepAt = now + 0.9f + Rnd() * 2.4f;
                b.sweep = (Rnd() - 0.5f) * (rand() % 5 ? 12.0f : 85.0f);
            }
            yaw = YawOf(to) + b.sweep;
            pitch = Len2D(to) > 60.0f ? PitchOf(to) * (fabsf(b.sweep) < 8.0f ? 1.0f : 0.5f) : 0.0f;
            // it doesn't stand like a post: a step to one side and back
            if (now >= b.jigAt || b.jigAt - now > 12.0f)
            {
                b.jigAt = now + 0.45f + Rnd() * 1.3f; // (people stop for 0.35 s at a time, 1 s the longest tenth)
                b.jig = Len2D(b.stand - me) > 16.0f ? 0 : rand() % 2 ? 1 : -1;
                b.jigUntil = now + 0.25f + Rnd() * 0.35f;
            }
            if (now < b.jigUntil && !b.duck && bot != g_tp.vip)
            {
                float to_ = b.jig ? yaw + 90.0f * b.jig : YawOf(b.stand - me);
                if (BodyRoom(bot, me, to_, 50.0f) > 40.0f)
                {
                    m.still = false;
                    m.way = m.yaw = to_;
                    m.drop = 18.0f;
                    a.quiet = true;
                }
            }
        }
        if (a.looking)
            yaw = YawOf(a.look - eye), pitch = PitchOf(a.look - eye);
        if (recent) // where it lost him: he'll lean out again
        {
            V3 to = b.enemyAt + V3{ 0, 0, 14 } - eye;
            yaw = YawOf(to);
            pitch = PitchOf(to);
            if (!a.run && hp > 0)
                m.still = true, m.duck = b.duck;
        }
    }
    if (!a.plant && !a.use)
    {
        float way;
        if (!m.still)
            b.wish = m.way, b.wishAt = now;
        if (TpGiveWay(bot, b, me, now, !m.still, m.way, way))
        {
            m.still = m.duck = false;
            m.way = m.yaw = way;
            m.drop = 18.0f;
        }
    }
    TpLook(b, aim, yaw, pitch, dt, now, quick);
    unsigned short keys = buttons & (IN_ATTACK | 32);
    buttons &= ~(IN_JUMP | IN_DUCK);
    if (m.still)
    {
        fwd = side = 0;
        buttons &= ~(8 | 16 | 512 | 1024);
        st.lastPos = me;
        st.lastProgress = now;
        if (m.duck)
            buttons |= IN_DUCK;
    }
    else
    {
        bool no = false;
        float view = aim[1];
        b.walk.lastSeen = now; // (GdmWalk leaves the view alone)
        GdmWalk(bot, st, b.walk, me, now, m.yaw, m.way, m.drop, view, no, fwd, side, buttons);
        float speed = sqrtf(fwd * fwd + side * side), top = F<float>(Vars(bot), EV_MAXSPEED) * 0.52f;
        if (a.quiet && speed > top && top > 40.0f)
            fwd *= top / speed, side *= top / speed;
    }
    buttons |= keys;
    return true;
}

// the round is over (round_end.inl): 1 the CTs won, 2 the Ts
static void TpRoundEnd(int status)
{
    if (g_tp.kind == TP_NONE || g_tp.level != g_nav.level || !TpMode())
        return;
    g_tp.endedAt = Now();
    g_tp.jumps = 0;
    static int reports = 0;
    if (reports++ < 60)
        Log("team play: round %d: the %s win, %s, T %d of %d and CT %d of %d alive, %.0f s", g_tp.rounds, status == 1 ? "CTs" : status == 2 ? "Ts" : "?", g_tp.planted ? "the bomb planted" : "no bomb",
            g_tp.alive[1], g_tp.total[1], g_tp.alive[2], g_tp.total[2], g_tp.start < 0 ? 0.0f : Now() - g_tp.start);
}

// a bot died
static void TpDied(int victim)
{
    void* e = victim >= 1 && victim <= 32 ? SfEdictOf(victim) : nullptr;
    auto it = e ? g_tpBots.find(e) : g_tpBots.end();
    if (it == g_tpBots.end() || g_tp.level != g_nav.level)
        return;
    TpFree(it->second);
}

// ---- the VIP is an AI player
// CHalfLifeMultiplay::PickNextVIP 0x1149b080 (thiscall, at each round of a map with a way out): who asked for it in the team menu
// (the queue at +0x50c, 5 player numbers), else the one of before for some rounds, else the first CT of the list. An AI player is put
// in the queue when nobody asked for it.
typedef void(__fastcall* TpPickVipFn)(unsigned char* rules, void* edx);
static TpPickVipFn g_TpPickVip;
static void TpQueueVip(unsigned char* rules)
{
    __try
    {
        if (!g_roomOpts.teamPlay || !Readable(rules + 0x504, 0x20))
            return;
        int* queue = (int*)(rules + 0x50c);
        for (int i = 0; i < 5; i++)
            if (queue[i])
                return;
        int bots[32], n = 0;
        for (int i = 1; i <= 32; i++)
        {
            void* e = SfEdictOf(i);
            if (e && SfPlayerAt(i) && (F<int>(Vars(e), EV_FLAGS) & FL_FAKECLIENT) && TeamOf(e) == 2)
                bots[n++] = i;
        }
        if (n)
            queue[0] = bots[rand() % n];
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}
static void __fastcall HookedPickVip(unsigned char* rules, void* edx)
{
    TpQueueVip(rules);
    g_TpPickVip(rules, edx);
}
static void InstallTeamPlay()
{
    static const unsigned char code[] = { 0x55, 0x8b, 0xec, 0x6a, 0xff }; // push ebp; mov ebp, esp; push -1
    if (!g_TpPickVip)
        g_TpPickVip = (TpPickVipFn)DetourChecked(0x1149b080, code, sizeof(code), (void*)HookedPickVip, "VIP");
}
