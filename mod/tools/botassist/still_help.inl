// Places where a bot stayed for good, found in the play data of issue 200 (2026-12-26 and 28). All are the game's own AI's, which
// walks by itself in most modes, so it's done here, after everything that moves a bot.
//
// - Crouched before something it has to jump on: cs_office's inner window (1511 352), 76 s; cs_italy, dm_suzhou. The next area of
//   the mesh is a crouched one, so it crouches before it gets there, and a crouched bot of the game never jumps, not even to get
//   itself unstuck. If its body fits once it's up there, it's made to jump; a little to one side when it's the frame that stops it.
// - On a ladder that goes up through a hole little wider than a body: cs_backalley's attic (hole of 48 units, ladder of 32 that a
//   body can climb 48 to each side of), a zombie with its head against the ceiling beside the hole for 90 s, and 13 more in line
//   above and below. It's taken to where there's room above its head, and through.
// - Fallen between rocks too steep to stand on: dm_dragonpeak's top (117 147 262), 75 and 160 s, neither falling nor standing, with
//   nothing to jump from. It goes back to where it last stood, a little before the fall.
// - At the foot of a ladder, on it and on the floor at once (cs_siege, under the vent: 2640 -145; 4 bots, up to 36 s each, again
//   and again in a match): the floor ends just before the ladder, so the engine doesn't find it under the middle of the body and
//   doesn't push it off, and the keys that go away from the ladder only take it down. It jumps, which does push it off.
// - The mouth of that vent (2636 -16) is 48 u up: a crouched jump rises 45, so bots hopped under it for 89 s. When a crouched jump
//   isn't enough it stands up first and crouches in the air, which takes its feet 18 higher.
static const float STILL_FOOT_AFTER = 1.2f;   // s on a ladder and on the floor with its keys pressed
static const float STILL_FOOT_NEAR = 60.0f;   // u it may slide along it meanwhile
static const float STILL_STAND_RISE = 18.0f;  // u higher from standing
static const float STILL_DUCK_AFTER = 1.0f;   // s crouched with its keys pressed and without leaving its place
static const float STILL_DUCK_NEAR = 8.0f;    // u it may slide along the wall meanwhile
static const float STILL_DUCK_RISE = 44.0f;   // u a crouched jump goes up
static const float STILL_DUCK_TIME = 1.7f;    // s it's given to get there
static const float STILL_ROOF_AFTER = 1.5f;   // s on a ladder with its head against something
static const float STILL_ROOF_TIME = 2.5f;
static const int STILL_EV_WATERLEVEL = 0x1f0; // (0x1ec is the most armor it can have)
static const float STILL_AIR_AFTER = 6.0f;    // s in the air without falling
static const float STILL_AIR_NEAR = 40.0f;    // u it may slide meanwhile
static const float STILL_AIR_BACK = 100.0f;   // u at least from there to where it's taken
static const float STILL_AGAIN = 2.0f;        // s before it's tried again, times the failures in a row (up to 5)

struct StillBot
{
    void* bot;
    V3 at;          // where it was when `since` began
    float since;
    float roofSince; // 0: nothing above its head
    int doing;      // 1 the jump, 2 the hole
    float until, rest;
    V3 from, to;    // `to`: where its body has to be first; then straight on (or up)
    float yaw, jumpAt;
    int fails;
    V3 stood[8];    // the last places it stood on (its feet), 48 u or more from each other
    int stands;     // how many so far
    V3 airAt;
    float airSince; // 0: it's on something
    int falls;      // times it has been taken back lately
    float fallAt;
    V3 footAt;
    float footSince; // 0: not at a ladder's foot
};
static std::vector<StillBot> g_stillBots;
static int g_stillLevel = -1, g_stillTold = 0;

static float StillRoom(void* bot, V3 from, V3 to, int hull)
{
    float a[3] = { from.x, from.y, from.z }, b[3] = { to.x, to.y, to.z };
    TraceResult tr;
    memset(&tr, 0, sizeof(tr));
    g_TraceHull(a, b, 1, hull, bot, &tr);
    return tr.fStartSolid || tr.fAllSolid ? 0.0f : tr.flFraction;
}

