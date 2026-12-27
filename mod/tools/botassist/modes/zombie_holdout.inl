// ---------------------------------------------------------------- holdout spots (Zombie, Zombie 2, Zombie Hero and its versions, Zombie Evolution)
// The human bots all walked to the one group around the human with the most others near (ZombieGroupMove), so the whole
// team ended up in a single place. Real players spread over the map in a few groups, each holding a place of its own
// (a dead end, a corner, high ground). In these modes the human bots do that now:
//  - each map gets up to HOLD_SPOTS holdout spots from its nav mesh: areas of the mesh's main part, big enough to stand
//    on, not in a hurt zone, scored by how closed in they are (few links, few areas around) and how high they are over
//    what's around; the best ones at least HOLD_SEPARATION apart
//  - each new life a human bot picks one of the first K spots (K: one per HOLD_GROUP humans, 2 to 6): the nearest one
//    that isn't full, so the groups are about the same size
//  - it walks there (shooting what it meets: only its legs are driven) and holds its own place there (the spot's
//    points inside its areas, one per bot), standing still while it shoots; zombies closer than HOLD_FLEE make it back off a little
//  - alone at its spot (the rest of its group turned or died), it joins the spot with the most humans left
//  - a few bots walk the map alone instead (one per HOLD_ROAM_PER humans, from HOLD_ROAM_FROM humans): to a random
//    place of the mesh's main part HOLD_ROAM_MIN to HOLD_ROAM_MAX away, then another
// Under a player's orders, or the hero with the chainsaw, it's left as before. Zombie Escape has its own route.
static const int HOLD_SPOTS = 8, HOLD_GROUP = 4, HOLD_ROAM_PER = 8, HOLD_ROAM_FROM = 6;
static const float HOLD_ROAM_MIN = 700.0f, HOLD_ROAM_MAX = 2500.0f, HOLD_ROAM_TIME = 25.0f;
static const float HOLD_SEPARATION = 900.0f, HOLD_RADIUS = 220.0f, HOLD_FLEE = 170.0f, HOLD_MIN_SIZE = 40.0f;
static const float HOLD_LEARNED_NEAR = 260.0f, HOLD_LEARNED_APART = 300.0f; // a players' spot: to its area; between two
static const float HOLD_PLACE_GAP = 72.0f; // between two places of a spot (crowding.inl's SpreadPoints)
// the places come from points this far apart inside the spot's areas, this far from their edges (crowding.inl's
// GridPoints); a spot keeps at most HOLD_PLACES_MAX
static const float HOLD_PLACE_STEP = 32.0f, HOLD_PLACE_INSET = 16.0f;
static const int HOLD_PLACES_MAX = 12;
static const int HOLD_STUCK = 4; // times in a row stuck near its place, the world in the way: the place is out
static const int HOLD_FALLS = 3; // climbs in a row that ended back at the foot of the ladder: the place is out

struct HoldSpot
{
    V3 at;
    int area;
    std::vector<V3> stand; // places around it to stand on
    std::vector<char> bad; // the ones nobody gets to (HoldSpotBad)
    int want = 0; // a player's Defend point (nav_hints.inl): that many bots, before the other spots are filled
};
struct HoldBot
{
    int spot = -1, place = 0;
    float nextCheck = 0, nextLog = 0;
    float blockedSince = -1; // walking to its spot with zombies in the way
    bool roam = false; // walks the map alone
    V3 roamGoal{};
    float roamUntil = 0;
};
static std::vector<int> g_holdMain; // areas of the mesh's main part (where the walkers go)
static std::vector<HoldSpot> g_holdSpots;
static int g_holdLevel = -1;
static std::map<void*, HoldBot> g_holdBots;

static bool HoldoutMode()
{
    int m = GameMode();
    return m == 8 || m == 9 || m == 14 || m == 44 || m == 45 || m == 58 || m == 54 /* Zombie Evolution (#299) */;
}

