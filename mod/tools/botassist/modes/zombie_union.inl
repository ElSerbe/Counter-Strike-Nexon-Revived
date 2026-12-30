// botassist: Zombie Union (modes 11 "Zombie Team" and 13 "Zombie Team Annihilation": CSOGameRulesZombiTeam /
// ZombiTeamAnn, made by the rules factory 0x11412000). Included by botassist.cpp (one translation unit).
//
// The top scoreboard crashed the game ~10 s into a mode 11 match (2026-12-07, client.dll+0x1177c28, null read): its
// preparation (client 0x02a77aa0, base 0x01900000, once a map) loads the Union background ("SBUnitehBG") and, for modes
// 11, 18, 21, 25, 38 and 39 (byte table 0x02a781ac: 0 = this case), shows its five numbers (+0x1c..+0x2c, vfunc 0x2c).
// Only the other modes' branch (0x02a78090) looks those numbers up (registry 0x02823020, 0x02af0360 by number: 2, 0, 1, 3
// and 4), so a Union match before any other mode's read a null pointer. The first fix went through that other branch,
// which also forgets every picture: no crash, and a scoreboard with nothing in it (#329). Now the case looks them up
// itself. And even with them it gave up: it wants the pictures SBText_AR, SBText_AB, SBText_BR and SBText_BB, which the
// game's hud.txt no longer has and its drawing (0x02a74aa0) never uses. Those four checks are gone.
static const DWORD CL_UNION_CASE = 0x1177c23, CL_UNION_RESUME = 0x1177c55, CL_SCORE_DEFAULT = 0x1178090;
static const DWORD CL_UNION_TEXTS = 0x1177ca6, CL_HUD_NUMBERS = 0xf23020, CL_HUD_NUMBER = 0x11f0360;

// The numbers the registry gives are pieces of the new scoreboard (CHudImageNumber), which draws them, and which Zombie Union
// doesn't show: here they are copies of them, put where the old scoreboard has its places, and drawn after it (its method 3).
// Copies, because the new scoreboard puts its own ones in place only once.
static const DWORD CL_HUD_NUMBERS_MAKE = 0xf23380, CL_UNION_VTABLE = 0x1865cdc, CL_UNION_DRAW = 0x1174aa0;
static unsigned char g_unionNumbers[5][0x74];

static int __cdecl UnionNumbers(void** score)
{
    static const int WHICH[] = { 2, 0, 1, 3, 4 };
    int mode = -1;
    SafeGameMode(&mode);
    if (mode != 11) // (18, 21, 25, 38 and 39 come here too: they have scoreboards of their own)
        return 0;
    unsigned char* base = (unsigned char*)GetModuleHandleA("client.dll");
    for (int i = 0; i < 5; i++)
    {
        void* all = ((void*(__cdecl*)())(base + CL_HUD_NUMBERS))();
        void* number = all ? ((void*(__thiscall*)(void*, int))(base + CL_HUD_NUMBER))(all, WHICH[i]) : nullptr;
        if (!number && all)
        {
            ((void(__cdecl*)())(base + CL_HUD_NUMBERS_MAKE))(); // the first match since the game started: nobody has made them
            number = ((void*(__thiscall*)(void*, int))(base + CL_HUD_NUMBER))(all, WHICH[i]);
        }
        if (!number)
        {
            Log("Zombie Union: the top scoreboard has no number %d: it stays empty", WHICH[i]);
            return 0;
        }
        memcpy(g_unionNumbers[i], number, sizeof(g_unionNumbers[i]));
        if (i) // the picture of the figures and its measures: the middle one's white ones, not red over red and blue over blue
        {
            memcpy(g_unionNumbers[i] + 0x30, g_unionNumbers[0] + 0x30, 8);
            memcpy(g_unionNumbers[i] + 0x48, g_unionNumbers[0] + 0x48, 16);
        }
        number = score[0x1c / 4 + i] = g_unionNumbers[i];
        ((void(__thiscall*)(void*, int))(*(void***)number)[0x2c / 4])(number, 1); // what the game does here
    }
    return 1;
}

typedef int(__fastcall* UnionDrawFn)(void** score, void*, float time);
static UnionDrawFn g_unionDraw;
static int __fastcall HookedUnionDraw(void** score, void*, float time)
{
    int r = g_unionDraw(score, nullptr, time);
    for (int i = 0; i < 5; i++)
    {
        unsigned char* n = g_unionNumbers[i];
        if (score[0x1c / 4 + i] != n || !(n[0x10] & 1))
            continue;
        n[0x14] = 1;                                 // shown
        *(int*)(n + 0x38) = 11, *(int*)(n + 0x3c) = 13; // a figure, as the picture has them
        n[0x29] = 1;                                 // between two
        *(DWORD*)(n + 0x58) = 0xffffffff;            // its colour (the old ones were white, and were painted grey)
        memcpy(n + 0x60, "%02d", 5);
        ((UnionDrawFn)(*(void***)n)[3])((void**)n, nullptr, time);
    }
    return r;
}

static void FixUnionScoreboard(HMODULE client)
{
    unsigned char* base = (unsigned char*)client;
    unsigned char *site = base + CL_UNION_CASE, *texts = base + CL_UNION_TEXTS;
    static const unsigned char expect[] = { 0x8b, 0x4e, 0x1c, 0x6a, 0x01 }; // mov ecx, [esi+0x1c]; push 1
    static const unsigned char resume[] = { 0x8b, 0x46, 0x30, 0x85, 0xc0 }; // mov eax, [esi+0x30]; test eax, eax
    static const unsigned char deflt[] = { 0xc7, 0x46, 0x30, 0xff, 0xff, 0xff, 0xff }; // mov [esi+0x30], -1
    bool same = Readable(site, 5) && !memcmp(site, expect, 5) && Readable(base + CL_UNION_RESUME, 5) && !memcmp(base + CL_UNION_RESUME, resume, 5) &&
        Readable(base + CL_SCORE_DEFAULT, 7) && !memcmp(base + CL_SCORE_DEFAULT, deflt, 7) && Readable(texts, 40);
    for (int i = 0; same && i < 4; i++) // cmp dword [esi+0x50 + 4i], 0; jl (gives up)
        same = texts[i * 10] == 0x83 && texts[i * 10 + 1] == 0x7e && texts[i * 10 + 2] == 0x50 + i * 4 && texts[i * 10 + 4] == 0x0f && texts[i * 10 + 5] == 0x8c;
    void** draw = (void**)(base + CL_UNION_VTABLE) + 3;
    same = same && Readable(draw, 4) && *draw == base + CL_UNION_DRAW;
    if (!same)
    {
        Log("Zombie Union: client.dll's top scoreboard isn't the expected code: not fixed");
        return;
    }
    unsigned char* cave = (unsigned char*)VirtualAlloc(NULL, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!cave)
        return;
    unsigned char* c = cave;
    *c++ = 0x56, *c++ = 0xe8;                              // push esi; call UnionNumbers
    *(int*)c = (int)((unsigned char*)UnionNumbers - (c + 4)), c += 4;
    memcpy(c, "\x83\xc4\x04\x85\xc0\x0f\x84", 7), c += 7;  // add esp, 4; test eax, eax; jz the other modes' branch
    *(int*)c = (int)(base + CL_SCORE_DEFAULT - (c + 4)), c += 4;
    *c++ = 0xe9;                                           // jmp past the five calls
    *(int*)c = (int)(base + CL_UNION_RESUME - (c + 4)), c += 4;
    DWORD old;
    VirtualProtect(site, 0xb0, PAGE_EXECUTE_READWRITE, &old);
    site[0] = 0xe9;
    *(int*)(site + 1) = (int)(cave - (site + 5));
    for (int i = 0; i < 4; i++)
        memset(texts + i * 10 + 4, 0x90, 6);
    VirtualProtect(site, 0xb0, old, &old);
    FlushInstructionCache(GetCurrentProcess(), site, 0xb0);
    g_unionDraw = (UnionDrawFn)*draw;
    PatchSlot(draw, (void*)HookedUnionDraw);
    Log("Zombie Union: the top scoreboard has its numbers, and does without four pictures the game no longer has");
}

