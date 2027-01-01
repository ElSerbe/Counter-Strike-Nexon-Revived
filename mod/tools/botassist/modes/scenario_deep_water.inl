// ---------------------------------------------------------------- the co-op modes: deep water
// Rendezvous 3 is a platform in the sea, its boss a shark that swims around it and breaks its middle (#442). The bots went
// for the shark as for any monster: off the edge, down to the sea's floor and there until they drowned, never shooting.
//
//   - what's in deep water isn't gone to from dry ground: they look for a dry place near it, from where it's seen
//   - whoever is about to step or back off into deep water turns aside (unless the way of the mesh goes through it)
//   - whoever falls in swims to the closest ladder that goes up to dry ground, and climbs it
static const float DW_DEEP = 90.0f;          // this much water above a point: nobody stands there with the head out
static const float DW_LOOK = 9.0f;           // seconds it stays at a place (what swims goes around faster than anybody runs)
static const float DW_EDGE = 44.0f;          // from the edge: the water below is seen from there
static const float DW_REACH = 1300.0f;       // how far that place may be
static const float DW_APART = 90.0f;         // between two bots' places
static const float DW_SWIM = 250.0f;

struct DwBot
{
    float look = 0, guardAt = 0, outAt = 0, topUntil = 0;
    V3 spot{};
    bool has = false, told = false, guard = false;
    float guardYaw = 0;
    int ladder = -1;
};
static std::map<void*, DwBot> g_dwBots;

static bool DwDeep(V3 at)
{
    return InWaterAt(at) && InWaterAt(at + V3{ 0, 0, DW_DEEP });
}

// the places of the map with dry ground (once per map); none of them matters when it has no deep water
static std::vector<int> g_dwDry;
static bool DwMap()
{
    static int level = -1;
    static bool deep = false;
    if (level == g_nav.level || !g_nav.ok)
        return deep && level == g_nav.level;
    level = g_nav.level;
    g_dwDry.clear();
    g_dwBots.clear();
    int wet = 0;
    for (int i = 0; i < (int)g_nav.areas.size(); i++)
    {
        const V3 c = g_nav.areas[i].center + V3{ 0, 0, 20 };
        if (DwDeep(c))
            wet++;
        else if (!InWaterAt(c))
            g_dwDry.push_back(i);
    }
    deep = wet > 0 && !g_dwDry.empty();
    if (deep)
        Log("deep water: %d of the mesh's %d areas are down there: bots keep out of it, and get out when they fall in", wet, (int)g_nav.areas.size());
    return deep;
}

// from a place on, towards what's in the water, as far as there's floor: less DW_EDGE
static V3 DwEdge(void* bot, V3 at, V3 want)
{
    const float yaw = YawOf(want - at);
    V3 last = at;
    for (float s = 24.0f; s <= 960.0f; s += 24.0f)
    {
        TraceResult tr;
        const V3 p = at + YawDir(yaw) * s;
        if (!Trace(last, p, bot, 1, tr))
            return at + YawDir(yaw) * (std::max)(0.0f, s - 24.0f - 20.0f);
        if (Trace(p, p - V3{ 0, 0, 36.0f + 60.0f }, bot, 1, tr))
            return at + YawDir(yaw) * (std::max)(0.0f, s - 24.0f - DW_EDGE);
        last = p;
    }
    return at;
}

static void DwGoal(void* bot, BotState& st, V3 pos, V3& goal, float& arrive, bool& wantMove, float now)
{
    if (!CoopMode() || !DwMap() || InWaterAt(pos))
        return;
    void* prey = st.target ? st.target : st.threat;
    if (!(wantMove && DwDeep(goal)) && !(prey && !wantMove && DwDeep(Center(prey))))
        return;
    const V3 want = wantMove && DwDeep(goal) ? goal : Center(prey);
    DwBot& d = g_dwBots[bot];
    if (now >= d.look || d.look > now + DW_LOOK * 2 || !d.has)
    {
        d.look = now + DW_LOOK + (rand() % 100) / 100.0f;
        float best = 1e30f;
        V3 found{};
        for (int k = 0; k < 24 && !g_dwDry.empty(); k++)
        {
            const NavArea& a = g_nav.areas[g_dwDry[rand() % g_dwDry.size()]];
            V3 at = a.center + V3{ 0, 0, 36 };
            const float walk = Len(at - pos);
            if (walk > DW_REACH || fabsf(at.z - pos.z) > 200.0f)
                continue;
            at = DwEdge(bot, at, want);
            float cost = Len2D(want - at) * 0.5f + walk;
            for (auto& o : g_dwBots)
                if (o.first != bot && o.second.has && Len2D(o.second.spot - at) < DW_APART)
                    cost += 250.0f;
            if (cost >= best)
                continue;
            TraceResult tr;
            if (!Trace(at + V3{ 0, 0, 20 }, want, bot, 1, tr) && !(tr.pHit && tr.pHit == prey))
                cost += 500.0f;
            if (cost < best)
                best = cost, found = at;
        }
        if (best < 1e29f)
            d.spot = found, d.has = true;
    }
    if (!d.has)
    {
        wantMove = false;
        goal = pos;
        return;
    }
    goal = d.spot;
    arrive = 50.0f;
    wantMove = true;
}