// Somebody standing still there shuts a passage: between walls with no room for a second body beside, and a way on at both ends; or
// right in front of the mouth of one. On de_rats two bots held their places inside a corridor one body wide and everybody else stood
// behind them, 960 bot-seconds of the match and one of them 223 s (#200, FMPPR's recording of 2026-12-26). The end of a dead one is fine.
static const float HOLD_BODY = 33.0f, HOLD_WAY_ON = 60.0f;
static float HoldRoom(V3 floor, float dx, float dy, float upTo)
{
    TraceResult tr;
    V3 a = floor + V3{ 0, 0, 38 }; // (a crouched body 20 over the floor: over a step, not over a box)
    HullLine(a, a + V3{ dx, dy, 0 } * upTo, 1, nullptr, tr);
    return tr.fStartSolid || tr.fAllSolid ? 0.0f : tr.flFraction * upTo;
}
static bool HoldShutsWay(V3 q)
{
    static const float way[4][2] = { { 1, 0 }, { 0, 1 }, { 0.7071f, 0.7071f }, { 0.7071f, -0.7071f } };
    auto narrow = [](V3 at, float x, float y, bool slanted) { // (bodies are boxes along the axes: aslant they need more)
        float beside = slanted ? HOLD_BODY * 1.4142f : HOLD_BODY;
        return HoldRoom(at, -y, x, beside + 4) < beside && HoldRoom(at, y, -x, beside + 4) < beside;
    };
    for (int i = 0; i < 4; i++)
    {
        float x = way[i][0], y = way[i][1];
        float on = HoldRoom(q, x, y, HOLD_WAY_ON + 40), back = HoldRoom(q, -x, -y, HOLD_WAY_ON + 40);
        if (on >= HOLD_WAY_ON && back >= HOLD_WAY_ON && narrow(q, x, y, i > 1))
            return true;
        if (i > 1)
            continue;
        for (int s = -1; s <= 1; s += 2) // the mouth of one, on either side
            if ((s > 0 ? on : back) >= HOLD_WAY_ON + 36 && narrow(q + V3{ x, y, 0 } * (36.0f * s), x, y, false))
                return true;
    }
    return false;
}

