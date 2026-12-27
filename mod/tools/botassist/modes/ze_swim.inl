// botassist: an AI player in the water under something (Zombie Escape). Included by zombie_escape.inl before ZeMove.
//
// Whoever falls short of Blood Castle's boat swims up, and comes up under its hull. There a body has no room to stand, so
// "is it safe to walk that way" (ZConSafeYaw) said no to every direction and the bot stayed there for good, and in the way of
// the boat (#361). Under something: it swims, a little lower, to the closest place with nothing overhead; there it comes
// straight up, and then goes where it was going (out of the open water they climb aboard in a second and a half).
//
// And the other way round, a way that goes on below the surface: Hitchhiking's pool has a flooded passage, and swimming at
// the surface a body meets the wall above its mouth, one unit too high. All eight stayed there till the zombies won. With its
// waypoint below the water and no way ahead at its height, it swims down to the height where there is one, and doesn't come
// up while there's something overhead.
static const float ZE_SWIM_REACH = 320.0f, ZE_SWIM_STEP = 32.0f; // how far it looks for open water
static const float ZE_SWIM_UP = 1.2f;                            // s it comes straight up once out
static const float ZE_DIVE_AHEAD = 64.0f, ZE_DIVE_DEEP = 256.0f, ZE_DIVE_STEP = 8.0f, ZE_DIVE_SPEED = 200.0f;

enum ZeSwimWay { ZE_SWIM_FREE, ZE_SWIM_OUT, ZE_SWIM_RISE, ZE_SWIM_DIVE };
struct ZeSwim
{
    float checkAt = 0, riseUntil = 0, yaw = 0;
    float down = 0, downAt = 0; // how much lower it has to be, and when that was last so
    bool under = false, dive = false, told = false;
};
static std::map<void*, ZeSwim> g_zeSwims;

static bool ZeSwimClear(void* bot, V3 a, V3 b, int hull)
{
    TraceResult tr;
    memset(&tr, 0, sizeof(tr));
    float p[3] = { a.x, a.y, a.z }, q[3] = { b.x, b.y, b.z };
    g_TraceHull(p, q, 1, hull, bot, &tr);
    return !tr.fStartSolid && !tr.fAllSolid && tr.flFraction >= 1.0f;
}

// how much lower the body has to be to go on towards the waypoint (0: it can at this height), or -1: nowhere
static float ZeDiveDepth(void* bot, V3 me, V3 wp, float wayYaw, int hull)
{
    V3 step = YawDir(wayYaw) * (std::min)(ZE_DIVE_AHEAD, (std::max)(Len2D(wp - me), 16.0f));
    for (float d = 0; d <= ZE_DIVE_DEEP; d += ZE_DIVE_STEP)
    {
        V3 at = me - V3{ 0, 0, d };
        if (d > 0 && !ZeSwimClear(bot, me, at, hull))
            break;
        if (ZeSwimClear(bot, at, at + step, hull))
            return d;
    }
    return -1.0f;
}

// what the move's upward part has to be (0: the usual)
static float ZeSwimUpMove(void* bot, float now)
{
    auto s = g_zeSwims.find(bot);
    return s != g_zeSwims.end() && s->second.dive && s->second.down > 0 && fabsf(now - s->second.downAt) < 0.5f ? -ZE_DIVE_SPEED : 0.0f;
}

static ZeSwimWay ZeSwimUnder(void* bot, V3 me, V3 wp, float wayYaw, float now, float& yaw)
{
    if (!g_TraceHull)
        return ZE_SWIM_FREE;
    ZeSwim& s = g_zeSwims[bot];
    if (now >= s.checkAt || s.checkAt > now + 5.0f) // (a new map's clock begins again)
    {
        s.checkAt = now + 0.3f;
        const bool was = s.under;
        int hull = (F<int>(Vars(bot), EV_FLAGS) & 0x4000 /* FL_DUCKING */) ? HULL_DUCK : 1;
        s.dive = false;
        if (wp.z + 36.0f < me.z + 4.0f) // its waypoint is below the surface
        {
            float d = ZeDiveDepth(bot, me, wp, wayYaw, hull);
            V3 low = me - V3{ 0, 0, 4.0f };
            s.dive = d > 0 || (d == 0 && ZeSwimClear(bot, low, low, hull) && !ZeSwimClear(bot, low, me + V3{ 0, 0, 40.0f }, hull));
            s.down = d;
            s.downAt = now;
            if (s.dive)
            {
                s.checkAt = now + 0.1f;
                s.under = false;
                static int reports = 0;
                if (!s.told && d > 0 && reports++ < 20)
                    Log("ZE: '%s' dives at (%.0f %.0f %.0f): the way to (%.0f %.0f %.0f) is %.0f u lower",
                        String(F<int>(Vars(bot), EV_NETNAME)), me.x, me.y, me.z, wp.x, wp.y, wp.z, d);
                s.told = true;
                return ZE_SWIM_DIVE;
            }
        }
        s.told = false;
        // (touching what's overhead counts as inside it: looked at from a little lower)
        V3 low = me - V3{ 0, 0, 4.0f };
        s.under = ZeSwimClear(bot, low, low, hull) && !ZeSwimClear(bot, low, me + V3{ 0, 0, 16.0f }, hull);
        if (s.under)
        {
            bool found = false;
            for (float r = ZE_SWIM_STEP; r <= ZE_SWIM_REACH && !found; r += ZE_SWIM_STEP)
            {
                float best = 1e9f;
                for (int k = 0; k < 16; k++)
                {
                    float y = k * 22.5f, off = fabsf(AngleDiff(y, wayYaw));
                    V3 to = low + YawDir(y) * r;
                    if (off >= best || !ZeSwimClear(bot, low, to, hull) || !ZeSwimClear(bot, to, to + V3{ 0, 0, 72.0f }, hull))
                        continue;
                    best = off;
                    s.yaw = y;
                    found = true;
                }
            }
            if (!found)
                s.under = false; // (no way out that it knows of: as always)
        }
        else if (was)
            s.riseUntil = now + ZE_SWIM_UP;
    }
    if (s.dive)
        return ZE_SWIM_DIVE;
    if (s.under)
    {
        yaw = s.yaw;
        return ZE_SWIM_OUT;
    }
    return now < s.riseUntil && s.riseUntil < now + 5.0f ? ZE_SWIM_RISE : ZE_SWIM_FREE;
}
