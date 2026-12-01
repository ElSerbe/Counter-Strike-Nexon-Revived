// ---------------------------------------------------------------- mp.dll fixes (every mode)
// Divine Titan EX: drawing it (CDivineTitan's function at 0x10c6a970, weapon id 0x23e) creates its drone entity by
// name, "divinetitanex_drone", and keeps it at +0x23c; this mp.dll exports no such entity (only "divinetitan_drone",
// the plain Divine Titan's), so the creation gave nothing and the game crashed writing to it (0x10c6aa1b, a Zombie
// Hero round start with 31 bots, crash dump 2026-11-19). Both places that name it (0x10c6a9d8 mov edx, 0x10c75949
// push) get the plain one's drone instead.
static const DWORD MP_DTEX_SITES[] = { 0x10c6a9d8, 0x10c75949 };
static const DWORD MP_DTEX_DRONE = 0x11840810, MP_DT_DRONE = 0x11840824;

static void FixDivineTitanEx(DWORD delta)
{
    int fixed = 0;
    for (DWORD siteVa : MP_DTEX_SITES)
    {
        unsigned char* site = (unsigned char*)(siteVa + delta);
        if (!Readable(site, 5) || (site[0] != 0xba && site[0] != 0x68))
            continue;
        DWORD* imm = (DWORD*)(site + 1);
        if (*imm == MP_DT_DRONE + delta)
        {
            fixed++;
            continue;
        }
        if (*imm != MP_DTEX_DRONE + delta)
            continue;
        DWORD old;
        VirtualProtect(imm, 4, PAGE_EXECUTE_READWRITE, &old);
        *imm = MP_DT_DRONE + delta;
        VirtualProtect(imm, 4, old, &old);
        FlushInstructionCache(GetCurrentProcess(), site, 5);
        fixed++;
    }
    Log("Divine Titan EX: %d of 2 places use divinetitan_drone (divinetitanex_drone doesn't exist: drawing it crashed)",
        fixed);
}

// Scenario monster supply boxes (CZBSItem / "zbsitem", ZBS_DropItem.cso):
// mp.dll 0x113678e0 bails out immediately when pfnIsDedicatedServer() (0x121d3c3c) returns 0, so listen servers
// never drop Scenario supply boxes. For offline play we bypass that check, scale the 10000-based roll divisor by
// cfg.scenarioDropRateMult, and restrict both killer-owned drops and "all" boss drops to human players.
static const DWORD MP_ZBS_DROP_DEDICATED_CALL = 0x113678ff;
static const DWORD MP_ZBS_DROP_LOOKUP_CALLS[] = { 0x113679ac, 0x11367a22 };
static const DWORD MP_ZBS_DROP_ROLL_DIV = 0x11367e4c;
static const DWORD MP_ZBS_DROP_KILLER_CHECK = 0x11367ea4;
static const DWORD MP_ZBS_DROP_NEXT_ID = 0x11368293;
static const DWORD MP_ZBS_DROP_PLAYER_CALLS[] = { 0x11367fc2, 0x11368378 };
static const DWORD MP_ZBS_DROP_ROW_LOOKUP = 0x11358b70;
static const DWORD MP_UTIL_PLAYER_BY_INDEX = 0x11517dd0;
static const DWORD MP_PFN_INDEX_OF_EDICT = 0x121d3b88;
static const DWORD MP_PFN_IS_DEDICATED = 0x121d3c3c;

typedef void*(__cdecl * UtilPlayerByIndexFn)(int);
typedef int(__cdecl * IndexOfEdictFn)(void*);
typedef void*(__thiscall * DropRowLookupFn)(void*, const int*);
static UtilPlayerByIndexFn g_mpUtilPlayerByIndex = nullptr;
static IndexOfEdictFn* g_mpIndexOfEdictPtr = nullptr;
static DropRowLookupFn g_mpDropRowLookup = nullptr;
static int g_scenarioDropDiv = 10000;

