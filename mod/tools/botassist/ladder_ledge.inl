// botassist: a ladder that begins above a ledge. Included by botassist.cpp before NextWaypoint.
//
// The waypoint at a ladder's foot counts as passed from 80 u away, whatever its height, because the bot lines up in front of
// the ladder. Where that foot is on top of something it has to jump onto first (Hitchhiking's tractor: bonnet 48, box 104,
// the ladder from 120 up), the bot "took the ladder" from the bonnet and pushed at the box for good, without the jump.
// (In the middle of that jump its feet are nearly as high as the box: it isn't on it till it stands there.)
static const float LADDER_LEDGE_STEP = 20.0f, LADDER_LEDGE_AIR = 8.0f; // its feet this much under the ladder's foot, standing and in the air

// flag: the path's, for the way after the foot (1 + ladder, or an exit half way up one)
static bool LadderHangsAbove(int flag, float feet, float foot, bool standing)
{
    int k = flag >= NAV_EXIT_FLAG ? g_ladderExits[(flag - NAV_EXIT_FLAG) / 2].ladder : flag - 1;
    return k >= 0 && k < (int)g_ladders.size() && feet < foot - (standing ? LADDER_LEDGE_STEP : LADDER_LEDGE_AIR) && g_ladders[k].lo.z > foot - LADDER_LEDGE_AIR;
}
