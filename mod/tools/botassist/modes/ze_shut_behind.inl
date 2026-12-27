// botassist: Zombie Escape, a button that shuts the way behind whoever presses it, and a button with a shut door before it.
// Included by zombie_escape.inl before ZeMove (what each button shuts is found in ZeLoad).
//
// Hitchhiking's sewer has two passages with a button in the middle of each: ten seconds after it a rock falls and the zombies
// have to find another way. The first AI player to get there pressed both at once and shut six of eight out, with the valve
// that opens the way for everybody on the other side; and that valve was "taken" by one of those outside, who walked to and
// fro before the shut door while the two inside had nothing to do (#361).
//   - whoever comes to such a button waits for those whose way on still goes through it, ZE_BEHIND_WAIT at most and not with a
//     zombie near, and the others go through at once: they stood about in the room before it, and it was shut on them;
//   - whoever would have to go through something shut to reach a button leaves it to the others at once;
//   - one that does nothing but shut the way is pressed in passing (`optional`): nobody goes round for it, and the next one doesn't wait
//     for it. Seven were already at the valve when one went back for the second passage's button and the rest with it: both rocks fell with
//     all seven outside;
//   - and once it's pressed, whoever pressed it and those near go through before it falls. With 29 AI players the first two came long before the
//     rest, waited for nobody, pressed both from the near side and stayed there: all 29 were shut out, with the valve on the other side.
static const float ZE_BEHIND_WAIT = 20.0f, ZE_BEHIND_NEAR = 1500.0f, ZE_BEHIND_ZOMBIE = 450.0f;
static const float ZE_BEHIND_FALLS = 9.0f, ZE_BEHIND_PACE = 190.0f; // s from the press to the fall, a little less; and how fast they walk
static const float ZE_TAKE_NEAR = 300.0f, ZE_TAKE_FURTHER = 500.0f; // units: whoever is this near takes it from one who's that much further
static const float ZE_NOWAY_AGAIN = 6.0f; // s till it looks again whether it's still shut
static const int ZE_NOWAY_TIMES = 4;      // after so many looks it goes all the same (something that isn't shut after all)

static bool ZeSegmentMeets(V3 a, V3 b, V3 lo, V3 hi)
{
    float from = 0, to = 1;
    const float p[3] = { a.x, a.y, a.z }, q[3] = { b.x, b.y, b.z }, l[3] = { lo.x, lo.y, lo.z }, h[3] = { hi.x, hi.y, hi.z };
    for (int k = 0; k < 3; k++)
    {
        float d = q[k] - p[k];
        if (fabsf(d) < 0.01f)
        {
            if (p[k] < l[k] || p[k] > h[k])
                return false;
            continue;
        }
        float s = (l[k] - p[k]) / d, e = (h[k] - p[k]) / d;
        from = (std::max)(from, (std::min)(s, e));
        to = (std::min)(to, (std::max)(s, e));
    }
    return from <= to;
}

// (a path's points are on the floor)
static bool ZeWayMeets(V3 feet, const std::vector<V3>& path, size_t from, const std::vector<ZeBlock>& boxes)
{
    V3 at = feet;
    for (size_t i = from; i < path.size(); i++)
    {
        for (auto& b : boxes)
            if (ZeSegmentMeets(at, path[i], b.lo - V3{ 16, 16, 40 }, b.hi + V3{ 16, 16, 8 }))
                return true;
        at = path[i];
    }
    return false;
}

