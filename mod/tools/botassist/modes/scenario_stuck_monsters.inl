// Zombie Scenario (15) and Zombie Disaster Zone (59): monsters that stand still where they spawned (#160, zs_deadend). Some spawn
// points are in pockets the monsters' paths don't leave: they freeze there for the whole wave, and their loot drops where nobody
// can reach it. A monster that hasn't moved for SSM_STILL seconds with no player near is put where another monster walked a moment
// ago, a place they can get out of. Bosses (a lot of health, or a boss's model) and Choi Ji Yoon (zs_follower) are left alone, and so
// are the ones that wait together for a scene to end: No Way Out's nest, with Dominus in it, was taken to the floor above (#336).
static const float SSM_STILL = 15.0f;       // seconds without moving before it counts as stuck
static const float SSM_MOVED = 40.0f;       // units: closer than this to where it was is "not moving"
static const float SSM_NEAR_PLAYER = 300.0f; // a player this close: it's fighting, not stuck
static const float SSM_LEVEL = 130.0f;      // units up or down: somebody further than this isn't in front of it but under it
static const float SSM_PERCHED = 8.0f;      // seconds, for the ones above everybody and out of sight (No Way Out's containers, #354)
static const float SSM_DROP = 800.0f;       // how far down those may be taken, to the floor somebody is on
static const float SSM_BOSS_HEALTH = 8000.0f;
static const float SSM_TRAIL_AGE = 30.0f;   // seconds a walked place is kept
static const int SSM_WALKED = 3;            // times it moved SSM_MOVED before its place counts as one it walked to (not its fall at the spawn)
static const float SSM_FAR = 1500.0f, SSM_FLOOR = 400.0f; // no further than this, nor to another floor
static const size_t SSM_SCENE = 5;          // this many still at once, and half of all: they're waiting for something

static const int SSM_EV_MODEL = 0xc8;