// Leaving Zombie Union: the new panel of health and ammunition (0x02aa30e0) draws nothing in this mode and never loaded its pictures
// if this was the first match since the game started. The room's mode changes before the match has gone, so for a moment it drew
// itself for the next mode, and the first picture it doesn't check (+0xa4) closed the game (seen in the hidden game, 2026-12-25).
static const DWORD CL_HUD_PANEL = 0x11a30e0;
typedef void(__fastcall* HudPanelFn)(unsigned char* panel, void*);
static HudPanelFn g_hudPanel;
static void __fastcall HookedHudPanel(unsigned char* panel, void*)
{
    if (*(void**)(panel + 0xa4))
        g_hudPanel(panel, nullptr);
}

static void FixUnionPanel(HMODULE client)
{
    unsigned char* fn = (unsigned char*)client + CL_HUD_PANEL;
    static const unsigned char code[] = { 0x55, 0x8b, 0xec, 0x6a, 0xff, 0x68 }; // push ebp; mov ebp, esp; push -1; push imm32
    if (Readable(fn, 10) && !memcmp(fn, code, sizeof(code)))
        g_hudPanel = (HudPanelFn)DetourCdecl(fn, 10, (void*)HookedHudPanel);
    Log("Zombie Union: the panel of health and ammunition %s", g_hudPanel ? "waits for its pictures" : "isn't the expected code: not fixed");
}

// The buy window (#329: "I can only get one weapon with a buy menu and not for my other weapon slots"). The client opens the window
// of weapon sets in the modes where people come back over and over (Deathmatch, the zombie ones...) and the shop's list in the
// others, by a table of the 58 modes (0x0291e714, read at 0x0291e63b: 0 = the sets); Zombie Union wasn't in it.
// client.dll has that table six times, one for each place that asks: opening it, the sets that come back while waiting to respawn (0x0291e920),
// and four of the window where a set is changed (E), which without them is the shop's, for one weapon (#394).
static const DWORD CL_BUY_WINDOW_MODES[] = { 0x101e714, 0x101ec60, 0x103a468, 0x103a4ac, 0x103b3b0, 0x103b61c };

static void FixUnionBuyWindow(HMODULE client)
{
    int done = 0;
    static const unsigned char expect[] = { 0, 0, 1, 0, 0, 1, 1, 0, 0, 1, 1, 1, 1, 0, 1, 1, 1, 1, 0, 0 };
    for (DWORD at : CL_BUY_WINDOW_MODES)
    {
        unsigned char* modes = (unsigned char*)client + at;
        if (!Readable(modes, 58) || memcmp(modes, expect, sizeof(expect)))
        {
            Log("Zombie Union: a table of the weapon windows' modes isn't the expected one (0x%08lX): it stays the shop's list", at);
            continue;
        }
        DWORD old;
        VirtualProtect(modes, 58, PAGE_EXECUTE_READWRITE, &old);
        modes[11 - 1] = modes[13 - 1] = 0;
        VirtualProtect(modes, 58, old, &old);
        done++;
    }
    Log("Zombie Union: people choose and change their weapon sets as in Deathmatch (%d of 6 places)", done);
}

// The game crashed as the first bot joined a mode 11 match (2026-12-07, mp+0x14d2d0d, null +8): a bot spawning in
// Zombie Union (player spawn 0x114d1a90) draws a zombie class at random (0..11 and 14..17) and reads its health and
// armour from hw.dll's Zombie Union class table (SharedDataMgr vfunc 0x1f0 = 0x02590970: row index =
// byte grid [mgr +0x10fc + mode * 27 + class], -1 = none; rows at mgr +0x176c, 0x3c bytes: mode, class, health,
// armour...). Its 24 rows are built into hw.dll (0x025abda0) for modes 11 and 13, classes 0..11 only, so classes 14..17
// had none and the spawn used a null row. Every class without a row now uses the normal zombie's (class 0: 2000 / 200).
// And a bot draws one of the twelve its mode was made with, up to the Sting Finger: 14 to 17 came years later (#414). The draw is
// rand() % 28, with 12, 13 and 18 to 27 as "stays human" (12 of 28); now it's rand() % 21, from 12 up human (9 of 21, the same share).
static void UnionClassDraw()
{
    static bool done = false;
    if (done)
        return;
    done = true;
    unsigned char* at = (unsigned char*)(0x114d2c63 + g_mpDelta); // mov ecx, 1ch; idiv ecx; cmp edx, 1bh; je human
    static const unsigned char was[12] = { 0xb9, 0x1c, 0, 0, 0, 0xf7, 0xf9, 0x83, 0xfa, 0x1b, 0x0f, 0x84 };
    DWORD old;
    if (!Readable(at, 12) || memcmp(at, was, 12) || !VirtualProtect(at, 12, PAGE_EXECUTE_READWRITE, &old))
    {
        Log("Zombie Union: the bots' draw of a class isn't the expected code: not changed");
        return;
    }
    at[1] = 21, at[9] = 12, at[11] = 0x83; // (jae)
    VirtualProtect(at, 12, old, &old);
    FlushInstructionCache(GetCurrentProcess(), at, 12);
    Log("Zombie Union: bots play the twelve zombies this mode was made with");
}

