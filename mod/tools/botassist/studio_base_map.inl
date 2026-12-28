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

// vxl_empty is made at half size: when the room's map is 254, 0x02133e80 sets a scale of 2.004 (0x02e107fc) and the engine
// multiplies every .bsp it reads by it (0x023f75b0: points, planes, boxes, textures; 0x024448f0 and 0x02444de0: the "origin" of
// the map's entities). Under our maps de_dust came out twice as big: the Studio map's props and starts, laid on the map at its
// own size, were under its ground and inside its walls, and so were the ways of the mesh (seen in two recordings of matches,
// 2026-12-28). A map of the game is read at its own size. The scale itself stays: it also chooses how coordinates go through the
// network (17 bits instead of 16), which host and guests set before they know the map's name.
static const DWORD HW_MAP_SCALE = 0x02e107fc, HW_LOAD_BRUSHES = 0x023f75b0, HW_WORLD_NAME = 0x03fb5fd0;
static const DWORD HW_READ_ENTITY[2] = { 0x024448f0, 0x02444de0 };
typedef int(__cdecl* TwoArgsFn)(void*, void*);
static TwoArgsFn g_loadBrushes, g_readEntity[2];
static DWORD g_sbHw; // hw.dll's address less HW_BASE

static bool SbOwnSize(const char* file) // "maps/de_dust.bsp"
{
    return Readable((void*)file, 16) && !_strnicmp(file, "maps/", 5) && _strnicmp(file + 5, "vxl_", 4);
}

static int SbAtOwnSize(TwoArgsFn fn, const char* file, void* a, void* b)
{
    float& scale = *(float*)(HW_MAP_SCALE + g_sbHw);
    float was = scale;
    if (was <= 1.0f || !SbOwnSize(file))
        return fn(a, b);
    scale = 1.0f;
    int r = fn(a, b);
    scale = was;
    return r;
}

static int __cdecl HookedLoadBrushes(void* model, void* file)
{
    float scale = *(float*)(HW_MAP_SCALE + g_sbHw);
    if (scale > 1.0f && SbOwnSize((const char*)model))
        Log("Studio map: %.40s is read at its own size, not at %.3f times it", (const char*)model, scale);
    return SbAtOwnSize(g_loadBrushes, (const char*)model, model, file);
}
static int __cdecl HookedReadEntity(void* data, void* entity)
{
    return SbAtOwnSize(g_readEntity[0], (const char*)(HW_WORLD_NAME + g_sbHw), data, entity);
}
static int __cdecl HookedReadEntity2(void* data, void* entity)
{
    return SbAtOwnSize(g_readEntity[1], (const char*)(HW_WORLD_NAME + g_sbHw), data, entity);
}

// Each frame the engine marks what it draws in a table of its voxel world (0x021ec120), which exists only once that world is ready. Its
// neighbour 0x021ec190 checks that there is one; this one doesn't: going from a match on an ordinary map straight into one on a Studio
// map closed the game now and then, in the frame that began the load (seen on 2026-12-28, hw.dll+0x4ec156). The question both
// begin with ("is it a voxel world?") says no there while there is no table.
static const DWORD HW_MARK_DRAWN = 0x021ec120, HW_IS_VOXEL = 0x02132c70, HW_VOXEL_TABLE = 0x02f217b0;
static int __cdecl VoxelWorldReady()
{
    return *(void**)(HW_VOXEL_TABLE + g_sbHw) ? ((int(__cdecl*)())(HW_IS_VOXEL + g_sbHw))() : 0;
}
static void InstallVoxelGuard()
{
    unsigned char* call = (unsigned char*)(HW_MARK_DRAWN + g_sbHw);
    DWORD old, to = HW_IS_VOXEL + g_sbHw;
    bool ok = Readable(call, 9) && call[0] == 0xe8 && (DWORD)(call + 5) + *(int*)(call + 1) == to && call[5] == 0x85 && call[6] == 0xc0 &&
              VirtualProtect(call, 5, PAGE_EXECUTE_READWRITE, &old);
    if (ok)
    {
        *(int*)(call + 1) = (int)((unsigned char*)VoxelWorldReady - (call + 5));
        VirtualProtect(call, 5, old, &old);
        FlushInstructionCache(GetCurrentProcess(), call, 5);
    }
    Log("from an ordinary map to a Studio one: %s", ok ? "nothing is marked before its world is ready" : "NOT patched (unexpected code)");
}

static void InstallMapSize(HMODULE hw)
{
    static const unsigned char load[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x38 };
    static const unsigned char read[2][9] = { { 0x55, 0x8b, 0xec, 0x81, 0xec, 0x34, 0x03, 0, 0 }, { 0x55, 0x8b, 0xec, 0x81, 0xec, 0x30, 0x01, 0, 0 } };
    g_sbHw = (DWORD)hw - HW_BASE;
    InstallVoxelGuard();
    unsigned char *a = (unsigned char*)(HW_LOAD_BRUSHES + g_sbHw), *b[2] = { (unsigned char*)(HW_READ_ENTITY[0] + g_sbHw), (unsigned char*)(HW_READ_ENTITY[1] + g_sbHw) };
    bool ok = Readable(a, sizeof(load)) && !memcmp(a, load, sizeof(load)) && Readable(b[0], 9) && !memcmp(b[0], read[0], 9) && Readable(b[1], 9) &&
              !memcmp(b[1], read[1], 9);
    if (ok)
    {
        g_loadBrushes = (TwoArgsFn)DetourCdecl(a, sizeof(load), (void*)HookedLoadBrushes);
        g_readEntity[0] = (TwoArgsFn)DetourCdecl(b[0], 9, (void*)HookedReadEntity);
        g_readEntity[1] = (TwoArgsFn)DetourCdecl(b[1], 9, (void*)HookedReadEntity2);
    }
    Log("the game's maps under a Studio map: %s", ok ? "at their own size" : "NOT hooked (unexpected code), they come out twice as big");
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
    InstallMapSize(hw);
    Log("Studio maps over the game's maps: %s", g_StartMapTramp ? "on" : "NOT hooked (unexpected code)");
}
