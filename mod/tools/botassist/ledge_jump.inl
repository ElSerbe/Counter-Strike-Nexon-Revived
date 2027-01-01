// ---------------------------------------------------------------- jumps onto a high step
// The game's jump is lower for 1.3 s after the one before: 268 u/s less 19 % for each second of pev fuser2 left (mp.dll 0x114e5af0's
// jump, 1315.79 ms set by each one). A step of 50-60 units needs nearly all of it and the legs tucked in the air, so a bot that had just
// jumped hit its edge, and tried again at once, tired each time: 8 s each at Blood Castle's step at (1376, 120), up to 39, with the zombies
// behind. Jumping crouched is 18 units short too. NavTraverse notes the step in front (LedgeNote); from there on its keys are decided here, over
// everything else (being stuck also makes them jump, which made it tired again): on its feet, still until the jump gets there (the ledge it
// stands on may be 16 units deep: it fell off those as it turned), straight at the step, and straight on in the air.
static const int LJ_FUSER2 = 0x288;
static const float LJ_SPEED = 268.33f, LJ_TIRED = 0.00019f, LJ_GRAVITY2 = 1600.0f, LJ_TUCK = 15.5f; // (18 of the legs, less a margin)

static bool LedgeRested(void* bot, float rise)
{
    const float tired = F<float>(Vars(bot), LJ_FUSER2);
    if (!(tired > 20.0f && tired < 2000.0f))
        return true;
    const float up = LJ_SPEED * (1.0f - tired * LJ_TIRED);
    return up * up / LJ_GRAVITY2 + LJ_TUCK >= rise;
}

static const float LJ_HIGH = 42.0f;    // from here on a jump needs the legs tucked and some rest
static const float LJ_TRIES = 6.0f;    // seconds at the same step before it's left to the rest (LJ_OFF seconds)
static const float LJ_OFF = 3.0f;

static void LedgeNote(BotState& st, V3 pos, float feetZ, float rise, V3 to, float now)
{
    if (fabsf(feetZ - st.ledgeZ) > 6.0f || Len2D(pos - st.ledgePos) > 64.0f || now > st.ledgeUntil + 2.0f || now < st.ledgeSince)
        st.ledgeSince = now;
    st.ledgeRise = rise;
    st.ledgeZ = feetZ;
    st.ledgePos = pos;
    st.ledgeTo = to;
    st.ledgeUntil = now + 2.0f;
}

// how high the step is between it and the waypoint (0: none it can jump on)
static float LedgeAhead(void* bot, V3 pos, V3 feet, V3 dir)
{
    float rise = 0;
    for (float d : { 20.0f, 36.0f }) // (a bevelled edge: its top is a bit further in)
    {
        V3 probe = pos + dir * d;
        probe.z = feet.z + JUMP_RISE + 8.0f;
        bool hurts = false;
        const float z = FloorUnder(bot, probe, JUMP_RISE + 72.0f, hurts) - feet.z;
        if (hurts || z < -1e7f)
            break;
        if (z > rise && z > 20.0f && z <= JUMP_RISE)
            rise = z;
    }
    return rise;
}

// a standing body fits there
static bool LedgeRoom(void* bot, V3 at)
{
    TraceResult tr{};
    g_TraceHull(&at.x, &at.x, 1, 1, bot, &tr);
    return !tr.fStartSolid && !tr.fAllSolid;
}

// the last word about its jump (after everything else has decided its keys)
static void LedgeJump(void* bot, BotState& st, float& fwd, float& side, unsigned short& buttons, float now)
{
    unsigned char* v = Vars(bot);
    const int flags = F<int>(v, EV_FLAGS);
    const V3 pos = Origin(bot);
    auto straight = [&]() {
        const float turn = AngleDiff(YawOf(st.ledgeTo - pos), ((float*)(v + EV_VANGLE))[1]) / RAD;
        fwd = cosf(turn) * 400.0f;
        side = -sinf(turn) * 400.0f;
    };
    if (F<int>(v, 0x118) == 5) // (on a ladder)
        return;
    if (!(flags & 0x200))
    {
        if (now < st.ledgeAirUntil && st.ledgeAirUntil - now < 1.5f && Len2D(st.ledgeTo - pos) > 6.0f)
            straight();
        return;
    }
    if (now > st.ledgeUntil || st.ledgeUntil - now > 3.0f || st.ledgeRise <= LJ_HIGH)
        return;
    const bool ducked = (flags & 0x4000) != 0;
    if (fabsf(pos.z - (ducked ? 18.0f : 36.0f) - st.ledgeZ) > 6.0f || Len2D(pos - st.ledgePos) > 48.0f)
        return;
    if (now - st.ledgeSince > LJ_TRIES)
    {
        if (now - st.ledgeSince > LJ_TRIES + LJ_OFF)
            st.ledgeSince = now;
        return;
    }
    if (ducked && !LedgeRoom(bot, V3{ pos.x, pos.y, st.ledgeZ + 36.1f }))
    {
        // under an overhang: out of it first, a step to where it can stand
        buttons &= ~IN_JUMP;
        for (float turn = 0; turn < 360.0f; turn += 45.0f)
        {
            const V3 to = pos + YawDir(turn) * 8.0f;
            if (!LedgeRoom(bot, V3{ to.x, to.y, st.ledgeZ + 36.1f }))
                continue;
            const float a = AngleDiff(turn, ((float*)(v + EV_VANGLE))[1]) / RAD;
            fwd = cosf(a) * 400.0f;
            side = -sinf(a) * 400.0f;
            break;
        }
        return;
    }
    buttons &= ~(IN_JUMP | IN_DUCK);
    st.duckUntil = 0;
    if (ducked || !LedgeRested(bot, st.ledgeRise))
    {
        fwd = side = 0;
        return;
    }
    straight();
    st.ledgeAirUntil = now + 1.0f;
    NavJump(st, buttons, now, "onto a high ledge", pos);
}
