// botassist: a leap over something that kills, along a link (NavTraverse). Included by botassist.cpp before NavTraverse.
//
// Hitchhiking's players leap from one train to the other over the rails, out of a doorway and at an angle. The AI players
// jumped as soon as they were at the edge, still going the way they had come through the door: 25 degrees off, they met the
// other wagon's side and fell. Two of every three died there, again and again. In the air a body hardly turns: it looks where
// this run would put it down, and when there's no floor there it steps back and runs at it straight.
static const float LEAP_DEEP = 200.0f;    // a fall from here on is worth the time
static const float LEAP_BACK = 0.35f;     // s it steps back
static const int LEAP_TRIES = 6;          // then it jumps all the same

static bool LeapMisses(void* bot, V3 pos, V3 feet, V3 wp)
{
    if (!g_TraceHull)
        return false;
    V3 vel = Vec((float*)(Vars(bot) + EV_VELOCITY)), to = wp - pos;
    float dist = Len2D(to), speed = Len2D(vel), rise = wp.z - feet.z, up = 268.0f;
    if (dist < 48.0f || up * up - 1600.0f * rise < 0.0f)
        return false;
    // what's between: nothing to fear in a ditch
    bool hurts = false;
    float floor = FloorUnder(bot, pos + V3{ to.x, to.y, 0 } * 0.55f, 36.0f + LEAP_DEEP, hurts);
    if (floor > -1e8f && !hurts && !InHurtZone(V3{ pos.x + to.x * 0.55f, pos.y + to.y * 0.55f, floor + 8.0f }, 24.0f))
        return false;
    float air = (up + sqrtf(up * up - 1600.0f * rise)) / 800.0f;
    if (speed < 60.0f || vel.x * to.x + vel.y * to.y < 0.0f)
        return true;
    float t = (std::min)(air, dist / speed); // (past where it leads: the wall behind stops it)
    V3 lands{ pos.x + vel.x * t, pos.y + vel.y * t, wp.z + 18.0f };
    TraceResult tr;
    HullLine(lands + V3{ 0, 0, 12 }, lands - V3{ 0, 0, 24 }, 1, bot, tr);
    return tr.fStartSolid || tr.fAllSolid || tr.flFraction >= 0.99f;
}
