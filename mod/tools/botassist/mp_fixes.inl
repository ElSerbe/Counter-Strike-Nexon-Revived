// Belial (Divine Titan EX) shares Sandalphon's server implementation, but
// its three entity exports are absent. Construct the surviving entity class,
// then give ONLY that instance the EX identity before Spawn/Precache runs.
// GetWeaponID drives native EX effects, sounds, property lookup and kill credit.
typedef void*(__cdecl* DtexCreateFn)(int name,int flags);
typedef void(__fastcall* DtexEntityFn)(void* self,void* edx);
typedef int(__cdecl* DtexPrecacheFn)(const char* name);
static DtexCreateFn g_dtexCreate=nullptr;
static void* g_dtexTables[3][98];
static bool g_dtexInstalled=false;
static const DWORD DTEX_TABLES[]={0x11840188,0x11840000,0x1183fe74};
static const int DTEX_TABLE_SIZES[]={97,97,98};
static const DWORD DTEX_SPAWN[]={0x10c73410,0x10c73590,0x10c73700};
static const char* DTEX_NAMES[]={"divinetitanex_drone","divinetitanex_grenade","divinetitanex_missile"};
static const DWORD DTEX_BASE_NAMES[]={0x11840824,0x11840838,0x118407c4};
static const char* DTEX_MODELS[]={"models/w_divinetitanex.mdl","models/w_divinetitanex.mdl","models/divinetitanex_missile.mdl"};

static int DtexKind(const char* name)
{
    if(name)for(int i=0;i<3;++i)if(!strcmp(name,DTEX_NAMES[i]))return i;
    return -1;
}
static int DtexInstanceKind(void* self)
{
    if(self)for(int i=0;i<3;++i)if(*(void***)self==g_dtexTables[i])return i;
    return -1;
}
static void __fastcall DtexSpawn(void* self,void* edx)
{
    int kind=DtexInstanceKind(self);if(kind<0)return;
    ((DtexEntityFn)(DTEX_SPAWN[kind]+g_mpDelta))(self,edx);
    unsigned char* pev=*(unsigned char**)((unsigned char*)self+8);
    typedef void(__cdecl* SetModelFn)(void*,const char*);
    (*(SetModelFn*)(0x121d3a64+g_mpDelta))(*(void**)(pev+EV_CONTAINING_ENTITY),DTEX_MODELS[kind]);
}
// Called from the map's HE grenade precache hook, before the server becomes
// active. Native EX precache initializes both variants' sprite indices too.
// Calling a new model's precache for the first time on equip is a Host_Error.
static void DtexMapPrecache(DtexPrecacheFn model,DtexPrecacheFn)
{
    if(!g_dtexInstalled)return;
    ((void(__cdecl*)())(0x10c75930+g_mpDelta))();
    model("models/ef_divinetitanex_amode.mdl");
}
static void* __cdecl DtexCreate(int name,int flags)
{
    int kind=DtexKind(String(name));
    if(kind<0)return g_dtexCreate(name,flags);
    const char* base=*(const char**)((DWORD)*g_pGlobals+GV_STRINGBASE);
    int replacement=(int)((const char*)(DTEX_BASE_NAMES[kind]+g_mpDelta)-base);
    void* edict=g_dtexCreate(replacement,flags);
    // Native Create (0x113e6940) reads pvPrivateData at +0x80. Use that
    // validated layout here: map precache precedes botassist's first-player
    // discovery of the generic edict offsets.
    void* self=edict?*(void**)((unsigned char*)edict+0x80):nullptr;
    if(self && *(DWORD*)self==DTEX_TABLES[kind]+g_mpDelta){
        *(void***)self=g_dtexTables[kind];
        // Retain the requested identity for client effects and save/restore.
        unsigned char* pev=*(unsigned char**)((unsigned char*)self+8);
        F<int>(pev,0 /* classname */)=name;
    }
    return edict;
}

