// botassist: do players of one side walk through each other in this match? Included by botassist.cpp before the ladders' turns.
// Zombie Escape lets them, and nothing in the entities says so (its ShouldCollide, mp 0x113e61f0, answers yes to all). So
// it's seen: two living players of one side well inside each other, both walking on, which two bodies that stop each
// other can't do. BP_SEEN times is enough, and it holds for the map.
//   - Ladders: nobody waits for a turn then (#361, ze_bloodcastle: eight people at the foot of the first ladder, one going
//     up at a time with the zombies behind).
static const float BP_EVERY = 0.2f, BP_INSIDE = 20.0f, BP_WALKS = 80.0f;
static const int BP_SEEN = 6;
static bool g_bodiesPass = false;

static bool BodiesPass()
{
    if (g_passMates) // (the room says so: pass_mates.inl)
        return true;
    static int level = -1, seen = 0;
    static std::string map;
    static float next = 0;
    float now = Now();
    if (level != g_nav.level)
    {
        level = g_nav.level;
        next = 0;
        if (map != g_nav.map) // (a round is a new level too: the same map keeps what was seen)
        {
            map = g_nav.map;
            seen = 0;
            g_bodiesPass = false;
        }
    }
    if (g_bodiesPass || (now < next && next - now <= BP_EVERY))
        return g_bodiesPass;
    next = now + BP_EVERY;
    struct Body { V3 at, v; int team; };
    static std::vector<Body> all;
    all.clear();
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        unsigned char* v = Vars(e);
        if (!(F<int>(v, EV_FLAGS) & FL_CLIENT) || !Alive(e))
            return;
        V3 speed = Vec((float*)(v + EV_VELOCITY));
        if (Len2D(speed) > BP_WALKS)
            all.push_back({ Origin(e), speed, TeamOf(e) });
    });
    for (size_t i = 0; i < all.size(); i++)
        for (size_t k = i + 1; k < all.size(); k++)
        {
            V3 d = all[i].at - all[k].at;
            if (all[i].team == all[k].team && fabsf(d.x) < BP_INSIDE && fabsf(d.y) < BP_INSIDE && fabsf(d.z) < 40.0f)
                seen++;
        }
    if (seen >= BP_SEEN)
    {
        g_bodiesPass = true;
        Log("players of one side walk through each other here: no turns at the ladders");
    }
    return g_bodiesPass;
}
