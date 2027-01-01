// ---------------------------------------------------------------- a map's load without the characters nobody is playing with
// Each map's load read about 7,800 files, 2.1 GB: 10 to 20 s in our PC, 30 to 40 s in #412's, up to 185 s in #405's (the "load:" lines of
// their logs). Counted by kind, 2027-01-01: 2,333 .seq and 454 .mdl of models/player, 1.26 GB, and their .dds, 0.2 GB. The client
// goes through the server's list of models (CL_PrecacheResources, hw 0x023bc557: Mod_ForName) and mp.dll has every character of the
// game in it, more than a hundred, for the ten or thirty of a match. They don't even stay: the engine's memory for models is
// 256 MB at most (-heapsize, hw 0x0249ac10), so what was loaded first, the weapons among it, was out again by the end, and was read a second
// time when it was seen (first_sight.inl's lines).
// The engine can leave a model for later (fs_lazy_precache, off in the game: Mod_FindName, and CL_GetModelByIndex 0x023ba270,
// SetModel 0x02441250 and Mod_Extradata 0x023f6780 load it when it's asked for). That setting leaves everything for later, the
// weapons and the sounds too, which would be read in the middle of a shot. Here only the characters are: first_sight.inl has each one's
// files read before anybody sees them.
// And once more: mp.dll asks that the characters' models be the same in everybody's PC (ForceUnmodified), and the engine reads all 182 of
// them whole when the map starts, to have their sums (0x02497840: 345 MB, 3.3 s in our PC). Whoever came in with another one, a mod's, was
// put out with "Bad file". There's nothing to protect here, between friends: no list, as with a server's mp_consistency 0.
// botassist.ini LazyPlayers=0 turns both off.
static const DWORD ML_CALL = 0x023bc557, ML_FORNAME = 0x023f6c60, ML_FINDNAME = 0x023f6860;
static const DWORD ML_SUMS = 0x02497840; // returns how many files are checked
static const int ML_TYPE = 0x88, ML_STUDIO = 3, ML_DATA = 0x200;
static DWORD g_mlHw = 0;

static void* __cdecl MlForName(const char* name, int crash, int track)
{
    if (name && !_strnicmp(name, "models/player/", 14))
    {
        size_t n = strlen(name);
        if (n > 18 && !_stricmp(name + n - 4, ".mdl"))
        {
            unsigned char* m = ((unsigned char*(__cdecl*)(int, const char*))(ML_FINDNAME + g_mlHw))(1, name);
            if (m && !*(void**)(m + ML_DATA))
                *(int*)(m + ML_TYPE) = ML_STUDIO; // (0, a map's, until it's loaded)
            if (m)
                return m;
        }
    }
    return ((void*(__cdecl*)(const char*, int, int))(ML_FORNAME + g_mlHw))(name, crash, track);
}

static void MlNoSums(DWORD delta)
{
    unsigned char* p = (unsigned char*)(ML_SUMS + delta);
    static const unsigned char code[] = { 0x55, 0x8b, 0xec, 0x81, 0xec, 0x28, 0x01, 0x00, 0x00 }, none[] = { 0x33, 0xc0, 0xc3 }; // (return 0)
    DWORD old;
    if (!Readable(p, sizeof(code)) || memcmp(p, code, sizeof(code)) || !VirtualProtect(p, sizeof(none), PAGE_EXECUTE_READWRITE, &old))
        return;
    memcpy(p, none, sizeof(none));
    VirtualProtect(p, sizeof(none), old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, sizeof(none));
}

static void InstallMapLoad()
{
    HMODULE hw = GetModuleHandleA("hw.dll");
    if (!hw || g_mlHw || !GetPrivateProfileIntA("BotAssist", "LazyPlayers", 1, (std::string(g_dir) + "botassist.ini").c_str()))
        return;
    DWORD delta = VcDelta(hw), old;
    unsigned char* p = (unsigned char*)(ML_CALL + delta);
    static const unsigned char call[] = { 0xe8, 0x04, 0xa7, 0x03, 0x00, 0x83, 0xc4, 0x0c, 0xeb, 0x64 };
    static const unsigned char find[] = { 0x55, 0x8b, 0xec };
    if (!Readable(p, sizeof(call)) || memcmp(p, call, sizeof(call)) || memcmp((void*)(ML_FINDNAME + delta), find, 3) || !VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &old))
    {
        Log("map load: hw.dll isn't the one known: every character is loaded with each map, as before");
        return;
    }
    g_mlHw = delta;
    MlNoSums(delta);
    *(int*)(p + 1) = (int)((unsigned char*)MlForName - (p + 5));
    VirtualProtect(p, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
    Log("map load: the characters are loaded when somebody has them, not all of them with each map");
}
