// A bot on a ladder it didn't mean to climb: it fell or walked into it on its way somewhere else. On a ladder nothing falls, and
// when its own way leads over a drop it stands still: Hitchhiking's last wagon has a hole at its end with the ladder to the roof
// in it, and an AI player hung there for half a minute, seven units too low to step out. It climbs to the end nearer to where it
// goes; from a ladder that leads nowhere it lets go.
static const float LADDER_HANG_TIME = 0.6f, LADDER_HANG_NEAR = 10.0f;

static void LadderHang(void* bot, BotState& st, V3 pos, V3 feet, V3 wp, float now, unsigned short& buttons)
{
    if (st.hangSince <= 0.0f || st.hangSince > now || Len(pos - st.hangAt) > LADDER_HANG_NEAR)
    {
        st.hangSince = now;
        st.hangAt = pos;
        return;
    }
    if (now - st.hangSince < LADDER_HANG_TIME)
        return;
    st.hangSince = now;
    int found = -1;
    for (size_t i = 0; i < g_ladders.size() && found < 0; i++)
    {
        const NavLadder& l = g_ladders[i];
        if (l.bottom >= 0 && pos.x > l.lo.x - 20.0f && pos.x < l.hi.x + 20.0f && pos.y > l.lo.y - 20.0f && pos.y < l.hi.y + 20.0f &&
            pos.z > l.lo.z - 40.0f && feet.z < l.hi.z)
            found = (int)i;
    }
    static int reports = 0;
    if (found < 0)
    {
        buttons |= IN_JUMP;
        if (reports++ < 40)
            Log("bot %d hangs on a ladder that leads nowhere, at (%.0f %.0f %.0f): it lets go", st.slot, pos.x, pos.y, pos.z);
        return;
    }
    const NavLadder& l = g_ladders[found];
    st.climbing = true;
    st.climbLadder = found;
    st.climbUp = wp.z > feet.z - 24.0f || feet.z - l.bottomPoint.z > l.topPoint.z - feet.z;
    if (reports++ < 40)
        Log("bot %d hangs on ladder %d at (%.0f %.0f %.0f), going to (%.0f %.0f %.0f): it climbs %s", st.slot, found, pos.x, pos.y, pos.z,
            wp.x, wp.y, wp.z, st.climbUp ? "up" : "down");
}
