// Zombie Scenario (15) and Zombie Disaster Zone (59): supply boxes out of reach (#159). A monster killed in its spawn pocket, on a
// roof or behind a fence drops its boxes ("zbsitem", one for each player: mp.dll 0x113678d0) where nobody can walk. botassist keeps
// the places the players walked this match; a box that has been on the floor SDB_WAIT seconds and isn't near any of them is moved to
// the nearest one, where it falls to the floor and can be picked up.
static const float SDB_WAIT = 20.0f;   // seconds a box lies before it's checked
static const float SDB_REACH = 160.0f; // a walked place this close (sideways): the box can be reached
static const float SDB_RISE = 90.0f;   // ... and this close up or down
static const float SDB_CELL = 64.0f;   // walked places are kept one per cell

static void SdbFrame()
{
    static float next = 0;
    static int level = -1;
    static std::map<long long, V3> walked; // cell -> a player's origin there
    static std::map<void*, float> boxes;   // box edict -> when it was first seen
    static int reports = 0;
    if (!SsmActive())
    {
        if (!walked.empty() || !boxes.empty())
            walked.clear(), boxes.clear();
        return;
    }
    float now = Now();
    if (level != g_nav.level || now < next - 5.0f)
        level = g_nav.level, walked.clear(), boxes.clear(), next = 0;
    if (now < next)
        return;
    next = now + 1.0f;

    std::vector<void*> seen;
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        unsigned char* v = Vars(e);
        int f = F<int>(v, EV_FLAGS);
        if (f & FL_CLIENT)
        {
            if (!Alive(e) || !(f & 0x200 /* FL_ONGROUND */) || walked.size() >= 6000)
                return;
            V3 o = Origin(e);
            long long key = ((long long)(int)floorf(o.x / SDB_CELL) & 0xfffff) << 40 |
                            ((long long)(int)floorf(o.y / SDB_CELL) & 0xfffff) << 20 | ((long long)(int)floorf(o.z / SDB_CELL) & 0xfffff);
            walked.emplace(key, o);
            return;
        }
        const char* cls = ClassName(e);
        if (cls && !strcmp(cls, "zbsitem"))
            seen.push_back(e);
    });

    std::map<void*, float> kept;
    for (void* e : seen)
    {
        auto it = boxes.find(e);
        float since = it != boxes.end() ? it->second : now;
        kept[e] = since;
        if (since < 0 || now - since < SDB_WAIT || walked.empty())
            continue;
        kept[e] = -1; // checked once: a box is moved at most once
        V3 o = Origin(e);
        const V3* best = nullptr;
        float bestD = 1e9f;
        bool reach = false;
        for (auto& w : walked)
        {
            V3 d = w.second - o;
            float side = sqrtf(d.x * d.x + d.y * d.y);
            if (side < SDB_REACH && fabsf(d.z) < SDB_RISE)
            {
                reach = true;
                break;
            }
            float dist = Len(d);
            if (dist < bestD)
                bestD = dist, best = &w.second;
        }
        if (reach || !best)
            continue;
        float to[3] = { best->x, best->y, best->z };
        float* vel = (float*)(Vars(e) + EV_VELOCITY);
        vel[0] = vel[1] = 0, vel[2] = -50.0f;
        ((SfUtilSetOriginFn)(MP_UTIL_SET_ORIGIN + g_mpDelta))(Vars(e), to);
        if (reports++ < 60)
            Log("supply boxes: a box at (%.0f %.0f %.0f) was out of the players' reach: moved %.0f units to where a player walked",
                o.x, o.y, o.z, bestD);
    }
    boxes.swap(kept);
}