// crouched at `at` and going to `yaw`: the place to jump from (it, or a little to one side), if a jump gets its body through
static bool StillLowJump(void* bot, V3 at, float yaw, V3& from, bool& jump, bool& stand)
{
    static const float sides[] = { 0, 4, -4, 8, -8, 12, -12, 16, -16, 24, -24, 32, -32 };
    V3 dir = YawDir(yaw), lat{ -dir.y, dir.x, 0 }, lift{ 0, 0, 1 };
    stand = false;
    for (int high2 = 0; high2 < 2; high2++) // (every side with a crouched jump first)
    for (float s : sides)
    {
        V3 b = at + lat * s + lift;
        if (s != 0.0f && StillRoom(bot, at + lift, b, HULL_DUCK) < 0.99f)
            continue;
        if (StillRoom(bot, b, b + dir * 24.0f, HULL_DUCK) >= 0.99f)
        {
            // free from here without a jump: only if it isn't where it already is
            if (fabsf(s) < 3.0f)
                return false;
            from = at + lat * s;
            jump = false;
            return true;
        }
        float rise = STILL_DUCK_RISE + (high2 ? STILL_STAND_RISE : 0.0f);
        V3 tall = b + V3{ 0, 0, STILL_STAND_RISE };
        if (high2 && StillRoom(bot, tall, tall + V3{ 0, 0, 4 }, 1 /* standing */) < 0.99f)
            continue;
        float up = StillRoom(bot, b, b + V3{ 0, 0, rise }, HULL_DUCK) * rise;
        if (up < 16.0f)
            continue;
        V3 high = b + V3{ 0, 0, up - 2.0f };
        if (StillRoom(bot, high, high + dir * 34.0f, HULL_DUCK) < 0.99f)
            continue;
        from = at + lat * s;
        jump = true;
        stand = high2 != 0;
        return true;
    }
    return false;
}

// on a ladder with something above its head: the closest place along the ladder with room for its body to go up
static bool StillRoofHole(void* bot, V3 at, int hull, V3& to, float& yaw)
{
    const NavLadder* on = nullptr;
    for (const NavLadder& l : g_ladders)
        if (at.x > l.lo.x - 20.0f && at.x < l.hi.x + 20.0f && at.y > l.lo.y - 20.0f && at.y < l.hi.y + 20.0f && at.z > l.lo.z - 40.0f && at.z < l.hi.z + 40.0f)
            on = &l;
    if (!on)
        return false;
    bool thinX = on->hi.x - on->lo.x < on->hi.y - on->lo.y;
    V3 lat = thinX ? V3{ 0, 1, 0 } : V3{ 1, 0, 0 }, mid = (on->lo + on->hi) * 0.5f;
    yaw = YawOf(thinX ? V3{ mid.x - at.x, 0, 0 } : V3{ 0, mid.y - at.y, 0 });
    V3 low = at - V3{ 0, 0, 3 };
    for (float r = 2.0f; r <= 56.0f; r += 2.0f)
        for (float s : { r, -r })
        {
            V3 b = low + lat * s;
            if (StillRoom(bot, low, b, hull) < 0.99f || StillRoom(bot, b, b + V3{ 0, 0, 72 }, hull) < 0.99f)
                continue;
            // (its middle, when there's more room further on: the hole's edge catches it again)
            V3 b2 = b + lat * (s > 0 ? 6.0f : -6.0f);
            if (StillRoom(bot, low, b2, hull) >= 0.99f && StillRoom(bot, b2, b2 + V3{ 0, 0, 72 }, hull) >= 0.99f)
                b = b2;
            to = b;
            return true;
        }
    return false;
}

static void StillEnd(StillBot& s, float now, bool well)
{
    s.fails = well ? 0 : min(s.fails + 1, 5);
    s.rest = now + (well ? 0.5f : STILL_AGAIN * s.fails);
    s.doing = 0;
    s.roofSince = 0;
    s.since = now;
}

// neither falling nor standing: back to one of the last places it stood on
static void StillFallen(void* bot, const BotState& st, StillBot& s, V3 at, bool ducked, float now)
{
    if (now - s.fallAt > 60.0f)
        s.falls = 0;
    int hull = ducked ? HULL_DUCK : 1, kept = min(s.stands, 8);
    TraceResult tr;
    for (int i = min(s.falls, max(kept - 1, 0)); i < kept; i++)
    {
        V3 to = s.stood[(s.stands - 1 - i) & 7] + V3{ 0, 0, (ducked ? 18.0f : 36.0f) + 0.1f };
        if (Len(to - at) < STILL_AIR_BACK || !WallBodyFree(bot, to, hull, WALL_ROOM, tr, 0))
            continue;
        if (g_stillTold++ < 60)
            Log("bot %d at (%.0f %.0f %.0f) has been in the air for %.0f s without falling: back to (%.0f %.0f %.0f)", st.slot, at.x, at.y, at.z, now - s.airSince, to.x, to.y, to.z);
        unsigned char* v = Vars(bot);
        float o[3] = { to.x, to.y, to.z }, *vel = (float*)(v + EV_VELOCITY);
        ((void(__cdecl*)(void*, const float*))(MP_UTIL_SET_ORIGIN + g_mpDelta))(v, o);
        vel[0] = vel[1] = vel[2] = 0;
        s.falls++;
        s.fallAt = now;
        s.airSince = 0;
        return;
    }
    s.airSince = now - STILL_AIR_AFTER + 2.0f; // looked at again in a while
}

