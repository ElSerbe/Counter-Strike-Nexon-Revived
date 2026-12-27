// botassist: the ends of the drawn and learned links that are just off the mesh. Included by botassist.cpp after BuildLinkAreas,
// which gives each of them a small area of its own: with nothing beside it, so a link that ended there led nowhere and one that
// began there was never taken. A player's recording is full of them, a step past the last floor the mesh knows (#361,
// ze_bloodcastle: everybody crawls through a window to the button of the second gate, one link up to its sill, one through it,
// one off it, and none of the three touched another: the bots stood before that gate for good; 263 of the 404 links learned on
// the escape maps had such an end). Here each one is joined to the floor and to the other ends around it, when a body goes
// from one to the other in the map as it is now:
//   - at one height (a step at most): both ways, standing or crouching;
//   - down from it: one way, walking off.
static const float LJ_REACH = 72.0f, LJ_STEP = 18.0f, LJ_DOWN = 100.0f;
static const int LJ_FLOORS = 3; // the nearest floors tried for each end

static bool LjFree(V3 a, V3 b, int hull)
{
    TraceResult tr;
    memset(&tr, 0, sizeof(tr));
    g_TraceHull(&a.x, &b.x, 1, hull, nullptr, &tr);
    return !tr.fStartSolid && !tr.fAllSolid && tr.flFraction >= 1.0f;
}

// a floor within reach of the feet, straight down
static bool LjFloor(V3 feet)
{
    TraceResult tr;
    HullLine(V3{ feet.x, feet.y, feet.z + 19.0f }, V3{ feet.x, feet.y, feet.z - 6.0f }, 1, nullptr, tr); // (crouched: its feet are 18 below)
    return !tr.fAllSolid && tr.flFraction < 1.0f;
}

// from p's feet to q's: LINK_WALK, LINK_CROUCH, or -1 when no body fits
static int LjWay(V3 p, V3 q)
{
    float z = (std::max)(p.z, q.z);
    static const float feetOf[2] = { 38.0f, 20.0f };
    for (int c = 0; c < 2; c++)
        if (LjFree(V3{ p.x, p.y, z + feetOf[c] }, V3{ q.x, q.y, z + feetOf[c] }, c ? HULL_DUCK : 1))
            return c ? LINK_CROUCH : LINK_WALK;
    return -1;
}

static void LjAdd(int a, int b, int kind, bool oneway)
{
    NavLink k;
    k.a = a, k.b = b, k.kind = kind, k.oneway = oneway, k.cost = 24.0f;
    k.made = k.joint = true;
    g_links.push_back(k);
}

static void JoinLinkPoints()
{
    if (!g_TraceHull || g_linkPoints.empty())
        return;
    size_t points = g_linkPoints.size(), links = g_links.size();
    std::set<int> done; // (the areas are built again when a ladder or a link is drawn: once is enough)
    for (auto& k : g_links)
        if (k.joint)
            done.insert(k.a);
    auto loose = [](const NavLinkPoint& p) { return !p.made && p.area >= 0 && (g_nav.areas[p.area].id >> 28) == 0xE; };
    int level = 0, down = 0, between = 0, ends = 0;
    for (size_t i = 0; i < points; i++)
    {
        if (!loose(g_linkPoints[i]) || done.count((int)i))
            continue;
        ends++;
        V3 p = g_linkPoints[i].pos;
        if (!LjFloor(p))
            continue; // (recorded on a lift or a train that isn't there now)
        // the other loose ends
        for (size_t j = i + 1; j < points; j++)
        {
            const NavLinkPoint& o = g_linkPoints[j];
            if (!loose(o) || Len2D(o.pos - p) > LJ_REACH || fabsf(o.pos.z - p.z) > LJ_STEP || !LjFloor(o.pos))
                continue;
            int kind = LjWay(p, o.pos);
            if (kind >= 0)
                LjAdd((int)i, (int)j, kind, false), between++;
        }
        // the floors of the mesh
        std::vector<std::pair<float, std::pair<int, V3>>> near_;
        for (size_t a = 0; a < g_nav.areas.size(); a++)
        {
            const NavArea& n = g_nav.areas[a];
            if ((n.id >> 28) >= 0xE)
                continue;
            float inX = (std::min)(12.0f, (n.hi[0] - n.lo[0]) * 0.5f), inY = (std::min)(12.0f, (n.hi[1] - n.lo[1]) * 0.5f);
            V3 c{ (std::min)((std::max)(p.x, n.lo[0] + inX), n.hi[0] - inX), (std::min)((std::max)(p.y, n.lo[1] + inY), n.hi[1] - inY), 0 };
            c.z = AreaZ(n, c.x, c.y);
            float d = Len2D(c - p);
            if (d <= LJ_REACH && p.z - c.z <= LJ_DOWN && c.z - p.z <= LJ_STEP)
                near_.push_back({ d + fabsf(p.z - c.z) * 2.0f, { (int)a, c } });
        }
        std::sort(near_.begin(), near_.end(), [](auto& x, auto& y) { return x.first < y.first; });
        int tried = 0;
        for (auto& f : near_)
        {
            if (tried++ >= LJ_FLOORS * 4)
                break;
            V3 c = f.second.second;
            bool flat = fabsf(p.z - c.z) <= LJ_STEP;
            int kind = LjWay(p, c);
            if (kind < 0 || (!flat && (Len2D(c - p) < 8.0f || !LjFree(V3{ c.x, c.y, p.z + 38.0f }, V3{ c.x, c.y, c.z + 38.0f }, 1))))
                continue;
            NavLinkPoint q;
            q.pos = c, q.area = f.second.first, q.made = true;
            g_linkPoints.push_back(q);
            LjAdd((int)i, (int)g_linkPoints.size() - 1, kind, !flat);
            (flat ? level : down)++;
            break;
        }
    }
    static int reports = 0;
    if (g_links.size() > links && reports++ < 40)
        Log("links (%s): %d ends off the mesh; joined to its floor %d, down to it %d, to each other %d", g_nav.map.c_str(), ends, level, down,
            between);
}