// nothing to stand on that way, and deep water below
static bool DwFallsIn(void* bot, V3 pos, float yaw, float ahead)
{
    TraceResult tr;
    const V3 at = pos + YawDir(yaw) * ahead;
    if (!Trace(pos, at, bot, 1, tr))
        return false; // (a wall first)
    if (!Trace(at, at - V3{ 0, 0, 36.0f + 110.0f }, bot, 1, tr))
        return false;
    return DwDeep(at - V3{ 0, 0, 36.0f + 260.0f });
}

// its place in front of the ladder, on the side a body fits
static bool DwFoot(void* bot, const NavLadder& l, V3& foot, float& yawIn, float z)
{
    const V3 c = (l.lo + l.hi) * 0.5f;
    const bool alongX = l.hi.x - l.lo.x < l.hi.y - l.lo.y; // its thin axis
    for (float side : { 1.0f, -1.0f })
    {
        V3 at = c + (alongX ? V3{ side * 26.0f, 0, 0 } : V3{ 0, side * 26.0f, 0 });
        at.z = z;
        TraceResult tr{};
        V3 top{ at.x, at.y, l.hi.z + 30.0f }; // (free all the way up: the other side may be under what it leads to)
        g_TraceHull(&at.x, &top.x, 1, 1, bot, &tr);
        if (tr.fStartSolid || tr.fAllSolid || tr.flFraction < 0.99f)
            continue;
        foot = at;
        yawIn = YawOf(V3{ c.x - at.x, c.y - at.y, 0 });
        return true;
    }
    return false;
}

// the mesh's own way out of the water, and the bot on it (a path that isn't one is the goal itself, whatever is in between)
static bool DwPathOut(void* bot, const BotState& st, V3 pos)
{
    if (st.path.size() < 3 || st.pathIndex >= st.path.size() || InWaterAt(st.path.back() + V3{ 0, 0, 20 }))
        return false;
    const V3 next = st.path[st.pathIndex] + V3{ 0, 0, 36 };
    TraceResult tr;
    return Len(next - pos) < 400.0f && Trace(pos, next, bot, 1, tr);
}