static void FixDivineTitanEx(DWORD delta)
{
    if(g_dtexInstalled)return;
    // Check all entities before installing the shared creation hook.
    for(int i=0;i<3;++i){
        DWORD* vt=(DWORD*)(DTEX_TABLES[i]+delta);
        if(!Readable(vt,DTEX_TABLE_SIZES[i]*4) || vt[3]!=DTEX_SPAWN[i]+delta || vt[78]!=0x10c69a50+delta){
            Log("Belial: unexpected entity table; asset repair skipped");return;
        }
    }
    for(int i=0;i<3;++i){
        memcpy(g_dtexTables[i],(void*)(DTEX_TABLES[i]+delta),DTEX_TABLE_SIZES[i]*4);
        g_dtexTables[i][3]=(void*)DtexSpawn;
        g_dtexTables[i][78]=(void*)(0x10c75990+delta); // original EX GetWeaponID: 574
    }
    DtexCreateFn* slot=(DtexCreateFn*)(0x121d3abc+delta);
    if(!Readable(slot,4) || !*slot)return;
    g_dtexCreate=*slot;
    InterlockedExchangePointer((PVOID volatile*)slot,(void*)DtexCreate);
    g_dtexInstalled=true;
    Log("Belial revision 2: EX entity identity/models; all EX effects registered during map precache");
}

// Space Arbalest retains the complete shared launch/Think/Touch logic and its
// own property object, but lacks the halogunex_projectile entity export.
// Give a base projectile instance the EX identity before native Spawn runs.
static DtexCreateFn g_hexCreate=nullptr;
static void* g_hexTable[98]; // RTTI locator followed by 97 native virtuals
static int g_hexSprite=0;
static const char* HEX_MODEL="models/ef_halogunex_projectile.mdl";
static const char* HEX_SPRITE="sprites/ef_halogunex_projectile.spr";
static void HexMapPrecache(DtexPrecacheFn model,DtexPrecacheFn)
{
    if(!g_hexCreate)return;
    model(HEX_MODEL);g_hexSprite=model(HEX_SPRITE);
}
static void __fastcall HexPrecache(void* self,void*)
{
    // Only map precache registers assets. Equip/Spawn uses the cached index.
    F<int>((unsigned char*)self,0x140)=g_hexSprite;
}
static void __fastcall HexSpawn(void* self,void* edx)
{
    ((DtexEntityFn)(0x10cdd1b0+g_mpDelta))(self,edx);
    unsigned char* pev=F<unsigned char*>((unsigned char*)self,8);
    typedef void(__cdecl* SetModelFn)(void*,const char*);
    (*(SetModelFn*)(0x121d3a64+g_mpDelta))(F<void*>(pev,EV_CONTAINING_ENTITY),HEX_MODEL);
}
static void* __cdecl HexCreate(int name,int flags)
{
    const char* requested=String(name);
    if(!requested||strcmp(requested,"halogunex_projectile"))return g_hexCreate(name,flags);
    const char* strings=*(const char**)((DWORD)*g_pGlobals+GV_STRINGBASE);
    int baseName=(int)((const char*)(0x1185039c+g_mpDelta)-strings);
    void* edict=g_hexCreate(baseName,flags);
    unsigned char* self=edict?*(unsigned char**)((unsigned char*)edict+0x80):nullptr;
    if(self&&F<DWORD>(self,0)==0x1184fc88+g_mpDelta){
        *(void***)self=g_hexTable+1;
        F<int>(F<unsigned char*>(self,8),0)=name;
    }
    return edict;
}
static void FixSpaceArbalest(DWORD delta)
{
    if(g_hexCreate)return;void** vt=(void**)(0x1184fc88+delta);
    if(!Readable(vt-1,98*4)||vt[3]!=(void*)(0x10cdd1b0+delta)||vt[4]!=(void*)(0x10cdc3a0+delta)||vt[78]!=(void*)(0x10ccd970+delta)){
        Log("Space Arbalest: unexpected projectile table; repair skipped");return;
    }
    DtexCreateFn* slot=(DtexCreateFn*)(0x121d3abc+delta);if(!Readable(slot,4)||!*slot)return;
    memcpy(g_hexTable,vt-1,sizeof(g_hexTable));
    g_hexTable[1+3]=(void*)HexSpawn;g_hexTable[1+4]=(void*)HexPrecache;
    g_hexTable[1+78]=(void*)(0x10ce0270+delta); // native EX GetWeaponID: 591
    g_hexCreate=*slot;InterlockedExchangePointer((PVOID volatile*)slot,(void*)HexCreate);
    Log("Space Arbalest: EX black-hole entity restored with native damage/stats, EX assets and weapon ID 591");
}