static void FixUnionZombieRows()
{
    UnionClassDraw();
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

// Zombie skills (test 2026-12-10: the round ended in a draw at the class choice and the game went back to the main
// menu, right after an exception at mp.dll+0x9455b4). The skill keys send "useitem zb_skill<n>"; the Union rules'
// command handler (vfunc 0x2c, 0x11460880, both vtables) passes it to 0x1144f710, which asks 0x10945ae0 for the
// player's skill object and uses it without a check. Those objects are made only by Zombie 2's rules constructor
// (0x11443400 -> 0x10945b30); the Union rules never make them, so the lookup gives null for everyone and any skill
// key (a bot's or a person's) read address 0. The slot gets a handler that drops "useitem" when the player has no
// skill object and leaves everything else to the original.
// Test 3 (2026-12-11: "the zombies' and the characters' skills don't work, and they should"): the skills themselves
// don't need that object in Union. 0x1144f710 asks it only for two checks before the skill runs: 0x109455b0 (the
// player's Icarus wings out: object +0xac) and 0x109491b0 (a player state); both read just the player's index (object
// +0) and that flag. Union's own branches follow (modes 11/13 listed: human sprint / deadly shot / knife from the
// player's own fields, zombie skills by class through 0x11450190 and the class skill table). So the two lookups
// (calls at 0x1144f7cc and 0x1144f800) go to UnionSkillObject: the real object when there is one, in Union a blank
// one per player (index set, nothing active) - the skill keys work instead of being dropped.
static const DWORD MP_UNION_TEAM_VTABLE = 0x1195bf20, MP_UNION_ANN_VTABLE = 0x1195c36c, MP_UNION_COMMAND = 0x11460880,
                   MP_ZB_SKILL_OBJECT = 0x10945ae0;
typedef bool(__fastcall* UnionCommandFn)(void* rules, void* edx, const char* cmd, void* player);
static UnionCommandFn g_UnionCommand;
static const DWORD MP_UNION_SKILL_LOOKUPS[] = { 0x1144f7cc, 0x1144f800 }; // call MP_ZB_SKILL_OBJECT in 0x1144f710
static int g_unionBlankSkill[33][0xdc / 4];                              // per player index: [0] = index, rest 0

static void* __cdecl UnionSkillObject(void* player)
{
    typedef void*(__cdecl * SkillObjectFn)(void* player);
    void* o = ((SkillObjectFn)(MP_ZB_SKILL_OBJECT + g_mpDelta))(player);
    int mode = GameMode();
    if (o || !player || (mode != 11 && mode != 13) || !g_IndexOfEdict)
        return o;
    __try
    {
        unsigned char* pev = *(unsigned char**)((unsigned char*)player + 8);
        int index = pev ? g_IndexOfEdict(*(void**)(pev + 0x238)) : 0;
        if (index < 1 || index > 32)
            return nullptr;
        int* blank = g_unionBlankSkill[index];
        blank[0] = index;
        return blank;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return nullptr;
    }
}

static bool __fastcall HookedUnionCommand(void* rules, void* edx, const char* cmd, void* player)
{
    __try
    {
        if (cmd && player && !strcmp(cmd, "useitem"))
        {
            if (!UnionSkillObject(player))
            {
                static int reports = 0;
                if (reports++ < 3)
                    Log("Zombie Union: a skill key dropped (this mode's rules make no zombie skills; it would crash)");
                return true;
            }
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return true;
    }
    return g_UnionCommand(rules, edx, cmd, player);
}

// Test 4 (2026-12-11): the game crashed at mp+0x945de3 - another of the skill object's little checks (0x10945de0,
// [object] = player index, like 0x109491b0) reached with the null lookup from somewhere else (a zombie bot's Fireball
// was the last thing logged). Blank objects at two call sites can't cover every caller, so Union gets REAL ones: the
// game's own maker 0x10945b30 (what Zombie 2's rules constructor 0x11443400 calls, cdecl (rules)) runs right after the
// rules factory 0x11412000 makes Union's rules (its call in InstallGameRules 0x1147f900, at 0x1147f959, goes through
// UnionMakeRules) - map loading time, as for Zombie 2, so its model and event precaches are allowed. Zombie 2's
// destructor frees them with 0x109487b0 (cdecl, no arguments); Union's rules have no such destructor, so their
// deleting destructor (vtable +0x4, 0x11410150, both vtables) is hooked to free them first. The blank objects stay as
// the fallback.
static const DWORD MP_RULES_FACTORY = 0x11412000, MP_RULES_FACTORY_CALL = 0x1147f959, MP_GAME_RULES = 0x121cac30,
                   MP_ZB_SKILLS_MAKE = 0x10945b30, MP_ZB_SKILLS_FREE = 0x109487b0, MP_ZB_SKILLS_BEGIN = 0x11e6625c,
                   MP_UNION_DELETE = 0x11410150;
typedef void*(__fastcall* UnionDeleteFn)(void* self, void* edx, unsigned int flags);
static UnionDeleteFn g_UnionDelete;
static void* g_unionSkillsOf = nullptr; // the Union rules the skill objects were made for

static int UnionSkillCount()
{
    DWORD* v = (DWORD*)(MP_ZB_SKILLS_BEGIN + g_mpDelta); // std::vector: begin, end, capacity end
    return (int)((v[1] - v[0]) / 4);
}

static void __cdecl UnionMakeRules(int mode, int arg)
{
    ((void(__cdecl*)(int, int))(MP_RULES_FACTORY + g_mpDelta))(mode, arg);
    __try
    {
        void* rules = *(void**)(MP_GAME_RULES + g_mpDelta);
        DWORD vt = rules ? *(DWORD*)rules - g_mpDelta : 0;
        if (vt != MP_UNION_TEAM_VTABLE && vt != MP_UNION_ANN_VTABLE)
            return;
        if (UnionSkillCount() > 0)
            ((void(__cdecl*)())(MP_ZB_SKILLS_FREE + g_mpDelta))(); // another mode's left over
        ((void(__cdecl*)(void*))(MP_ZB_SKILLS_MAKE + g_mpDelta))(rules);
        g_unionSkillsOf = rules;
        Log("Zombie Union: the game's zombie skill objects made for this match (%d players)", UnionSkillCount());
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        Log("Zombie Union: making the skill objects failed (0x%08lX): skill keys use blank ones", GetExceptionCode());
    }
}

static void* __fastcall HookedUnionDelete(void* self, void* edx, unsigned int flags)
{
    if (self && self == g_unionSkillsOf)
    {
        g_unionSkillsOf = nullptr;
        __try
        {
            ((void(__cdecl*)())(MP_ZB_SKILLS_FREE + g_mpDelta))();
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
        }
    }
    return g_UnionDelete(self, edx, flags);
}

static void InstallUnionCommand(DWORD delta)
{
    bool made = false;
    {
        unsigned char* site = (unsigned char*)(MP_RULES_FACTORY_CALL + delta);
        if (Readable(site, 5) && site[0] == 0xe8 && (DWORD)(site + 5 + *(int*)(site + 1)) == MP_RULES_FACTORY + delta)
        {
            int deletes = 0;
            for (DWORD vt : { MP_UNION_TEAM_VTABLE, MP_UNION_ANN_VTABLE })
            {
                void** slot = (void**)(vt + delta + 0x4);
                if (Readable(slot, 4) && *slot == (void*)(MP_UNION_DELETE + delta))
                {
                    g_UnionDelete = (UnionDeleteFn)(MP_UNION_DELETE + delta);
                    PatchSlot(slot, (void*)HookedUnionDelete);
                    deletes++;
                }
            }
            if (deletes == 2)
            {
                DWORD old;
                VirtualProtect(site, 5, PAGE_EXECUTE_READWRITE, &old);
                *(int*)(site + 1) = (int)((unsigned char*)UnionMakeRules - (site + 5));
                VirtualProtect(site, 5, old, &old);
                FlushInstructionCache(GetCurrentProcess(), site, 5);
                made = true;
            }
        }
        Log("Zombie Union: %s", made ? "the rules get the game's zombie skill objects (made and freed with them)"
                                     : "the skill objects can't be hooked in (unexpected code): blank ones only");
    }
    int hooked = 0;
    for (DWORD vt : { MP_UNION_TEAM_VTABLE, MP_UNION_ANN_VTABLE })
    {
        void** slot = (void**)(vt + delta + 0x2c);
        if (!Readable(slot, 4) || *slot != (void*)(MP_UNION_COMMAND + delta))
            continue;
        g_UnionCommand = (UnionCommandFn)(MP_UNION_COMMAND + delta);
        PatchSlot(slot, (void*)HookedUnionCommand);
        hooked++;
    }
    int lookups = 0;
    for (DWORD at : MP_UNION_SKILL_LOOKUPS)
    {
        unsigned char* site = (unsigned char*)(at + delta);
        if (!Readable(site, 5) || site[0] != 0xe8 || (DWORD)(site + 5 + *(int*)(site + 1)) != MP_ZB_SKILL_OBJECT + delta)
            continue;
        DWORD old;
        VirtualProtect(site, 5, PAGE_EXECUTE_READWRITE, &old);
        *(int*)(site + 1) = (int)((unsigned char*)UnionSkillObject - (site + 5));
        VirtualProtect(site, 5, old, &old);
        FlushInstructionCache(GetCurrentProcess(), site, 5);
        lookups++;
    }
    Log("Zombie Union: %d of 2 rules' command handlers guard the skill keys; %d of 2 skill checks get a blank skill object (skills work)",
        hooked, lookups);
}

// The match's score limit (tests 2026-12-10: "round draw" as soon as the person picked a class, then back to the main
// menu). Zombie Union (Team, 11) plays for points: 2 a kill, 1 an item. Its game-over check (vfunc 0x100, 0x11460410)
// ends the match through 0x11498440 once a team's points (match object +0x280 / +0x282) reach the limit (+0x4fc), and
// calls it a draw when they are level. The limit is mp_endfrags (0x1149b920), the room's "Score to Win" (the kill
// limit); GameModeList.csv gave this mode none ("Not used" in Create Room), so it was 0 and 0-0 "reached" it. The row
// has a kill limit now (80-400, 120 by default); a room made before that still gets UNION_SCORE_LIMIT. (10, the first
// fix, was reached in 20 s and ended the match after one round.) Annihilation (13) plays for rounds and its
// game-over check (0x114610a0) doesn't read this limit.
static const int UNION_SCORE_LIMIT = 120, CSO_WIN_LIMIT = 0x4fc;
// Buying (test 2026-12-11: "as a human only the weapons show, one weapon, no ammo or armor"): the game buys ammo and
// armor only in a buy zone (player +0xe88 bit 0, the signal raised at +0xe84 by func_buyzone's touch), and a respawned
// human is far from one. Every frame, a living human of either team is in a buy zone wherever it stands.
static void UnionBuyAnywhere()
{
    int m = GameMode();
    if (m != 11 && m != 13)
        return;
    static int told = -1;
    static std::vector<void*> players; // the clients, looked up again twice a second (the signal is raised every frame)
    static float listedAt = -1;
    float now = Now();
    if (now < listedAt || now - listedAt > 0.5f)
    {
        listedAt = now;
        players.clear();
        ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
            if (F<int>(Vars(e), EV_FLAGS) & FL_CLIENT)
                players.push_back(e);
        });
    }
    for (void* e : players)
    {
        if (!(F<int>(Vars(e), EV_FLAGS) & FL_CLIENT) || !Alive(e))
            continue;
        unsigned char* q = (unsigned char*)PrivateOf(e);
        if (!q || !Readable(q, 0x2170) || q[0x2166])
            continue;
        *(unsigned*)(q + 0xe84) |= 1;
    }
    if (told != g_nav.level)
    {
        told = g_nav.level;
        Log("Zombie Union: humans buy (weapons, ammo, armor) anywhere on the map");
    }
}

