// ---------------------------------------------------------------- the AI players jump as they run (Extra Settings > Moving, #385)
// People who cross a map with nobody around hop along; the game's AI never does. With the room's option (off by default) some of
// the bots do it now and then ("Some"), or all of them nearly every time ("Many"): two to five jumps in a row on a straight stretch.
//
// Only where a jump can't take them anywhere they weren't going: running at their full speed, straight for a while already, with a
// body's room and the floor going on ahead for the whole jump and a bit more, dry, standing, and with no fight on. Each landing
// looks again. They jump by the game's rules, with the key new at each landing, so they tire like anybody (unless the room has
// "Jumps in a row"), which is why it's a few jumps and then a rest.
static const float BH_SPEED = 190.0f;    // u/s at least
static const float BH_STRAIGHT = 0.6f;   // s without a turn before the first one
static const float BH_TURN = 9.0f;       // degrees that count as one
static const float BH_AIR = 0.67f;       // s a jump on the flat lasts
static const float BH_AFTER = 80.0f;     // u of way it has to have after the landing
static const float BH_QUIET = 3.0f;      // s since its last shot
static const float BH_STEP = 40.0f;      // u between the floor's samples
static const int BH_EV_WATERLEVEL = 0x1f0; // (0x1ec is the most armor it can have: until 2026-12-29 whoever had some was "in the water")

struct BhBot
{
    void* bot = nullptr;
    float yaw = 0, since = 0; // where it runs to, and since when
    float shot = -100, rest = 0;
    int left = 0;             // jumps left of this run
    bool air = false;
};
static BhBot g_bhBots[65];
static int g_bhLevel = -1, g_bhJumps = 0;

// not where a jump is part of the game, gives somebody away or moves a character of its own: Challenge, Soccer, Beast, Hide and
// Seek, All Star, Prop Hunt, Hide-Out, Touchdown
static bool BhMode(int mode)
{
    static const int no[] = { 12, 16, 27, 37, 40, 41, 46, 48, 49, 55 };
    return std::find(std::begin(no), std::end(no), mode) == std::end(no);
}

static float BhRandom()
{
    static unsigned seed = 20261228;
    seed = seed * 1103515245u + 12345u;
    return ((seed >> 16) & 0x7fff) / 32768.0f;
}

// a bot that follows a way of ours: is that way straight on for as long?
static bool BhRoute(const BotState& st, V3 at, V3 dir, float length)
{
    if (!st.ordered || st.path.empty())
        return true; // (the game's AI walks by itself: that it has gone straight on is all that's known)
    for (size_t k = st.pathIndex; k < st.path.size(); k++)
    {
        V3 d = st.path[k] - at;
        float on = d.x * dir.x + d.y * dir.y;
        if (fabsf(d.x * dir.y - d.y * dir.x) > 24.0f || (k < st.pathFlags.size() && st.pathFlags[k]))
            return false;
        if (on >= length)
            return true;
    }
    return false;
}

// room for the body and a floor under it, all the way
static bool BhWay(void* bot, V3 at, V3 dir, float length)
{
    TraceResult tr;
    memset(&tr, 0, sizeof(tr));
    float a[3] = { at.x, at.y, at.z + 2.0f }, b[3] = { at.x + dir.x * length, at.y + dir.y * length, at.z + 2.0f };
    g_TraceHull(a, b, 0, 1 /* standing */, bot, &tr);
    if (tr.fStartSolid || tr.flFraction < 1.0f)
        return false;
    a[2] = b[2] = at.z + 44.0f; // and as high as it gets, or it bumps its head
    memset(&tr, 0, sizeof(tr));
    g_TraceHull(a, b, 0, 1, bot, &tr);
    if (tr.fStartSolid || tr.flFraction < 1.0f)
        return false;
    for (float on = BH_STEP; on <= length; on += BH_STEP)
    {
        float c[3] = { at.x + dir.x * on, at.y + dir.y * on, at.z }, d[3] = { c[0], c[1], at.z - 38.0f };
        memset(&tr, 0, sizeof(tr));
        g_TraceHull(c, d, 1, 3 /* crouched: the body's middle is 18 above its feet */, bot, &tr);
        if (tr.fStartSolid || tr.flFraction >= 1.0f || tr.vecPlaneNormal[2] < 0.9f)
            return false;
    }
    return true;
}

