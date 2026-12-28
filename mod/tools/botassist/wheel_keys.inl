// ---------------------------------------------------------------- the mouse wheel's own keys in third person (#279)
// While the camera is in third person (a weapon's or a mode's view: the server asks for it, client.dll 0x02a58f10) the game's
// Key_Event (hw.dll 0x02428900) turns the wheel into the camera's zoom and never looks at what the player bound to it. Whoever
// jumps or crouches with the wheel couldn't any more. A wheel bound to a held action (+jump, +duck...) keeps it; bound to
// anything else (changing weapon, or nothing) it zooms as always.
// The two cvars it asks for are 0 only during the call: what a key runs goes to the command buffer, for later.
// Untested in game (2026-12-22).
// The report itself (#279) turned out to be in first person, holding the right button with the Gungnir. Nothing in the game's
// code explains it: the window handler, Key_Event, the client's key filter, +jump/+duck and the Gungnir's charge all treat the
// wheel the same with the button held. So the log says what reaches the game then (WkNote): no line = the wheel never arrives.
static const DWORD WK_KEY_EVENT = 0x02428900, WK_FIND_CVAR = 0x023e2e50, WK_BINDINGS = 0x0458bf80;
static const DWORD WK_KEYS_DOWN = 0x0458ab80, WK_KEY_DEST = 0x035ba078;
static const int WK_WHEEL_DOWN = 0xef, WK_WHEEL_UP = 0xf0, WK_MOUSE2 = 0xf2;
static void (*g_wkKeyEvent)(int key, int down);
static DWORD g_wkHw = 0;

// The wheel used while the right button is held: what it is bound to and what could take it away. A few lines a session.
static void WkNote(int key, const char* bound, float thirdPerson, float wheelZoom)
{
    static int lines = 0;
    static DWORD last = 0;
    if (lines >= 12 || !((int*)(WK_KEYS_DOWN + g_wkHw))[WK_MOUSE2] || GetTickCount() - last < 2000)
        return;
    last = GetTickCount();
    lines++;
    Log("wheel keys: %s with the right button held, bound to \"%.40s\" (keys go to %d, third person %.0f, wheel zoom %.0f)",
        key == WK_WHEEL_UP ? "up" : "down", bound, *(int*)(WK_KEY_DEST + g_wkHw), thirdPerson, wheelZoom);
}

static void HookedWkKeyEvent(int key, int down)
{
    KbKey own(key); // (the player's own bind: key_binds.inl)
    const char* bound = down && (key == WK_WHEEL_DOWN || key == WK_WHEEL_UP) ? ((const char**)(WK_BINDINGS + g_wkHw))[key] : nullptr;
    if (!bound || (*bound != '+' && !g_vtMine)) // (one's own third person, view_third.inl: the wheel is for the weapons)
        return g_wkKeyEvent(key, down);
    float *value[2] = {}, was[2] = {};
    static const char* const names[2] = { "cam_thirdperson_active2", "cam_thirdperson_wheelzoom" };
    for (int i = 0; i < 2; i++)
        if (char* cvar = ((char* (*)(const char*))(WK_FIND_CVAR + g_wkHw))(names[i]))
        {
            value[i] = (float*)(cvar + 0xc);
            was[i] = *value[i];
            *value[i] = 0;
        }
    WkNote(key, bound, was[0], was[1]);
    g_wkKeyEvent(key, down);
    for (int i = 0; i < 2; i++)
        if (value[i])
            *value[i] = was[i];
}

static void InstallWheelKeys(DWORD hw)
{
    g_wkHw = hw;
    InstallKeyBinds(hw);
    static const unsigned char start[] = { 0x55, 0x8b, 0xec, 0x81, 0xec, 0x08, 0x04, 0x00, 0x00 }, find[] = { 0x55, 0x8b, 0xec };
    bool ok = Readable((void*)(WK_FIND_CVAR + hw), 3) && !memcmp((void*)(WK_FIND_CVAR + hw), find, sizeof(find)) &&
              VcHook(WK_KEY_EVENT + hw, start, sizeof(start), 9, (void*)HookedWkKeyEvent, (void**)&g_wkKeyEvent);
    Log("wheel keys: %s", ok ? "ok" : "NOT hooked");
}
