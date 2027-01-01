// ---------------------------------------------------------------- what somebody sees (included by botassist.cpp)
// A line against everything makes the engine work out, bone by bone, the body of every monster and player near its way: with forty
// zombies around each line cost ~100 us instead of ~8, and the AI players' lines of sight took 135 ms of every second (No Way Out's last
// fight, nine of them, 2026-12-26; #356). The same answer for less: the walls first, which most of those lines end in; and the bodies
// only when somebody's box is really on the way.
static const int SIGHT_EV_SOLID = 0x11c;
static const float SIGHT_BODIES_EVERY = 0.2f, SIGHT_PAD = 24.0f; // (an arm or a gun may stick out of the box)
static std::vector<void*> g_sightBodies; // solid, and not brushes
static int SightLevel(); // the map's number (botassist.cpp)

static bool SightBody(void* e)
{
    int solid = *(int*)e ? 0 : F<int>(Vars(e), SIGHT_EV_SOLID);
    return solid == 2 || solid == 3; // SOLID_BBOX, SOLID_SLIDEBOX
}

static const std::vector<void*>& SightBodies()
{
    static float at = 0;
    static int level = -1;
    float now = Now();
    if (level == SightLevel() && now >= at && now < at + SIGHT_BODIES_EVERY)
        return g_sightBodies;
    level = SightLevel();
    at = now;
    g_sightBodies.clear();
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        if (SightBody(e))
            g_sightBodies.push_back(e);
    });
    return g_sightBodies;
}

// does the line touch its box, `pad` wider all around
static bool SightBoxOnLine(void* e, V3 from, V3 to, float pad)
{
    unsigned char* v = Vars(e);
    const float *lo = (float*)(v + EV_ABSMIN), *hi = (float*)(v + EV_ABSMAX);
    float a[3] = { from.x, from.y, from.z }, d[3] = { to.x - from.x, to.y - from.y, to.z - from.z }, in = 0, out = 1;
    for (int k = 0; k < 3; k++)
    {
        float l = lo[k] - pad - a[k], h = hi[k] + pad - a[k];
        if (fabsf(d[k]) < 0.001f)
        {
            if (l > 0 || h < 0)
                return false;
            continue;
        }
        float t0 = l / d[k], t1 = h / d[k];
        in = (std::max)(in, (std::min)(t0, t1));
        out = (std::min)(out, (std::max)(t0, t1));
        if (in > out)
            return false;
    }
    return true;
}

// In a crowd there is always somebody on the way, and each whole line costs ~390 us instead of ~100: the engine remembers the bones of 16
// bodies, and works them all out again when there are more (31 AI players in Zombie Disaster Zone: 430 ms of every second, 2026-12-27; in Zombie Touchdown, 5000 lines a second).
// The answer for the same two is kept for a moment there, while neither has moved much. (Looking at each body on the way by itself,
// TraceModel, was half the price and gave another answer one time in three where they stand close together: not used.)
static const size_t SIGHT_CROWD = 16;
static const float SIGHT_KEEP = 0.12f, SIGHT_KEEP_MOVED = 24.0f;
// when they all ask at once (a round begins with 32 face to face: 350 ms of a second, in pictures of 100 ms) a frame works out what
// SIGHT_FRAME takes, and for the rest the last answer is good a bit longer
static const double SIGHT_FRAME = 0.005;
static const float SIGHT_KEEP_LATE = 0.6f;
struct SightKept
{
    void *skip, *target;
    V3 from, to;
    float at;
    bool open;
    TraceResult tr;
};
static SightKept g_sightKept[32768]; // 32 players by 256 others by 4 parts of a body: each has its own place

// Where teammates walk through each other (the scenario modes) the eye can be inside somebody else's body: the line ended there at once
// and the AI player saw nothing, all nine standing in the same spot with the zombies on top of them (zs_crack1, 2027-01-01: they fired
// 1 % of the time). It begins where it comes out of the people it's inside of.
static V3 SightOut(V3 from, V3 to, void* skip, void* target)
{
    for (int round = 0; round < 3; round++)
    {
        bool moved = false;
        for (void* e : SightBodies())
        {
            if (e == skip || e == target || !(F<int>(Vars(e), EV_FLAGS) & 8 /* FL_CLIENT */) || !SightBody(e))
                continue;
            unsigned char* v = Vars(e);
            const float *lo = (float*)(v + EV_ABSMIN), *hi = (float*)(v + EV_ABSMAX);
            float a[3] = { from.x, from.y, from.z }, d[3] = { to.x - from.x, to.y - from.y, to.z - from.z }, out = 1;
            bool inside = true;
            for (int k = 0; k < 3; k++)
            {
                inside = inside && a[k] > lo[k] && a[k] < hi[k];
                if (fabsf(d[k]) > 0.001f)
                    out = (std::min)(out, ((d[k] > 0 ? hi[k] : lo[k]) - a[k]) / d[k]);
            }
            const float len = Len(to - from);
            if (!inside || len < 1.0f)
                continue;
            out = (std::min)(0.95f, out + 2.0f / len);
            from = from + (to - from) * out;
            moved = true;
        }
        if (!moved)
            break;
    }
    return from;
}

// a line to `target`: true, nothing on the way. False, and tr.pHit what is (it may be the target itself)
static bool SightLineNow(V3 from, V3 to, void* skip, void* target, TraceResult& tr)
{
    bool open = Trace(from, to, skip, 1 /* no monsters */, tr), itself = tr.pHit && tr.pHit == target;
    if (!open && !itself && !tr.fStartSolid)
    {
        // a wall. Unless the point is in it and the rest of the body isn't
        V3 end = Vec(tr.vecEndPos);
        if (!SightBoxOnLine(target, end, end, 4.0f))
            return false;
    }
    from = SightOut(from, to, skip, target);
    bool somebody = false;
    for (void* e : SightBodies())
        if (e != skip && e != target && SightBody(e) && SightBoxOnLine(e, from, to, SIGHT_PAD))
        {
            somebody = true;
            break;
        }
    if (!somebody && (open || itself))
        return open;
    return Trace(from, to, skip, 0, tr);
}

static bool SightLine(V3 from, V3 to, void* skip, void* target, TraceResult& tr)
{
    if (SightBodies().size() <= SIGHT_CROWD || !skip || !target)
        return SightLineNow(from, to, skip, target, tr);
    float now = Now();
    // (the same body is looked at by its head and by its middle: each has its place)
    unsigned part = (unsigned)(int)floorf((to.z - Origin(target).z) / 16.0f);
    static const unsigned EDICT = 0x374; // one after another: divided by their size, their numbers but for a constant
    SightKept& k = g_sightKept[((unsigned)skip / EDICT & 31) << 10 | ((unsigned)target / EDICT & 255) << 2 | (part & 3)];
    static float frame = 0;
    static double spent = 0;
    if (frame != now)
        frame = now, spent = 0;
    if (k.skip == skip && k.target == target && now >= k.at &&
        ((now - k.at < SIGHT_KEEP && Len(from - k.from) < SIGHT_KEEP_MOVED && Len(to - k.to) < SIGHT_KEEP_MOVED) ||
         (spent > SIGHT_FRAME && now - k.at < SIGHT_KEEP_LATE)))
    {
        tr = k.tr;
        return k.open;
    }
    double began = PerfNow();
    bool open = SightLineNow(from, to, skip, target, tr);
    spent += PerfNow() - began;
    k = { skip, target, from, to, now, open, tr };
    return open;
}

static bool CanSee(void* bot, V3 eye, void* target)
{
    TraceResult tr;
    return SightLine(eye, Center(target), bot, target, tr) || tr.pHit == target;
}
