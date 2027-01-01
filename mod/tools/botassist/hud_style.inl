// ---------------------------------------------------------------- the old HUD or the new one, in any mode
// The game has two HUDs: the old one (yellow numbers with their pictures along the bottom, the weapons in yellow boxes) in Zombie
// Union, Metal Arena, Bazooka Battle and modes 21, 25 and 38, and the new one (white numbers, the character's picture) in all the
// others. Asked for by the user (2026-12-30): the player's own choice. Launcher > Crosshair and camera > Effects, cl_hud_style in the
// console: 0 as the mode has it, 1 the new one, 2 the old one.
// client.dll asks for the mode in some 95 places, all compiled the same: "add eax, -11 / cmp eax, 28 / ja <new> / movzx eax,
// byte [eax + table] / jmp", where the table has one number for those six modes and another for the rest. Those six bytes become
// "xor eax, eax" (the first mode of the list: old) or "or eax, -1" (none of them: new); the places are found by that code, and only
// the ones whose table is exactly those six modes are touched (others ask about other modes with the same code).
// The numbers' pictures are chosen when a map starts: a change in the middle of a match is complete in the next one.
// The score on top of the screen is the new HUD's: the old one of those six modes has none there, or their own. In the other modes the old
// one left them without it (Discord), so these parts stay as the mode has them: CHudScoreBoardCommon, CHudMultiplayScoreBoard,
// CHudZBSScoreBoard, and CHudRoundTimer, whose clock is in that score too.
static const DWORD HS_SCORE[][2] = { { 0x028205a0, 3504 }, { 0x02821690, 736 }, { 0x02822f60, 192 }, { 0x02823c70, 624 },
    { 0x02a74aa0, 3280 }, { 0x02a76290, 1104 }, { 0x02a77aa0, 1840 }, { 0x02a789f0, 672 } };
static std::vector<unsigned char*> g_hsPlaces;
static int g_hsNow = 0;

static void HsFind(HMODULE client)
{
    IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)((unsigned char*)client + ((IMAGE_DOS_HEADER*)client)->e_lfanew);
    IMAGE_SECTION_HEADER* s = IMAGE_FIRST_SECTION(nt);
    unsigned char *lo = (unsigned char*)client + s->VirtualAddress, *hi = lo + s->Misc.VirtualSize - 32, *end = (unsigned char*)client + nt->OptionalHeader.SizeOfImage - 32;
    static const unsigned char code[6] = { 0x83, 0xc0, 0xf5, 0x83, 0xf8, 0x1c };
    g_hsPlaces.clear();
    g_hsNow = 0;
    for (unsigned char* p = lo; p < hi && (p = (unsigned char*)memchr(p, 0x83, hi - p)); p++)
    {
        if (memcmp(p, code, 6))
            continue;
        unsigned char* t = p[6] == 0x77 ? p + 8 : p[6] == 0x0f && p[7] == 0x87 ? p + 12 : nullptr;
        if (!t || t[0] != 0x0f || t[1] != 0xb6 || t[2] != 0x80)
            continue;
        unsigned char* table = *(unsigned char**)(t + 3);
        if (table < lo || table > end)
            continue;
        bool same = table[0] != table[1];
        for (int m = 0; m <= 28 && same; m++)
        {
            bool old = m == 0 || m == 7 || m == 10 || m == 14 || m == 27 || m == 28; // modes 11, 18, 21, 25, 38 and 39
            same = table[m] == table[old ? 0 : 1];
        }
        if (same)
            g_hsPlaces.push_back(p);
    }
}

// from the watcher
static void HudStyleWatch(HMODULE client, int want)
{
    static HMODULE found = nullptr;
    if (!client || (found != client && !want))
        return;
    if (found != client)
    {
        found = client;
        __try
        {
            HsFind(client);
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            g_hsPlaces.clear();
        }
        Log("HUD: %d places of the game choose between the old one and the new one", (int)g_hsPlaces.size());
    }
    if (want == g_hsNow || g_hsPlaces.size() < 50)
        return;
    static const unsigned char kinds[3][6] = { { 0x83, 0xc0, 0xf5, 0x83, 0xf8, 0x1c }, { 0x83, 0xc8, 0xff, 0x90, 0x90, 0x90 }, { 0x31, 0xc0, 0x90, 0x90, 0x90, 0x90 } };
    for (unsigned char* p : g_hsPlaces)
    {
        DWORD old;
        if (!VirtualProtect(p, 6, PAGE_EXECUTE_READWRITE, &old))
            continue;
        int kind = want;
        if (want == 2)
            for (auto& s : HS_SCORE)
                if ((DWORD)(p - (unsigned char*)client) + 0x01900000 - s[0] < s[1])
                    kind = 0;
        memcpy(p, kinds[kind], 6);
        VirtualProtect(p, 6, old, &old);
    }
    FlushInstructionCache(GetCurrentProcess(), nullptr, 0);
    g_hsNow = want;
    Log("HUD: %s", want == 2 ? "the old one in every mode" : want == 1 ? "the new one in every mode" : "as each mode has it");
}