// Test 7 (2026-12-11): "you can only buy one weapon; it should give the weapon's whole ammo, not one magazine". The
// client's menu here is the Deathmatch weapon picker (it sends item_<id> then client_buy_close at once), and a bought
// gun comes with one magazine. So a person's item_<id> in Union is followed, a moment later (once the gun is in hand),
// by primammo and secammo until full (the game refuses past the cap or the money) and a helmet with armor.
struct UnionRefill
{
    void* player;
    float at;
};
static std::vector<UnionRefill> g_unionRefills;

// Test 8 (2026-12-11): "when I take the same class several times I suddenly spawn with a pistol and that's it; it doesn't
// buy anything, not even the set's own pistol". The command log keeps only the first of each command, so a repeated
// set's item_<id> never showed. Now in 10/11/13 every buy-related command is logged, and the guns a person bought in
// a life are kept: one who is alive as a human 2.5 s after spawning with nothing in the primary slot and no item_ in
// this life gets the last life's guns bought again (whatever the menu failed to send).
struct UnionPerson
{
    void* player = nullptr;
    bool alive = false, boughtThisLife = false, rebought = false;
    float spawnAt = 0;
    std::vector<std::string> lastBuys, buys; // last life's guns, this life's
};
static std::vector<UnionPerson> g_unionPersons;

static UnionPerson& UnionPersonOf(void* player)
{
    for (auto& u : g_unionPersons)
        if (u.player == player)
            return u;
    g_unionPersons.push_back(UnionPerson());
    g_unionPersons.back().player = player;
    return g_unionPersons.back();
}

