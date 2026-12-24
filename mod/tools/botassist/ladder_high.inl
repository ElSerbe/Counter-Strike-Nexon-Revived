// Ladders that start over the floor (dm_airport's basin, 72 u over it): a body standing under one doesn't touch it, a jump
// does. They weren't linked to the floor below, so bots took the mesh's way up beside them, a wall: the play data of #200
// has them walking into it for minutes.
static const float LADDER_STAND_REACH = 71.0f; // a standing body's height, just under
static const float LADDER_JUMP_REACH = 104.0f; // and with a jump (45 u), with some to spare

// the floor right under a ladder no floor is level with (-1: none, or no room to jump there)
static int LadderHighBottom(const NavLadder& l, V3 mid)
{
    int best = -1;
    float bestGap = 40.0f;
    for (size_t i = 0; i < g_nav.areas.size(); i++)
    {
        const NavArea& a = g_nav.areas[i];
        float gap = AreaGap2D(a, l.lo, l.hi);
        if (gap >= bestGap || (a.attr & NAV_CROUCH))
            continue;
        V3 p = AreaPointNear(a, mid, 0.0f);
        if (p.z > l.lo.z - 40.0f || p.z < l.lo.z - LADDER_JUMP_REACH)
            continue;
        TraceResult tr;
        if (!Trace(p + V3{ 0, 0, 20 }, V3{ p.x, p.y, l.lo.z + 8.0f }, nullptr, 1, tr))
            continue; // something between that floor and the ladder
        bestGap = gap;
        best = (int)i;
    }
    return best;
}

// NavTraverse, walking into the ladder it goes up: jump for it
static bool LadderJumpFor(int slot, float& jumpAt, const NavLadder& l, V3 feet, float gap, bool grounded, float now)
{
    if (!grounded || gap > 24.0f || l.lo.z - feet.z <= LADDER_STAND_REACH || (now >= jumpAt && now - jumpAt < 0.6f))
        return false;
    jumpAt = now;
    static int reports = 0;
    if (reports++ < 20)
        Log("bot %d jumps for the ladder at (%.0f %.0f %.0f), %.0f u over the floor", slot, l.lo.x, l.lo.y, l.lo.z, l.lo.z - feet.z);
    return true;
}
