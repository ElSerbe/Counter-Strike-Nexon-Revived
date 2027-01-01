// Zombie Shelter: a shut door across a bot's way that a button opens (Hellride's two control rooms). The mesh is made with every door open,
// so its way led through it: the one sent to the barricade with its C4 pushed at the door for as long as the order lasted, with the button
// two steps to its side (2027-01-01). It goes to the button first, presses it and walks on.
static void NwFireTargets(const char* name, void* who); // no_way_out.inl
static const int SH_EV_TARGET = 0x1f8;
struct ShDoor
{
    void *door, *button;
};
static const float SH_DOOR_NEAR = 220.0f, SH_BUTTON_NEAR = 700.0f, SH_BUTTON_REACH = 70.0f;

static bool ShDoorShut(void* door)
{
    unsigned char* p = (unsigned char*)PrivateOf(door);
    return p && Readable(p, DOOR_TOGGLE_STATE + 4) && F<int>(Vars(door), EV_SOLID) && F<int>(p, DOOR_TOGGLE_STATE) == 1; // TS_AT_BOTTOM
}

// the map's doors with a name and the button that has it as its target, once per map
static const std::vector<ShDoor>& ShDoors()
{
    static std::vector<ShDoor> list;
    static int level = -1;
    if (level == g_nav.level)
        return list;
    level = g_nav.level;
    list.clear();
    std::vector<void*> doors, buttons;
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        const char* cls = ClassName(e);
        if (!cls)
            return;
        if (!strcmp(cls, "func_door") && F<int>(Vars(e), DOOR_TARGETNAME))
            doors.push_back(e);
        else if (!strcmp(cls, "func_button") && F<int>(Vars(e), SH_EV_TARGET))
            buttons.push_back(e);
    });
    for (void* d : doors)
        for (void* b : buttons)
            if (!strcmp(String(F<int>(Vars(d), DOOR_TARGETNAME)), String(F<int>(Vars(b), SH_EV_TARGET))) &&
                Len(ShClosest(Center(b), d) - Center(b)) < SH_BUTTON_NEAR)
                list.push_back({ d, b });
    if (!list.empty())
        Log("Shelter: %d buttons open a door of the map", (int)list.size());
    return list;
}

// does the way from here to there go through the door
static bool ShCrosses(V3 from, V3 to, void* door)
{
    V3 lo = Vec((float*)(Vars(door) + EV_ABSMIN)), hi = Vec((float*)(Vars(door) + EV_ABSMAX));
    float len = Len2D(to - from);
    for (float s = 0; s <= len; s += 16.0f)
    {
        V3 p = from + (to - from) * (len > 1.0f ? s / len : 0.0f);
        if (p.x > lo.x - 20.0f && p.x < hi.x + 20.0f && p.y > lo.y - 20.0f && p.y < hi.y + 20.0f && p.z > lo.z - 40.0f && p.z < hi.z)
            return true;
    }
    return false;
}

// true: `goal` is the button for now
static bool ShDoorFirst(void* bot, BotState& st, ShBot& b, V3 pos, float now, V3& goal, float& arrive)
{
    if (b.doorButton && (now > b.doorUntil || b.doorUntil - now > 20.0f || !ShDoorShut(b.doorOf)))
        b.doorButton = b.doorOf = nullptr;
    if (!b.doorButton && now >= b.doorCheck && st.pathIndex < st.path.size())
    {
        b.doorCheck = now + 0.5f;
        for (const ShDoor& d : ShDoors())
        {
            if (Len(ShClosest(pos, d.door) - pos) > SH_DOOR_NEAR || !ShDoorShut(d.door))
                continue;
            V3 from = pos;
            bool across = false;
            for (size_t i = st.pathIndex; i < st.path.size() && i < st.pathIndex + 4 && !across; i++)
                across = ShCrosses(from, st.path[i], d.door), from = st.path[i];
            // (its button on this side: a wall or the door itself between them and it's the other side's)
            TraceResult tr;
            if (!across || (!Trace(Eye(bot), Center(d.button), bot, 1, tr) && tr.pHit != d.button))
                continue;
            b.doorOf = d.door;
            b.doorButton = d.button;
            b.doorUntil = now + 15.0f;
            break;
        }
    }
    else if (b.doorCheck - now > 1.0f)
        b.doorCheck = 0; // (a new map's clock)
    if (!b.doorButton)
        return false;
    V3 at = ShClosest(pos, b.doorButton);
    if (Len(ShClosest(Eye(bot), b.doorButton) - Eye(bot)) < SH_BUTTON_REACH || Len(at - pos) < SH_BUTTON_REACH)
    {
        Log("Shelter: '%s' presses the button of a shut door at (%.0f %.0f %.0f)", ShBotName(bot).c_str(), at.x, at.y, at.z);
        NwFireTargets(String(F<int>(Vars(b.doorButton), SH_EV_TARGET)), bot);
        b.doorCheck = now + 2.0f;
        b.doorButton = b.doorOf = nullptr;
        return false;
    }
    goal = V3{ at.x, at.y, pos.z };
    arrive = 24.0f;
    return true;
}
