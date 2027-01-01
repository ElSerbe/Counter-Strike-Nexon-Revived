// "?way" in csnz_places (other_goals.inl): a way for something with wheels, from where the Terrorists come in to where the
// Counter-Terrorists do (Payload, other_payload.sma). It goes along the navigation mesh, but only where it can be pushed both ways: no
// ladders, no crouching, no ledges, and by the wide places before the narrow ones. The answer is "x y z;x y z;...", points of the
// floor, at most OM_WAY_MOST; between one and the next it goes straight. "none": the map has no such way.
static const int OM_WAY_MOST = 48;
static const float OM_WAY_STEP = 20.0f, OM_WAY_WIDE = 30.0f; // what the wheels go up; from its middle to a wall

// can it go straight from a to b (points of the floor)? The floor all along, and room at both sides
static bool OmWayStraight(V3 a, V3 b)
{
    V3 d = b - a;
    float len = Len2D(d);
    if (len < 1.0f)
        return true;
    V3 u{ d.x / len, d.y / len, 0 }, right{ -u.y, u.x, 0 };
    int steps = (std::max)(1, (int)ceilf(len / 20.0f));
    float z = a.z;
    V3 before[3];
    for (int i = 0; i <= steps; i++)
    {
        V3 p = a + u * (len * i / steps);
        TraceResult tr;
        Trace(V3{ p.x, p.y, z + 40.0f }, V3{ p.x, p.y, z - 60.0f }, nullptr, 1, tr);
        if (tr.flFraction >= 1.0f || tr.fStartSolid)
            return false;
        float floor = z + 40.0f - 100.0f * tr.flFraction;
        if (i && fabsf(floor - z) > OM_WAY_STEP)
            return false;
        z = floor;
        for (int s = 0; s < 3; s++)
        {
            V3 q = V3{ p.x, p.y, z + 40.0f } + right * (OM_WAY_WIDE * (s - 1));
            if (i && (!Trace(before[s], q, nullptr, 1, tr) || tr.fStartSolid))
                return false;
            before[s] = q;
        }
    }
    return fabsf(z - b.z) < 40.0f;
}

static std::string OmWayBetween(const std::vector<V3> (&spawns)[2]) // the Terrorists', the Counter-Terrorists'
{
    if (!g_nav.ok || g_nav.areas.empty())
        return "none";
    size_t n = min(g_nav.areas.size(), g_navBaseAreas ? g_navBaseAreas : g_nav.areas.size());
    // each side's end: the area of the starting point nearest to the middle of them all
    int end[2] = { -1, -1 };
    for (int s = 0; s < 2; s++)
    {
        V3 mid{};
        for (V3 p : spawns[s])
            mid = mid + p * (1.0f / spawns[s].size());
        float best = 1e9f;
        for (V3 p : spawns[s])
        {
            int a = AreaAt(p);
            if (a >= 0 && a < (int)n && Len(p - mid) < best)
                best = Len(p - mid), end[s] = a;
        }
    }
    if (end[0] < 0 || end[1] < 0 || end[0] == end[1])
    {
        Log("Other modes: no way with wheels on %s: a side has no starting points", g_nav.map.c_str());
        return "none";
    }
    struct Step
    {
        float cost = 1e30f;
        int from = -1;
        V3 gate{};
    };
    std::vector<Step> at(n);
    typedef std::pair<float, int> Node;
    std::priority_queue<Node, std::vector<Node>, std::greater<Node>> open;
    at[end[0]].cost = 0;
    open.push({ 0.0f, end[0] });
    while (!open.empty())
    {
        Node cur = open.top();
        open.pop();
        if (cur.first > at[cur.second].cost)
            continue;
        if (cur.second == end[1])
            break;
        const NavArea& a = g_nav.areas[cur.second];
        for (int d = 0; d < 4; d++)
            for (int nb : a.adj[d])
            {
                if (nb >= (int)n)
                    continue;
                const NavArea& b = g_nav.areas[nb];
                if ((b.attr & (NAV_CROUCH | NAV_JUMP)) || NavAreaHurts(nb) || std::find(b.adj[(d + 2) % 4].begin(), b.adj[(d + 2) % 4].end(), cur.second) == b.adj[(d + 2) % 4].end())
                    continue;
                V3 gate = Portal(cur.second, d, nb);
                if (fabsf(AreaZ(a, gate.x, gate.y) - gate.z) > OM_WAY_STEP)
                    continue;
                int k = d == 0 || d == 2 ? 0 : 1;
                float wide = min(a.hi[k], b.hi[k]) - max(a.lo[k], b.lo[k]);
                V3 from = cur.second == end[0] ? a.center : at[cur.second].gate;
                float cost = cur.first + Len(gate - from) * (wide < 50.0f ? 3.0f : wide < 90.0f ? 1.6f : 1.0f);
                if (cost < at[nb].cost)
                {
                    at[nb].cost = cost, at[nb].from = cur.second, at[nb].gate = gate;
                    open.push({ cost, nb });
                }
            }
    }
    if (at[end[1]].from < 0)
    {
        Log("Other modes: no way with wheels on %s from one side's start to the other's", g_nav.map.c_str());
        return "none";
    }
    std::vector<V3> way;
    auto middle = [](int i) {
        const NavArea& a = g_nav.areas[i];
        return V3{ a.center.x, a.center.y, AreaZ(a, a.center.x, a.center.y) };
    };
    way.push_back(middle(end[1]));
    for (int i = end[1]; at[i].from >= 0; i = at[i].from)
    {
        way.push_back(at[i].gate);
        way.push_back(middle(at[i].from)); // (the one after the gate, on the way back)
    }
    std::reverse(way.begin(), way.end());
    // as straight as it can go: from each point to the last one it reaches in a straight line
    std::vector<V3> out;
    size_t i = 0;
    int rough = 0;
    out.push_back(way[0]);
    while (i + 1 < way.size())
    {
        size_t to = i + 1;
        for (size_t j = min(way.size() - 1, i + 40); j > i + 1; j--)
            if (Len2D(way[j] - way[i]) < 1100.0f && OmWayStraight(way[i], way[j]))
            {
                to = j;
                break;
            }
        rough += to == i + 1 && !OmWayStraight(way[i], way[to]);
        out.push_back(way[to]);
        i = to;
    }
    float len = 0;
    for (size_t k = 1; k < out.size(); k++)
        len += Len(out[k] - out[k - 1]);
    if ((int)out.size() > OM_WAY_MOST || len < 900.0f)
    {
        Log("Other modes: the way with wheels on %s isn't one: %d points, %.0f units", g_nav.map.c_str(), (int)out.size(), len);
        return "none";
    }
    std::string text;
    for (V3 p : out)
    {
        char one[64];
        snprintf(one, sizeof(one), "%s%.0f %.0f %.0f", text.empty() ? "" : ";", p.x, p.y, p.z);
        text += one;
    }
    Log("Other modes: a way with wheels on %s: %d points, %.0f units, %d of its parts rough: %s", g_nav.map.c_str(), (int)out.size(), len, rough, text.c_str());
    return text;
}

static std::string OmWay()
{
    LoadNav();
    UpdateHurtZones();
    std::vector<V3> spawns[2];
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        const char* cls = ClassName(e);
        if (cls && !strcmp(cls, "info_player_deathmatch"))
            spawns[0].push_back(Origin(e));
        else if (cls && !strcmp(cls, "info_player_start"))
            spawns[1].push_back(Origin(e));
    });
    return OmWayBetween(spawns);
}
