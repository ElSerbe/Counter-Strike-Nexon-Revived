// ---------------------------------------------------------------- how many places a match has, after another one
// Leaving a match leaves the engine's own server running behind the lobby. The next match's commands begin with "maxplayers <the room's
// number>", which the engine refuses while a server runs ("cannot be changed while a server is running"), and only then comes "map", which
// stops that server and starts the new one: with the places of the match before. A room for 32 after one of Scenario TX's four had six:
// nobody else came in, people or AI players (hidden game, 2026-12-27: Metal Arena, Bazooka, Gun Deathmatch). The number refused is kept
// and set as the new server starts.
static const DWORD SP_REFUSED = 0x02431ea7; // hw.dll: "maxplayers" while a server runs, before it says so
static const DWORD SP_REFUSED_TEXT = 0x02bdc55c;
static const DWORD SP_SPAWN = 0x024878c0;   // SV_SpawnServer(demo, map, start spot)
static const DWORD SP_ACTIVE = 0x03fb5ee0, SP_PLACES = 0x042862e8, SP_MOST = 0x042862ec;
static int g_spWanted = 0;
static DWORD g_spHw = 0;
using SpSpawnFn = int(__cdecl*)(int, const char*, const char*);
static SpSpawnFn g_spSpawn;

static void __cdecl SpRefused() // (it's jumped to: its "ret" is the command's)
{
    const char* n = g_CmdArgv ? g_CmdArgv(1) : nullptr;
    int most = *(int*)(SP_MOST + g_spHw), want = n ? atoi(n) : 0;
    if (want > 0)
        g_spWanted = (std::min)((std::max)(want, 1), most);
}

static int __cdecl HookedSpSpawn(int demo, const char* map, const char* spot)
{
    int& places = *(int*)(SP_PLACES + g_spHw);
    if (g_spWanted && !*(int*)(SP_ACTIVE + g_spHw))
    {
        if (places != g_spWanted)
        {
            Log("the match's places: %d, not the %d of the one before", g_spWanted, places);
            places = g_spWanted;
            if (g_CVarGetString && g_CVarSetString)
                SetCvar("deathmatch", places == 1 ? "0" : "1"); // (as the command does)
        }
        g_spWanted = 0;
    }
    return g_spSpawn(demo, map, spot);
}

static void InstallServerPlaces()
{
    HMODULE hw = GetModuleHandleA("hw.dll");
    if (!hw)
        return;
    g_spHw = VcDelta(hw);
    unsigned char* p = (unsigned char*)(SP_REFUSED + g_spHw);
    static const unsigned char spawn[] = { 0x55, 0x8b, 0xec, 0x81, 0xec, 0xc8, 0, 0, 0 };
    bool ok = Readable(p, 14) && p[0] == 0x68 && *(DWORD*)(p + 1) == SP_REFUSED_TEXT + g_spHw && p[5] == 0xe8 && p[13] == 0xc3 &&
              VcHook(SP_SPAWN + g_spHw, spawn, sizeof(spawn), sizeof(spawn), (void*)HookedSpSpawn, (void**)&g_spSpawn);
    DWORD old;
    if (ok && VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &old))
    {
        p[0] = 0xe9;
        *(int*)(p + 1) = (int)((unsigned char*)SpRefused - (p + 5));
        VirtualProtect(p, 5, old, &old);
        FlushInstructionCache(GetCurrentProcess(), p, 5);
    }
    Log("a match's places after another one %s", ok ? "ok" : "NOT hooked");
}