// Born inside something: the dogs' origin is at their feet, not in their middle, so they come out 35 units higher than the rest,
// and in No Way Out's containers that puts them in the roof: they push and don't move until something takes them elsewhere. The body
// the engine moves them with is the human one, 72 high, from their feet up. The nearest free place under or beside it, in a straight line.
static bool SsmUnwedge(void* e, V3 o)
{
    if (!g_TraceHull)
        return false;
    unsigned char* v = Vars(e);
    float wide = F<float>(v, EV_ABSMAX) - F<float>(v, EV_ABSMIN), feet = F<float>(v, EV_ABSMIN + 8) + 1.0f - o.z;
    int hull = wide > 38.0f ? 2 /* large */ : 1 /* human */;
    float half = hull == 2 ? 32.0f : 36.0f;
    auto inside = [&](V3 at) {
        float a[3] = { at.x, at.y, at.z + feet + half };
        TraceResult tr;
        memset(&tr, 0, sizeof(tr));
        g_TraceHull(a, a, 1, hull, e, &tr);
        return tr.fStartSolid || tr.fAllSolid;
    };
    if (!inside(o))
        return false;
    static const float DOWN[] = { 0, 8, 16, 24, 32, 40, 48, 64 };
    for (float out : { 0.0f, 16.0f, 32.0f })
        for (float down : DOWN)
            for (int k = 0; k < (out > 0 ? 8 : 1); k++)
            {
                V3 to = o + V3{ cosf(k * 0.7853982f) * out, sinf(k * 0.7853982f) * out, -down };
                TraceResult tr;
                if (inside(to) || !Trace(o + V3{ 0, 0, 4 }, to + V3{ 0, 0, 4 }, e, 1, tr) || tr.fStartSolid)
                    continue;
                float at[3] = { to.x, to.y, to.z };
                ((SfUtilSetOriginFn)(MP_UTIL_SET_ORIGIN + g_mpDelta))(v, at);
                static int reports = 0;
                if (reports++ < 12)
                    Log("stuck monsters: '%s' (%s) was born inside something at (%.0f %.0f %.0f): %.0f down, %.0f aside", ClassName(e),
                        String(F<int>(v, SSM_EV_MODEL)), o.x, o.y, o.z, down, out);
                return true;
            }
    return false;
}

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
    int wedge = 0; // times it was looked at, just born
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
    std::vector<void*> people, monsters;
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        unsigned char* v = Vars(e);
        int f = F<int>(v, EV_FLAGS);
        if (f & FL_CLIENT)
        {
            if (Alive(e))
                players.push_back(Origin(e)), people.push_back(e);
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
    std::set<void*> up; // of those, the ones above everybody
    for (void* e : monsters)
    {
        V3 o = Origin(e);
        auto it = watch.find(e);
        SsmWatch w = it != watch.end() ? it->second : SsmWatch{ o, now, 0 };
        if (w.moves == 0 && w.wedge < 3 && Len(o - w.at) < 2.0f)
        {
            w.wedge++;
            if (SsmUnwedge(e, o))
                w.at = o = Origin(e);
        }
        if (Len(o - w.at) > SSM_MOVED)
        {
            w.at = o, w.since = now, w.moves++;
            unsigned char* v = Vars(e);
            V3 lo = Vec((float*)(v + EV_ABSMIN)), hi = Vec((float*)(v + EV_ABSMAX));
            if (w.moves >= SSM_WALKED && (F<int>(v, EV_FLAGS) & 0x200 /* FL_ONGROUND */) && trail.size() < 400)
                trail.push_back({ o, now, hi - lo });
        }
        else if (now - w.since >= SSM_PERCHED)
        {
            // up where it spawned, over the heads of the ones below: nobody reaches it and it doesn't come down. One that sees
            // somebody from there may be shooting, and gets shot: no hurry
            bool someone = false, perched = !players.empty();
            for (const V3& p : players)
                perched = perched && o.z - p.z >= SSM_LEVEL;
            for (size_t k = 0; k < players.size() && !someone; k++)
                if (perched && CanSee(e, o + V3{ 0, 0, 20 }, people[k]))
                    perched = false;
            for (const V3& p : players)
                someone = someone || (!perched && Len(p - o) < SSM_NEAR_PLAYER);
            if (!perched && now - w.since < SSM_STILL)
            {
                kept[e] = w;
                continue;
            }
            if (!someone)
            {
                stuck.push_back(e);
                if (perched)
                    up.insert(e);
            }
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
        bool high = up.count(e) != 0;
        for (const Walked& w : trail)
        {
            float d = Len(w.at - o);
            if (d < 250.0f || d >= bestD || d > SSM_FAR || fabsf(w.at.z - o.z) > (high ? SSM_DROP : SSM_FLOOR) || w.size.x + 8.0f < size.x)
                continue;
            if (high && std::none_of(players.begin(), players.end(), [&](const V3& p) { return fabsf(p.z - w.at.z) < SSM_LEVEL; }))
                continue; // another ledge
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
                it->second.since += 5.0f; // nowhere yet: look again in 5 s
            continue;
        }
        float to[3] = { best->at.x, best->at.y, best->at.z };
        float* vel = (float*)(v + EV_VELOCITY);
        vel[0] = vel[1] = vel[2] = 0;
        ((SfUtilSetOriginFn)(MP_UTIL_SET_ORIGIN + g_mpDelta))(v, to);
        float still = it != watch.end() ? now - it->second.since : SSM_STILL;
        if (it != watch.end())
            it->second = SsmWatch{ best->at, now, it->second.moves };
        if (reports++ < 60)
            Log("stuck monsters: '%s' stood still %.0f s at (%.0f %.0f %.0f) with nobody near%s: moved %.0f units to where a monster walked",
                ClassName(e), still, o.x, o.y, o.z, high ? ", up there" : "", bestD);
    }
}