static void HoldPickSpots()
{
    g_holdLevel = g_nav.level;
    g_holdSpots.clear();
    g_holdBots.clear();
    g_holdMain.clear();
    size_t n = (std::min)(g_navBaseAreas ? g_navBaseAreas : g_nav.areas.size(), g_nav.areas.size());
    if (!g_nav.ok || n < 20)
        return;
    // the mesh's main part (links both ways)
    std::vector<std::vector<int>> links(n);
    for (size_t i = 0; i < n; i++)
        for (int d = 0; d < 4; d++)
            for (int j : g_nav.areas[i].adj[d])
                if (j >= 0 && (size_t)j < n)
                {
                    links[i].push_back(j);
                    links[j].push_back((int)i);
                }
    std::vector<int> part(n, -1);
    int best = -1, bestSize = 0;
    for (size_t s = 0, id = 0; s < n; s++)
    {
        if (part[s] >= 0)
            continue;
        std::vector<int> todo{ (int)s };
        part[s] = (int)id;
        int size = 0;
        while (!todo.empty())
        {
            int a = todo.back();
            todo.pop_back();
            size++;
            for (int b : links[a])
                if (part[b] < 0)
                {
                    part[b] = (int)id;
                    todo.push_back(b);
                }
        }
        if (size > bestSize)
        {
            bestSize = size;
            best = (int)id;
        }
        id++;
    }
    // scores
    struct Cand
    {
        int area;
        float score;
    };
    std::vector<Cand> cands;
    for (size_t i = 0; i < n; i++)
        if (part[i] == best && !NavAreaHurts((int)i) && !(g_nav.areas[i].attr & (NAV_JUMP | NAV_CROUCH)))
            g_holdMain.push_back((int)i);
    for (size_t i = 0; i < n; i++)
    {
        const NavArea& a = g_nav.areas[i];
        if (part[i] != best || NavAreaHurts((int)i) || InHurtZone(a.center) || (a.attr & (NAV_JUMP | NAV_CROUCH)))
            continue;
        if (a.hi[0] - a.lo[0] < HOLD_MIN_SIZE || a.hi[1] - a.lo[1] < HOLD_MIN_SIZE)
            continue;
        int around = 0;
        float zSum = 0;
        int zN = 0;
        for (size_t j = 0; j < n; j++)
        {
            float d = Len2D(g_nav.areas[j].center - a.center);
            if (d < 350.0f && fabsf(g_nav.areas[j].center.z - a.center.z) < 120.0f)
                around++;
            if (d < 1000.0f)
            {
                zSum += g_nav.areas[j].center.z;
                zN++;
            }
        }
        float deg = (float)links[i].size() / 2.0f; // (each link counted from both ends)
        float height = zN ? a.center.z - zSum / zN : 0;
        float score = (deg <= 1.5f ? 2.0f : deg <= 2.5f ? 1.2f : deg <= 3.5f ? 0.5f : 0.0f) +
                      (std::max)(-1.0f, (std::min)(2.0f, height / 120.0f)) - around / 12.0f;
        cands.push_back({ (int)i, score });
    }
    // where recorded players held out on this map (2026-12-14: Bin\botassist_nav\<map>.spots, "hold x y z seconds" lines,
    // the longest held first; tools/botassist/gen_trails.py makes them from the play data shared in the project's
    // thread): the area nearest each one goes before every spot picked from the mesh's shape, in the file's order, so
    // the first groups hold where people do. One the mesh's main part doesn't reach (a box only a jump leads onto) is
    // left out.
    int learned = 0, learnedRead = 0;
    {
        std::string path = NavToolsDir() + g_nav.map + ".spots";
        if (FILE* f = fopen(path.c_str(), "r"))
        {
            char line[128];
            V3 p;
            float secs;
            while (fgets(line, sizeof(line), f))
            {
                if (sscanf(line, "hold %f %f %f %f", &p.x, &p.y, &p.z, &secs) != 4)
                    continue;
                Cand* nearest = nullptr;
                float nearestD = HOLD_LEARNED_NEAR;
                for (Cand& c : cands)
                {
                    V3 at = g_nav.areas[c.area].center;
                    float d = Len2D(at - p);
                    if (d < nearestD && fabsf(at.z - p.z) < 70.0f && c.score < 50.0f)
                    {
                        nearestD = d;
                        nearest = &c;
                    }
                }
                if (nearest)
                {
                    nearest->score = 100.0f - (float)learnedRead; // before the mesh's own, in the file's order
                    learned++;
                }
                learnedRead++;
            }
            fclose(f);
            Log("holdout: %s: %d of %d places where players held out are on the mesh; the bots' groups take them first",
                path.c_str(), learned, learnedRead);
        }
    }
    std::sort(cands.begin(), cands.end(), [](const Cand& x, const Cand& y) { return x.score > y.score; });
    // the Defend points a player put on the map (the navigation mesh editor, poi_add defend; 2026-12-23) come first, also
    // where only a ladder leads (the roof of cs_assault isn't in the mesh's main part)
    for (const Poi& p : g_pois)
    {
        if (p.kind != POI_DEFEND || (int)g_holdSpots.size() >= HOLD_SPOTS)
            continue;
        int area = AreaAt(p.pos + V3{ 0, 0, 36 });
        std::vector<V3> way;
        if (area < 0 || g_holdMain.empty() || !FindPath(g_nav.areas[g_holdMain[g_holdMain.size() / 2]].center + V3{ 0, 0, 36 }, p.pos + V3{ 0, 0, 36 }, way))
        {
            Log("holdout: no way to the point to defend at (%.0f %.0f %.0f): not used", p.pos.x, p.pos.y, p.pos.z);
            continue;
        }
        HoldSpot s;
        s.at = p.pos;
        s.area = area;
        s.stand = HintPlaces(p, (std::min)(p.radius, HOLD_RADIUS), (std::max)(p.bots, 2));
        s.bad.assign(s.stand.size(), 0);
        s.want = p.bots;
        g_holdSpots.push_back(s);
    }
    int shut = 0; // places left out for the passage they'd shut
    for (const Cand& c : cands)
    {
        V3 at = g_nav.areas[c.area].center;
        bool apart = true;
        for (auto& s : g_holdSpots)
            apart = apart && Len2D(s.at - at) >= (c.score >= 50.0f ? HOLD_LEARNED_APART : HOLD_SEPARATION);
        if (!apart)
            continue;
        HoldSpot s;
        s.at = at;
        s.area = c.area;
        // the places: points inside the spot's areas (every HOLD_PLACE_STEP, HOLD_PLACE_INSET from their edges, on the
        // floor), nearest its middle first, each HOLD_PLACE_GAP from the others (side by side points put the group
        // shoulder to shoulder). The areas' middles alone gave de_dust's spots 1 or 2 places for groups of 5: the others
        // walked onto a place a bot already stood on, and pushed into it.
        std::vector<V3> inSpot;
        for (size_t j = 0; j < n; j++)
        {
            const NavArea& b = g_nav.areas[j];
            if (part[j] != best || NavAreaHurts((int)j) || Len2D(b.center - at) > HOLD_RADIUS + 400.0f)
                continue;
            for (auto& xy : GridPoints(b.lo[0], b.lo[1], b.hi[0], b.hi[1], HOLD_PLACE_STEP, HOLD_PLACE_INSET))
            {
                V3 q{ xy.first, xy.second, AreaZ(b, xy.first, xy.second) };
                if (Len2D(q - at) < HOLD_RADIUS && fabsf(q.z - at.z) < 60.0f)
                    inSpot.push_back(q);
            }
        }
        std::sort(inSpot.begin(), inSpot.end(), [&](const V3& x, const V3& y) { return Len2D(x - at) < Len2D(y - at); });
        for (const V3& q : inSpot) // (SpreadPoints' way, looking only at the ones that would be taken)
        {
            if ((int)s.stand.size() >= HOLD_PLACES_MAX)
                break;
            bool clear = true;
            for (const V3& k : s.stand)
                clear = clear && Len2D(k - q) >= HOLD_PLACE_GAP;
            if (!clear)
                continue;
            if (HoldShutsWay(q))
                shut++;
            else
                s.stand.push_back(q);
        }
        if (s.stand.empty() && !inSpot.empty())
            continue; // all of it is a passage: no place to hold
        if (s.stand.empty())
            s.stand.push_back(g_nav.areas[c.area].center);
        s.bad.assign(s.stand.size(), 0);
        g_holdSpots.push_back(s);
        if ((int)g_holdSpots.size() >= HOLD_SPOTS)
            break;
    }
    std::string list;
    for (auto& s : g_holdSpots)
    {
        char b[64];
        snprintf(b, sizeof(b), "%s(%.0f %.0f %.0f) %d places", list.empty() ? "" : ", ", s.at.x, s.at.y, s.at.z,
                 (int)s.stand.size());
        list += b;
    }
    Log("holdout: %d spots on %s for the human bots' groups: %s; %d places left out, they'd shut a passage", (int)g_holdSpots.size(),
        g_nav.map.c_str(), list.c_str(), shut);
}

