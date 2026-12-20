// ---------------------------------------------------------------- more than one game at once (-nomutex)
// cstrike-online.exe takes the mutex "NexonCSOMutex" when it starts and keeps it until it closes; another copy that can't take it
// says "Only one instance of this game can be run at one time" and ends. The exe doesn't know -nomutex. With it in the command line
// (launcher, More > Launch options) the game lets go of the mutex once it has started, so the next copy can take it. Only the
// thread that took it can do that, the game's main one: the one loading this file, or else the one of its window.
static bool LetGoOfGameMutex()
{
    HANDLE m = OpenMutexA(MUTEX_MODIFY_STATE | SYNCHRONIZE, FALSE, "NexonCSOMutex");
    if (!m)
        return false;
    bool done = ReleaseMutex(m) != FALSE;
    CloseHandle(m);
    return done;
}

static volatile LONG g_sgTry = 0;

static LRESULT CALLBACK SeveralGamesMessage(int code, WPARAM w, LPARAM l)
{
    if (code >= 0 && InterlockedExchange(&g_sgTry, 0))
        Log(LetGoOfGameMutex() ? "-nomutex: another game can be opened" : "-nomutex: the game's mutex couldn't be released (error %lu)", GetLastError());
    return CallNextHookEx(nullptr, code, w, l);
}

static DWORD WINAPI SeveralGamesWait(LPVOID)
{
    HWND game = nullptr;
    for (int i = 0; i < 300 && !game; i++)
    {
        Sleep(1000);
        EnumWindows(FindGameWindow, (LPARAM)&game); // crash_watch.inl
    }
    if (!game)
        return 0;
    HHOOK hook = SetWindowsHookExA(WH_GETMESSAGE, SeveralGamesMessage, nullptr, GetWindowThreadProcessId(game, nullptr));
    if (!hook)
        return 0;
    InterlockedExchange(&g_sgTry, 1);
    for (int i = 0; i < 60 && g_sgTry; i++)
    {
        PostMessageA(game, WM_NULL, 0, 0);
        Sleep(1000);
    }
    UnhookWindowsHookEx(hook);
    return 0;
}

static void SeveralGamesInit() // from DllMain
{
    const char* arg = StrStrIA(GetCommandLineA(), "-nomutex");
    if (!arg || (arg[8] && arg[8] != ' ' && arg[8] != '"'))
        return;
    if (LetGoOfGameMutex())
        Log("-nomutex: another game can be opened");
    else
        CreateThread(NULL, 0, SeveralGamesWait, NULL, 0, NULL);
}
