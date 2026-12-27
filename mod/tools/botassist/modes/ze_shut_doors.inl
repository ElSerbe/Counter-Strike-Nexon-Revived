// botassist: Zombie Escape, the doors that are shut now. Included by modes/zombie_escape.inl. The mesh is made with every door
// open, so the way to the next route box could go through one that only its button or a countdown opens, seen from the side
// where nobody can do either (#361, ze_bloodcastle: from box 4 all eight went down to the back of the first door instead
// of round it with the players' way, and the zombies caught them there). Going into a shut door costs ZE_SHUT_COST
// more, once per door (NavShutStep): another way goes first when there is one, and when there is none they still go to the door and hold there.
// What counts is what stands in the way, not what the door is called: Blood Castle's block over the crawling window falls
// into it 25 s after the button, "opened" for the game, and shuts it for good; the way is then the door that opens at 28 s.
static const float ZE_SHUT_COST = 1500.0f, ZE_WAGON_DOOR = 96.0f;
static std::vector<int> g_zeShut; // per area: which of the doors is across it, from 1 (those that touch each other are one), 0 none
struct ZeShutBox
{
    V3 lo, hi;
    bool open;
};
static std::vector<ZeShutBox> g_zeShutBoxes; // and the things themselves

// shut, or slid open right into somebody's way (`openInTheWay`: only what covers a place's middle counts then)
static bool ZeIsShut(void* e, bool& openInTheWay)
{
    openInTheWay = false;
    const char* cls = ClassName(e);
    // (a wagon's door that runs on rails of its own: Hitchhiking's last train, where people climb over the roof and open it
    // from inside. Tall and narrow, and standing still)
    if (cls && !strcmp(cls, "func_train"))
    {
        V3 size = Vec((float*)(Vars(e) + EV_ABSMAX)) - Vec((float*)(Vars(e) + EV_ABSMIN));
        return F<int>(Vars(e), EV_SOLID) && size.z > ZE_WAGON_DOOR && (std::max)(size.x, size.y) < ZE_WAGON_DOOR &&
               Len(Vec((float*)(Vars(e) + EV_VELOCITY))) < 1.0f;
    }
    if (!cls || (strcmp(cls, "func_door") && strcmp(cls, "func_door_rotating") && strcmp(cls, "func_wall_toggle")))
        return false;
    if (!F<int>(Vars(e), EV_SOLID) || DoorOpensTouched(e))
        return false;
    unsigned char* p = (unsigned char*)PrivateOf(e);
    if (!strcmp(cls, "func_wall_toggle"))
        return true;
    if (!p || !Readable(p, DOOR_TOGGLE_STATE + 4))
        return false;
    openInTheWay = F<int>(p, DOOR_TOGGLE_STATE) == DOOR_AT_TOP;
    return !openInTheWay || !strcmp(cls, "func_door"); // (a turned door's box is much bigger than the door)
}

// A door that only reaches into the area's edge isn't in its way: Hitchhiking's laser wall, 330 units deep, had its first ten over the
// strips of the hall before it, and each strip of that hall cost as much as a shut door. Seven AI players went all the way round to get
// from one side of the hall to the other, out by a passage that shut behind them, and the valve that opens the way was left inside.
// (A thin one along the edge is in the way all the same)
static bool ZeOnlyBrushes(const NavArea& a, V3 lo, V3 hi)
{
    const float al[2] = { a.lo[0], a.lo[1] }, ah[2] = { a.hi[0], a.hi[1] }, dl[2] = { lo.x, lo.y }, dh[2] = { hi.x, hi.y }, mid[2] = { a.center.x, a.center.y };
    for (int k = 0; k < 2; k++)
    {
        float over = (std::min)(ah[k], dh[k]) - (std::max)(al[k], dl[k]);
        if ((mid[k] < dl[k] || mid[k] > dh[k]) && over < (dh[k] - dl[k]) * 0.5f && over < 24.0f)
            return true;
    }
    return false;
}

// ZeUpdate, twice a second: which areas have a shut door across them
static void ZeShutDoors()
{
    static int level = -1;
    static double told = -1;
    auto& doors = g_zeShutBoxes;
    doors.clear();
    double sum = 0;
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        bool open;
        if (!ZeIsShut(e, open))
            return;
        V3 lo = Vec((float*)(Vars(e) + EV_ABSMIN)), hi = Vec((float*)(Vars(e) + EV_ABSMAX));
        doors.push_back({ lo, hi, open });
        sum += lo.x * 3.0 + lo.y * 5.0 + lo.z * 7.0 + hi.x + hi.y + hi.z;
    });
    if (level == g_nav.level && told == sum && g_zeShut.size() == g_nav.areas.size())
        return; // the same doors in the same places
    level = g_nav.level;
    told = sum;
    g_zeShut.assign(g_nav.areas.size(), 0);
    std::vector<int> same(doors.size());
    for (size_t i = 0; i < doors.size(); i++)
    {
        same[i] = (int)i;
        for (size_t k = 0; k < i; k++)
            if (doors[i].lo.x <= doors[k].hi.x + 8.0f && doors[i].hi.x >= doors[k].lo.x - 8.0f && doors[i].lo.y <= doors[k].hi.y + 8.0f &&
                doors[i].hi.y >= doors[k].lo.y - 8.0f && doors[i].lo.z <= doors[k].hi.z + 8.0f && doors[i].hi.z >= doors[k].lo.z - 8.0f)
            {
                int from = same[i], to = same[k];
                for (size_t q = 0; q <= i; q++)
                    if (same[q] == from)
                        same[q] = to;
            }
    }
    int areas = 0;
    for (size_t i = 0; i < g_nav.areas.size(); i++)
    {
        const NavArea& a = g_nav.areas[i];
        for (auto& d : doors)
        {
            // (from the shins to the head of somebody standing there: a lift under the feet is no door)
            float floor = a.center.z;
            if (a.hi[0] < d.lo.x || a.lo[0] > d.hi.x || a.hi[1] < d.lo.y || a.lo[1] > d.hi.y || floor + 24.0f > d.hi.z ||
                floor + 64.0f < d.lo.z || ZeOnlyBrushes(a, d.lo, d.hi))
                continue;
            if (d.open && (a.center.x < d.lo.x || a.center.x > d.hi.x || a.center.y < d.lo.y || a.center.y > d.hi.y ||
                           floor + 32.0f < d.lo.z))
                continue;
            g_zeShut[i] = same[&d - &doors[0]] + 1;
            areas++;
            break;
        }
    }
    static int reports = 0;
    if (reports++ < 40)
        Log("ZE: %d doors shut now, across %d areas: the ways round them first", (int)doors.size(), areas);
}