static void UnionPlayerCommand(void* player, const std::string& c)
{
    int m = GameMode();
    if (m != 10 && m != 11 && m != 13)
        return;
    bool buy = c.compare(0, 5, "item_") == 0;
    static int logged = 0;
    if ((buy || c == "respawn" || c == "rpn" || c == "selhz" || c == "rebuy_in" || c == "cl_rebuy" || c == "cl_prebuy" ||
         c == "client_buy_close" || c == "joinclass" || c == "buy" || c == "buyequip") && logged++ < 300)
    {
        const char* a1 = g_CmdArgv(1);
        Log("Zombie Union: person's buy command %s %s (mode %d, alive %d)", c.c_str(), a1 ? a1 : "", m, Alive(player) ? 1 : 0);
    }
    UnionPersonOf(player); // known from now on (its spawns are watched)
    if (m == 10 || !buy)
        return;
    UnionPerson& u = UnionPersonOf(player);
    u.boughtThisLife = true;
    u.buys.push_back(c);
    for (auto& r : g_unionRefills)
        if (r.player == player)
        {
            r.at = Now() + 0.3f;
            return;
        }
    g_unionRefills.push_back({ player, Now() + 0.3f });
}

static bool UnionHasPrimary(void* e)
{
    __try
    {
        unsigned char* pl = (unsigned char*)PrivateOf(e);
        return pl && Readable(pl + PLAYER_ITEMS + 16, 8) && ItemHandle(pl + PLAYER_ITEMS + 16) != nullptr;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return true;
    }
}

static void UnionSpawnWatch()
{
    int m = GameMode();
    if (m != 11 && m != 13)
    {
        g_unionPersons.clear();
        return;
    }
    static float checkAt = 0;
    float now = Now();
    if (now < checkAt && checkAt - now < 1.0f)
        return;
    checkAt = now + 0.25f;
    for (auto& u : g_unionPersons)
    {
        void* e = u.player;
        bool alive = (F<int>(Vars(e), EV_FLAGS) & FL_CLIENT) && Alive(e);
        if (alive && !u.alive)
        {
            u.spawnAt = now;
            if (!u.buys.empty())
                u.lastBuys = u.buys;
            u.buys.clear();
            u.boughtThisLife = u.rebought = false;
        }
        u.alive = alive;
        if (!alive || u.boughtThisLife || u.rebought || now - u.spawnAt < 2.5f)
            continue;
        unsigned char* q = (unsigned char*)PrivateOf(e);
        if (!q || !Readable(q, 0x2170) || q[0x2166])
            continue;
        u.rebought = true;
        if (UnionHasPrimary(e))
            continue;
        if (u.lastBuys.empty())
        {
            Log("Zombie Union: the person spawned with no gun and the menu sent no purchase (nothing bought before to repeat)");
            continue;
        }
        std::string list;
        *(unsigned*)(q + 0xe84) |= 1;
        for (auto& b : u.lastBuys)
        {
            FakeCommand(e, b.c_str());
            list += " " + b;
        }
        u.buys = u.lastBuys;
        g_unionRefills.push_back({ e, now + 0.3f });
        Log("Zombie Union: the person spawned with no gun and the menu sent no purchase: bought again%s, primary now %d",
            list.c_str(), UnionHasPrimary(e) ? 1 : 0);
    }
}

static void UnionRefillWatch()
{
    UnionSpawnWatch();
    if (g_unionRefills.empty())
        return;
    float now = Now();
    for (size_t i = 0; i < g_unionRefills.size();)
    {
        UnionRefill r = g_unionRefills[i];
        if (now < r.at && r.at - now < 5.0f)
        {
            i++;
            continue;
        }
        g_unionRefills.erase(g_unionRefills.begin() + i);
        void* e = r.player;
        if (!(F<int>(Vars(e), EV_FLAGS) & FL_CLIENT) || !Alive(e))
            continue;
        unsigned char* q = (unsigned char*)PrivateOf(e);
        if (!q || !Readable(q, 0x2170) || q[0x2166])
            continue;
        *(unsigned*)(q + 0xe84) |= 1; // in the buy zone right now
        for (int k = 0; k < 10; k++)
            FakeCommand(e, "primammo");
        for (int k = 0; k < 6; k++)
            FakeCommand(e, "secammo");
        FakeCommand(e, "vesthelm");
        static int told = 0;
        if (told++ < 100)
            Log("Zombie Union: a person bought a weapon: its ammo filled up, armor and helmet (primary %d)",
                UnionHasPrimary(e) ? 1 : 0);
    }
}

// Endless rounds in Zombie Union (#232): the match is one round with a clock, and when the clock runs out the game
// gives the win to the side with more points (rules vfunc +0x114, 0x11460750 -> round end with a winner, the win screen),
// a way past endless_rounds.inl's limits. With the option on, the clock gets UNION_ENDLESS_ADD more seconds shortly before
// it runs out, the way the game itself adds time (0x10808c40's last soldier: CHalfLifeMultiplay round time +0x250 (s,
// from the round start +0x248) grows, then MSG_ALL RoundTime (message id at 0x121d28c8) with the seconds left).
static const DWORD MP_MSG_ROUND_TIME = 0x121d28c8;
static const int UNION_ENDLESS_ADD = 600;

static void UnionEndlessClock()
{
    if (!g_roomOpts.endless || !g_MessageBegin || !g_WriteShort || !g_MessageEnd)
        return;
    unsigned char* cso = *(unsigned char**)(MP_CSO_RULES + g_mpDelta);
    if (!cso || !Readable(cso, 0x280))
        return;
    float now = Now();
    int& roundTime = *(int*)(cso + 0x250);
    float start = *(float*)(cso + 0x248);
    float left = (float)roundTime + start - now;
    if (roundTime <= 0 || left > 5.0f || left < -2.0f || roundTime > 1000000)
        return;
    roundTime += UNION_ENDLESS_ADD;
    int id = *(int*)(MP_MSG_ROUND_TIME + g_mpDelta);
    if (id > 0)
    {
        g_MessageBegin(2 /* MSG_ALL */, id, nullptr, nullptr);
        g_WriteShort((int)((float)roundTime + start - now));
        g_MessageEnd();
    }
    static int told = 0;
    if (told++ < 20)
        Log("Zombie Union: endless rounds: the clock ran out, %d s more (no win at the time limit)", UNION_ENDLESS_ADD);
}

