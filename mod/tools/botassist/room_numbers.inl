// ---------------------------------------------------------------- how many players the room's window offers
// The window takes the fewer of what the mode and the map say, and CSNZ_Server sends both tables raised to 32 (roomsize.cpp). For two
// modes it has a number of its own (GameUI 0x105c36e0, the list of the drop-down): Zombie Conquest up to 20, Zombie Touchdown up to 6.
// And it shows the list for some modes only (0x105c20f0; its table 0x105c26b8 has a 0 for those). Zombie Scenario and Human Scenario
// weren't among them (#375): their rooms took the number last chosen in another mode, and the way to change it was to go there.
static const DWORD ROOM_NUMBER_TABLE = 0x105c26b8, ROOM_NUMBER_USE = 0x105c220d; // movzx eax, byte ptr [edi + table]
static const DWORD ROOM_NUMBER_LABELS = 0x105c26fc;                               // the same for the words before the list
static const DWORD ROOM_GUIDE_PLACE = 0x105b2cac; // SetBounds(5, 282, 272, 41) of Zombie Scenario's Difficulty Guide: right on the room's list
static void ShowRoomNumbers()
{
    unsigned char* use = (unsigned char*)(ROOM_NUMBER_USE + g_gameUiDelta);
    unsigned char* t = (unsigned char*)(ROOM_NUMBER_TABLE + g_gameUiDelta);
    const unsigned char code[3] = { 0x0f, 0xb6, 0x87 };
    DWORD old;
    bool ok = Readable(use, 7) && !memcmp(use, code, 3) && *(DWORD*)(use + 3) == (DWORD)t && Readable(t, 0x80) && t[0] == 0 && t[15] == 1 && t[17] == 1 &&
              !memcmp(t, t + (ROOM_NUMBER_LABELS - ROOM_NUMBER_TABLE), 0x3c) && VirtualProtect(t, 0x80, PAGE_EXECUTE_READWRITE, &old);
    if (ok)
    {
        t[15] = t[17] = 0;
        t[ROOM_NUMBER_LABELS - ROOM_NUMBER_TABLE + 15] = t[ROOM_NUMBER_LABELS - ROOM_NUMBER_TABLE + 17] = 0;
        VirtualProtect(t, 0x80, old, &old);
        unsigned char* g = (unsigned char*)(ROOM_GUIDE_PLACE + g_gameUiDelta);
        const unsigned char place[14] = { 0x6a, 0x29, 0x68, 0x10, 1, 0, 0, 0x68, 0x1a, 1, 0, 0, 0x6a, 5 };
        if (Readable(g, 14) && !memcmp(g, place, 14) && VirtualProtect(g, 14, PAGE_EXECUTE_READWRITE, &old))
        {
            *(int*)(g + 8) = 0x144;
            VirtualProtect(g, 14, old, &old);
            FlushInstructionCache(GetCurrentProcess(), g, 14);
        }
    }
    Log("room: the number of players of Zombie Scenario and Human Scenario in the window %s", ok ? "ok" : "NOT done");
}

static void HookRoomNumbers()
{
    ShowRoomNumbers();
    struct { DWORD at; unsigned char was; const char* mode; } list[] = { { 0x105c3834, 20, "Zombie Conquest" }, { 0x105c381b, 6, "Zombie Touchdown" } };
    for (auto& l : list)
    {
        unsigned char* p = (unsigned char*)(l.at + g_gameUiDelta);
        const unsigned char code[7] = { 0xc7, 0x45, 0x8c, l.was, 0, 0, 0 }; // mov [ebp-0x74], n
        DWORD old;
        bool ok = Readable(p, 7) && !memcmp(p, code, 7) && VirtualProtect(p, 7, PAGE_EXECUTE_READWRITE, &old);
        if (ok)
        {
            p[3] = 32;
            VirtualProtect(p, 7, old, &old);
            FlushInstructionCache(GetCurrentProcess(), p, 7);
        }
        Log("room: %s up to 32 players in the window %s", l.mode, ok ? "ok" : "NOT done");
    }
}
