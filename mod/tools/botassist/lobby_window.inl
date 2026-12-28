// ---------------------------------------------------------------- the lobby's window after alt-tab (#382)
// The lobby and the match have a size and a kind of window each (full screen, window, no borders). Coming back to the game with
// alt-tab, some people's lobby has the match's window around it: it's drawn at 1024x768 in a corner of a window of 1920x1079, small and
// with the rest in red. The engine puts the window back by the numbers it kept, and nothing checks them against what it draws. So a
// moment after the game is in front again both are compared, and if they aren't the same size it's told to set the lobby's window anew.
static const DWORD LW_ACTIVE = 0x0249c150, LW_VIDEO = 0x02f2ddd8, LW_STATE = 0x02f2e2c8, LW_WIDTH = 0x0458ea9c, LW_WINDOW = 0x02e19748;
typedef void(__fastcall* LwActiveFn)(void* self, void* edx, char active);
static LwActiveFn g_lwActive = nullptr;
static int g_lwChecks = 0, g_lwLines = 0;

static void LwCheck()
{
    DWORD hw = VcDelta(GetModuleHandleA("hw.dll"));
    void **video = *(void***)(LW_VIDEO + hw), **state = *(void***)(LW_STATE + hw);
    void** window = *(void***)(LW_WINDOW + hw);
    if (!video || !state || !window || ((int(__fastcall*)(void*, void*))(*(void***)state)[0x70 / 4])(state, nullptr) == 6) // (6: in a match)
        return;
    HWND w = ((HWND(__fastcall*)(void*, void*))(*(void***)window)[0x24 / 4])(window, nullptr);
    RECT r = {};
    HWND front = GetForegroundWindow();
    if (!w || IsIconic(w) || (front && front != w) || !GetClientRect(w, &r))
        return;
    int wide = *(int*)(LW_WIDTH + hw), high = *(int*)(LW_WIDTH + hw + 4);
    int* mode = ((int*(__fastcall*)(void*, void*))(*(void***)video)[0x10 / 4])(video, nullptr);
    bool windowed = ((char(__fastcall*)(void*, void*))(*(void***)video)[0x1c / 4])(video, nullptr) != 0,
         borderless = ((char(__fastcall*)(void*, void*))(*(void***)video)[0x20 / 4])(video, nullptr) != 0;
    bool same = r.right == wide && abs(r.bottom - high) <= 1 && (!mode || (mode[0] == wide && abs(mode[1] - high) <= 1));
    if (!same || g_lwLines < 3)
        if (g_lwLines++ < 12)
            Log("the lobby in front again: window %ldx%ld (screen %dx%d, %s), drawn %dx%d, mode %dx%d%s", r.right, r.bottom, GetSystemMetrics(0), GetSystemMetrics(1),
                borderless ? "no borders" : windowed ? "a window" : "full screen", wide, high, mode ? mode[0] : 0, mode ? mode[1] : 0, same ? "" : ": set anew");
    if (!same)
        ((void(__fastcall*)(void*, void*))(*(void***)video)[0x48 / 4])(video, nullptr);
}

static void CALLBACK LwTimer(HWND, UINT, UINT_PTR id, DWORD)
{
    if (++g_lwChecks >= 3)
        KillTimer(nullptr, id);
    __try
    {
        LwCheck();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        KillTimer(nullptr, id);
    }
}

static void __fastcall HookedLwActive(void* self, void* edx, char active)
{
    g_lwActive(self, edx, active);
    static UINT_PTR timer = 0;
    if (timer)
        KillTimer(nullptr, timer);
    timer = 0, g_lwChecks = 0;
    if (active)
        timer = SetTimer(nullptr, 0, 700, LwTimer); // (the screen may take a moment to change its size)
}

static void InstallLobbyWindow()
{
    static const unsigned char code[] = { 0x55, 0x8b, 0xec, 0x83, 0x3d };
    HMODULE hw = GetModuleHandleA("hw.dll");
    if (!g_lwActive && hw && !VcHook(LW_ACTIVE + VcDelta(hw), code, sizeof(code), 10, (void*)HookedLwActive, (void**)&g_lwActive))
        Log("the lobby's window: hw.dll isn't the expected one");
}
