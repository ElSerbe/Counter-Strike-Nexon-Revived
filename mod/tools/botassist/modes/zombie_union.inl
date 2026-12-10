// botassist: Zombie Union (modes 11 "Zombie Team" and 13 "Zombie Team Annihilation": CSOGameRulesZombiTeam /
// ZombiTeamAnn, made by the rules factory 0x11412000). Included by botassist.cpp (one translation unit).
//
// The top scoreboard crashed the game ~10 s into a mode 11 match (2026-12-07, client.dll+0x1177c28, null read): its
// think (client 0x02a77aa0, base 0x01900000) loads the Union background ("SBUnitehBG") and, for modes 11, 18, 21, 25,
// 38 and 39 (byte table 0x02a781ac: 0 = this case), calls vfunc 0x2c on its five number panels (+0x1c..+0x2c). Only
// the other modes' branch (0x02a78090) makes those panels (0x02af0360), so a Union match started before any other
// mode's match had made them reads a null pointer. The case now checks the first panel: none yet, the other branch
// runs once (it makes the five and draws nothing that frame), then the Union scoreboard is drawn as before.
static const DWORD CL_UNION_CASE = 0x1177c23, CL_UNION_RESUME = 0x1177c28, CL_SCORE_DEFAULT = 0x1178090;

static void FixUnionScoreboard(HMODULE client)
{
    unsigned char* base = (unsigned char*)client;
    unsigned char* site = base + CL_UNION_CASE;
    static const unsigned char expect[] = { 0x8b, 0x4e, 0x1c, 0x6a, 0x01 }; // mov ecx, [esi+0x1c]; push 1
    static const unsigned char deflt[] = { 0xc7, 0x46, 0x30, 0xff, 0xff, 0xff, 0xff }; // mov [esi+0x30], -1
    if (!Readable(site, 5) || memcmp(site, expect, 5) || !Readable(base + CL_SCORE_DEFAULT, 7) ||
        memcmp(base + CL_SCORE_DEFAULT, deflt, 7))
    {
        Log("Zombie Union: client.dll's top scoreboard isn't the expected code: not fixed");
        return;
    }
    unsigned char* cave = (unsigned char*)VirtualAlloc(NULL, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!cave)
        return;
    unsigned char* c = cave;
    memcpy(c, "\x8b\x4e\x1c", 3), c += 3;                  // mov ecx, [esi+0x1c]
    memcpy(c, "\x85\xc9", 2), c += 2;                      // test ecx, ecx
    *c++ = 0x0f, *c++ = 0x84;                              // jz the other modes' branch (makes the panels)
    *(int*)c = (int)(base + CL_SCORE_DEFAULT - (c + 4)), c += 4;
    *c++ = 0x6a, *c++ = 0x01;                              // push 1
    *c++ = 0xe9;                                           // jmp back
    *(int*)c = (int)(base + CL_UNION_RESUME - (c + 4)), c += 4;
    DWORD old;
    VirtualProtect(site, 5, PAGE_EXECUTE_READWRITE, &old);
    site[0] = 0xe9;
    *(int*)(site + 1) = (int)(cave - (site + 5));
    VirtualProtect(site, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), site, 5);
    Log("Zombie Union: the top scoreboard makes its number panels before using them (no crash in modes 11/18/21/25/38/39)");
}