// Persistent Survival (item 136, "Strong Lifepower" in the CSO wiki) in Zombie Union: 500 of health and 50 of armour more for its
// owner's zombie (#329, #341: Light Zombie 800 -> 1300, half of what it gives in the other zombie modes). mp.dll notes who uses it here
// too (player +0x216b, 0x113f78b0), but the spawn (0x114d1a90) only reads the class's row. The game sets the maximum (pev +0x1dc)
// again at each spawn.
static const float UNION_LIFE_HEALTH = 500.0f, UNION_LIFE_ARMOR = 50.0f;
static void UnionLifepower()
{
    static std::map<void*, float> given; // each one's maximum with the item's in it
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        auto v = Vars(e);
        int flags = F<int>(v, EV_FLAGS);
        if (!(flags & FL_CLIENT) || (flags & FL_FAKECLIENT))
            return;
        auto p = (unsigned char*)PrivateOf(e);
        if (!p || !Readable(p, 0x2e90) || !Alive(e) || !p[0x2166] || !p[0x216b])
        {
            given.erase(e);
            return;
        }
        float& most = F<float>(v, WB_EV_MAX_HEALTH);
        auto it = given.find(e);
        if ((it != given.end() && it->second == most) || most <= 1.0f)
            return;
        most += UNION_LIFE_HEALTH;
        F<float>(v, EV_HEALTH) += UNION_LIFE_HEALTH;
        F<float>(v, EV_ARMORVALUE) += UNION_LIFE_ARMOR;
        *(float*)(p + 0x2e8c) += UNION_LIFE_HEALTH; // the class's health, which it goes back to right after the spawn
        given[e] = most;
        static int told = 0;
        if (told++ < 6)
            Log("Zombie Union: '%s' has Persistent Survival: %.0f of health, %.0f of armour", String(F<int>(v, EV_NETNAME)), F<float>(v, EV_HEALTH),
                F<float>(v, EV_ARMORVALUE));
    });
}

static bool UnionMode(int mode);
static void UnionWatch()
{
    if (UnionMode(GameMode()))
        UnionLifepower();
    UnionBuyAnywhere();
    UnionRefillWatch();
    if (GameMode() != 11)
        return;
    __try
    {
        UnionEndlessClock();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
    unsigned char* cso = *(unsigned char**)(MP_CSO_RULES + g_mpDelta);
    if (!cso || !Readable(cso, CSO_WIN_LIMIT + 4))
        return;
    int& limit = *(int*)(cso + CSO_WIN_LIMIT);
    static int lastSeen = -12345;
    if (limit != lastSeen && limit > 0)
        Log("Zombie Union: the match is played to %d points", limit);
    lastSeen = limit;
    if (limit > 0)
        return;
    Log("Zombie Union: the room has no score to win (a drawn match at once); played to %d points", UNION_SCORE_LIMIT);
    limit = lastSeen = UNION_SCORE_LIMIT;
}

// Bots with the items and skills (test 3, 2026-12-11: "the bots don't pick up the items to use them afterwards; the
// zombies' and characters' skills don't work, and the bots should use them to get the upper hand"). An item comes out
// of a supply box (the client's helper HUD marks them as SupplyBox_zbt; 1 point when one is taken) and is used with
// the skill keys, "useitem hm_skill<n>" / "zb_skill<n>" (the client sends nothing else; 0x1144f710 runs a zombie's
// through the class table, 0x11450190). So:
// - with no enemy in sight within UNION_FIGHT_SEEN a bot walks to the nearest supply box (any entity drawn with a
//   supplybox model; two bots a box at most; one it can't reach in time is left for a minute);
// - with an enemy in sight it presses the skill keys: a zombie's class skills are modes/zombie_skills.inl's (now on in
//   Union), the other slots and a human's every few seconds (the game refuses what isn't there or still cooling down).
// - what came out of a box and isn't used by itself waits in the player's hand (+0x2f26, -1 none) for the use key (0x114be9b0 looks
//   for a new press of it, 0x114e4570 uses it): bots never pressed it (#414). They do with an enemy in sight, or after some seconds.
// What the boxes are (class and model) and the keys people press are logged once per map, to check the guesses.
static const float UNION_FIGHT_SEEN = 900.0f, UNION_BOX_RANGE = 1600.0f, UNION_BOX_SPEED = 180.0f;
struct UnionBot
{
    void* box = nullptr;
    float pickAt = 0, until = 0, lastAlive = 0, keyAt = 0, threatAt = 0;
    bool threat = false;
    float slotAt[4] = { 0, 0, 0, 0 };
    float itemAt = 0, useAt = 0, letGoAt = 0; // the item in hand since then; the use key goes down, and up again
    float boxMoveAt = -1; // the frame the way to a box moved it
    float nearAt = 0;     // the next look for a zombie close by
    void* nearZombie = nullptr;
    std::map<void*, float> skip;
};
static std::map<void*, UnionBot> g_unionBots;
static int g_unionLevel = -1;

static bool UnionMode(int mode) { return mode == 11 || mode == 13; }

static bool UnionBox(void* e)
{
    if (!e)
        return false;
    unsigned char* v = Vars(e);
    if ((F<int>(v, EV_FLAGS) & FL_CLIENT) || (F<int>(v, EV_EFFECTS) & EF_NODRAW))
        return false;
    const char* m = String(F<int>(v, 0xc8)); // pev->model
    if (!m || !*m)
        return false;
    std::string s = m;
    for (auto& ch : s)
        ch = (char)tolower((unsigned char)ch);
    return s.find("supplybox") != std::string::npos;
}

// an enemy in sight close by (the fight is the game's AI and the PvP code's)
static void* UnionThreat(void* bot, V3 me, V3 eye, float range)
{
    int team = TeamOf(bot);
    void* seen = nullptr;
    ForEntitiesNear(me, range, [&](void* e) {
        if (seen || e == bot || !(F<int>(Vars(e), EV_FLAGS) & FL_CLIENT) || !Alive(e) || TeamOf(e) == team)
            return;
        if (CanSee(bot, eye, e))
            seen = e;
    });
    return seen;
}

// once a map, 40 s in: what the supply boxes are, to check UnionBox's guess
static void UnionCensus()
{
    static int level = -1;
    static float at = 0;
    float now = Now();
    if (!UnionMode(GameMode()))
        return;
    if (level != g_nav.level)
    {
        level = g_nav.level;
        at = now + 40.0f;
        return;
    }
    if (at == 0 || now < at)
        return;
    at = 0;
    std::map<std::string, int> seen;
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        unsigned char* v = Vars(e);
        if (F<int>(v, EV_FLAGS) & FL_CLIENT)
            return;
        const char* c = ClassName(e);
        const char* m = String(F<int>(v, 0xc8));
        if (!c || !*c || !strncmp(c, "func_", 5) || !strncmp(c, "info_", 5) || !strncmp(c, "trigger_", 8) ||
            !strncmp(c, "weapon_", 7) || !strncmp(c, "light", 5) || !strncmp(c, "env_", 4) || !strncmp(c, "ambient_", 8))
            return;
        seen[std::string(c) + " (" + (m ? m : "") + ((F<int>(v, EV_EFFECTS) & EF_NODRAW) ? ", hidden)" : ")")]++;
    });
    std::string list;
    for (auto& kv : seen)
        list += (list.empty() ? "" : ", ") + kv.first + " x" + std::to_string(kv.second);
    Log("Zombie Union: things on the map 40 s in: %s", list.empty() ? "none" : list.c_str());
}