static int HoldSpotsInUse()
{
    int humans = 0;
    for (const ZfPlayer& pl : ZfPlayers())
        humans += !pl.zombie;
    int k = (humans + HOLD_GROUP - 1) / HOLD_GROUP;
    k = (std::max)(2, (std::min)(6, k));
    // a player's points: all of them, and the map's own spots for the humans they leave over
    int wanted = 0, points = 0;
    for (auto& s : g_holdSpots)
        if (s.want)
            points++, wanted += s.want;
    if (points)
        k = points + (humans > wanted ? (std::min)(6, (humans - wanted + HOLD_GROUP - 1) / HOLD_GROUP) : 0);
    if (!g_roomOpts.groups)
        k = 1; // the room's option: no groups, every human bot holds the best spot
    return (std::min)(k, (int)g_holdSpots.size());
}

// the living human bots holding each spot
static std::vector<int> HoldMembers(void* except = nullptr)
{
    std::vector<int> count(g_holdSpots.size(), 0);
    for (const ZfPlayer& pl : ZfPlayers())
    {
        if (pl.zombie || pl.e == except)
            continue;
        auto it = g_holdBots.find(pl.e);
        if (it != g_holdBots.end() && it->second.spot >= 0 && it->second.spot < (int)count.size())
            count[it->second.spot]++;
    }
    return count;
}

// A place nobody gets to: a wall inside its area of the mesh. The way there is then a straight line into the wall, and
// there's no link to mark as blocked, so the bot jumped at it for good (the play data of 2026-12-19, modes 14, 45 and 58:
// cs_assault (-1606 2780), on the other side of the wall from its places at (-1670 2911): 45 bots, one of them 828 s).
static bool HoldSpotBad(const HoldSpot& s)
{
    for (char b : s.bad)
        if (!b)
            return false;
    return true;
}

