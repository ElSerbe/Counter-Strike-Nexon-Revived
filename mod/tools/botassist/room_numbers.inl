// ---------------------------------------------------------------- how many players the room's window offers
// The window takes the fewer of what the mode and the map say, and CSNZ_Server sends both tables raised to 32 (roomsize.cpp). For two
// modes it has a number of its own (GameUI 0x105c36e0, the list of the drop-down): Zombie Conquest up to 20, Zombie Touchdown up to 6.
static void HookRoomNumbers()
{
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