// how many are still to come through what this button shuts, on their way to where everybody goes next. Nobody when the way there
// is shut for the one at the button too: it's what opens it (Hitchhiking's gate, with its wall behind: all eight stood 20 s before it)
static int ZeStillToPass(void* bot, V3 me, const ZeButton& button, V3 next, bool hasNext, float now)
{
    static float nextLook = 0;
    static int last = 0;
    static const ZeButton* lastFor = nullptr;
    if (lastFor == &button && now < nextLook && nextLook < now + 2.0f)
        return last;
    lastFor = &button;
    nextLook = now + 1.0f;
    last = 0;
    std::vector<V3> own;
    std::vector<ZeBlock> shut;
    for (auto& b : g_zeShutBoxes)
        if (!b.open)
            shut.push_back({ b.lo, b.hi });
    if (!hasNext || !FindPath(me, next, own) || ZeWayMeets(me - V3{ 0, 0, 36.0f }, own, 0, shut))
        return 0;
    bool zombie = false;
    ForEntitiesNear(me, ZE_BEHIND_NEAR, [&](void* e) {
        if (e == bot || !(F<int>(Vars(e), EV_FLAGS) & FL_CLIENT) || !Alive(e))
            return;
        V3 at = Origin(e);
        if (ZeIsZombie(e))
        {
            zombie = zombie || Len(at - me) < ZE_BEHIND_ZOMBIE;
            return;
        }
        std::vector<V3> path;
        if (FindPath(at, next, path) && ZeWayMeets(at - V3{ 0, 0, 36.0f }, path, 0, button.shuts))
            last++;
    });
    if (zombie)
        last = 0;
    return last;
}

// the others: is somebody waiting for them at such a button, and where do they have to get to?
static bool ZeGoThrough(void* bot, V3 me, float now, V3& goal)
{
    for (auto& b : g_ze.buttons)
        if (!b.pressed && b.waitFrom > 0 && now >= b.waitFrom && now - b.waitFrom < ZE_BEHIND_WAIT + 3.0f && b.claimedBy != bot &&
            Len(b.beyond - me) < ZE_BEHIND_NEAR)
        {
            goal = b.beyond;
            return true;
        }
    return false;
}

// pressed a moment ago, and the way on goes through what's about to fall: through it now, if there's time
static bool ZeRunThrough(void* bot, ZeBot& z, V3 me, float now, V3& goal)
{
    for (auto& b : g_ze.buttons)
    {
        if (b.shuts.empty() || b.usedSince <= 0 || b.waitFrom <= 0 || now < b.usedSince || now - b.usedSince > ZE_BEHIND_FALLS ||
            (!b.pressed && b.claimedBy == bot))
            continue;
        if (z.runFor != &b || now >= z.runLook || z.runLook > now + 1.0f)
        {
            z.runFor = &b;
            z.runLook = now + 0.5f;
            z.runs = false;
            std::vector<V3> path;
            if (Len(b.beyond - me) < ZE_BEHIND_NEAR && FindPath(me, b.beyond, path) && ZeWayMeets(me - V3{ 0, 0, 36.0f }, path, 0, b.shuts))
            {
                // to the last step that goes through it
                float walk = 0;
                V3 at = me - V3{ 0, 0, 36.0f };
                size_t k = 0;
                for (; k < path.size() && ZeWayMeets(at, path, k, b.shuts); k++)
                    walk += Len(path[k] - at), at = path[k];
                z.runs = walk < (ZE_BEHIND_FALLS - (now - b.usedSince)) * ZE_BEHIND_PACE;
                static int reports = 0;
                if (z.runs && z.runTold != &b && reports++ < 60)
                    Log("ZE: '%s' goes through at (%.0f %.0f %.0f) before it's shut: %.0f to walk, %.1f s left", String(F<int>(Vars(bot), EV_NETNAME)), me.x,
                        me.y, me.z, walk, ZE_BEHIND_FALLS + 1.0f - (now - b.usedSince));
                if (z.runs)
                    z.runTold = &b;
            }
        }
        if (z.runs)
        {
            goal = b.beyond;
            return true;
        }
    }
    return false;
}

