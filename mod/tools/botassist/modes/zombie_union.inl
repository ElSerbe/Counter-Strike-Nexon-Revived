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