static void DwStep(void* bot, BotState& st, float* aim, float& fwd, float& side, float& up, unsigned short& buttons, float now)
{
    if (!CoopMode() || !Alive(bot) || !DwMap())
        return;
    unsigned char* v = Vars(bot);
    const V3 pos = Origin(bot);
    DwBot& d = g_dwBots[bot];
    const auto go = [&](float yaw, float speed) {
        const float off = AngleDiff(yaw, aim[1]) / RAD;
        fwd = cosf(off) * speed;
        side = -sinf(off) * speed;
    };
    const bool onLadder = F<int>(v, 0x118 /* movetype */) == 5 /* FLY */;
    if (now < d.topUntil && d.topUntil < now + 2.0f) // at the ladder's top: on to the floor
    {
        aim[0] = 0;
        aim[1] = d.guardYaw;
        fwd = DW_SWIM, side = 0;
        buttons = (buttons & ~(IN_BACK | IN_MOVELEFT | IN_MOVERIGHT | IN_JUMP | IN_DUCK)) | IN_FORWARD;
        return;
    }
    const bool wet = F<int>(v, 0x1f0 /* waterlevel */) >= 2 && DwDeep(pos - V3{ 0, 0, 100 });
    const bool climbs = d.ladder >= 0 && d.ladder < (int)g_ladders.size() && pos.z < g_ladders[d.ladder].hi.z + 40.0f &&
                        Len2D((g_ladders[d.ladder].lo + g_ladders[d.ladder].hi) * 0.5f - pos) < 64.0f;
    if (wet || climbs || (d.ladder >= 0 && InWaterAt(pos - V3{ 0, 0, 30 })))
    {
        d.has = false;
        if (!climbs && DwPathOut(bot, st, pos))
            return;
        if (!climbs && (now >= d.outAt || d.outAt > now + 5.0f || d.ladder < 0))
        {
            d.outAt = now + 1.0f;
            float best = 1e30f;
            d.ladder = -1;
            for (size_t i = 0; i < g_ladders.size(); i++)
            {
                const NavLadder& l = g_ladders[i];
                const V3 c = (l.lo + l.hi) * 0.5f;
                V3 foot;
                float in;
                if (InWaterAt(V3{ c.x, c.y, l.hi.z + 30.0f }) || !InWaterAt(V3{ c.x, c.y, l.lo.z + 10.0f }) || !DwFoot(bot, l, foot, in, l.lo.z + 50.0f))
                    continue;
                float cost = Len(foot - pos);
                TraceResult tr;
                if (!Trace(pos, foot, bot, 1, tr))
                    cost += 800.0f;
                for (auto& o : g_dwBots) // (one at a time fits)
                    if (o.first != bot && o.second.ladder == (int)i)
                        cost += 250.0f;
                if (cost < best)
                    best = cost, d.ladder = (int)i;
            }
        }
        if (d.ladder < 0 || d.ladder >= (int)g_ladders.size())
        {
            up = DW_SWIM; // no way out that it knows of: at least its head out
            return;
        }
        const NavLadder& l = g_ladders[d.ladder];
        V3 foot;
        float in;
        if (!DwFoot(bot, l, foot, in, l.lo.z + 50.0f))
            return;
        static int reports = 0;
        if (!d.told && reports++ < 20)
            Log("deep water: '%s' fell in at (%.0f %.0f %.0f): to the ladder at (%.0f %.0f), %.0f u", String(F<int>(v, EV_NETNAME)), pos.x, pos.y, pos.z,
                foot.x, foot.y, Len(foot - pos));
        d.told = true;
        buttons &= ~(IN_ATTACK | IN_ATTACK2 | IN_BACK | IN_MOVELEFT | IN_MOVERIGHT | IN_JUMP | IN_DUCK | IN_FORWARD);
        const float off = Len2D(foot - pos);
        if (onLadder || (off < 40.0f && pos.z > l.lo.z))
        {
            aim[0] = pos.z < l.hi.z + 30.0f ? -70.0f : 0.0f; // (v_angle: up)
            aim[1] = in;
            fwd = DW_SWIM, side = 0, up = onLadder ? 0 : DW_SWIM;
            buttons |= IN_FORWARD;
            if (pos.z - 36.0f > l.hi.z - 12.0f)
            {
                d.topUntil = now + 0.7f;
                d.guardYaw = in;
                d.ladder = -1;
                d.told = false;
            }
            return;
        }
        const V3 to = foot - pos;
        aim[0] = 0;
        aim[1] = YawOf(to);
        fwd = off > 24.0f ? DW_SWIM : off * 6.0f;
        side = 0;
        up = (std::max)(-DW_SWIM, (std::min)(DW_SWIM, to.z * 4.0f));
        // something in its way: under it or over it
        if (Len2D(Vec((float*)(v + EV_VELOCITY))) < 30.0f && off > 48.0f)
            up = (int)(now / 1.5f) % 2 ? -DW_SWIM : DW_SWIM;
        return;
    }
    d.ladder = -1;
    d.told = false;
    if (onLadder || !(fabsf(fwd) + fabsf(side) > 20.0f))
        return;
    // dry: not into it by itself
    if (!st.path.empty() && st.pathIndex < st.path.size() && DwDeep(st.path[st.pathIndex] + V3{ 0, 0, 20 }))
        return;
    const float yaw = aim[1] - atan2f(side, fwd) * RAD;
    const float speed = sqrtf(fwd * fwd + side * side);
    if (now >= d.guardAt || d.guardAt > now + 1.0f)
    {
        d.guardAt = now + 0.1f;
        const float ahead = 40.0f + Len2D(Vec((float*)(v + EV_VELOCITY))) * 0.2f;
        d.guard = DwFallsIn(bot, pos, yaw, ahead);
        if (d.guard)
        {
            d.guardYaw = NAN;
            for (float t : { 40.0f, -40.0f, 75.0f, -75.0f, 110.0f, -110.0f, 150.0f, -150.0f, 180.0f })
                if (!DwFallsIn(bot, pos, yaw + t, ahead))
                {
                    d.guardYaw = yaw + t;
                    break;
                }
        }
    }
    if (!d.guard)
        return;
    buttons &= ~IN_JUMP;
    if (d.guardYaw != d.guardYaw)
        fwd = side = 0;
    else
        go(d.guardYaw, speed);
}
