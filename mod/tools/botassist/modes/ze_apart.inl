// botassist: AI players that shoot down what's in their way without shooting each other (Zombie Escape). Included by
// zombie_escape.inl before ZeMove.
//
// People of one side walk through each other here, so the whole group ends at one point in front of a barrier, one inside the
// other. A bullet that starts inside somebody's body stops there: seven bots spent two minutes on the boards at the top of
// Blood Castle's first ladder (1683 of health) that one alone takes down in a few seconds, and three of eight matches ended
// there (#361). So they step apart first, each shoots the part of the barrier in front of itself, and nobody shoots with one
// of their own in the line.
static const float ZE_APART = 36.0f; // two bodies closer than this touch

// where the others push it: away from everyone of its side whose body touches its own
static bool ZeApart(void* bot, V3 me, float& yaw)
{
    V3 push = { 0, 0, 0 };
    int team = TeamOf(bot), slot = g_IndexOfEdict ? g_IndexOfEdict(bot) : 0;
    bool any = false;
    ForEntitiesNear(me, ZE_APART + 32.0f, [&](void* e) {
        if (e == bot || !(F<int>(Vars(e), EV_FLAGS) & FL_CLIENT) || !Alive(e) || TeamOf(e) != team)
            return;
        V3 d = me - Origin(e);
        float l = Len2D(d);
        if (l >= ZE_APART || fabsf(d.z) > 64.0f)
            return;
        // (at the very same point each has a direction of its own, far from its neighbours')
        V3 to = l < 2.0f ? YawDir(slot * 137.5f) : V3{ d.x / l, d.y / l, 0 };
        push = push + to * (1.2f - l / ZE_APART);
        any = true;
    });
    if (!any || Len2D(push) < 0.01f)
        return any ? (yaw = slot * 137.5f, true) : false;
    yaw = YawOf(push);
    return true;
}

// the first thing a bullet from its eyes would meet on the way there
static void* ZeFirstInLine(void* bot, V3 eye, V3 to)
{
    TraceResult tr;
    memset(&tr, 0, sizeof(tr));
    Trace(eye, to, bot, 0, tr);
    return tr.pHit;
}

// shooting a barrier down: where to aim, whether to shoot now, and the step to take (0 = none)
static bool ZeShootAt(void* bot, V3 me, V3 eye, void* barrier, float now, V3& aim, float& stepYaw)
{
    unsigned char* v = Vars(barrier);
    V3 lo = Vec((float*)(v + EV_ABSMIN)), hi = Vec((float*)(v + EV_ABSMAX));
    auto within = [](float a, float l, float h) { return h - l < 16.0f ? (l + h) * 0.5f : a < l + 8.0f ? l + 8.0f : a > h - 8.0f ? h - 8.0f : a; };
    aim = { within(eye.x, lo.x, hi.x), within(eye.y, lo.y, hi.y), within(eye.z, lo.z, hi.z) }; // the part in front of it
    V3 beyond = aim + (aim - eye) * 0.2f;
    void* first = ZeFirstInLine(bot, eye, beyond);
    if (first != barrier)
    {
        V3 middle = (lo + hi) * 0.5f; // (it has a hole there, or it isn't a box: its middle, as always)
        void* other = ZeFirstInLine(bot, eye, middle);
        bool mate = first && (F<int>(Vars(first), EV_FLAGS) & FL_CLIENT);
        if (!mate || other == barrier)
            aim = middle, first = other;
    }
    bool mate = first && (F<int>(Vars(first), EV_FLAGS) & FL_CLIENT) && TeamOf(first) == TeamOf(bot);
    stepYaw = -1000.0f;
    float apart;
    if (ZeApart(bot, me, apart))
        stepYaw = apart;
    else if (mate) // somebody in front: to one side for a while, then to the other
        stepYaw = YawOf(aim - me) + (((int)(now / 1.5f) + (g_IndexOfEdict ? g_IndexOfEdict(bot) : 0)) & 1 ? 90.0f : -90.0f);
    return !mate;
}
