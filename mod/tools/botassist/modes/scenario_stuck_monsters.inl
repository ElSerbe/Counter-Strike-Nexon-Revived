// Zombie Scenario (15) and Zombie Disaster Zone (59): monsters that stand still where they spawned (#160, zs_deadend). Some spawn
// points are in pockets the monsters' paths don't leave: they freeze there for the whole wave, and their loot drops where nobody
// can reach it. A monster that hasn't moved for SSM_STILL seconds with no player near is put where another monster walked a moment
// ago, a place they can get out of. Bosses (a lot of health, or a boss's model) and Choi Ji Yoon (zs_follower) are left alone, and so
// are the ones that wait together for a scene to end: No Way Out's nest, with Dominus in it, was taken to the floor above (#336).
static const float SSM_STILL = 15.0f;       // seconds without moving before it counts as stuck
static const float SSM_MOVED = 40.0f;       // units: closer than this to where it was is "not moving"
static const float SSM_NEAR_PLAYER = 300.0f; // a player this close: it's fighting, not stuck
static const float SSM_BOSS_HEALTH = 8000.0f;
static const float SSM_TRAIL_AGE = 30.0f;   // seconds a walked place is kept
static const int SSM_WALKED = 3;            // times it moved SSM_MOVED before its place counts as one it walked to (not its fall at the spawn)
static const float SSM_FAR = 1500.0f, SSM_FLOOR = 400.0f; // no further than this, nor to another floor
static const size_t SSM_SCENE = 5;          // this many still at once, and half of all: they're waiting for something

static const int SSM_EV_MODEL = 0xc8;

static bool SsmActive()
{
    int m = GameMode();
    return m == 15 || m == 59;
}

struct SsmWatch
{
    V3 at;        // where it was when the clock started
    float since;  // when it was there
    int moves = 0;
};

static void SsmFrame()
{
    static float next = 0;
    static int level = -1;
    static std::map<void*, SsmWatch> watch;
    struct Walked { V3 at; float when; V3 size; };
    static std::vector<Walked> trail;
    static int reports = 0;
    if (!SsmActive())
    {
        if (!watch.empty() || !trail.empty())
            watch.clear(), trail.clear();
        return;
    }
    float now = Now();
    if (level != g_nav.level || now < next - 5.0f)
        level = g_nav.level, watch.clear(), trail.clear(), next = 0;
    if (now < next)
        return;
    next = now + 1.0f;

    std::vector<V3> players;
    std::vector<void*> monsters;
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        unsigned char* v = Vars(e);
        int f = F<int>(v, EV_FLAGS);
        if (f & FL_CLIENT)
        {
            if (Alive(e))
                players.push_back(Origin(e));
            return;
        }
        if (!IsLivingMonster(e) || F<float>(v, EV_HEALTH) > SSM_BOSS_HEALTH)
            return;
        const char* model = String(F<int>(v, SSM_EV_MODEL));
        if (model && strstr(model, "/boss/"))
            return;
        const char* cls = ClassName(e);
        if (!cls || !strcmp(cls, "zs_follower") || strstr(cls, "turret")) // (zbs82turret, zs_neoncity1: it never walks, #246)
            return;
        monsters.push_back(e);
    });

    trail.erase(std::remove_if(trail.begin(), trail.end(), [&](const Walked& w) { return now - w.when > SSM_TRAIL_AGE; }), trail.end());
    std::map<void*, SsmWatch> kept;
    std::vector<void*> stuck;
    for (void* e : monsters)
    {
        V3 o = Origin(e);
        auto it = watch.find(e);
        SsmWatch w = it != watch.end() ? it->second : SsmWatch{ o, now, 0 };
        if (Len(o - w.at) > SSM_MOVED)
        {
            w.at = o, w.since = now, w.moves++;
            unsigned char* v = Vars(e);
            V3 lo = Vec((float*)(v + EV_ABSMIN)), hi = Vec((float*)(v + EV_ABSMAX));
            if (w.moves >= SSM_WALKED && (F<int>(v, EV_FLAGS) & 0x200 /* FL_ONGROUND */) && trail.size() < 400)
                trail.push_back({ o, now, hi - lo });
        }
        else if (now - w.since >= SSM_STILL)
        {
            bool someone = false;
            for (const V3& p : players)
                someone = someone || Len(p - o) < SSM_NEAR_PLAYER;
            if (!someone)
                stuck.push_back(e);
            else
                w.since = now; // fighting someone: start again
        }
        kept[e] = w;
    }
    watch.swap(kept);
    if (stuck.size() >= SSM_SCENE && stuck.size() * 2 >= monsters.size())
    {
        for (void* e : stuck)
            watch[e].since = now; // a scene, or the round hasn't begun: they start counting again
        return;
    }

    for (void* e : stuck)
    {
        unsigned char* v = Vars(e);
        V3 o = Origin(e), lo = Vec((float*)(v + EV_ABSMIN)), hi = Vec((float*)(v + EV_ABSMAX));
        V3 size = hi - lo, mid = (lo + hi) * 0.5f - o; // the body's middle, from its origin
        int hull = (size.x > 40.0f || size.z > 80.0f) ? 2 /* large */ : 1 /* human */;
        // the nearest walked place that isn't this same corner and fits the body
        const Walked* best = nullptr;
        float bestD = 1e9f;
        for (const Walked& w : trail)
        {
            float d = Len(w.at - o);
            if (d < 250.0f || d >= bestD || d > SSM_FAR || fabsf(w.at.z - o.z) > SSM_FLOOR || w.size.x + 8.0f < size.x)
                continue;
            if (g_TraceHull)
            {
                V3 c = w.at + mid;
                float a[3] = { c.x, c.y, c.z };
                TraceResult tr;
                memset(&tr, 0, sizeof(tr));
                g_TraceHull(a, a, 0, hull, e, &tr);
                if (tr.fStartSolid || tr.fAllSolid)
                    continue; // something stands there now
            }
            bestD = d, best = &w;
        }
        auto it = watch.find(e);
        if (!best)
        {
            if (it != watch.end())
                it->second.since = now - SSM_STILL + 5.0f; // nowhere yet: look again in 5 s
            continue;
        }
        float to[3] = { best->at.x, best->at.y, best->at.z };
        float* vel = (float*)(v + EV_VELOCITY);
        vel[0] = vel[1] = vel[2] = 0;
        ((SfUtilSetOriginFn)(MP_UTIL_SET_ORIGIN + g_mpDelta))(v, to);
        if (it != watch.end())
            it->second = SsmWatch{ best->at, now, it->second.moves };
        if (reports++ < 60)
            Log("stuck monsters: '%s' stood still %.0f s at (%.0f %.0f %.0f) with nobody near: moved %.0f units to where a monster walked",
                ClassName(e), SSM_STILL, o.x, o.y, o.z, bestD);
    }
}