// the skill keys in a fight: a human's 4, a zombie's last 2 (its first 2 are ZombieBotSkills')
static void UnionBotItem(void* bot, unsigned char* p, UnionBot& u, unsigned short& buttons)
{
    static const int UN_ITEM = 0x2f26;
    static const unsigned short UN_USE = 32;
    float now = Now();
    int item = (signed char)p[UN_ITEM];
    if (item < 0)
    {
        u.itemAt = 0;
        return;
    }
    if (u.itemAt <= 0 || now < u.itemAt)
        u.itemAt = now, u.useAt = now + 0.6f + Rnd(), u.letGoAt = 0;
    if (u.letGoAt > 0 && now < u.letGoAt)
    {
        buttons |= UN_USE;
        return;
    }
    buttons &= ~UN_USE; // (it has to be a new press)
    if (now < u.useAt)
        return;
    u.useAt = now + 0.5f;
    if (now - u.itemAt < 12.0f && !UnionThreat(bot, Origin(bot), Eye(bot), 1000.0f))
        return;
    u.letGoAt = now + 0.2f;
    buttons |= UN_USE;
    static int reports = 0;
    if (reports++ < 30)
        Log("Zombie Union: bot '%s' uses item %d, %.1f s after it took it", String(F<int>(Vars(bot), EV_NETNAME)), item, now - u.itemAt);
}

static void UnionBotKeys(void* bot, unsigned short& buttons)
{
    if (!UnionMode(GameMode()) || !Alive(bot))
        return;
    unsigned char* p = (unsigned char*)PrivateOf(bot);
    if (!p || !Readable(p, 0x2200))
        return;
    UnionBot& u = g_unionBots[bot];
    float now = Now();
    UnionBotItem(bot, p, u, buttons);
    if (now < u.keyAt && now > u.keyAt - 30.0f)
        return;
    u.keyAt = now + 0.7f;
    V3 me = Origin(bot), eye = Eye(bot);
    void* enemy = UnionThreat(bot, me, eye, 1300.0f);
    if (!enemy)
        return;
    bool zombie = p[0x2166] != 0;
    float d = Len(Origin(enemy) - me);
    for (int slot = zombie ? 2 : 0; slot < 4; slot++)
    {
        if (now < u.slotAt[slot] && now > u.slotAt[slot] - 60.0f)
            continue;
        if (!zombie && slot == 0 && d < 300.0f)
            continue; // the sprint: for closing in or getting away, not at arm's length
        u.slotAt[slot] = now + 6.0f + Rnd() * 4.0f;
        char key[16];
        sprintf(key, "%s_skill%d", zombie ? "zb" : "hm", slot);
        FakeCommand(bot, "useitem", key);
        static int reports = 0;
        if (reports++ < 20)
            Log("Zombie Union: bot '%s' presses %s (an enemy %.0f away)", String(F<int>(Vars(bot), EV_NETNAME)), key, d);
        return; // one key a press
    }
}

// a supply box to fetch while nothing is in sight; false = not driving (the game's AI and the PvP code go on)
static bool DriveUnionBox(void* bot, BotState& st, float& yaw, float& pitch, float& fwd, float& side, unsigned short& buttons)
{
    if (st.ordered && st.order != ORDER_INDEPENDENT)
        return false;
    if (!g_nav.ok || !Alive(bot))
        return false;
    if (g_unionLevel != g_nav.level)
    {
        g_unionLevel = g_nav.level;
        g_unionBots.clear();
    }
    unsigned char* v = Vars(bot);
    if (F<float>(v, EV_MAXSPEED) <= 1.0f || (F<int>(v, EV_FLAGS) & FL_FROZEN))
        return false;
    UnionBot& u = g_unionBots[bot];
    float now = Now();
    V3 me = Origin(bot), eye = Eye(bot);
    if (now - u.lastAlive > 1.0f)
        u.box = nullptr; // a new life
    u.lastAlive = now;
    if (now >= u.threatAt || now < u.threatAt - 5.0f)
    {
        u.threatAt = now + 0.3f; // (every frame for every bot was 640 ms a second: the stutters of test 4)
        u.threat = UnionThreat(bot, me, eye, UNION_FIGHT_SEEN) != nullptr;
    }
    if (u.threat)
    {
        u.box = nullptr;
        return false;
    }
    if (u.box && !UnionBox(u.box))
    {
        if (Len(Origin(u.box) - me) < 120.0f)
        {
            static int reports = 0;
            if (reports++ < 20)
                Log("Zombie Union: bot '%s' took a supply box", String(F<int>(v, EV_NETNAME)));
        }
        u.box = nullptr;
    }
    if (u.box && now >= u.until)
    {
        u.skip[u.box] = now + 60.0f; // not reached in time
        u.box = nullptr;
    }
    if (!u.box && now >= u.pickAt)
    {
        u.pickAt = now + 0.5f;
        std::map<void*, int> claims;
        for (auto& kv : g_unionBots)
            if (kv.first != bot && kv.second.box)
                claims[kv.second.box]++;
        float best = UNION_BOX_RANGE;
        ForEntitiesNear(me, UNION_BOX_RANGE, [&](void* e) {
            if (!UnionBox(e) || claims[e] >= 2)
                return;
            auto s = u.skip.find(e);
            if (s != u.skip.end() && now < s->second)
                return;
            float d = Len(Origin(e) - me);
            if (d < best)
            {
                best = d;
                u.box = e;
            }
        });
        if (u.box)
            u.until = now + best / UNION_BOX_SPEED + 4.0f;
    }
    if (!u.box)
        return false;
    GdmBot& z = g_gdmBots[bot]; // GdmWalk's stuck and jump state
    V3 goal = Origin(u.box), wp;
    if (!NextWaypoint(bot, st, me, goal, 32.0f, wp))
        wp = goal;
    float wayYaw = YawOf(wp - me), maxDrop = ZCON_FREE_DROP;
    if (me.z - 36.0f - wp.z + 32.0f > maxDrop)
        maxDrop = min(me.z - 36.0f - wp.z + 32.0f, HURT_DROP_MAX);
    bool setView = false;
    float view = yaw;
    bool walked = GdmWalk(bot, st, z, me, now, wayYaw, wayYaw, maxDrop, view, setView, fwd, side, buttons);
    if (setView)
    {
        yaw = view;
        pitch = 0;
    }
    if (z.stuckNow && z.stuck >= 3)
    {
        u.skip[u.box] = now + 60.0f;
        u.box = nullptr;
    }
    if (walked)
        u.boxMoveAt = now;
    return walked;
}