static void BunnyHop(void* bot, const BotState& st, const float* aim, float fwd, float side, unsigned short& buttons, float now)
{
    int how = g_roomOpts.botHops, i = g_IndexOfEdict ? g_IndexOfEdict(bot) : 0;
    if (!how || i < 1 || i > 64 || !g_TraceHull)
        return;
    if (g_bhLevel != g_nav.level)
    {
        g_bhLevel = g_nav.level;
        g_bhJumps = 0;
        for (auto& b : g_bhBots)
            b = BhBot();
    }
    BhBot& b = g_bhBots[i];
    if (b.bot != bot || now < b.since)
        b = BhBot(), b.bot = bot, b.since = now;
    unsigned char* v = Vars(bot);
    int flags = F<int>(v, EV_FLAGS);
    if (buttons & (IN_ATTACK | IN_RELOAD | 0x800 /* IN_ATTACK2 */ | 0x20 /* IN_USE */))
        b.shot = now;
    V3 speed = Vec((float*)(v + EV_VELOCITY));
    float fast = Len2D(speed), heading = atan2f(speed.y, speed.x) * 57.29578f, wish = aim[1] - atan2f(side, fwd) * 57.29578f;
    // whatever makes it do something else ends the run of jumps, on the ground or not
    if (F<int>(v, NAV_EV_MOVETYPE) != 3 /* MOVETYPE_WALK */ || F<int>(v, EV_DEADFLAG) || (flags & (FL_DUCKING | FL_FROZEN)) || (buttons & IN_DUCK) || F<int>(v, BH_EV_WATERLEVEL) > 0 ||
        st.target || now - b.shot < BH_QUIET || HeldStill(bot) || fast < BH_SPEED || fabsf(fwd) + fabsf(side) < 100.0f || fabsf(AngleDiff(wish, heading)) > BH_TURN)
    {
        b.left = 0;
        b.since = now;
        b.air = false;
        return;
    }
    if (!(flags & FL_ONGROUND))
    {
        b.air = true;
        if (b.left > 0)
            buttons &= ~IN_JUMP; // a new press at the landing
        return;
    }
    bool landed = b.air;
    b.air = false;
    if (buttons & IN_JUMP) // something else of its own
    {
        b.left = 0;
        b.since = now;
        return;
    }
    if (!landed || b.left <= 0)
    {
        if (fabsf(AngleDiff(heading, b.yaw)) > BH_TURN)
        {
            b.yaw = heading;
            b.since = now;
        }
        b.left = 0;
        if (now - b.since < BH_STRAIGHT || now < b.rest)
            return;
        // some never do it; which ones, by their place in the match
        bool likes = how >= 2 || (i * 7 + g_nav.level) % 5 < 2;
        b.rest = now + (how >= 2 ? 1.5f : 4.0f) + BhRandom() * (how >= 2 ? 3.0f : 10.0f);
        if (!likes || BhRandom() > (how >= 2 ? 0.8f : 0.5f))
            return;
        b.left = 2 + (int)(BhRandom() * (how >= 2 ? 3.99f : 1.99f));
    }
    V3 at = Origin(bot), dir{ speed.x / fast, speed.y / fast, 0 };
    float length = fast * BH_AIR + BH_AFTER;
    if (!BhRoute(st, at, dir, length) || !BhWay(bot, at, dir, length))
    {
        b.left = 0;
        return;
    }
    buttons |= IN_JUMP;
    b.left--;
    if (!b.left)
        b.rest = (std::max)(b.rest, now + (how >= 2 ? 2.0f : 5.0f));
    if (++g_bhJumps == 1 || g_bhJumps == 100)
        Log("bunny hop: %d jump%s of the AI players as they run (%s)", g_bhJumps, g_bhJumps == 1 ? "" : "s", how >= 2 ? "many" : "some");
}