// The game crashed as the first bot joined a mode 11 match (2026-12-07, mp+0x14d2d0d, null +8): a bot spawning in
// Zombie Union (player spawn 0x114d1a90) draws a zombie class at random (0..11 and 14..17) and reads its health and
// armour from hw.dll's Zombie Union class table (SharedDataMgr vfunc 0x1f0 = 0x02590970: row index =
// byte grid [mgr +0x10fc + mode * 27 + class], -1 = none; rows at mgr +0x176c, 0x3c bytes: mode, class, health,
// armour...). Its 24 rows are built into hw.dll (0x025abda0) for modes 11 and 13, classes 0..11 only, so classes 14..17
// had none and the spawn used a null row. Every class without a row now uses the normal zombie's (class 0: 2000 / 200).
static void FixUnionZombieRows()
{
    static bool done = false;
    if (done || !g_hwLo)
        return;
    __try
    {
        unsigned char* mgr = *(unsigned char**)(g_hwLo + HW_SHAREDDATA - HW_BASE);
        if (!mgr)
            return;
        unsigned char* rows = *(unsigned char**)(mgr + 0x176c);
        unsigned char* rowsEnd = *(unsigned char**)(mgr + 0x1770);
        if (!rows || rowsEnd <= rows)
            return; // not built yet
        done = true;
        int count = (int)((rowsEnd - rows) / 0x3c);
        signed char* grid = (signed char*)(mgr + 0x10fc);
        int filled = 0;
        for (int mode : { 11, 13 })
        {
            int base = grid[mode * 27];
            if (base < 0 || base >= count || *(int*)(rows + base * 0x3c) != mode || *(int*)(rows + base * 0x3c + 4) != 0)
            {
                Log("Zombie Union: hw.dll's class table for mode %d isn't the expected one: left as it is", mode);
                continue;
            }
            for (int cls = 1; cls < 27; cls++)
                if (grid[mode * 27 + cls] < 0)
                {
                    grid[mode * 27 + cls] = (signed char)base;
                    filled++;
                }
        }
        Log("Zombie Union: %d zombie classes without a row in the class table (%d rows) use the normal zombie's", filled, count);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        done = true;
        Log("Zombie Union: exception 0x%08lX reading the class table", GetExceptionCode());
    }
}

// The game crashed at the class selection of a mode 13 match (2026-12-07, client.dll+0x118a54c, null read): a player's
// Union zombie class (the per-player short +0x29c, flag +0x29e of the table at client 0x03de9240, 0x298 a player) picks a
// sprite (0x03b46aa8[class]) and its rectangle (0x03b46b14[class]) for an icon, but the code that loaded those two arrays
// is gone from this client.dll (nothing writes them: always null). With no rectangle the icon now falls back to the
// one the other players get (0x02a8a62d), instead of reading through the null.
static const DWORD CL_UNION_ICON = 0x118a540, CL_UNION_ICON_RESUME = 0x118a54c, CL_UNION_ICON_PLAIN = 0x118a62d,
                   CL_UNION_ICON_RECTS = 0x2246b14; // (0x03b46b14 - 0x01900000)

static void FixUnionClassIcons(HMODULE client)
{
    unsigned char* base = (unsigned char*)client;
    unsigned char* site = base + CL_UNION_ICON;
    unsigned char expect[12] = { 0xc6, 0x44, 0x24, 0x17, 0x01, 0x8b, 0x0c, 0x8d };
    *(DWORD*)(expect + 8) = (DWORD)(base + CL_UNION_ICON_RECTS);
    if (!Readable(site, 12) || memcmp(site, expect, 12))
    {
        Log("Zombie Union: client.dll's class icon code isn't the expected one: not fixed");
        return;
    }
    unsigned char* cave = (unsigned char*)VirtualAlloc(NULL, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!cave)
        return;
    unsigned char* c = cave;
    memcpy(c, site + 5, 7), c += 7;                        // mov ecx, [ecx*4 + rects]
    memcpy(c, "\x85\xc9", 2), c += 2;                      // test ecx, ecx
    *c++ = 0x0f, *c++ = 0x84;                              // jz the plain icon
    *(int*)c = (int)(base + CL_UNION_ICON_PLAIN - (c + 4)), c += 4;
    memcpy(c, site, 5), c += 5;                            // mov byte [esp+0x17], 1 (the class icon's rectangle in use)
    *c++ = 0xe9;                                           // jmp back
    *(int*)c = (int)(base + CL_UNION_ICON_RESUME - (c + 4)), c += 4;
    DWORD old;
    VirtualProtect(site, 12, PAGE_EXECUTE_READWRITE, &old);
    site[0] = 0xe9;
    *(int*)(site + 1) = (int)(cave - (site + 5));
    memset(site + 5, 0x90, 7);
    VirtualProtect(site, 12, old, &old);
    FlushInstructionCache(GetCurrentProcess(), site, 12);
    Log("Zombie Union: a player's zombie class icon with nothing loaded for it is drawn as the plain one (no crash)");
}