static void HoldAssign(void* bot, HoldBot& h, bool join, int avoid = -1)
{
    int k = HoldSpotsInUse();
    if (k <= 0)
    {
        h.spot = -1;
        return;
    }
    std::vector<int> count = HoldMembers(bot);
    int humans = 1;
    for (int c : count)
        humans += c;
    int cap = (humans + k - 1) / k;
    V3 me = Origin(bot);
    int pick = -1;
    float bestCost = 1e30f;
    for (int i = 0; i < k; i++)
    {
        float cost = join ? -1000.0f * count[i] + Len2D(g_holdSpots[i].at - me) * 0.1f // the biggest group left
                          : Len2D(g_holdSpots[i].at - me) + (count[i] >= cap ? 4000.0f * (count[i] - cap + 1) : 0.0f);
        if (g_holdSpots[i].want && !join)
            cost += count[i] < g_holdSpots[i].want ? -20000.0f : 8000.0f; // a player's point: filled first, and no further
        if (HoldSpotBad(g_holdSpots[i]))
            cost += 100000.0f;
        if ((join && (count[i] == 0 || i == h.spot)) || i == avoid)
            continue;
        if (cost < bestCost)
        {
            bestCost = cost;
            pick = i;
        }
    }
    if (pick < 0)
        return;
    int was = h.spot;
    h.spot = pick;
    // the place none of the group stands on: "the next number" (count[pick]) put a bot that joined on the place of one
    // still there once an earlier one was infected
    std::vector<int> taken;
    int places = (int)g_holdSpots[pick].stand.size();
    for (const ZfPlayer& pl : ZfPlayers())
    {
        if (pl.zombie || pl.e == bot)
            continue;
        auto it = g_holdBots.find(pl.e);
        if (it != g_holdBots.end() && it->second.spot == pick && !it->second.roam && places > 0)
            taken.push_back(it->second.place % places);
    }
    for (int i = 0; i < places; i++)
        if (g_holdSpots[pick].bad[i])
            taken.insert(taken.end(), 32, i); // (more than any place can have: the last ones taken)
    h.place = LeastUsedPlace(taken, places);
    static int reports = 0;
    if (reports++ < 80)
        Log("holdout: bot '%s' %s spot %d (%.0f %.0f), %d humans there with it, %d spots in use",
            String(F<int>(Vars(bot), EV_NETNAME)), join && was >= 0 ? "alone: joins" : "holds", pick, g_holdSpots[pick].at.x,
            g_holdSpots[pick].at.y, count[pick] + 1, k);
}

// a new life: a walker if there are fewer than there should be, else a spot
static void HoldNewLife(void* bot, HoldBot& h)
{
    int humans = 0, walkers = 0;
    for (const ZfPlayer& pl : ZfPlayers())
    {
        if (pl.zombie)
            continue;
        humans++;
        auto it = g_holdBots.find(pl.e);
        walkers += pl.e != bot && it != g_holdBots.end() && it->second.roam;
    }
    int want = humans >= HOLD_ROAM_FROM && g_roomOpts.walkers ? (std::max)(1, humans / HOLD_ROAM_PER) : 0;
    h.roam = walkers < want && !g_holdMain.empty();
    h.roamUntil = 0;
    if (!h.roam)
    {
        HoldAssign(bot, h, false);
        return;
    }
    h.spot = -1;
    static int reports = 0;
    if (reports++ < 40)
        Log("holdout: bot '%s' walks the map alone (%d of %d walkers, %d humans)", String(F<int>(Vars(bot), EV_NETNAME)),
            walkers + 1, want, humans);
}

// a zombie in sight within HOLD_DANGER whose direction is within HOLD_DANGER_CONE degrees of the way
static const float HOLD_DANGER = 900.0f, HOLD_DANGER_CONE = 50.0f, HOLD_BLOCKED_TIME = 5.0f;
static bool HoldZombieAhead(void* bot, V3 me, float moveYaw)
{
    V3 eye = Eye(bot);
    for (const ZfPlayer& pl : ZfPlayers())
        if (pl.zombie && Len(pl.at - me) < HOLD_DANGER && fabsf(AngleDiff(YawOf(pl.at - me), moveYaw)) < HOLD_DANGER_CONE &&
            ZfSees(bot, eye, pl.e))
            return true;
    return false;
}

