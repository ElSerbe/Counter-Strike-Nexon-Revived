// botassist: round a corner the path cuts. A path's points lie on the edges between the mesh's areas, and an area can be wider than
// what a body fits in: the top of ZM_abyss2's ladder is one area with a doorway 24 u wide in the middle, and the straight way to
// the next point ran into the wall beside it (the event of 2026-12-28: 22 bots, 3000 bot-seconds there); at the foot of
// cs_backalley's ladder a pane stands between the bot and the side it's climbed on (1000 bot-seconds). A bot that gets no nearer to
// its waypoint while its body doesn't fit the straight way looks for the way on a small grid around itself, and goes by its corners.
// Part of botassist.cpp (NextWaypoint).
static const float CS_NEAR = 260.0f;    // of the waypoint: further away it's another matter
static const float CS_WAIT = 0.6f;      // no nearer for this long
static const float CS_GAIN = 8.0f;      // nearer: by this much
static const float CS_REACH = 7.0f;     // at the place
static const float CS_KEEP = 1.6f;      // seconds each place is walked to at most
static const float CS_CELL = 12.0f;     // the grid of places tried around the bot
static const int CS_SIDE = 11, CS_WIDE = 2 * CS_SIDE + 1; // cells each way
static float g_csNext = 0;              // one search at a time: bots stuck together don't all look in the same frame

// the body goes straight from one place to the other. BodyClear lifts it to pass over steps, and crouched in a duct there's no room for
// that: it takes a line then, which sees no walls beside it (the top of ZM_abyss2's ladder). Here the crouched body at its own height
static bool CsFits(void* bot, V3 from, V3 to)
{
    if (!(F<int>(Vars(bot), EV_FLAGS) & 0x4000 /* FL_DUCKING */))
        return BodyClear(bot, from, to);
    bool seen = false;
    for (float lift : { 1.0f, 8.0f, 16.0f }) // (over a kerb)
    {
        TraceResult tr;
        HullLine(V3{ from.x, from.y, from.z + lift }, V3{ to.x, to.y, from.z + lift }, 1, bot, tr);
        if (tr.fStartSolid || tr.fAllSolid)
            continue;
        if (tr.flFraction >= 0.99f)
            return true;
        seen = true;
    }
    return !seen && BodyClear(bot, from, to);
}

