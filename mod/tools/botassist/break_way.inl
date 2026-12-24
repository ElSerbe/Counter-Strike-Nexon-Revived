// Glass, grilles, planks and crates in the way of a bot botassist walks: it breaks them. The meshes link through them (a
// person shoots them and goes on), and only the modes with code of their own for it did (Zombie Escape, Zombie Files, Zombie
// Shelter, the giant): a bot following a player walked against de_nuke's vent grille or cs_office's windows, turned back,
// and tried again. Found with the crowd simulator (2026-12-22): most of the routes that never arrived ended at one.
static const float BREAK_WAY_AHEAD = 40.0f;   // how far ahead of its body it looks
static const float BREAK_WAY_HEALTH = 400.0f; // tougher ones are part of the map, not in the way
static const float BREAK_WAY_TRY = 6.0f, BREAK_WAY_LEAVE = 30.0f; // no damage done in this time: left alone for this long

static int g_breakWayTold = 0; // log lines

static bool BreakWayMode()
{
    int m = GameMode();
    return m != 16 && m != 20 && m != 28 && m != 33 && m != 49; // soccer, prop hunt (props!), and the ones with their own code
}

// what a person would break: takes damage, isn't too tough, and doesn't blow up (pev->impulse: explodemagnitude)
static bool BreakWayThing(void* e)
{
    const char* cls = e ? ClassName(e) : nullptr;
    if (!cls || strcmp(cls, "func_breakable"))
        return false;
    unsigned char* v = Vars(e);
    float hp = F<float>(v, EV_HEALTH);
    return F<int>(v, EV_SOLID) && F<float>(v, EV_TAKEDAMAGE) != 0.0f && hp > 0.0f && hp <= BREAK_WAY_HEALTH && F<int>(v, 0x1a8) <= 0;
}

// in the way of a bot that would break it (not one it gave up on)
static bool BreakWayWants(const BotState& st, void* e, float now)
{
    return BreakWayMode() && BreakWayThing(e) && !(e == st.breakWayBad && now < st.breakWayBadUntil && st.breakWayBadUntil - now <= BREAK_WAY_LEAVE);
}

static void BreakWay(void* bot, BotState& st, float* aim, float& fwd, float& side, unsigned short& buttons)
{
    float now = Now();
    if (!g_TraceHull || st.path.empty() || now - st.navLastCall > 0.25f || now < st.navLastCall || now < st.ladderWaitUntil || !BreakWayMode() || !Alive(bot))
    {
        st.breakWay = nullptr;
        return;
    }
    if (buttons & IN_ATTACK)
    {
        st.breakWay = nullptr; // shooting at someone: that first
        return;
    }
    unsigned char* v = Vars(bot);
    float feet = Origin(bot).z - ((F<int>(v, EV_FLAGS) & 0x4000 /* FL_DUCKING */) ? 18.0f : 36.0f);
    V3 pos = Origin(bot);
    if (now >= st.breakWayLook || st.breakWayLook - now > 1.0f)
    {
        st.breakWayLook = now + 0.15f;
        void* was = st.breakWay;
        st.breakWay = nullptr;
        V3 wp = st.pathIndex < st.path.size() ? st.path[st.pathIndex] : pos;
        float moveYaw = st.breakWayYaw;
        if (!was)
        {
            if (fabsf(fwd) < 1.0f && fabsf(side) < 1.0f)
                return;
            moveYaw = aim[1] + atan2f(-side, fwd) * RAD; // the way it walks (sidemove positive is right)
        }
        V3 low{ pos.x, pos.y, feet + 37.0f }; // the crouched body over a step
        TraceResult tr;
        HullLine(low, low + YawDir(moveYaw) * BREAK_WAY_AHEAD, 1, bot, tr);
        void* e = tr.flFraction < 0.99f || tr.fStartSolid ? tr.pHit : nullptr;
        if (!BreakWayWants(st, e, now))
            return;
        unsigned char* ev = Vars(e);
        float top = F<float>(ev, EV_ABSMAX + 8);
        if (top <= feet + 18.0f || (st.pathIndex + 1 < st.path.size() && fabsf(top - wp.z) < 20.0f && wp.z > feet + 12.0f))
            return; // walked over, or its way goes on top of it (a crate)
        float hp = F<float>(ev, EV_HEALTH);
        if (e != was || hp < st.breakWayHp)
        {
            if (e != was && g_breakWayTold++ < 40)
                Log("bot %d breaks a %s in its way at (%.0f %.0f %.0f), health %.0f", st.slot, ClassName(e), pos.x, pos.y, pos.z, hp);
            st.breakWaySince = now;
            st.breakWayHp = hp;
        }
        else if (now - st.breakWaySince > BREAK_WAY_TRY)
        {
            st.breakWayBad = e;
            st.breakWayBadUntil = now + BREAK_WAY_LEAVE;
            Log("bot %d leaves the %s at (%.0f %.0f %.0f): no damage done to it", st.slot, ClassName(e), pos.x, pos.y, pos.z);
            return;
        }
        st.breakWay = e;
        st.breakWayYaw = moveYaw;
    }
    if (!st.breakWay || !BreakWayThing(st.breakWay))
        return;
    std::string nade = SlotClass(bot, 4);
    const char* held = MaHeldClass(bot);
    if (held && !nade.empty() && nade == held)
        return; // not with a grenade
    // at its nearest point, a little inside; still meanwhile (against it with a blade in hand)
    unsigned char* ev = Vars(st.breakWay);
    V3 eye = Eye(bot), lo = Vec((float*)(ev + EV_ABSMIN)), hi = Vec((float*)(ev + EV_ABSMAX)), at = pos + YawDir(st.breakWayYaw) * 64.0f;
    auto in = [](float x, float a, float b) { float m = min(6.0f, (b - a) * 0.5f); return x < a + m ? a + m : x > b - m ? b - m : x; };
    V3 to{ in(at.x, lo.x, hi.x), in(at.y, lo.y, hi.y), in(eye.z, lo.z, hi.z) };
    V3 d = to - eye;
    aim[0] = -atan2f(d.z, Len2D(d)) * RAD;
    aim[1] = AngleDiff(YawOf(d), 0.0f);
    float *va = (float*)(v + EV_VANGLE), *ang = (float*)(v + EV_ANGLES);
    va[0] = aim[0], va[1] = aim[1], va[2] = 0;
    ang[0] = aim[0] / -3.0f, ang[1] = aim[1];
    fwd = 60.0f;
    side = 0.0f;
    buttons &= ~(IN_ATTACK | IN_JUMP);
    if (fmodf(now, 0.24f) < 0.12f)
        buttons |= IN_ATTACK; // tapped: a pistol fires once a press
    st.navAnchor = pos; // busy, not stuck
    st.navAnchorAt = now;
}