static void* __fastcall ScenarioDropLookupRow(void* self, void* /*edx*/, const int* key)
{
    void* row = g_mpDropRowLookup(self, key);
    if (row && Readable(row, 8) && *(const unsigned char*)((const char*)row + 4) == 2)
    {
        float minGuaranteed = (float)g_scenarioDropDiv / 100.0f + 1.0f;
        if (minGuaranteed < 100.0f)
            minGuaranteed = 100.0f;
        float* ratio = (float*)row;
        if (*ratio < minGuaranteed)
            *ratio = minGuaranteed;
    }
    return row;
}

static bool IsHumanPlayerEnt(void* ent)
{
    if (!ent || !Readable(ent, 0x10))
        return false;
    unsigned char* pev = *(unsigned char**)((char*)ent + 8);
    if (!pev || !Readable(pev, 0x240))
        return false;
    int flags = F<int>(pev, EV_FLAGS);
    return (flags & FL_CLIENT) && !(flags & FL_FAKECLIENT);
}

static void* __cdecl ScenarioDropHumanByIndex(int index)
{
    if (!g_mpUtilPlayerByIndex)
        return nullptr;
    void* pl = g_mpUtilPlayerByIndex(index);
    return IsHumanPlayerEnt(pl) ? pl : nullptr;
}

static int __cdecl ScenarioDropKillerIndex(void* killer)
{
    if (!IsHumanPlayerEnt(killer))
        return 0;
    void* pev = *(void**)((char*)killer + 8);
    void* edict = *(void**)((char*)pev + 0x238);
    if (!edict || !g_mpIndexOfEdictPtr || !*g_mpIndexOfEdictPtr)
        return 0;
    return (*g_mpIndexOfEdictPtr)(edict);
}