// to a place on foot (path, ledges, getting unstuck); false: a drop ahead, the stock AI moves it. blocked: zombies in
// the way, it stands (and shoots: ZombieAwareAim) instead of walking into them
static bool HoldWalk(void* bot, BotState& st, float viewYaw, V3 place, float speed, float& fwd, float& side,
                     unsigned short& buttons, bool* blocked = nullptr)
{
    float now = Now();
    V3 me = Origin(bot), wp;
    if (!NextWaypoint(bot, st, me, place, 40.0f, wp))
        wp = place;
    float moveYaw = WalkYaw(bot, me, YawOf(wp - me), 40.0f);
    if (blocked)
        *blocked = HoldZombieAhead(bot, me, moveYaw);
    if (blocked && *blocked && F<int>(Vars(bot), EV_MOVETYPE) != MOVETYPE_FLY)
    {
        fwd = side = 0;
        buttons &= ~IN_JUMP;
        return true;
    }
    bool onLadder = F<int>(Vars(bot), EV_MOVETYPE) == MOVETYPE_FLY;
    bool ladderActive = onLadder || st.climbing || now < st.ladderWaitUntil || now < st.exitHoldUntil || now < st.climbDismountUntil;
    if (!ladderActive && DropAhead(bot, me, moveYaw, 72.0f, HURT_DROP_MAX))
        return false;
    if (!ladderActive && LedgeAhead(bot, me, moveYaw) && !DropAhead(bot, me, moveYaw, 120.0f, FLEE_FREE_DROP))
        buttons |= IN_JUMP;
    if (now < st.ladderWaitUntil || Len2D(me - st.lastPos) > 24.0f || (onLadder && fabsf(me.z - st.lastPos.z) > 24.0f))
    {
        st.lastPos = me;
        st.lastProgress = now;
    }
    else if (now - st.lastProgress > 1.5f)
    {
        st.lastProgress = now;
        st.nextRepath = 0;
        if (!ladderActive)
            buttons |= IN_JUMP;
    }
    float rel = (moveYaw - viewYaw) / RAD;
    fwd = cosf(rel) * speed;
    side = -sinf(rel) * speed;
    return true;
}

static bool HoldRoam(void* bot, BotState& st, HoldBot& h, float viewYaw, float& fwd, float& side, unsigned short& buttons)
{
    float now = Now();
    V3 me = Origin(bot);
    if (now >= h.roamUntil || Len2D(h.roamGoal - me) < 80.0f)
    {
        for (int k = 0; k < 40; k++)
        {
            V3 at = g_nav.areas[g_holdMain[rand() % g_holdMain.size()]].center;
            float d = Len2D(at - me);
            if (d >= HOLD_ROAM_MIN && d <= HOLD_ROAM_MAX && !InHurtZone(at) && (k > 30 || !HoldZombieAhead(bot, me, YawOf(at - me))))
            {
                h.roamGoal = at;
                break;
            }
        }
        h.roamUntil = now + HOLD_ROAM_TIME;
        DLog("holdout: walker '%s' goes to (%.0f %.0f), %.0f u away", String(F<int>(Vars(bot), EV_NETNAME)), h.roamGoal.x,
             h.roamGoal.y, Len2D(h.roamGoal - me));
    }
    bool blocked = false;
    if (!HoldWalk(bot, st, viewYaw, h.roamGoal, 230.0f, fwd, side, buttons, &blocked))
    {
        h.roamUntil = 0; // another place
        return false;
    }
    if (blocked)
        h.roamUntil = 0; // zombies that way: somewhere else
    return true;
}

static bool HoldoutAtSpot(void* bot)
{
    auto it = g_holdBots.find(bot);
    if (it == g_holdBots.end() || it->second.spot < 0 || it->second.spot >= (int)g_holdSpots.size())
        return false;
    return Len2D(Origin(bot) - g_holdSpots[it->second.spot].at) < HOLD_RADIUS;
}

// the spot this bot holds and is at (CrowdReport), -1 none: walking there, walking the map alone, another mode
static int HoldoutSpotOf(void* bot)
{
    if (!HoldoutMode() || g_holdLevel != g_nav.level || !HoldoutAtSpot(bot))
        return -1;
    return g_holdBots.find(bot)->second.spot;
}

static float HoldoutFleeRange(void* bot, float normal)
{
    return HoldoutAtSpot(bot) ? HOLD_FLEE : normal;
}

