// Zombie Hero Classic without its arms restriction (#371). The game has that mode with "New Classic [ZHC]" and nothing else: the
// engine answers 16 for the room's restriction in mode 58 whatever the room says (0x025f9250, and the same inside 0x025fce..), and the
// room's window empties its list to that one entry. So Extra Settings' "None" reached the AI players only: people still had the buy
// menu of the [ZHC] weapons, and the window still said so. Now the room's own value counts, and "None" is in the window's list; the
// server starts the mode with the restriction on, as the game does.
static void* DetourCdecl(unsigned char* fn, int len, void* hook);
static const DWORD GAMEUI_ARMS_LIST = 0x105c4420, GAMEUI_ARMS_TEXT = 0x105c40d0, GAMEUI_ARMS_ADD = 0x105c1150;
typedef void* (__cdecl* ArmsListFn)(void* list, int mode, int map);
static ArmsListFn g_armsList = nullptr;
static void* __cdecl HookedArmsList(void* list, int mode, int map)
{
    void* made = g_armsList(list, mode, map);
    if (mode == 58)
    {
        int none = 0, where[4] = {};
        const wchar_t* text = ((const wchar_t* (__cdecl*)(int))(GAMEUI_ARMS_TEXT + g_gameUiDelta))(none);
        ((void* (__thiscall*)(void*, int*, int*, const wchar_t**))(GAMEUI_ARMS_ADD + g_gameUiDelta))(list, where, &none, &text);
    }
    return made;
}

static void HookRoomArms()
{
    // the engine: cmp eax, 58 / jne: always the room's value
    DWORD hw = (DWORD)GetModuleHandleA("hw.dll") - 0x01d00000;
    static const DWORD sites[] = { 0x025f925b, 0x025fceff };
    static const unsigned char was[] = { 0x83, 0xf8, 0x3a, 0x75, 0x07, 0xb8, 0x10, 0, 0, 0 };
    int done = 0;
    for (DWORD at : sites)
    {
        unsigned char* p = (unsigned char*)(at + hw);
        DWORD old;
        if (!Readable(p, sizeof(was)))
            continue;
        if (p[3] == 0xeb)
            done++; // (GameUI came up again)
        else if (!memcmp(p, was, sizeof(was)) && VirtualProtect(p + 3, 1, PAGE_EXECUTE_READWRITE, &old))
        {
            p[3] = 0xeb;
            VirtualProtect(p + 3, 1, old, &old);
            FlushInstructionCache(GetCurrentProcess(), p + 3, 1);
            done++;
        }
    }
    static const unsigned char code[] = { 0x55, 0x8b, 0xec, 0x6a, 0xff };
    unsigned char *fn = (unsigned char*)(GAMEUI_ARMS_LIST + g_gameUiDelta), *add = (unsigned char*)(GAMEUI_ARMS_ADD + g_gameUiDelta);
    bool ok = done == 2 && Readable(fn, 5) && !memcmp(fn, code, 5) && Readable(add, 5) && !memcmp(add, code, 5);
    g_armsList = ok ? (ArmsListFn)DetourCdecl(fn, 5, (void*)HookedArmsList) : nullptr;
    Log("room: Zombie Hero Classic's arms restriction can be turned off: %s", g_armsList ? "ok" : "NOT done");
}