// the way on a small grid around the bot to the first place from where the body fits straight to `body`: its corners only
static bool CornerWay(void* bot, V3 pos, V3 body, std::vector<V3>& way)
{
    static float cost[CS_WIDE][CS_WIDE];
    static short from[CS_WIDE][CS_WIDE];
    static bool done[CS_WIDE][CS_WIDE];
    for (int y = 0; y < CS_WIDE; y++)
        for (int x = 0; x < CS_WIDE; x++)
            cost[y][x] = 1e9f, from[y][x] = -1, done[y][x] = false;
    auto at = [&](int x, int y) { return V3{ pos.x + (x - CS_SIDE) * CS_CELL, pos.y + (y - CS_SIDE) * CS_CELL, pos.z }; };
    std::vector<std::pair<float, int>> open{ { Len2D(body - pos), CS_SIDE * CS_WIDE + CS_SIDE } }; // a heap, the least first
    auto later = [](const std::pair<float, int>& a, const std::pair<float, int>& b) { return a.first > b.first; };
    cost[CS_SIDE][CS_SIDE] = 0;
    int goal = -1, tight = -1; // tight: the way on from there grazes a corner, where a body sticks
    while (!open.empty() && goal < 0)
    {
        std::pop_heap(open.begin(), open.end(), later);
        int c = open.back().second, x = c % CS_WIDE, y = c / CS_WIDE;
        open.pop_back();
        if (done[y][x])
            continue;
        done[y][x] = true;
        V3 p = at(x, y);
        if (tight >= 0 && cost[y][x] > cost[tight / CS_WIDE][tight % CS_WIDE] + 40.0f)
            break;
        V3 end{ body.x, body.y, p.z };
        if (c != CS_SIDE * CS_WIDE + CS_SIDE && CsFits(bot, p, end))
        {
            float yaw = YawOf(end - p);
            V3 beside = YawDir(yaw + 90.0f) * 4.0f;
            if (CsFits(bot, p + beside, end) && CsFits(bot, p - beside, end))
            {
                goal = c;
                break;
            }
            if (tight < 0)
                tight = c;
        }
        for (int d = 0; d < 8; d++)
        {
            static const int DX[8] = { 1, -1, 0, 0, 1, 1, -1, -1 }, DY[8] = { 0, 0, 1, -1, 1, -1, 1, -1 };
            int nx = x + DX[d], ny = y + DY[d];
            if (nx < 0 || ny < 0 || nx >= CS_WIDE || ny >= CS_WIDE || done[ny][nx])
                continue;
            float to = cost[y][x] + CS_CELL * (d < 4 ? 1.0f : 1.4142f);
            V3 q = at(nx, ny);
            if (to >= cost[ny][nx] || !CsFits(bot, p, q))
                continue;
            TraceResult tr; // with floor under it that hurts nobody
            if (Trace(q, q - V3{ 0, 0, 72 }, bot, 1, tr) || InHurtZone(V3{ q.x, q.y, tr.vecEndPos[2] + 8.0f }, 0.0f))
                continue;
            // right beside a wall or a doorway's frame costs more: the body sticks to it there
            for (int k = 0; k < 4; k++)
                if (!CsFits(bot, q, q + V3{ DX[k] * 4.0f, DY[k] * 4.0f, 0 }))
                {
                    to += CS_CELL * 2.0f;
                    break;
                }
            if (to >= cost[ny][nx])
                continue;
            cost[ny][nx] = to;
            from[ny][nx] = (short)c;
            open.push_back({ to + Len2D(body - q), ny * CS_WIDE + nx });
            std::push_heap(open.begin(), open.end(), later);
        }
    }
    if (goal < 0)
        goal = tight;
    if (goal < 0)
        return false;
    std::vector<V3> cells;
    for (int c = goal; c >= 0 && c != CS_SIDE * CS_WIDE + CS_SIDE; c = from[c / CS_WIDE][c % CS_WIDE])
        cells.push_back(at(c % CS_WIDE, c / CS_WIDE));
    std::reverse(cells.begin(), cells.end());
    way.clear();
    V3 last = pos;
    for (size_t i = 0; i < cells.size(); i++) // a place is a corner when the one after it can't be walked to straight
        if (i + 1 == cells.size() || !CsFits(bot, last, cells[i + 1]) || !FloorAlong(bot, last, cells[i + 1]))
        {
            way.push_back(cells[i]);
            last = cells[i];
        }
    return true;
}

// the point to walk to instead of the waypoint `body` (where the body stands there), or false: the waypoint itself
static bool CornerStep(void* bot, BotState& st, V3 pos, V3 body, bool grounded, float now, V3& out)
{
    float dist = Len2D(body - pos);
    bool same = Len2D(st.cornerFor - body) < 4.0f;
    if (!st.cornerWay.empty())
    {
        if (Len2D(st.cornerWay.front() - pos) <= CS_REACH)
        {
            st.cornerWay.erase(st.cornerWay.begin());
            st.cornerUntil = now + CS_KEEP;
        }
        // (to the last place, also when the waypoint can be seen before: that line grazes the corner, and the body stuck to it)
        if (same && !st.cornerWay.empty() && now < st.cornerUntil && now > st.cornerUntil - CS_KEEP - 1.0f)
        {
            out = st.cornerWay.front();
            return true;
        }
        st.cornerWay.clear();
        st.cornerDone = now;
        st.cornerBest = dist;
        st.cornerSince = now;
        return false;
    }
    if (!same || dist < st.cornerBest - CS_GAIN || now < st.cornerSince)
    {
        st.cornerFor = body;
        st.cornerBest = dist;
        st.cornerSince = now;
        return false;
    }
    if (!g_TraceHull || !grounded || dist > CS_NEAR || dist < 28.0f || now - st.cornerSince < CS_WAIT || fabsf(body.z - pos.z) > 60.0f ||
        (now < g_csNext && now > g_csNext - 1.0f))
        return false;
    st.cornerSince = now; // looked for at most this often
    if (CsFits(bot, pos, V3{ body.x, body.y, pos.z }))
        return false;
    g_csNext = now + 0.05f;
    if (!CornerWay(bot, pos, body, st.cornerWay) || st.cornerWay.empty())
        return false;
    st.cornerUntil = now + CS_KEEP;
    static int told = 0;
    if (told++ < 30)
        Log("bot %d goes round a corner at %.0f %.0f %.0f: by %.0f %.0f (%d places) to its waypoint %.0f %.0f", st.slot, pos.x, pos.y, pos.z,
            st.cornerWay[0].x, st.cornerWay[0].y, (int)st.cornerWay.size(), body.x, body.y);
    out = st.cornerWay.front();
    return true;
}
