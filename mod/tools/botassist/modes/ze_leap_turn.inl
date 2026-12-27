// botassist: whose turn it is at a leap that kills who falls short (Zombie Escape). Included by zombie_escape.inl before ZeMove.
//
// Hitchhiking's last train is left through a doorway, over the rails, onto the next one. One AI player alone did it; with twenty
// of them in that doorway each one walked round the others, the way round led its look over the rails, and it turned back: they
// danced there until the round ended, and those pushed out died. Now the one nearest to the take-off goes, straight and looking
// no further than that, and the others stand and wait for it to be over.
static const float LT_NEAR = 110.0f; // of the take-off: in the queue
static const float LT_TIME = 4.0f;   // s of a turn; one that didn't use it lets the others go first for twice as long
static const float LT_DEEP = 200.0f; // a fall from here on
static const float LT_CROSS = 1.1f;  // s from the queue to the other side, with some to spare

static float FloorUnder(void* bot, V3 pos, float maxDrop, bool& hurts); // botassist.cpp

enum ZeLeap { ZE_LEAP_NONE, ZE_LEAP_MINE, ZE_LEAP_WAIT };

static bool LeapFlag(int flag)
{
    return flag >= NAV_LINK_FLAG && (flag - NAV_LINK_FLAG) / 2 < (int)g_links.size() && g_links[(flag - NAV_LINK_FLAG) / 2].kind == LINK_JUMP;
}

// (the engine's own: 48th of its functions here, three more than in Valve's list before it)
static bool InWaterAt(V3 at)
{
    typedef int(__cdecl * PointContentsFn)(const float* at);
    auto fn = (PointContentsFn)((void**)(MP_ENGFUNCS + g_mpDelta))[48];
    float p[3] = { at.x, at.y, at.z };
    int what = fn ? fn(p) : -1;
    return what <= -3 && what >= -14; // water, slime, lava, currents
}

// nothing but death between the two ends (looked at once for each link of the map)
static bool LeapDeadly(void* bot, int flag, V3 from, V3 to)
{
    static std::map<int, bool> known;
    static int level = -1;
    if (level != g_nav.level)
        level = g_nav.level, known.clear();
    auto it = known.find(flag);
    if (it != known.end())
        return it->second;
    V3 mid = from + (to - from) * 0.55f;
    mid.z = (std::max)(from.z, to.z) + 36.0f;
    bool hurts = false;
    float floor = FloorUnder(bot, mid, 36.0f + LT_DEEP, hurts);
    bool wet = false; // (Hitchhiking's sewer: a deep pool, and people swim)
    for (float down = 16.0f; down < 36.0f + LT_DEEP && !wet && mid.z - down > floor; down += 24.0f)
        wet = InWaterAt(mid - V3{ 0, 0, down });
    bool deadly = !wet && (floor < -1e8f || hurts || InHurtZone(V3{ mid.x, mid.y, floor + 8.0f }, 24.0f));
    if (deadly)
        Log("ZE: the leap from (%.0f %.0f %.0f) to (%.0f %.0f %.0f) is taken one at a time", from.x, from.y, from.z, to.x, to.y, to.z);
    return known[flag] = deadly;
}

