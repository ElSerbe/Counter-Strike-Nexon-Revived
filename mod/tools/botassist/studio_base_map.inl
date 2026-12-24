// ---------------------------------------------------------------- a Studio map over one of the game's maps
// hw.dll makes the block world when the room's map is 254, whatever .bsp is loaded: vxl_empty is only the map list's file for it. So
// the match starts on the Studio map's "base" instead (the server's slot, GET /api/matchbots "studioBase"): the game's map with
// its walls, light and collisions, and the blocks, devices and props of the Studio map on top. Prop Hunt on de_dust2 and the
// like work that way (tools/gen_real_maps.py).
// Only the host does this: the others load the map their host's server says. 0x0241f920 (cdecl: command origin, command line,
// map, changelevel) is what the console's "map" ends in; it starts the server and, with it, the client.
static const DWORD HW_STARTMAP = 0x0241f920;
typedef void(__cdecl* StartMapFn)(int src, const char* line, const char* map, int change);
static StartMapFn g_StartMapTramp;

static std::string StudioBaseFor(const char* map)
{
    if (!map || _stricmp(map, "vxl_empty"))
        return "";
    std::string base = JsonStr(HttpGet(L"/api/matchbots"), "studioBase");
    for (char c : base)
        if (!isalnum((unsigned char)c) && c != '_' && c != '-')
            return "";
    return base.size() <= 40 ? base : "";
}

static void __cdecl HookedStartMap(int src, const char* line, const char* map, int change)
{
    OmBeforeMap(); // other_modes.inl
    static char name[64]; // (the engine may keep the pointer past this call)
    {
        std::string base = StudioBaseFor(map);
        strncpy_s(name, sizeof(name), base.c_str(), _TRUNCATE);
        g_studioBase = base;
        g_studioAsked = false;
        if (name[0])
            Log("Studio map over %s: the match loads it instead of %s", name, map);
    }
    g_StartMapTramp(src, line, name[0] ? name : map, change);
}

// tried from the watcher until hw.dll's code is there
static void InstallStudioBaseMap()
{
    static bool done = false;
    HMODULE hw = done ? NULL : GetModuleHandleA("hw.dll");
    if (!hw)
        return;
    static const unsigned char code[] = { 0x55, 0x8b, 0xec, 0x56, 0x57, 0x6a, 0x00 };
    unsigned char* fn = (unsigned char*)hw + (HW_STARTMAP - HW_BASE);
    if (!Readable(fn, sizeof(code)))
        return;
    done = true;
    if (!memcmp(fn, code, sizeof(code)))
        g_StartMapTramp = (StartMapFn)DetourCdecl(fn, sizeof(code), (void*)HookedStartMap);
    Log("Studio maps over the game's maps: %s", g_StartMapTramp ? "on" : "NOT hooked (unexpected code)");
}
