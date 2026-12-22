// ---------------------------------------------------------------- the mouse wheel's own keys in third person (#279)
// While the camera is in third person (a weapon's or a mode's view: the server asks for it, client.dll 0x02a58f10) the game's
// Key_Event (hw.dll 0x02428900) turns the wheel into the camera's zoom and never looks at what the player bound to it. Whoever
// jumps or crouches with the wheel couldn't any more. A wheel bound to a held action (+jump, +duck...) keeps it; bound to
// anything else (changing weapon, or nothing) it zooms as always.
// The two cvars it asks for are 0 only during the call: what a key runs goes to the command buffer, for later.
// Untested in game (2026-12-22).
static const DWORD WK_KEY_EVENT = 0x02428900, WK_FIND_CVAR = 0x023e2e50, WK_BINDINGS = 0x0458bf80;
static const int WK_WHEEL_DOWN = 0xef, WK_WHEEL_UP = 0xf0;
static void (*g_wkKeyEvent)(int key, int down);
static DWORD g_wkHw = 0;

static void HookedWkKeyEvent(int key, int down)
{
    const char* bound = down && (key == WK_WHEEL_DOWN || key == WK_WHEEL_UP) ? ((const char**)(WK_BINDINGS + g_wkHw))[key] : nullptr;
    if (!bound || *bound != '+')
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
    g_wkKeyEvent(key, down);
    for (int i = 0; i < 2; i++)
        if (value[i])
            *value[i] = was[i];
}

static void InstallWheelKeys(DWORD hw)
{
    g_wkHw = hw;
    static const unsigned char start[] = { 0x55, 0x8b, 0xec, 0x81, 0xec, 0x08, 0x04, 0x00, 0x00 }, find[] = { 0x55, 0x8b, 0xec };
    bool ok = Readable((void*)(WK_FIND_CVAR + hw), 3) && !memcmp((void*)(WK_FIND_CVAR + hw), find, sizeof(find)) &&
              VcHook(WK_KEY_EVENT + hw, start, sizeof(start), 9, (void*)HookedWkKeyEvent, (void**)&g_wkKeyEvent);
    Log("wheel keys: %s", ok ? "ok" : "NOT hooked");
}