static ZeLeap ZeLeapTurn(void* bot, const BotState& st, ZeBot& z, V3 me, float now)
{
    size_t i = st.pathIndex;
    const bool onIt = i < st.pathFlags.size() && LeapFlag(st.pathFlags[i]); // (backing off for its run, or in the air)
    const int flag = onIt ? st.pathFlags[i] : i + 1 < st.pathFlags.size() && LeapFlag(st.pathFlags[i + 1]) ? st.pathFlags[i + 1] : 0;
    z.leapFlag = 0;
    if (!flag)
        return ZE_LEAP_NONE;
    const NavLink& k = g_links[(flag - NAV_LINK_FLAG) / 2];
    const bool back = ((flag - NAV_LINK_FLAG) & 1) != 0;
    V3 from = g_linkPoints[back ? k.b : k.a].pos, to = g_linkPoints[back ? k.a : k.b].pos;
    const float dist = Len2D(from - me);
    if (dist > LT_NEAR || (!onIt && fabsf(me.z - 36.0f - from.z) > 48.0f) || !LeapDeadly(bot, flag, from, to))
        return ZE_LEAP_NONE;
    z.leapFlag = flag;
    // (last: who had its turn and didn't use it, and before them who has a wall between it and the take-off)
    TraceResult tr;
    memset(&tr, 0, sizeof(tr));
    HullLine(me, V3{ from.x, from.y, me.z }, 1, bot, tr);
    z.leapDist = dist + (onIt ? -1000.0f : now < z.leapOut && z.leapOut - now < 60.0f ? 500.0f : tr.flFraction < 0.99f ? 200.0f : 0.0f);
    z.leapSeen = now;
    if (onIt)
        return ZE_LEAP_MINE;
    for (auto& o : g_zeBots)
        if (o.first != bot && o.second.leapFlag == flag && now - o.second.leapSeen < 0.3f && now >= o.second.leapSeen &&
            (o.second.leapDist < z.leapDist || (o.second.leapDist == z.leapDist && o.first < bot)))
        {
            z.leapSince = 0;
            return ZE_LEAP_WAIT;
        }
    if (z.leapSince <= 0 || z.leapSince > now)
        z.leapSince = now;
    if (now - z.leapSince > LT_TIME)
    {
        z.leapSince = 0;
        z.leapOut = now + LT_TIME * 2.0f;
        static int reports = 0;
        if (reports++ < 20)
            Log("ZE: '%s' didn't get to the leap in its turn, from (%.0f %.0f %.0f)", String(F<int>(Vars(bot), EV_NETNAME)), me.x, me.y, me.z);
    }
    return ZE_LEAP_MINE;
}

// What kills whoever is in its way and goes by between the two ends: the lamps of the tunnel round Hitchhiking's trains, 600 u/s
// along the rails, one every seven seconds. True: one gets to the box between these two points within `seconds`
static bool LeapSwept(V3 a, V3 b, float seconds)
{
    static std::vector<void*> killers;
    static float next = 0;
    static int level = -1;
    const float now = Now();
    if (level != g_nav.level || now >= next || next > now + 6.0f)
    {
        level = g_nav.level;
        next = now + 5.0f;
        killers.clear();
        ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
            const char* cls = ClassName(e);
            if (cls && F<float>(Vars(e), EV_DMG) >= 100.0f && (!strcmp(cls, "func_train") || !strcmp(cls, "func_tracktrain")))
                killers.push_back(e);
        });
    }
    for (void* e : killers)
    {
        if (*(int*)e || !PrivateOf(e) || !F<int>(Vars(e), EV_SOLID))
            continue;
        const float* lo = (float*)(Vars(e) + EV_ABSMIN);
        const float* hi = (float*)(Vars(e) + EV_ABSMAX);
        const float* speed = (float*)(Vars(e) + EV_VELOCITY);
        const float p[3] = { a.x, a.y, a.z }, q[3] = { b.x, b.y, b.z }, half[3] = { 18, 18, 36 };
        if (fabsf(speed[0]) + fabsf(speed[1]) + fabsf(speed[2]) < 1.0f)
            continue;
        float from = 0, to = seconds; // when it's in the box, on all three axes at once
        for (int k = 0; k < 3; k++)
        {
            const float l = (std::min)(p[k], q[k]) - half[k] - hi[k], h = (std::max)(p[k], q[k]) + half[k] - lo[k];
            if (fabsf(speed[k]) < 1.0f)
            {
                if (l > 0 || h < 0)
                    from = 1e9f;
                continue;
            }
            const float t0 = l / speed[k], t1 = h / speed[k];
            from = (std::max)(from, (std::min)(t0, t1));
            to = (std::min)(to, (std::max)(t0, t1));
        }
        if (from <= to)
            return true;
    }
    return false;
}