// Scenario monster supply boxes (CZBSItem / "zbsitem", ZBS_DropItem.cso):
// mp.dll 0x113678e0 bails out immediately when pfnIsDedicatedServer() (0x121d3c3c) returns 0, so listen servers
// never drop Scenario supply boxes. For offline play we bypass that check, scale the 10000-based roll divisor by
// cfg.scenarioDropRateMult, guarantee 100% boss drops, restrict "all" boss drops to human players,
// and redirect bot-kill drops to a human player.
static const DWORD MP_ZBS_DROP_DEDICATED_CALL = 0x113678ff;
static const DWORD MP_ZBS_DROP_NORMAL_LOOKUP_CALL = 0x113679ac;
static const DWORD MP_ZBS_DROP_ELITE_LOOKUP_CALL = 0x11367a22;
static const DWORD MP_ZBS_DROP_ROLL_DIV = 0x11367e4c;
static const DWORD MP_ZBS_DROP_KILLER_CHECK = 0x11367ea4;
static const DWORD MP_ZBS_DROP_NEXT_ID = 0x11368293;
static const DWORD MP_ZBS_DROP_MODE17_KILLER_CHECK = 0x11368352;
static const DWORD MP_ZBS_DROP_MODE17_DONE = 0x11368428;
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

struct ZbsDropRow
{
    float ratio;
    unsigned char ownerType;
    unsigned char count;
    unsigned short duration;
    unsigned int itemId;
};

static unsigned short g_lastValidZbsDropDuration = 15;
static unsigned int g_lastValidZbsDropItemId = 0;

static float ScenarioDropMinGuaranteed()
{
    float minGuaranteed = (float)g_scenarioDropDiv / 100.0f + 1.0f;
    return minGuaranteed < 100.0f ? 100.0f : minGuaranteed;
}

static void* __fastcall ScenarioDropLookupRow(void* self, void* /*edx*/, const int* key)
{
    void* raw = g_mpDropRowLookup(self, key);
    if (raw && Readable(raw, sizeof(ZbsDropRow)))
    {
        auto* row = (ZbsDropRow*)raw;
        if (row->itemId != 0)
        {
            g_lastValidZbsDropItemId = row->itemId;
            if (row->duration > 0)
                g_lastValidZbsDropDuration = row->duration;
        }
        if (row->ownerType == 2 || row->ratio >= 100.0f) // (a sure box stays sure with fewer boxes)
        {
            float minGuaranteed = ScenarioDropMinGuaranteed();
            if (row->ratio < minGuaranteed)
                row->ratio = minGuaranteed;
        }
    }
    return raw;
}

