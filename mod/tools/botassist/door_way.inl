// Doors that open when somebody walks into them. To the body trace of WalkYaw a closed one is a wall: 32 u from it the bot
// turned aside, never touched it, and it never opened. In a corridor there's no other side to turn to, so they got through;
// from a room they didn't: anderlli0053's Gun Deathmatch recording (#200, 2026-12-23) has the terrorists of
// cs_estate_child's upper bedroom shut in for the whole match, 896 bot-seconds at its door against 1 time through it.
static bool Readable(const void* p, size_t n);
static const int DOOR_SPAWNFLAGS = 0x1c4, DOOR_TARGETNAME = 0x1fc, DOOR_TOGGLE_STATE = 0xd0, DOOR_MASTER = 0x14c; // pev, CBaseToggle, CBaseDoor
static const int DOOR_USE_ONLY = 0x100, DOOR_AT_TOP = 0;
static const float DOOR_HURTS = 20.0f; // (a crusher: not walked into)

// closed or closing, and walking into it opens it: no name (a button's), no lock, not with the use key only.
// DoorTouch 0x1146ec70, DoorActivate 0x1146e3e0. Open, its leaf is an obstacle like any other.
static bool DoorOpensTouched(void* e)
{
    const char* cls = e ? ClassName(e) : nullptr;
    if (!cls || (strcmp(cls, "func_door") && strcmp(cls, "func_door_rotating")))
        return false;
    unsigned char *v = Vars(e), *p = (unsigned char*)PrivateOf(e);
    if (F<int>(v, DOOR_TARGETNAME) || (F<int>(v, DOOR_SPAWNFLAGS) & DOOR_USE_ONLY) || F<float>(v, EV_DMG) > DOOR_HURTS)
        return false;
    return p && Readable(p, DOOR_MASTER + 4) && !F<int>(p, DOOR_MASTER) && F<int>(p, DOOR_TOGGLE_STATE) != DOOR_AT_TOP;
}