static void StillLook(void* bot, float* aim, float yaw, float pitch)
{
    unsigned char* v = Vars(bot);
    float* va = (float*)(v + EV_VANGLE), *ang = (float*)(v + EV_ANGLES);
    aim[0] = va[0] = pitch;
    aim[1] = va[1] = AngleDiff(yaw, 0.0f);
    va[2] = 0;
    ang[0] = pitch / -3.0f;
    ang[1] = va[1];
}

static void StillHelp(void* bot, const BotState& st, float* aim, float& fwd, float& side, unsigned short& buttons, float now)
{
    if (!g_TraceHull || !g_mpDelta)
        return;
    if (g_stillLevel != g_nav.level)
        g_stillLevel = g_nav.level, g_stillBots.clear(), g_stillTold = 0;
    size_t i = 0;
    while (i < g_stillBots.size() && g_stillBots[i].bot != bot)
        i++;
    V3 at = Origin(bot);
    if (i == g_stillBots.size())
        g_stillBots.push_back({ bot, at, now });
    StillBot& s = g_stillBots[i];
    unsigned char* v = Vars(bot);
    int type = F<int>(v, NAV_EV_MOVETYPE), flags = F<int>(v, EV_FLAGS);
    if (now < s.since || F<int>(v, EV_DEADFLAG) || HeldStill(bot) || (flags & FL_FROZEN) || (type != 3 /* MOVETYPE_WALK */ && type != NAV_MOVETYPE_FLY))
    {
        s = { bot, at, now };
        return;
    }
    bool fly = type == NAV_MOVETYPE_FLY, ducked = (flags & FL_DUCKING) != 0, ground = (flags & FL_ONGROUND) != 0;

    if (s.doing == 1)
    {
        V3 dir = YawDir(s.yaw), lat{ -dir.y, dir.x, 0 }, d = at - s.from;
        float on = d.x * dir.x + d.y * dir.y, off = d.x * lat.x + d.y * lat.y;
        if (fly || now > s.until || on > 30.0f || Len2D(d) > 90.0f)
        {
            StillEnd(s, now, on > 18.0f);
            return;
        }
        V3 way = dir;
        float speed = 250.0f;
        if (s.jumpAt == 0.0f && fabsf(off) > 1.5f)
        {
            way = lat * (off > 0 ? -1.0f : 1.0f);
            speed = min(250.0f, 60.0f + fabsf(off) * 20.0f);
        }
        else if (s.jumpAt == 0.0f && s.to.z > 1.5f && ducked)
            speed = 0; // (it stands up first)
        else if (s.jumpAt == 0.0f)
        {
            s.jumpAt = now;
            if (s.to.z > 0.5f) // (1: with a jump)
                buttons |= IN_JUMP;
        }
        else if (now - s.jumpAt > 0.05f)
            buttons &= ~IN_JUMP;
        if (s.to.z > 1.5f && (s.jumpAt == 0.0f || now - s.jumpAt < 0.12f))
            buttons &= ~IN_DUCK;
        else
            buttons |= IN_DUCK;
        float rel = AngleDiff(YawOf(way), aim[1]) / RAD;
        fwd = cosf(rel) * speed;
        side = -sinf(rel) * speed;
        return;
    }
    if (s.doing == 2)
    {
        if (!fly || now > s.until || at.z > s.from.z + 60.0f)
        {
            StillEnd(s, now, at.z > s.from.z + 30.0f);
            return;
        }
        V3 d = s.to - at;
        V3 right{ sinf(s.yaw / RAD), -cosf(s.yaw / RAD), 0 };
        float off = d.x * right.x + d.y * right.y;
        bool up = fabsf(off) < 2.5f || at.z > s.from.z + 8.0f;
        StillLook(bot, aim, s.yaw, up ? -45.0f : 0.0f);
        buttons &= ~(IN_FORWARD | IN_BACK | IN_MOVELEFT | IN_MOVERIGHT | IN_JUMP);
        fwd = up ? 250.0f : 0.0f;
        side = up ? 0.0f : off > 0 ? 250.0f : -250.0f;
        buttons |= up ? IN_FORWARD : off > 0 ? IN_MOVERIGHT : IN_MOVELEFT;
        return;
    }

    if (fly || ground || F<int>(v, STILL_EV_WATERLEVEL) > 1)
    {
        s.airSince = 0;
        V3 feet = at - V3{ 0, 0, ducked ? 18.0f : 36.0f };
        if (ground && !fly && (!s.stands || Len(feet - s.stood[(s.stands - 1) & 7]) > 48.0f))
            s.stood[s.stands++ & 7] = feet;
    }
    else if (s.airSince == 0.0f || Len(at - s.airAt) > STILL_AIR_NEAR)
    {
        s.airSince = now;
        s.airAt = at;
    }
    else if (now - s.airSince > STILL_AIR_AFTER)
        StillFallen(bot, st, s, at, ducked, now);

    if (now < s.rest)
        return;
    if (fly)
    {
        s.since = now;
        s.at = at;
        if (!ground || (fabsf(fwd) < 50.0f && fabsf(side) < 50.0f) || s.footSince == 0.0f || Len(at - s.footAt) > STILL_FOOT_NEAR ||
            fabsf(at.z - s.footAt.z) > 4.0f)
        {
            s.footSince = now;
            s.footAt = at;
        }
        else if (now - s.footSince > STILL_FOOT_AFTER)
        {
            if (g_stillTold++ < 60)
                Log("bot %d at a ladder's foot (%.0f %.0f %.0f) for %.1f s, on it and on the floor: it jumps off", st.slot, at.x, at.y, at.z, now - s.footSince);
            buttons |= IN_JUMP;
            s.footSince = now;
            return;
        }
        int hull = ducked ? HULL_DUCK : 1;
        // (looked at five times a second)
        if (s.until > now && s.until - now < 0.3f)
            return;
        s.until = now + 0.2f;
        if (StillRoom(bot, at, at + V3{ 0, 0, 6 }, hull) >= 0.99f)
        {
            s.roofSince = 0;
            return;
        }
        if (s.roofSince == 0.0f)
            s.roofSince = now;
        if (now - s.roofSince < STILL_ROOF_AFTER)
            return;
        V3 to;
        float yaw;
        bool found = StillRoofHole(bot, at, hull, to, yaw);
        if (g_stillTold++ < 60)
            Log("bot %d on a ladder at (%.0f %.0f %.0f) has had its head against something for %.1f s: %s (%.0f %.0f)", st.slot, at.x, at.y, at.z, now - s.roofSince,
                found ? "there's room to go up at" : "no room to go up beside it", to.x, to.y);
        if (!found)
        {
            StillEnd(s, now, false);
            return;
        }
        s.doing = 2;
        s.from = at;
        s.to = to;
        s.yaw = yaw;
        s.until = now + STILL_ROOF_TIME;
        return;
    }
    s.roofSince = s.footSince = 0;
    if (!ducked || !ground || (fabsf(fwd) < 50.0f && fabsf(side) < 50.0f) || Len(at - s.at) > STILL_DUCK_NEAR)
    {
        s.at = at;
        s.since = now;
        return;
    }
    if (now - s.since < STILL_DUCK_AFTER)
        return;
    float yaw = AngleDiff(aim[1] + atan2f(-side, fwd) * RAD, 0.0f);
    V3 from;
    bool jump = false, stand = false;
    if (!StillLowJump(bot, at, yaw, from, jump, stand))
    {
        s.since = now - STILL_DUCK_AFTER * 0.5f; // looked at again in a moment
        return;
    }
    if (g_stillTold++ < 60)
        Log("bot %d crouched at (%.0f %.0f %.0f) for %.1f s against something it has to %s, going to %.0f: from (%.0f %.0f)", st.slot, at.x, at.y, at.z,
            now - s.since, stand ? "stand up and jump on" : jump ? "jump on" : "go round", yaw, from.x, from.y);
    s.doing = 1;
    s.from = from;
    s.to = V3{ 0, 0, stand ? 2.0f : jump ? 1.0f : 0.0f };
    s.yaw = yaw;
    s.jumpAt = 0;
    s.until = now + STILL_DUCK_TIME + (stand ? 0.6f : 0.0f);
}
