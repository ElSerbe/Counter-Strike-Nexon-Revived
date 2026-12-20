// ---------------------------------------------------------------- the mods of a room's host (CSNZ_Server's roommods.h)
// A player about to enter a room whose host has mods they don't is asked first, on a page (web/mods). The server can't open the
// game's browser window by itself: it sets an event, and this opens it. With the mods there, the launcher sets another event to
// close the game (it runs as administrator, the launcher doesn't), and starts it again with them.
// Both are done by the game's own thread, at its next message (a WH_GETMESSAGE hook for that thread only).
static volatile LONG g_rmOpen = 0, g_rmQuit = 0;

static LRESULT CALLBACK RoomModsMessage(int code, WPARAM w, LPARAM l)
{
    if (code >= 0)
    {
        if (InterlockedExchange(&g_rmOpen, 0))
            OpenWebView("mods");
        if (InterlockedExchange(&g_rmQuit, 0))
            if (HMODULE hw = GetModuleHandleA("hw.dll"))
            {
                Log("the launcher starts the game again with the room's mods");
                typedef void (*CbufAddTextFn)(const char* text);
                ((CbufAddTextFn)((DWORD)hw - 0x1D00000 + 0x23D8710))("quit\n");
            }
    }
    return CallNextHookEx(nullptr, code, w, l);
}

static DWORD WINAPI RoomModsWait(LPVOID)
{
    // the server makes them when it starts, before the game
    HANDLE on[2] = {};
    while (!on[0] || !on[1])
    {
        if (!on[0])
            on[0] = OpenEventA(SYNCHRONIZE, FALSE, "Local\\csnz_revived_openview");
        if (!on[1])
            on[1] = OpenEventA(SYNCHRONIZE, FALSE, "Local\\csnz_revived_quit");
        if (!on[0] || !on[1])
            Sleep(3000);
    }
    HHOOK hook = nullptr;
    DWORD hooked = 0;
    for (;;)
    {
        DWORD which = WaitForMultipleObjects(2, on, FALSE, INFINITE) - WAIT_OBJECT_0;
        if (which > 1)
            return 0;
        HWND game = nullptr;
        EnumWindows(FindGameWindow, (LPARAM)&game); // crash_watch.inl
        DWORD thread = game ? GetWindowThreadProcessId(game, nullptr) : 0;
        if (thread && thread != hooked)
        {
            if (hook)
                UnhookWindowsHookEx(hook);
            hook = SetWindowsHookExA(WH_GETMESSAGE, RoomModsMessage, nullptr, thread);
            hooked = hook ? thread : 0;
        }
        if (!hooked)
            Log("room mods: the game's window isn't there to %s", which ? "close" : "open the page");
        InterlockedExchange(which ? &g_rmQuit : &g_rmOpen, 1);
        if (game)
            PostMessageA(game, WM_NULL, 0, 0);
        if (which)
        {
            Sleep(20000); // a game that doesn't close when it's told to
            Log("the game didn't close by itself: closed");
            TerminateProcess(GetCurrentProcess(), 0);
        }
    }
}
