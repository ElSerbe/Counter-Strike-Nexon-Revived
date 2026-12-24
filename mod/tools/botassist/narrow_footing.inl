// botassist: nobody sidesteps off a beam. Included by botassist.cpp.
//
// Adapted from Loner-Strike's bot brain (LsBeside, LsNarrowFooting and LsNoSidestep in cs_bot_ls.cpp,
// https://github.com/jamesontucker/ReGameDLL_CS): MIT, Copyright (c) 2015-2025 ReGameDLL_CS Contributors, see
// LICENSE-ReGameDLL_CS.txt beside this file.
//
// On a strip about a stride wide with a drop that hurts beside it, whatever asked for a step to the side (a dodge, a look around
// while walking, getting round a teammate) took the bot off it. There the move keeps only its part along the strip. A bot whose
// whole way goes across it (it means to get down there) is let go after a second.
static const float NF_STRIP = 40.0f, NF_SIDE = 40.0f, NF_EVERY = 0.2f, NF_ACROSS = 1.0f, NF_LET_GO = 2.0f,
                   NF_HURTS = 236.0f; // a fall of 10 damage
struct NarrowState { float next = 0, along = 0, acrossSince = 0, freeUntil = 0; bool on = false; };
static NarrowState g_narrow[65];

static int NfBeside(void* bot, V3 pos, float yaw) // 0 floor, 1 a wall, 2 a drop that hurts (or something that kills)
{
    TraceResult tr;
    V3 dir{ cosf(yaw / RAD), sinf(yaw / RAD), 0 }, low = pos - V3{ 0, 0, 12 };
    if (!Trace(low, low + dir * NF_SIDE, bot, 1, tr))
        return 1;
    return DropAhead(bot, pos, yaw, NF_SIDE + 8.0f, NF_HURTS) ? 2 : 0;
}

static bool NfNarrow(void* bot, V3 pos, V3 vel, float viewYaw, NarrowState& n, float now)
{
    if (now < n.next && now > n.next - 1.0f)
        return n.on;
    n.next = now + NF_EVERY;
    n.on = false;
    int a = AreaAt(pos);
    if (a < 0 || min(g_nav.areas[a].hi[0] - g_nav.areas[a].lo[0], g_nav.areas[a].hi[1] - g_nav.areas[a].lo[1]) > NF_STRIP)
        return false;
    bool moving = vel.x * vel.x + vel.y * vel.y > 30.0f * 30.0f;
    float yaw = moving ? atan2f(vel.y, vel.x) * RAD : viewYaw;
    for (int pair = 0; pair < (moving ? 1 : 2); pair++) // across its way; standing, along it too
    {
        float across = yaw + 90.0f * (1 - pair);
        int one = NfBeside(bot, pos, across);
        int other = one ? NfBeside(bot, pos, across + 180.0f) : 0;
        if ((one == 2 && other) || (other == 2 && one))
        {
            n.on = true;
            n.along = across - 90.0f;
            float w = g_nav.areas[a].hi[0] - g_nav.areas[a].lo[0], h = g_nav.areas[a].hi[1] - g_nav.areas[a].lo[1];
            if (w >= 1.5f * h || h >= 1.5f * w) // the strip's own long side, when it has one
                n.along = w > h ? 0.0f : 90.0f;
            return true;
        }
    }
    return false;
}

static void NarrowFooting(void* bot, const float* aim, float& fwd, float& side, unsigned short& buttons, float now)
{
    int i = CwIndex(bot);
    unsigned char* v = Vars(bot);
    if (i < 1 || i > 64 || (fwd == 0 && side == 0) || !(F<int>(v, EV_FLAGS) & FL_ONGROUND) || (buttons & IN_JUMP) ||
        F<int>(v, NAV_EV_MOVETYPE) == NAV_MOVETYPE_FLY || !Alive(bot) || PwIsZombie(bot)) // (a zombie falls as far as it wants)
        return;
    NarrowState& n = g_narrow[i];
    V3 vel{ F<float>(v, EV_VELOCITY), F<float>(v, EV_VELOCITY + 4), 0 };
    if (now < n.freeUntil && n.freeUntil - now <= NF_LET_GO)
        return;
    if (!NfNarrow(bot, Origin(bot), vel, aim[1], n, now))
        return;
    float c = cosf(aim[1] / RAD), s = sinf(aim[1] / RAD), ax = cosf(n.along / RAD), ay = sinf(n.along / RAD);
    float wx = c * fwd + s * side, wy = s * fwd - c * side; // the move in the world
    float k = wx * ax + wy * ay, across = fabsf(wy * ax - wx * ay);
    if (across > fabsf(k)) // its way goes down there
    {
        if (!n.acrossSince || now < n.acrossSince || now - n.acrossSince > 2 * NF_ACROSS)
            n.acrossSince = now;
        else if (now - n.acrossSince > NF_ACROSS)
        {
            n.freeUntil = now + NF_LET_GO;
            n.acrossSince = 0;
            return;
        }
    }
    else
        n.acrossSince = 0;
    fwd = ax * k * c + ay * k * s;
    side = ax * k * s - ay * k * c;
    buttons &= ~(IN_FORWARD | IN_BACK | IN_MOVELEFT | IN_MOVERIGHT);
    buttons |= (fwd > 1.0f ? IN_FORWARD : fwd < -1.0f ? IN_BACK : 0) | (side > 1.0f ? IN_MOVERIGHT : side < -1.0f ? IN_MOVELEFT : 0);
}
