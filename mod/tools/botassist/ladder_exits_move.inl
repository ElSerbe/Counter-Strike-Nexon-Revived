// botassist: taking a way off a ladder halfway (ladder_exits.inl), for NavTraverse. Included by botassist.cpp before
// NavTraverse.
//
// The path has the ladder's foot (or top) and then the landing, flagged NAV_EXIT_FLAG + 2 x exit (+ 1 from the top).
// Till it is off, the bot climbs the ladder up or down to the exit's height (NavTraverse's ladder climb, given the
// ladder and a waypoint just past that height), then: a jump presses the jump key a moment, looking at the ladder, and
// steers at the landing in the air; a step presses the side key towards the floor beside it. Its path stays meanwhile
// (BotState::exitHoldUntil). Landed somewhere else, or back on the ladder, counts against the exit.

// true: done this move (fwd, side, aim, buttons set); false with ladderFlag/climbTo set: climb the ladder to there first
static bool LadderExitStep(void* bot, BotState& st, int flag, V3 pos, V3 feet, bool onLadder, float* aim, float& fwd, float& side,
                           unsigned short& buttons, int& ladderFlag, V3& climbTo)
{
    float now = Now();
    int ei = (flag - NAV_EXIT_FLAG) / 2;
    NavLadderExit& x = g_ladderExits[ei];
    bool fromTop = ((flag - NAV_EXIT_FLAG) & 1) != 0;
    unsigned char* v = Vars(bot);
    float* va = (float*)(v + EV_VANGLE);
    float* ang = (float*)(v + EV_ANGLES);
    auto look = [&](float yaw, float pitch) {
        aim[0] = va[0] = pitch;
        aim[1] = va[1] = AngleDiff(yaw, 0.0f);
        va[2] = 0;
        ang[0] = pitch / -3.0f;
        ang[1] = va[1];
    };
    if (st.exitDone != flag)
    {
        bool up = !fromTop;
        bool there = up ? feet.z >= x.at.z - 12.0f : feet.z <= x.at.z + 12.0f;
        if (!onLadder || !there)
        {
            ladderFlag = x.ladder + 1;
            climbTo = V3{ x.at.x, x.at.y, x.at.z + (up ? 20.0f : -20.0f) };
            return false;
        }
        st.exitDone = flag;
        st.exitAt = now;
        st.exitHoldUntil = now + 2.5f;
        static int reports = 0, reportLevel = -1;
        if (reportLevel != g_nav.level)
            reportLevel = g_nav.level, reports = 0;
        if (reports++ < 60)
            Log("bot %d gets off ladder %d halfway (%s at %.0f %.0f %.0f) to land at (%.0f %.0f %.0f)", st.slot, x.ladder,
                x.jump ? "a jump back" : "a step to the side", feet.x, feet.y, feet.z, x.land.x, x.land.y, x.land.z);
    }
    st.climbing = true; // (its path stays till it lands: NextWaypoint)
    buttons &= ~IN_DUCK;
    st.duckUntil = 0;
    float since = now - st.exitAt;
    bool grounded = (F<int>(v, EV_FLAGS) & FL_ONGROUND) != 0;
    if (onLadder && since > 0.6f)
    {
        // still on it, or on it again: this way off doesn't work from here
        x.fails++;
        Log("bot %d: the way off ladder %d at (%.0f %.0f %.0f) didn't work (%d of %d)%s", st.slot, x.ladder, x.at.x, x.at.y, x.at.z,
            x.fails, LADDER_EXIT_FAILS, x.fails >= LADDER_EXIT_FAILS ? ": left out for this map" : "");
        st.exitDone = 0;
        st.exitHoldUntil = 0;
        st.nextRepath = 0;
        st.path.clear();
        return true;
    }
    if (!onLadder && grounded && since > 0.15f)
    {
        // landed: where it should?
        int here = AreaAt(pos);
        if (here != x.area && Len2D(feet - x.land) > 64.0f)
        {
            x.fails++;
            Log("bot %d: off ladder %d it landed at (%.0f %.0f %.0f), not at (%.0f %.0f %.0f) (%d of %d)%s", st.slot, x.ladder, feet.x,
                feet.y, feet.z, x.land.x, x.land.y, x.land.z, x.fails, LADDER_EXIT_FAILS,
                x.fails >= LADDER_EXIT_FAILS ? ": left out for this map" : "");
            st.nextRepath = 0;
            st.path.clear();
        }
        st.exitDone = 0;
        st.exitHoldUntil = 0;
        // (on the landing's floor: NextWaypoint passes the landing point and goes on)
        float yaw = YawOf(x.land - pos);
        float rel = AngleDiff(yaw, aim[1]) / RAD;
        fwd = cosf(rel) * 250.0f;
        side = -sinf(rel) * 250.0f;
        buttons &= ~IN_JUMP;
        return true;
    }
    V3 toLadder{ -x.face.x, -x.face.y, 0 };
    if (onLadder)
    {
        look(YawOf(toLadder), 0.0f);
        if (x.jump)
        {
            fwd = side = 0;
            buttons |= IN_JUMP; // thrown off straight back
        }
        else
        {
            // along the ladder: the side key (its right, looking at the ladder: forward turned 90 degrees clockwise)
            float yaw = YawOf(toLadder) / RAD;
            V3 right{ sinf(yaw), -cosf(yaw), 0 };
            fwd = 0;
            side = (x.dir.x * right.x + x.dir.y * right.y) >= 0 ? 250.0f : -250.0f;
            buttons &= ~IN_JUMP;
        }
        return true;
    }
    // in the air or just off: at the landing (the little the air lets a body steer)
    buttons &= ~IN_JUMP;
    float yaw = YawOf(x.land - pos);
    look(yaw, 0.0f);
    fwd = Len2D(x.land - pos) > 12.0f ? 250.0f : 0.0f;
    side = 0;
    return true;
}