// Going for the other team (2026-12-19). With no box to fetch the game's AI moved the bots as in a bomb or hostage round:
// the same few routes, all in a file (a log of cs_italy and DM_union: the same three places full of "stuck" lines), and
// nobody looked for the enemy. Now, with Gun Deathmatch's helpers (its targets shared out in the team, its routes through a
// place of their own; the game's AI still aims and shoots):
// - a zombie goes for the nearest enemy, human or zombie, straight when it is close or in sight, and claws it at arm's length;
// - a human looks for the enemy, shoots a human moving round them, and backs off from an enemy zombie that comes close.
// Both modes alike; the bots with an order keep to it.
static const float UNION_STRAIGHT = 1200.0f, UNION_CLAWS = 85.0f, UNION_BACK_OFF = 380.0f;

static void* UnionNearZombie(void* bot, V3 me, V3 eye, int team)
{
    void* found = nullptr;
    float best = UNION_BACK_OFF;
    ForEntitiesNear(me, UNION_BACK_OFF, [&](void* e) {
        if (e == bot || !(F<int>(Vars(e), EV_FLAGS) & FL_CLIENT) || !Alive(e) || TeamOf(e) == team)
            return;
        unsigned char* q = (unsigned char*)PrivateOf(e);
        if (!q || !Readable(q, 0x2170) || !q[0x2166])
            return;
        float d = Len(Origin(e) - me);
        if (d < best && CanSee(bot, eye, e))
        {
            best = d;
            found = e;
        }
    });
    return found;
}

static bool UnionMove(void* bot, BotState& st, float& viewYaw, bool& setView, float& fwd, float& side, unsigned short& buttons)
{
    setView = false;
    if ((st.ordered && st.order != ORDER_INDEPENDENT) || !g_nav.ok || !Alive(bot))
        return false;
    unsigned char* p = (unsigned char*)PrivateOf(bot);
    if (!p || !Readable(p, 0x2200))
        return false;
    UnionBot& u = g_unionBots[bot];
    GdmBot& z = g_gdmBots[bot];
    float now = Now();
    if (u.boxMoveAt == now)
        return false; // on its way to a box
    V3 me = Origin(bot), eye = Eye(bot);
    bool zombie = p[0x2166] != 0;
    z.team = TeamOf(bot);
    if (now - z.aliveAt > 1.0f || now < z.aliveAt)
    {
        // a new life (or a new map, whose clock starts again): nothing kept from before
        z = GdmBot();
        z.team = TeamOf(bot);
        z.viaAt = now + (rand() % 3 ? 0.0f : 6.0f);
        u.nearZombie = nullptr;
        u.nearAt = 0;
    }
    z.aliveAt = now;
    if (F<float>(Vars(bot), EV_MAXSPEED) <= 1.0f || (F<int>(Vars(bot), EV_FLAGS) & FL_FROZEN))
    {
        st.lastPos = me;
        st.lastProgress = now;
        return false;
    }
    if (now >= z.retargetAt || !z.target)
    {
        z.retargetAt = now + GDM_RETARGET * (0.8f + Rnd() * 0.4f); // (not every bot in the same frame)
        GdmPickTarget(bot, z, me, eye, z.team);
    }
    if (!z.target)
        return false; // nobody left: the game's AI
    if (!(F<int>(Vars(z.target), EV_FLAGS) & FL_CLIENT) || !Alive(z.target) || TeamOf(z.target) == z.team)
    {
        z.target = nullptr;
        return false;
    }
    V3 at = Origin(z.target);
    float d = Len(at - me);
    bool seen = CanSee(bot, eye, z.target);
    if (seen)
        z.lastSeen = now;
    if (!zombie && now >= u.nearAt)
    {
        u.nearAt = now + 0.2f;
        u.nearZombie = UnionNearZombie(bot, me, eye, z.team);
    }
    bool back = !zombie && u.nearZombie && (F<int>(Vars(u.nearZombie), EV_FLAGS) & FL_CLIENT) && Alive(u.nearZombie);
    float wantYaw, wayYaw, maxDrop = ZCON_FREE_DROP;
    if (now >= z.strafeAt)
    {
        z.strafeAt = now + GDM_STRAFE * (0.6f + Rnd() * 0.8f);
        z.strafe = rand() % 2 ? 1 : -1;
    }
    if (back)
    {
        // away from it, a little to one side: a wall behind is slid along
        z.lastSeen = now; // it keeps looking at the fight
        wayYaw = YawOf(me - Origin(u.nearZombie));
        wantYaw = wayYaw + z.strafe * 30.0f;
        buttons &= ~IN_DUCK;
    }
    else if (zombie && seen && d < UNION_CLAWS)
    {
        wayYaw = wantYaw = YawOf(at - me);
        viewYaw = wayYaw;
        setView = true;
        buttons |= IN_ATTACK;
    }
    else if (!zombie && seen && d < GDM_CLOSE && fabsf(at.z - me.z) < 60.0f)
    {
        wayYaw = YawOf(at - me); // a human close by: round them
        wantYaw = wayYaw + z.strafe * (d < GDM_TOO_CLOSE ? 120.0f : 70.0f);
    }
    else
    {
        V3 goal = at;
        if (seen || d < UNION_STRAIGHT)
            z.hasVia = false;
        else
        {
            if (!z.hasVia && now >= z.viaAt)
                GdmPickVia(bot, z, me, at);
            if (z.hasVia && (Len2D(z.via - me) < GDM_VIA_REACHED || now >= z.viaUntil))
            {
                z.hasVia = false;
                z.viaAt = now + 3.0f + Rnd() * 7.0f;
            }
            if (z.hasVia)
                goal = z.via;
        }
        V3 wp;
        if (!NextWaypoint(bot, st, me, goal, 32.0f, wp))
            wp = goal;
        wayYaw = wantYaw = YawOf(wp - me);
        if (me.z - 36.0f - wp.z + 32.0f > maxDrop)
            maxDrop = min(me.z - 36.0f - wp.z + 32.0f, HURT_DROP_MAX);
    }
    float keepView = viewYaw;
    bool claws = setView;
    bool walked = GdmWalk(bot, st, z, me, now, wantYaw, wayYaw, maxDrop, viewYaw, setView, fwd, side, buttons);
    if (claws)
    {
        viewYaw = keepView;
        setView = true;
    }
    static int reports = 0;
    static float nextReport = 0;
    if (reports < 40 && (now >= nextReport || now < nextReport - 30.0f))
    {
        nextReport = now + 5.0f;
        reports++;
        Log("Zombie Union: %s bot '%s' %s '%s' (%s), %.0f away%s", zombie ? "zombie" : "human", String(F<int>(Vars(bot), EV_NETNAME)),
            back ? "backs off from a zombie; hunting" : "goes for", String(F<int>(Vars(z.target), EV_NETNAME)),
            seen ? "in sight" : "not in sight", d, z.hasVia ? ", by a way of its own" : "");
    }
    if (z.stuckNow && z.stuck >= 4)
    {
        z.target = nullptr; // stuck after a few tries: another one
        z.hasVia = false;
    }
    return walked;
}
