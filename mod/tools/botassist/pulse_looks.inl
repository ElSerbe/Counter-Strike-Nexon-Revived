// ---------------------------------------------------------------- Pulse Reactor SIGNAL LOST: the parts of its view model
// The Pulse Reactor's view model is three: the gun, and two that client.dll puts over it by itself (the reactor's ring and its
// core), by their names. Nexon's SIGNAL LOST (mods/nexon_weapons, on weapon_alterationammogun) has its own two, with the name of its
// gun. Here the client asks for the names of whichever is in the hands, known as in viper_looks.inl; the rest is the same in both.
// Untested in game (2026-12-23).
static const DWORD PL_PART1 = 0x2517aa0, PL_PART2 = 0x2517bd0, PL_SLOT1 = 0x30a8480, PL_SLOT2 = 0x30a849c, PL_NAME1 = 0x2517b1b, PL_NAME2 = 0x25170b9;
typedef void(__fastcall* PlPartFn)(void* self, void* edx, int* part);
static DWORD g_plDelta = 0;
static char g_plName[2][64];

static void PlPart(int k, DWORD fn, void* self, int* part)
{
    static int last[2] = { 0, 0 };
    unsigned char* (__cdecl * local)() = *(unsigned char*(__cdecl**)())(0x3a83a68 + g_plDelta);
    unsigned char* e = local ? local() : nullptr;
    int model = e && Readable(e + 0x394, 4) ? *(int*)(e + 0x394) : 0;
    const char* own = k ? "models/v_alterationammogunex_parts02.mdl" : "models/v_alterationammogunex_parts01.mdl";
    unsigned char* api = *(unsigned char**)(0x3a83aec + g_plDelta);
    int(__cdecl * find)(const char*) = api ? *(int(__cdecl**)(const char*))(api + 0xc) : nullptr;
    int look = model > 0 && find && find("models/p_alterationammogunex.mdl") == model && find(own) > 0; // (a host without them: the others)
    if (look != last[k])
    {
        last[k] = look;
        strcpy_s(g_plName[k], look ? own : k ? "models/v_alterationammogun_parts02.mdl" : "models/v_alterationammogun_parts01.mdl");
        *part = 0; // (it asks for its model again)
    }
    ((PlPartFn)(fn + g_plDelta))(self, nullptr, part);
}
static void __fastcall PlPart1(void* self, void*, int* part) { PlPart(0, PL_PART1, self, part); }
static void __fastcall PlPart2(void* self, void*, int* part) { PlPart(1, PL_PART2, self, part); }

static void FixPulseLooks(HMODULE client)
{
    DWORD delta = (DWORD)client - 0x1900000;
    struct { DWORD at, was, now; } patches[] = {
        { PL_NAME1, 0, (DWORD)g_plName[0] }, { PL_NAME2, 0, (DWORD)g_plName[1] },
        { PL_SLOT1, PL_PART1 + delta, (DWORD)PlPart1 }, { PL_SLOT2, PL_PART2 + delta, (DWORD)PlPart2 },
    };
    strcpy_s(g_plName[0], "models/v_alterationammogun_parts01.mdl");
    strcpy_s(g_plName[1], "models/v_alterationammogun_parts02.mdl");
    for (int k = 0; k < 4; k++)
    {
        void* at = (void*)(patches[k].at + delta);
        if (!Readable(at, 4) || (k < 2 ? !Readable(*(void**)at, 48) || strcmp(*(const char**)at, g_plName[k]) : *(DWORD*)at != patches[k].was))
        {
            Log("pulse looks: client.dll isn't the one known at 0x%08lX: the SIGNAL LOST keeps the Pulse Reactor's parts", patches[k].at);
            return;
        }
    }
    g_plDelta = delta;
    for (auto& p : patches)
    {
        DWORD old;
        if (VirtualProtect((void*)(p.at + delta), 4, PAGE_EXECUTE_READWRITE, &old))
        {
            *(DWORD*)(p.at + delta) = p.now;
            VirtualProtect((void*)(p.at + delta), 4, old, &old);
        }
    }
    FlushInstructionCache(GetCurrentProcess(), nullptr, 0);
    Log("pulse looks: the SIGNAL LOST has its own parts");
}