static void FixScenarioDropBoxes(DWORD delta)
{
    if (cfg.scenarioDropRateMult <= 0.0f)
    {
        Log("Scenario drop boxes: disabled (ScenarioDropRateMult=%.2f)", cfg.scenarioDropRateMult);
        return;
    }

    g_mpUtilPlayerByIndex = (UtilPlayerByIndexFn)(MP_UTIL_PLAYER_BY_INDEX + delta);
    g_mpIndexOfEdictPtr = (IndexOfEdictFn*)(MP_PFN_INDEX_OF_EDICT + delta);
    g_mpDropRowLookup = (DropRowLookupFn)(MP_ZBS_DROP_ROW_LOOKUP + delta);

    int applied = 0;

    // 1. Bypass pfnIsDedicatedServer() check at 0x113678ff
    {
        unsigned char* site = (unsigned char*)(MP_ZBS_DROP_DEDICATED_CALL + delta);
        if (Readable(site, 6) && site[0] == 0xff && site[1] == 0x15 && *(DWORD*)(site + 2) == MP_PFN_IS_DEDICATED + delta)
        {
            static const unsigned char kMovEax1Nop[6] = { 0xb8, 0x01, 0x00, 0x00, 0x00, 0x90 };
            DWORD old;
            VirtualProtect(site, 6, PAGE_EXECUTE_READWRITE, &old);
            memcpy(site, kMovEax1Nop, 6);
            VirtualProtect(site, 6, old, &old);
            FlushInstructionCache(GetCurrentProcess(), site, 6);
            applied++;
        }
    }

    // 2. Scale drop roll divisor (mov ecx, 10000 at 0x11367e4c)
    float mult = cfg.scenarioDropRateMult;
    if (mult < 0.31f)
        mult = 0.31f;
    if (mult > 10000.0f)
        mult = 10000.0f;
    int div = (int)(10000.0f / mult + 0.5f);
    if (div < 1)
        div = 1;
    if (div > 32767)
        div = 32767;
    g_scenarioDropDiv = div;
    {
        unsigned char* site = (unsigned char*)(MP_ZBS_DROP_ROLL_DIV + delta);
        if (Readable(site, 5) && site[0] == 0xb9 && *(DWORD*)(site + 1) == 10000)
        {
            DWORD old;
            VirtualProtect(site + 1, 4, PAGE_EXECUTE_READWRITE, &old);
            *(DWORD*)(site + 1) = (DWORD)div;
            VirtualProtect(site + 1, 4, old, &old);
            FlushInstructionCache(GetCurrentProcess(), site, 5);
            applied++;
        }
    }

    // 3. Filter UTIL_PlayerByIndex calls in "all" boss drops and mode 17 direct awards to human players only
    for (DWORD va : MP_ZBS_DROP_PLAYER_CALLS)
    {
        unsigned char* site = (unsigned char*)(va + delta);
        if (Readable(site, 5) && site[0] == 0xe8 && site + 5 + *(int*)(site + 1) == (unsigned char*)(MP_UTIL_PLAYER_BY_INDEX + delta))
        {
            DWORD old;
            VirtualProtect(site + 1, 4, PAGE_EXECUTE_READWRITE, &old);
            *(int*)(site + 1) = (int)((unsigned char*)&ScenarioDropHumanByIndex - (site + 5));
            VirtualProtect(site + 1, 4, old, &old);
            FlushInstructionCache(GetCurrentProcess(), site, 5);
            applied++;
        }
    }

    // 4. Filter owner_type == 0 killer drops at 0x11367ea4 to human killers only (0-based index in esi / [ebp-0x30])
    {
        unsigned char* site = (unsigned char*)(MP_ZBS_DROP_KILLER_CHECK + delta);
        if (Readable(site, 39) && site[0] == 0x85 && site[1] == 0xf6 && site[2] == 0x74 && site[3] == 0x23 &&
            site[4] == 0x8b && site[5] == 0x46 && site[6] == 0x08 && site[37] == 0xeb && site[38] == 0x43)
        {
            unsigned char patch[39];
            int relCall = (int)((unsigned char*)&ScenarioDropKillerIndex - (site + 6));
            int relNextId = (int)((unsigned char*)(MP_ZBS_DROP_NEXT_ID + delta) - (site + 17));
            patch[0] = 0x56; // push esi
            patch[1] = 0xe8; // call ScenarioDropKillerIndex
            memcpy(patch + 2, &relCall, 4);
            patch[6] = 0x83;
            patch[7] = 0xc4;
            patch[8] = 0x04; // add esp, 4
            patch[9] = 0x85;
            patch[10] = 0xc0; // test eax, eax
            patch[11] = 0x0f;
            patch[12] = 0x8e; // jle MP_ZBS_DROP_NEXT_ID
            memcpy(patch + 13, &relNextId, 4);
            patch[17] = 0xc7;
            patch[18] = 0x45;
            patch[19] = 0xe8;
            patch[20] = 0x01;
            patch[21] = 0x00;
            patch[22] = 0x00;
            patch[23] = 0x00; // mov dword ptr [ebp-0x18], 1
            patch[24] = 0x48; // dec eax
            patch[25] = 0x89;
            patch[26] = 0x45;
            patch[27] = 0xd0; // mov dword ptr [ebp-0x30], eax
            patch[28] = 0x8b;
            patch[29] = 0xf0; // mov esi, eax
            patch[30] = 0xeb;
            patch[31] = 0x4a; // jmp 0x11367f0e
            memset(patch + 32, 0x90, 7);

            DWORD old;
            VirtualProtect(site, 39, PAGE_EXECUTE_READWRITE, &old);
            memcpy(site, patch, 39);
            VirtualProtect(site, 39, old, &old);
            FlushInstructionCache(GetCurrentProcess(), site, 39);
            applied++;
        }
    }

    // 5. Guarantee 100% boss drops (owner_type == 2) on every difficulty (including Easy Boss)
    for (DWORD va : MP_ZBS_DROP_LOOKUP_CALLS)
    {
        unsigned char* site = (unsigned char*)(va + delta);
        if (Readable(site, 5) && site[0] == 0xe8 && site + 5 + *(int*)(site + 1) == (unsigned char*)(MP_ZBS_DROP_ROW_LOOKUP + delta))
        {
            DWORD old;
            VirtualProtect(site + 1, 4, PAGE_EXECUTE_READWRITE, &old);
            *(int*)(site + 1) = (int)((unsigned char*)&ScenarioDropLookupRow - (site + 5));
            VirtualProtect(site + 1, 4, old, &old);
            FlushInstructionCache(GetCurrentProcess(), site, 5);
            applied++;
        }
    }

    Log("Scenario drop boxes: %d of 7 patches applied (rate x%.2f, roll divisor %d/10000, bosses 100%%, human-only)",
        applied, mult, div);
}
