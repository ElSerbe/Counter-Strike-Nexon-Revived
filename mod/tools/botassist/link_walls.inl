// botassist: drawn links with a wall between their ends. Included by botassist.cpp before NavTraverse.
//
// A jump learned from a recording keeps where the player took off and where he landed, not the way in between: in Hitchhiking's
// sewer people swam round the end of a wall, and the link went straight through it. Two AI players jumped at that wall from one
// minute to the end of every round. A jump that ends where it began is looked into: with a wall of the map between the
// ends at any height a jump gets to, the link is no way for anybody (a door or a person in between is another matter: those
// go away).
static const float LW_SAME = 40.0f;            // landed this near to where it took off, and
static const float LW_SHORT = 40.0f;           // this far from the link's end: it led nowhere
static const float LW_STEP = 8.0f, LW_HIGH = 72.0f; // heights over the floors looked at (a crouched jump gets to 63)

// nothing of the map between two places for a crouched body whose feet are this much above them
static bool LinkClearAt(V3 a, V3 b, float up, void* skip)
{
    TraceResult tr;
    a.z += up + 19.0f;
    b.z += up + 19.0f;
    HullLine(a, b, 1, skip, tr);
    if (!tr.fStartSolid && tr.flFraction >= 1.0f)
        return true;
    return !tr.fAllSolid && tr.pHit && strcmp(ClassName(tr.pHit), "worldspawn") != 0; // (something that may move or break)
}

static bool LinkThroughWall(const NavLink& k, void* skip)
{
    if (!g_TraceHull || k.kind == LINK_LADDER)
        return false;
    V3 a = g_linkPoints[k.a].pos, b = g_linkPoints[k.b].pos;
    const float top = (std::max)(a.z, b.z);
    for (float up = 0; up <= LW_HIGH; up += LW_STEP)
        if (LinkClearAt(a, b, up, skip) || LinkClearAt(V3{ a.x, a.y, top }, V3{ b.x, b.y, top }, up, skip))
            return false;
    return true;
}

// a jump along a link has ended here
static void LinkJumpEnded(void* bot, BotState& st, V3 pos)
{
    if (st.jumpLink < 0 || st.jumpLink >= (int)g_links.size() || !(F<int>(Vars(bot), EV_FLAGS) & 0x200 /* FL_ONGROUND */))
        return;
    NavLink& k = g_links[st.jumpLink];
    if (k.off || k.made || Len2D(pos - st.jumpLinkFrom) > LW_SAME || Len2D(pos - g_linkPoints[k.b].pos) < LW_SHORT)
        return;
    if (!LinkThroughWall(k, bot))
        return;
    k.off = true;
    st.linkHoldUntil = 0;
    st.nextRepath = 0;
    V3 a = g_linkPoints[k.a].pos, b = g_linkPoints[k.b].pos;
    static int reports = 0;
    if (reports++ < 40)
        Log("links: the jump from (%.0f %.0f %.0f) to (%.0f %.0f %.0f) goes through a wall (bot %d jumped at it from (%.0f %.0f %.0f)): no way for anybody",
            a.x, a.y, a.z, b.x, b.y, b.z, st.slot, pos.x, pos.y, pos.z);
}