static bool HoldoutMove(void* bot, BotState& st, float viewYaw, float& fwd, float& side, unsigned short& buttons, bool& handled)
{
    handled = false;
    if (g_holdLevel != g_nav.level)
        HoldPickSpots();
    unsigned char* p = (unsigned char*)PrivateOf(bot);
    if (p && Readable(p, 0x2170) && p[0x2166])
    {
        // a zombie now: its spot and place are free (they counted for its group till its next life as a human, so the
        // groups and places of a new round started from the last round's)
        auto it = g_holdBots.find(bot);
        if (it != g_holdBots.end())
        {
            it->second.spot = -1;
            it->second.roam = false;
        }
    }
    if (g_holdSpots.size() < 2 || !p || !Readable(p, 0x2170) || p[0x2166] || st.ordered)
        return false;
    handled = true; // (the single-group regrouping isn't used in these modes)
    HoldBot& h = g_holdBots[bot];
    float now = Now();
    if (st.newLife || (!h.roam && (h.spot < 0 || h.spot >= (int)g_holdSpots.size())))
        HoldNewLife(bot, h);
    if (h.roam)
        return HoldRoam(bot, st, h, viewYaw, fwd, side, buttons);
    if (now >= h.nextCheck)
    {
        h.nextCheck = now + 3.0f;
        if (!g_holdSpots[h.spot].want && HoldoutAtSpot(bot) && HoldMembers(bot)[h.spot] == 0)
            HoldAssign(bot, h, true); // its group is gone
    }
    if (h.spot < 0)
        return false;
    const HoldSpot& s = g_holdSpots[h.spot];
    V3 me = Origin(bot);
    V3 place = s.stand[h.place % s.stand.size()];
    float d = Len2D(place - me);
    if (d < 48.0f && fabsf(place.z - me.z) < 64.0f && F<int>(Vars(bot), EV_MOVETYPE) != MOVETYPE_FLY /* not on a ladder yet */)
    {
        // holding: the stock AI aims and shoots. Not its jumps: it wants to walk, finds itself in the same place and jumps
        // to get unstuck (play data of 2026-12-20: 70 % of the time bots held a place they were hopping on it, a third of
        // it in the air, missing)
        fwd = side = 0;
        buttons &= ~IN_JUMP;
        st.climbFails = 0;
        return true;
    }
    // inside its spot: no running (it may be shooting)
    float speed = Len2D(s.at - me) < HOLD_RADIUS ? 150.0f : 250.0f;
    bool blocked = false;
    if (!HoldWalk(bot, st, viewYaw, place, speed, fwd, side, buttons, Len2D(s.at - me) < HOLD_RADIUS ? nullptr : &blocked))
        return false;
    bool falls = st.climbFails >= HOLD_FALLS; // it keeps falling off the ladder there
    if (falls || (st.navStuck >= HOLD_STUCK && d < HOLD_RADIUS + 200.0f && !PlayerInTheWay(bot, me, place)))
    {
        st.climbFails = 0;
        // (NavProgress: 1.5 s each without moving 64 u) the world's in the way: that place is out for the map
        int i = h.place % (int)s.stand.size(), was = h.spot;
        g_holdSpots[was].bad[i] = 1;
        st.navStuck = 0;
        st.path.clear();
        HoldAssign(bot, h, false, HoldSpotBad(s) ? was : -1);
        static int reports = 0;
        if (reports++ < 60)
            Log("holdout: bot '%s' at (%.0f %.0f %.0f) can't get to place (%.0f %.0f %.0f) of spot %d: not used again, now spot %d",
                String(F<int>(Vars(bot), EV_NETNAME)), me.x, me.y, me.z, place.x, place.y, place.z, was, h.spot);
        return true;
    }
    if (!blocked)
        h.blockedSince = -1;
    else if (h.blockedSince < 0 || now < h.blockedSince)
        h.blockedSince = now;
    else if (now - h.blockedSince > HOLD_BLOCKED_TIME)
    {
        // the way stays full of zombies: another spot (the nearest that isn't this one)
        h.blockedSince = -1;
        int was = h.spot;
        HoldAssign(bot, h, false, was);
        static int reports = 0;
        if (h.spot != was && reports++ < 40)
            Log("holdout: bot '%s' can't reach spot %d (zombies in the way): spot %d", String(F<int>(Vars(bot), EV_NETNAME)),
                was, h.spot);
    }
    if (now >= h.nextLog)
    {
        h.nextLog = now + 15.0f;
        DLog("holdout: bot '%s' walks to spot %d, %.0f u away", String(F<int>(Vars(bot), EV_NETNAME)), h.spot, d);
    }
    return true;
}