// Elite miniboss lookup (0x11367a22, called only when CEliteMonsterMgr::IsEliteMonster is true):
// Supply box drops for purple elite minibosses (issue #144): always with ScenarioSupplyBoxRate 1 or more, below it that
// share of the time (half by default since 2.0.4: too many boxes), routed to all human players
// (ownerType = 2, matching bosses so bot kills still credit humans and ownerType == 1 never wastes drops on bots),
// and backfill count/duration/itemId if ZBS_Elite returned a missing/zero drop row offline.
static void* __fastcall ScenarioDropLookupEliteRow(void* self, void* /*edx*/, const int* key)
{
    void* raw = g_mpDropRowLookup(self, key);
    if (raw && Readable(raw, sizeof(ZbsDropRow)))
    {
        auto* row = (ZbsDropRow*)raw;
        // (the roll: a number up to the divisor under ratio x 100)
        float rate = cfg.scenarioDropRateMult;
        row->ratio = rate >= 1.0f ? (std::max)(row->ratio, ScenarioDropMinGuaranteed()) : (float)g_scenarioDropDiv / 100.0f * rate;
        row->ownerType = 2;
        if (row->count == 0)
            row->count = 1;
        if (row->duration == 0)
            row->duration = g_lastValidZbsDropDuration > 0 ? g_lastValidZbsDropDuration : 15;
        if (row->itemId == 0 && g_lastValidZbsDropItemId != 0)
            row->itemId = g_lastValidZbsDropItemId;

        static bool s_loggedElite = false;
        if (!s_loggedElite)
        {
            s_loggedElite = true;
            Log("Scenario drop boxes: elite miniboss drop row (key=%d, itemId=%u, count=%u, duration=%us, ratio=%.1f)",
                key ? *key : -1, row->itemId, (unsigned)row->count, (unsigned)row->duration, row->ratio);
        }
    }
    return raw;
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

static bool IsBotPlayerEnt(void* ent)
{
    if (!ent || !Readable(ent, 0x10))
        return false;
    unsigned char* pev = *(unsigned char**)((char*)ent + 8);
    if (!pev || !Readable(pev, 0x240))
        return false;
    int flags = F<int>(pev, EV_FLAGS);
    return (flags & FL_FAKECLIENT) != 0;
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
    if (IsHumanPlayerEnt(killer))
    {
        void* pev = *(void**)((char*)killer + 8);
        void* edict = *(void**)((char*)pev + 0x238);
        if (!edict || !g_mpIndexOfEdictPtr || !*g_mpIndexOfEdictPtr)
            return 0;
        int idx = (*g_mpIndexOfEdictPtr)(edict);
        return idx > 0 ? idx : 0;
    }
    if (!IsBotPlayerEnt(killer) || !g_mpUtilPlayerByIndex)
        return 0;
    int humans[32];
    int count = 0;
    for (int i = 1; i <= 32; ++i)
    {
        void* pl = g_mpUtilPlayerByIndex(i);
        if (IsHumanPlayerEnt(pl) && Readable(pl, 0xfb0) && *(const short*)((const char*)pl + 0xfac) > 0)
            humans[count++] = i;
    }
    if (count == 0)
    {
        for (int i = 1; i <= 32; ++i)
        {
            void* pl = g_mpUtilPlayerByIndex(i);
            if (IsHumanPlayerEnt(pl))
                humans[count++] = i;
        }
    }
    if (count == 0)
        return 0;
    static unsigned s_botDropRr = 0;
    return humans[s_botDropRr++ % (unsigned)count];
}

static void FixScenarioDropBoxes(DWORD delta)
{
    if (cfg.scenarioDropRateMult <= 0.0f)
    {
        Log("Scenario drop boxes: disabled (ScenarioSupplyBoxRate=%.2f)", cfg.scenarioDropRateMult);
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

    // 4. Route owner_type == 0 killer drops at 0x11367ea4: keep human killers, redirect bot kills to a human player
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

    // 5. Guarantee 100% boss drops (owner_type == 2) at 0x113679ac and 100% elite miniboss drops at 0x11367a22
    {
        struct LookupPatch
        {
            DWORD va;
            void* target;
        };
        const LookupPatch lookupPatches[] = {
            { MP_ZBS_DROP_NORMAL_LOOKUP_CALL, (void*)&ScenarioDropLookupRow },
            { MP_ZBS_DROP_ELITE_LOOKUP_CALL, (void*)&ScenarioDropLookupEliteRow },
        };
        for (const auto& lp : lookupPatches)
        {
            unsigned char* site = (unsigned char*)(lp.va + delta);
            if (Readable(site, 5) && site[0] == 0xe8 && site + 5 + *(int*)(site + 1) == (unsigned char*)(MP_ZBS_DROP_ROW_LOOKUP + delta))
            {
                DWORD old;
                VirtualProtect(site + 1, 4, PAGE_EXECUTE_READWRITE, &old);
                *(int*)(site + 1) = (int)((unsigned char*)lp.target - (site + 5));
                VirtualProtect(site + 1, 4, old, &old);
                FlushInstructionCache(GetCurrentProcess(), site, 5);
                applied++;
            }
        }
    }

    // 6. Redirect mode 17 (Human Scenario) killer drops at 0x11368352 so bot kills also credit a human player
    {
        unsigned char* site = (unsigned char*)(MP_ZBS_DROP_MODE17_KILLER_CHECK + delta);
        if (Readable(site, 31) && site[0] == 0x85 && site[1] == 0xf6 && site[2] == 0x74 && site[3] == 0x16 &&
            site[4] == 0x8b && site[5] == 0x46 && site[6] == 0x08 && site[26] == 0xb8 && site[27] == 0x01 &&
            site[28] == 0x00 && site[29] == 0x00 && site[30] == 0x00)
        {
            unsigned char patch[31];
            int relCall = (int)((unsigned char*)&ScenarioDropKillerIndex - (site + 6));
            int relDone = (int)((unsigned char*)(MP_ZBS_DROP_MODE17_DONE + delta) - (site + 17));
            patch[0] = 0x56; // push esi
            patch[1] = 0xe8; // call ScenarioDropKillerIndex
            memcpy(patch + 2, &relCall, 4);
            patch[6] = 0x83;
            patch[7] = 0xc4;
            patch[8] = 0x04; // add esp, 4
            patch[9] = 0x85;
            patch[10] = 0xc0; // test eax, eax
            patch[11] = 0x0f;
            patch[12] = 0x8e; // jle MP_ZBS_DROP_MODE17_DONE
            memcpy(patch + 13, &relDone, 4);
            memset(patch + 17, 0x90, 14); // fall through to 0x11368371

            DWORD old;
            VirtualProtect(site, 31, PAGE_EXECUTE_READWRITE, &old);
            memcpy(site, patch, 31);
            VirtualProtect(site, 31, old, &old);
            FlushInstructionCache(GetCurrentProcess(), site, 31);
            applied++;
        }
    }

    Log("Scenario drop boxes: %d of 8 patches applied (rate x%.2f, roll divisor %d/10000, bosses/elites 100%%, bot kills -> human)",
        applied, mult, div);
}

// Low-ammo / out-of-ammo Tutor notice (issue #146):
// CCSTutor (TheTutor at 0x1220f3c8) displays YOU_ARE_OUT_OF_AMMO (msg id 2, green top-right TutorTextWindow:
// "Your weapon is out of ammo / Please switch to a different weapon.") and YOU_NEED_TO_RELOAD (msg id 1) via
// CheckForNeedToReload (0x1153e870), but never sends TutorClose (gmsgTutorClose at 0x121d291c) when the player
// switches weapons, refills ammo, dies/respawns, or starts a new round. Dismiss the stale banner on those transitions.
static const DWORD MP_THE_TUTOR = 0x1220f3c8;
static const DWORD MP_GMSG_TUTOR_CLOSE = 0x121d291c;
static const int TUTOR_MSG_RELOAD = 1;
static const int TUTOR_MSG_OUT_OF_AMMO = 2;
static const int TUTOR_MSG_NONE = 0x8f;

struct TutorAmmoPlayerState
{
    void* lastWeapon = nullptr;
    int lastClip = -1;
    bool lastAlive = false;
    int lastMsg = TUTOR_MSG_NONE;
    bool bannerOpen = false;
};

static bool TutorWeaponAmmoState(unsigned char* pl, unsigned char* weapon, bool& hasClipWeapon, int& outClip, bool& outOfAmmo)
{
    hasClipWeapon = false;
    outClip = -1;
    outOfAmmo = false;
    if (!pl || !weapon || !Readable(weapon, 0x168))
        return false;
    int ammoType = *(const int*)(weapon + 0x158);
    int clip = *(const int*)(weapon + 0x160);
    if (ammoType < 0 || ammoType >= 32 || clip < 0)
        return true;
    hasClipWeapon = true;
    outClip = clip;
    int reserve = Readable(pl + PLAYER_AMMO + ammoType * 4, 4) ? *(const int*)(pl + PLAYER_AMMO + ammoType * 4) : 0;
    outOfAmmo = (clip == 0 && reserve == 0);
    return true;
}

static void SendTutorCloseToPlayer(void* edict)
{
    if (!edict || !g_MessageBegin || !g_MessageEnd || !g_mpDelta)
        return;
    int* msgPtr = (int*)(MP_GMSG_TUTOR_CLOSE + g_mpDelta);
    if (!Readable(msgPtr, 4) || *msgPtr <= 0)
        return;
    g_MessageBegin(1 /* MSG_ONE */, *msgPtr, nullptr, edict);
    g_MessageEnd();
}

static void TutorAmmoNoticeFrame()
{
    if (!g_mpDelta)
        return;
    static int s_lastLevel = -1;
    static TutorAmmoPlayerState s_states[33];
    auto playerByIdx = (UtilPlayerByIndexFn)(MP_UTIL_PLAYER_BY_INDEX + g_mpDelta);
    unsigned char* tutor = nullptr;
    void** tutorPtr = (void**)(MP_THE_TUTOR + g_mpDelta);
    if (Readable(tutorPtr, 4) && *tutorPtr && Readable(*tutorPtr, 0x34))
        tutor = (unsigned char*)*tutorPtr;

    int curMsg = tutor ? *(int*)(tutor + 0x20) : TUTOR_MSG_NONE;
    bool ammoMsgActive = (curMsg == TUTOR_MSG_OUT_OF_AMMO || curMsg == TUTOR_MSG_RELOAD);

    int lv = CheckClock();
    if (lv != s_lastLevel)
    {
        if (tutor && ammoMsgActive)
        {
            *(int*)(tutor + 0x20) = TUTOR_MSG_NONE;
            *(float*)(tutor + 0x24) = 0.0f;
            *(float*)(tutor + 0x2c) = 0.0f;
            curMsg = TUTOR_MSG_NONE;
            ammoMsgActive = false;
        }
        for (int i = 1; i <= 32; ++i)
        {
            if (s_states[i].bannerOpen)
            {
                unsigned char* pl = (unsigned char*)playerByIdx(i);
                if (IsHumanPlayerEnt(pl))
                {
                    unsigned char* pev = *(unsigned char**)(pl + 8);
                    SendTutorCloseToPlayer(*(void**)(pev + EV_CONTAINING_ENTITY));
                }
            }
            s_states[i] = TutorAmmoPlayerState{};
        }
        s_lastLevel = lv;
    }

    for (int i = 1; i <= 32; ++i)
    {
        unsigned char* pl = (unsigned char*)playerByIdx(i);
        TutorAmmoPlayerState& st = s_states[i];
        if (!IsHumanPlayerEnt(pl))
        {
            st = TutorAmmoPlayerState{};
            continue;
        }
        unsigned char* pev = *(unsigned char**)(pl + 8);
        void* edict = *(void**)(pev + EV_CONTAINING_ENTITY);
        bool alive = F<float>(pev, EV_HEALTH) > 0.0f && F<int>(pev, EV_DEADFLAG) == 0;
        unsigned char* weapon = alive ? ItemHandle(pl + PLAYER_ACTIVE_ITEM) : nullptr;

        bool hasClipWeapon = false;
        int clip = -1;
        bool outOfAmmo = false;
        if (alive && weapon)
            TutorWeaponAmmoState(pl, weapon, hasClipWeapon, clip, outOfAmmo);

        if (ammoMsgActive)
        {
            st.bannerOpen = true;
            st.lastMsg = curMsg;
        }

        if (st.bannerOpen)
        {
            bool diedOrRespawned = !alive || !st.lastAlive;
            bool switchedWeapon = (weapon != st.lastWeapon);
            int activeMsg = ammoMsgActive ? curMsg : st.lastMsg;
            bool ammoRestored = (activeMsg == TUTOR_MSG_OUT_OF_AMMO && !outOfAmmo) ||
                                (activeMsg == TUTOR_MSG_RELOAD && (!hasClipWeapon || (st.lastClip >= 0 && clip > st.lastClip)));

            if (diedOrRespawned || switchedWeapon || ammoRestored)
            {
                if (tutor && ammoMsgActive)
                {
                    *(int*)(tutor + 0x20) = TUTOR_MSG_NONE;
                    *(float*)(tutor + 0x24) = 0.0f;
                    *(float*)(tutor + 0x2c) = 0.0f;
                    curMsg = TUTOR_MSG_NONE;
                    ammoMsgActive = false;
                }
                SendTutorCloseToPlayer(edict);
                st.bannerOpen = false;
                st.lastMsg = TUTOR_MSG_NONE;
            }
        }

        st.lastWeapon = weapon;
        st.lastClip = clip;
        st.lastAlive = alive;
    }
}

// ---------------------------------------------------------------- timed callbacks of a player who is gone
// The game crashed in Zombie Giant rooms with many AI players (issues #198, #206, 2026-12-10 and 2026-12-12 crash
// logs): mp.dll's timer list (0x10967e90, run every frame) calls each due entry's handler object (0x10967f2e:
// mov ecx, [group+4]; push [entry+0x10]; call [[ecx]]). The giants' skills and death animations (handlers
// 0x1091cbf0, 0x1091d290 "death_loop"/"death_end", 0x1091d850 Revenant fireballs) keep their player at +0x18,
// and the engine frees a player's entity without destroying the objects it owns, so a timer of a giant that left
// called into freed memory (pev 0x107c at 0x113d61a3, a null model at hw.dll+0x75b69e). The call now goes through
// GuardedTimerCall: a giant handler whose player isn't a live entity any more is skipped, and any handler that
// faults is caught (the entry still counts as done, so it isn't called again).
static const DWORD MP_TIMER_CALL_SITE = 0x10967f2e;
static const DWORD MP_ZG_HANDLER_LO = 0x1091a000, MP_ZG_HANDLER_HI = 0x10922000;
static DWORD g_timerDelta;

static bool TimerOwnerAlive(unsigned char* owner)
{
    __try
    {
        if (!Readable(owner, 12))
            return false;
        unsigned char* pev = *(unsigned char**)(owner + 8);
        if (!Readable(pev, 0x23c))
            return false;
        unsigned char* edict = *(unsigned char**)(pev + 0x238);
        if (!Readable(edict, 4) || *(int*)edict != 0) // edict_t.free
            return false;
        return Vars(edict) == pev && PrivateOf(edict) == owner;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

static void __stdcall GuardedTimerCall(unsigned char* group, unsigned char* entry)
{
    static int reports = 0;
    unsigned char* obj = nullptr;
    DWORD fn = 0;
    __try
    {
        obj = *(unsigned char**)(group + 4);
        int id = *(int*)(entry + 0x10);
        fn = **(DWORD**)obj;
        DWORD rel = fn - g_timerDelta;
        if (rel >= MP_ZG_HANDLER_LO && rel < MP_ZG_HANDLER_HI && !TimerOwnerAlive(*(unsigned char**)(obj + 0x18)))
        {
            if (reports++ < 20)
                Log("timers: a Zombie Giant skill timer (handler 0x%08lx) of a player who is gone: skipped (no crash)", rel);
            return;
        }
        typedef void(__fastcall * HandlerFn)(void* self, void* edx, int id);
        ((HandlerFn)fn)(obj, nullptr, id);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        if (reports++ < 20)
            Log("timers: handler 0x%08lx (object 0x%08lx) faulted: skipped (no crash)", fn ? fn - g_timerDelta : 0,
                (DWORD)obj);
    }
}

static void GuardTimerCalls(DWORD delta)
{
    unsigned char* site = (unsigned char*)(MP_TIMER_CALL_SITE + delta);
    static const unsigned char code[] = { 0x8b, 0x4b, 0x04, 0xff, 0x76, 0x10, 0x8b, 0x01, 0xff, 0x10 };
    if (!Readable(site, sizeof(code)) || memcmp(site, code, sizeof(code)))
    {
        Log("timers: unexpected code at the timer call: NOT guarded");
        return;
    }
    g_timerDelta = delta;
    // push esi (entry); push ebx (group); call GuardedTimerCall (stdcall, pops both); 3 nops
    unsigned char patch[10] = { 0x56, 0x53, 0xe8, 0, 0, 0, 0, 0x90, 0x90, 0x90 };
    *(int*)(patch + 3) = (int)((unsigned char*)GuardedTimerCall - (site + 7));
    DWORD old;
    VirtualProtect(site, sizeof(patch), PAGE_EXECUTE_READWRITE, &old);
    memcpy(site, patch, sizeof(patch));
    VirtualProtect(site, sizeof(patch), old, &old);
    FlushInstructionCache(GetCurrentProcess(), site, sizeof(patch));
    Log("timers: timed callbacks are guarded (a gone giant's skill timer no longer crashes)");
}

// ---------------------------------------------------------------- a list of objects with a broken one in it
// A Zombie Scenario match (Pursuit: Total War, Inferno) crashed calling address 0 (issue #173, crash log 2026-12-05):
// 0x110974d0 walks a list (its +4: a circular list, each node's +0xc an object) and calls each object's vfunc 0x78,
// and one object's vtable slot was empty (a freed object still in the list). The function is replaced by the same
// walk that calls only objects whose vtable and slot point into a loaded module; a bad one is skipped and logged.
static const DWORD MP_OBJLIST_CALL78 = 0x110974d0;

static bool CodePointerInModule(const void* p)
{
    HMODULE m = nullptr;
    return p && GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                   (LPCSTR)p, &m) && m;
}

static void __fastcall GuardedListCall78(unsigned char* self)
{
    static int reports = 0;
    typedef void(__fastcall * Fn)(void* obj, void* edx);
    __try
    {
        unsigned char* head = *(unsigned char**)(self + 4);
        int guard = 0;
        for (unsigned char* node = *(unsigned char**)head; node != head && guard < 100000; node = *(unsigned char**)node, guard++)
        {
            void* obj = *(void**)(node + 0xc);
            void** vt = Readable(obj, 4) ? *(void***)obj : nullptr;
            void* fn = vt && Readable(vt, 0x7c) ? vt[0x78 / 4] : nullptr;
            if (!CodePointerInModule(vt) || !CodePointerInModule(fn))
            {
                if (reports++ < 20)
                    Log("list 0x110974d0: object 0x%08lx has no valid vfunc 0x78 (vtable 0x%08lx): skipped (no crash)",
                        (DWORD)obj, (DWORD)vt);
                continue;
            }
            ((Fn)fn)(obj, nullptr);
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        if (reports++ < 20)
            Log("list 0x110974d0: exception 0x%08lX walking it: stopped (no crash)", GetExceptionCode());
    }
}

static void GuardObjectListCall(DWORD delta)
{
    unsigned char* fn = (unsigned char*)(MP_OBJLIST_CALL78 + delta);
    // push ebp; mov ebp, esp; sub esp, 8; push esi; push edi; mov edi, [ecx+4]
    static const unsigned char code[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x08, 0x56, 0x57, 0x8b, 0x79, 0x04 };
    if (!Readable(fn, sizeof(code)) || memcmp(fn, code, sizeof(code)))
    {
        Log("list 0x110974d0: unexpected code: NOT guarded");
        return;
    }
    unsigned char patch[5] = { 0xe9 };
    *(int*)(patch + 1) = (int)((unsigned char*)GuardedListCall78 - (fn + 5)); // jmp: the whole function is ours
    DWORD old;
    VirtualProtect(fn, 5, PAGE_EXECUTE_READWRITE, &old);
    memcpy(fn, patch, 5);
    VirtualProtect(fn, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), fn, 5);
    Log("list 0x110974d0: objects without a valid vfunc 0x78 are skipped (no crash)");
}

// ---- rounds past 31 (#260)
// The zombie modes' round manager keeps something for each round in 32 bits (+0xcf4), and its reader (0x10872b80, asked
// by every AI player's update) throws "invalid bitset position" for round 32 and later, which nobody catches: the game
// closed 75 minutes into a Zombie Z match. Past the table the answer is now "no".
static void FixRoundsPast31(DWORD delta)
{
    unsigned char* p = (unsigned char*)(0x10872bac + delta);
    static const unsigned char before[] = { 0x73, 0x1e }; // jae, at 0x10872b8c, to p
    // pop esi; xor al, al; pop ebp; ret 4 (over the call that throws and the padding after it)
    static const unsigned char now[] = { 0x5e, 0x30, 0xc0, 0x5d, 0xc2, 0x04, 0x00 };
    if (!Readable(p - 0x20, 0x30) || memcmp(p - 0x20, before, 2) || p[0] != 0xe8 || p[5] != 0xcc || p[6] != 0xcc)
    {
        Log("rounds past 31: unexpected code in mp.dll, left alone");
        return;
    }
    DWORD old;
    if (!VirtualProtect(p, sizeof(now), PAGE_EXECUTE_READWRITE, &old))
        return;
    memcpy(p, now, sizeof(now));
    VirtualProtect(p, sizeof(now), old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, sizeof(now));
    Log("rounds past 31: the game's AI no longer closes the game there");
}