// Somebody else's button, or one given up for a moment: this one takes it all the same when it's right there and the other isn't. (The one
// who had claimed the button behind the last sewer was still in the water 2100 units away, 20 s of each 35, with 22 standing at it.)
static bool ZeMuchNearer(void* bot, const ZeButton& b, V3 me)
{
    V3 mid = (b.lo + b.hi) * 0.5f;
    float mine = Len(mid - me);
    if (mine > ZE_TAKE_NEAR)
        return false;
    if (b.claimedBy && b.claimedBy != bot)
        return !Alive(b.claimedBy) || Len(mid - Origin(b.claimedBy)) > mine + ZE_TAKE_FURTHER;
    return b.leftFrom > mine + ZE_TAKE_FURTHER; // (given up by one who got no closer than that)
}

// it's at the button: wait before pressing it?
static bool ZeWaitBehind(void* bot, V3 me, ZeButton& button, V3 next, bool hasNext, float now)
{
    if (button.shuts.empty() || button.usedSince > 0)
        return false;
    // where everybody goes next: the players' next button, after those that shut something (Hitchhiking's two passages side by side)
    int order = 1 << 30;
    for (auto& b : g_ze.buttons)
        if (button.learned && b.learned && !b.pressed && b.shuts.empty() && b.order > button.order && b.order < order)
            order = b.order, next = b.from, hasNext = true;
    if (!hasNext)
        return false;
    button.beyond = next;
    if (button.waitFrom <= 0 || button.waitFrom > now)
        button.waitFrom = now;
    int left = now - button.waitFrom < ZE_BEHIND_WAIT ? ZeStillToPass(bot, me, button, next, hasNext, now) : 0;
    static int reports = 0;
    if (left && !button.waitTold && reports++ < 40)
    {
        V3 m = (button.lo + button.hi) * 0.5f;
        Log("ZE: '%s' waits before pressing the %s at (%.0f %.0f %.0f), it shuts the way behind: %d still to pass",
            String(F<int>(Vars(bot), EV_NETNAME)), button.cls.c_str(), m.x, m.y, m.z, left);
        button.waitTold = true;
    }
    return left > 0;
}

// a button nobody needs, and its way there isn't on the way: left alone
static const float ZE_OPTIONAL_WAY = 450.0f;
static bool ZeFarOptional(const BotState& st, V3 me, const ZeButton& button)
{
    if (!button.optional || button.usedSince > 0 || button.waitFrom > 0)
        return false;
    V3 end = button.learned ? button.from : (button.lo + button.hi) * 0.5f, at = me;
    float left = 0;
    for (size_t i = st.pathIndex; i < st.path.size(); i++)
        left += Len(st.path[i] - at), at = st.path[i];
    return Len2D(at - end) < 100.0f && left > ZE_OPTIONAL_WAY;
}

// its way to the button goes through something shut (not the last steps: a door with its button beside it)
static bool ZeWayShut(const BotState& st, V3 me, const ZeButton& button)
{
    if (st.path.size() < 2)
        return false;
    // (the things themselves, not the areas they touch: the whole floor before Hitchhiking's gate is one of those)
    V3 end = button.learned ? button.from : (button.lo + button.hi) * 0.5f, at = me - V3{ 0, 0, 36.0f };
    for (size_t i = st.pathIndex; i < st.path.size(); i++)
    {
        V3 to = st.path[i];
        for (auto& d : g_zeShutBoxes)
        {
            V3 mid = (d.lo + d.hi) * 0.5f;
            if (Len2D(V3{ (std::max)(d.lo.x, (std::min)(d.hi.x, end.x)), (std::max)(d.lo.y, (std::min)(d.hi.y, end.y)), 0 } - V3{ end.x, end.y, 0 }) < 60.0f &&
                fabsf(mid.z - end.z) < 100.0f)
                continue; // the door with its button beside it
            // (what's between the shins and the head of somebody walking there)
            if (ZeSegmentMeets(at, to, d.lo - V3{ 0, 0, 64.0f }, d.hi - V3{ 0, 0, 24.0f }))
                return true;
        }
        at = to;
    }
    return false;
}
