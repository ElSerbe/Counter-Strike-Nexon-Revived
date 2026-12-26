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

// a line to `target`: true, nothing on the way. False, and tr.pHit what is (it may be the target itself)
static bool SightLine(V3 from, V3 to, void* skip, void* target, TraceResult& tr)
{
    bool open = Trace(from, to, skip, 1 /* no monsters */, tr), itself = tr.pHit && tr.pHit == target;
    if (!open && !itself && !tr.fStartSolid)
    {
        // a wall. Unless the point is in it and the rest of the body isn't
        V3 end = Vec(tr.vecEndPos);
        if (!SightBoxOnLine(target, end, end, 4.0f))
            return false;
    }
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

static bool CanSee(void* bot, V3 eye, void* target)
{
    TraceResult tr;
    return SightLine(eye, Center(target), bot, target, tr) || tr.pHit == target;
}
