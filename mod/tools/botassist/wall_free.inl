// A bot whose body is inside a wall. The engine's own way out (PM_CheckStuck) tries a small push, sees it would do, and
// doesn't apply it on the server: a person's own game corrects them, a bot has none and stays for the rest of its life,
// pressing its keys (play data: dm_airport's basin 238 s, dm_chapel 55 s, 16 u into the wall after a jump).
// Touching one is enough: the engine leaves a body 0.03 u from what stops it, and one at 0 is stuck the same (tried in the
// game, 2026-12-24: bots put there stayed, 0.0 u in 6 s).
// A bot that presses its keys and doesn't move at all is looked at; inside something, it goes to the closest free place.
static const float WALL_FREE_AFTER = 0.7f;  // s without moving before its body is checked
static const float WALL_FREE_AGAIN = 0.5f;
static const float WALL_FREE_REACH = 32.0f; // the longest way out
static const float WALL_TOUCH = 0.02f, WALL_ROOM = 0.05f; // closer than this to something: stuck in it; the room it's given
static const float WALL_STILL_LOG = 4.0f;   // not inside anything, and still there after this: a line in the log

struct WallStay
{
    void* bot;
    V3 at;
    float since, next;
    bool told;
};
static std::vector<WallStay> g_wallStays;
static int g_wallReports, g_wallLevel = -1;

// alone 0: the bodies of people and monsters count too. Two bots one inside the other are stuck like in a wall, both of them, and
// only the walls were looked at: hs_blaze's helicopter, two at 32 u from each other for 206 s (play data of issue 200).
static bool WallBodyFree(void* bot, V3 at, int hull, float room, TraceResult& tr, int alone = 1)
{
    for (int k = 0; k < 7; k++)
    {
        float p[3] = { at.x, at.y, at.z };
        if (k)
            p[(k - 1) / 2] += k & 1 ? room : -room;
        memset(&tr, 0, sizeof(tr));
        g_TraceHull(p, p, alone, hull, bot, &tr);
        if (tr.fStartSolid || tr.fAllSolid)
            return false;
    }
    return true;
}

// the closest place its body fits, with nothing between (false: none within reach)
static bool WallWayOut(void* bot, V3 at, int hull, V3& out, int alone)
{
    static const float steps[] = { 0.1f, 0.25f, 0.5f, 1, 2, 4, 6, 8, 12, 16, 20, 24, WALL_FREE_REACH };
    TraceResult tr;
    memset(&tr, 0, sizeof(tr));
    Trace(at, at + V3{ 0, 0, 0.1f }, bot, 1, tr);
    bool middle = !tr.fStartSolid && !tr.fAllSolid; // its middle isn't in the wall: a line tells what's between
    for (float r : steps)
    {
        if (!middle && r > 16.0f)
            break;
        for (int z = 0; z < 3; z++)
            for (int k = 0; k < 9; k++)
            {
                if (k == 8 && z == 0)
                    continue;
                V3 to = at + (k < 8 ? YawDir(k * 45.0f) * r : V3{ 0, 0, 0 }) + V3{ 0, 0, z == 0 ? 0.0f : z == 1 ? r : -r };
                if (!WallBodyFree(bot, to, hull, WALL_ROOM, tr, alone) || (middle && r >= 1.0f && !Trace(at, to, bot, 1, tr)))
                    continue;
                out = to;
                return true;
            }
    }
    return false;
}

// HookedRunPlayerMove, with the keys of the move about to run
static void WallFreeBot(void* bot, const BotState& st, float fwd, float side, float now)
{
    if (!g_TraceHull || !g_mpDelta)
        return;
    if (g_wallLevel != g_nav.level)
        g_wallLevel = g_nav.level, g_wallStays.clear(), g_wallReports = 0;
    size_t i = 0;
    while (i < g_wallStays.size() && g_wallStays[i].bot != bot)
        i++;
    V3 at = Origin(bot);
    if (i == g_wallStays.size())
        g_wallStays.push_back({ bot, at, now, now + WALL_FREE_AFTER, false });
    WallStay& s = g_wallStays[i];
    unsigned char* v = Vars(bot);
    int type = F<int>(v, NAV_EV_MOVETYPE), flags = F<int>(v, EV_FLAGS);
    bool wants = fabsf(fwd) > 50.0f || fabsf(side) > 50.0f;
    if (now < s.since || Len(at - s.at) > 0.5f || !wants || F<int>(v, EV_DEADFLAG) || HeldStill(bot) || (type != 3 /* MOVETYPE_WALK */ && type != NAV_MOVETYPE_FLY))
    {
        s = { bot, at, now, now + WALL_FREE_AFTER, false };
        return;
    }
    if (now < s.next)
        return;
    s.next = now + WALL_FREE_AGAIN;
    int hull = (flags & FL_DUCKING) ? HULL_DUCK : 1;
    TraceResult tr;
    if (!WallBodyFree(bot, at, hull, WALL_TOUCH, tr) || !WallBodyFree(bot, at, hull, 0.0f, tr, 0))
    {
        void* in = tr.pHit;
        V3 to = at;
        // (not into another body: the way out of a wall put one inside its neighbour, and both stayed. With none left, any)
        bool found = WallWayOut(bot, at, hull, to, 0) || WallWayOut(bot, at, hull, to, 1);
        if (g_wallReports++ < 60)
            Log("bot %d at (%.2f %.2f %.2f)%s is inside %s %s, keys and no way for %.1f s: %s (%.2f %.2f %.2f)", st.slot, at.x, at.y, at.z, hull == 1 ? "" : " ducked",
                in ? ClassName(in) : "?", in ? String(F<int>(Vars(in), 0xc8)) : "", now - s.since, found ? "moved to" : "no free place close to it", to.x, to.y, to.z);
        if (found)
        {
            float o[3] = { to.x, to.y, to.z };
            ((void(__cdecl*)(void*, const float*))(MP_UTIL_SET_ORIGIN + g_mpDelta))(v, o);
            s = { bot, to, now, now + WALL_FREE_AFTER, false };
        }
        return;
    }
    if (s.told || now - s.since < WALL_STILL_LOG)
        return;
    s.told = true;
    if (g_wallReports++ >= 60)
        return;
    bool stands = hull == 1 || WallBodyFree(bot, at + V3{ 0, 0, (flags & FL_ONGROUND) ? 18.0f : 0.0f }, 1, 0.0f, tr);
    V3 vel = Vec((float*)(v + EV_VELOCITY));
    Log("bot %d hasn't moved for %.1f s with its keys pressed, and isn't inside anything: (%.2f %.2f %.2f) keys %.0f %.0f, speed %.0f %.0f %.0f of %.0f, %s%s%s", st.slot, now - s.since,
        at.x, at.y, at.z, fwd, side, vel.x, vel.y, vel.z, F<float>(v, EV_MAXSPEED), type == NAV_MOVETYPE_FLY ? "on a ladder" : (flags & FL_ONGROUND) ? "on the ground" : "in the air",
        hull == 1 ? "" : ", ducked", stands ? "" : ", no room to stand up");
}