// Its turn: to the take-off, on its feet, looking no further than that. No way of its own round who bumps into it but WalkYaw's,
// no backing off, no crouching: those left it dancing in the doorway
static bool ZeLeapGo(void* bot, BotState& st, ZeBot& z, V3 me, V3 wp, float maxDrop, float now, float& moveYaw, unsigned short& buttons, bool& stand)
{
    // not in front of a lamp: it waits for it where it can't be hit (and on the ledge already, it goes on)
    const NavLink& k = g_links[(z.leapFlag - NAV_LINK_FLAG) / 2];
    V3 end = g_linkPoints[((z.leapFlag - NAV_LINK_FLAG) & 1) ? k.a : k.b].pos;
    if (!LeapSwept(me, me, LT_CROSS) && LeapSwept(me, V3{ end.x, end.y, end.z + 36.0f }, LT_CROSS))
    {
        stand = true;
        z.leapSince = now;
        z.stuck = 0;
        st.lastPos = me;
        st.lastProgress = now;
        moveYaw = YawOf(wp - me);
        return true;
    }
    // (as far as the take-off and no further: what's looked at is a body's half width ahead of it, and past the edge there's a
    // drop, of course. One stood 30 units before it, creeping)
    const float straight = YawOf(wp - me), look = (std::min)(Len2D(wp - me) - 16.0f, 72.0f);
    moveYaw = WalkYaw(bot, me, straight, 40.0f);
    bool go = !DropAhead(bot, me, moveYaw, fabsf(AngleDiff(moveYaw, straight)) > 25.0f ? (std::max)(look, 48.0f) : look, maxDrop);
    if (!go && moveYaw != straight)
        moveYaw = straight, go = !DropAhead(bot, me, straight, look, maxDrop);
    static float told = 0;
    static int reports = 0;
    if ((now > told || told > now + 5.0f) && reports < 20)
    {
        reports++;
        told = now + 2.0f;
        Log("ZE: '%s' at (%.0f %.0f %.0f) has the turn at the leap: %s, yaw %.0f (straight %.0f), %.0f u left, %.0f u/s%s",
            String(F<int>(Vars(bot), EV_NETNAME)), me.x, me.y, me.z, go ? "goes" : "sees a drop", moveYaw, straight, Len2D(wp - me),
            Len2D(Vec((float*)(Vars(bot) + EV_VELOCITY))), (F<int>(Vars(bot), EV_FLAGS) & 0x4000) ? ", crouched" : "");
    }
    if (!go)
        return false;
    if (now >= st.duckUntil || !ZeLowAhead(bot, me, straight))
        st.duckUntil = 0, buttons &= ~IN_DUCK;
    if (Len2D(me - st.lastPos) > 24.0f || now - st.lastProgress > 0.8f)
    {
        st.lastPos = me;
        st.lastProgress = now;
    }
    z.stuck = 0;
    return true;
}

// the pane over a hole its way drops through (Hitchhiking's last wagon again, entered by the window in its roof): shot from above
static void* ZePaneBelow(void* bot, const BotState& st, V3 me)
{
    for (size_t i = st.pathIndex; i < st.pathFlags.size() && i < st.pathIndex + 2; i++)
    {
        const int flag = st.pathFlags[i];
        if (flag < NAV_LINK_FLAG || (flag - NAV_LINK_FLAG) / 2 >= (int)g_links.size())
            continue;
        const NavLink& k = g_links[(flag - NAV_LINK_FLAG) / 2];
        const bool back = ((flag - NAV_LINK_FLAG) & 1) != 0;
        V3 from = g_linkPoints[back ? k.b : k.a].pos, to = g_linkPoints[back ? k.a : k.b].pos;
        if (from.z - to.z < 60.0f || Len2D(from - me) > 96.0f || fabsf(me.z - 36.0f - from.z) > 64.0f)
            continue;
        void* pane = nullptr;
        ForEntitiesNear((from + to) * 0.5f, 400.0f, [&](void* e) {
            const char* cls = ClassName(e);
            if (pane || !cls || (strcmp(cls, "ze_breakable") && strcmp(cls, "func_breakable")))
                return;
            unsigned char* v = Vars(e);
            if (F<float>(v, EV_HEALTH) <= 0 || F<float>(v, EV_TAKEDAMAGE) == 0.0f || !F<int>(v, EV_SOLID) || (F<int>(v, 0x1c4 /* spawnflags */) & 1))
                return;
            V3 lo = Vec((float*)(v + EV_ABSMIN)), hi = Vec((float*)(v + EV_ABSMAX));
            // (it lies flat between the two floors, over where the way goes down)
            if (hi.z > from.z + 16.0f || lo.z < to.z + 40.0f || hi.z - lo.z > 40.0f || to.x < lo.x - 16.0f || to.x > hi.x + 16.0f ||
                to.y < lo.y - 16.0f || to.y > hi.y + 16.0f)
                return;
            pane = e;
        });
        if (pane)
            return pane;
    }
    return nullptr;
}
