// AMX Mod X: server plugins, as in Counter-Strike 1.6 (mod/amxx, its README says how it works). Loaded only when the game is
// started with -amxx (the launcher's option), or by the first match of a mode of the "Other" section (other_modes.inl).
//
// Metamod is a program of its own (GPL, mod/amxx), next to the game in Bin\cstrike (the name plugins expect). All that happens here is loading it at the
// right moment: hw.dll's 0x024981e0 loads mp.dll and each gets the other's functions; as soon as it returns, and before
// anything of the game runs (GameInit is next), Metamod puts itself between the two. mp.dll is loaded once, when the game
// starts, and stays until it closes.

static const DWORD HW_LOADGAMEDLL = 0x024981e0;
typedef void(__cdecl* LoadGameDllFn)(void* dir);
static LoadGameDllFn g_AmxLoadTramp;
static bool g_amxOn = false;
static volatile LONG g_amxBusy = 0; // the watcher takes mp.dll's functions when this is over (they are Metamod's then)

static bool AmxWanted()
{
    const char* at = strstr(GetCommandLineA(), " -amxx");
    return at && (at[6] == 0 || at[6] == ' ');
}

static const char* AmxWhy(int r)
{
    return r == 0 ? "on" : r == 2 ? "already on" : r == 3 || r == 4 ? "NOT on: the game's files aren't the ones it was made for"
        : r == 5 ? "NOT on: Metamod couldn't start (cstrike\\addons\\metamod)" : "NOT on";
}

static void AmxAttach()
{
    char path[MAX_PATH + 64];
    GetModuleFileNameA(NULL, path, MAX_PATH);
    char* slash = strrchr(path, '\\');
    if (!slash)
        return;
    strcpy(slash + 1, "cstrike\\addons\\metamod\\dlls\\metamod.dll");
    HMODULE meta = LoadLibraryA(path);
    if (!meta)
    {
        Log("AMX Mod X: %s couldn't be loaded (error %lu)", path, GetLastError());
        return;
    }
    auto attach = (int(__cdecl*)(const char*))GetProcAddress(meta, "CsnzAttach");
    DWORD t0 = GetTickCount();
    int r = attach ? attach("cstrike") : -1;
    g_amxOn = r == 0 || r == 2;
    Log("AMX Mod X: %s (%d, %lu ms)", AmxWhy(r), r, GetTickCount() - t0);
}

// for a match that needs it, in a game that was started without it (other_modes.inl): between two matches, on the game's thread
static void AmxAttachNow()
{
    InterlockedExchange(&g_amxBusy, 1);
    AmxAttach();
    InterlockedExchange(&g_amxBusy, 0);
}

static void __cdecl HookedLoadGameDll(void* dir)
{
    InterlockedExchange(&g_amxBusy, 1);
    g_AmxLoadTramp(dir);
    AmxAttach();
    InterlockedExchange(&g_amxBusy, 0);
}

// from DllMain: the engine is loaded by then, and the game's DLL a couple of seconds later
static void AmxInit()
{
    if (!AmxWanted())
        return;
    DWORD lo = 0, hi = 0;
    ModuleRange("hw.dll", lo, hi);
    unsigned char* fn = (unsigned char*)(lo + HW_LOADGAMEDLL - HW_BASE);
    static const unsigned char code[] = { 0x55, 0x8b, 0xec, 0x81, 0xec, 0x98, 0x04, 0x00, 0x00 };
    bool late = GetModuleHandleA("mp.dll") != NULL;
    if (lo && !late && Readable(fn, sizeof(code)) && !memcmp(fn, code, sizeof(code)))
        g_AmxLoadTramp = (LoadGameDllFn)DetourCdecl(fn, sizeof(code), (void*)HookedLoadGameDll);
    Log("AMX Mod X: %s", g_AmxLoadTramp ? "waiting for the game" : late ? "NOT on: the game was loaded already" : "NOT on (unexpected code)");
}
