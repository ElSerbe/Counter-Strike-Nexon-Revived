// ---------------------------------------------------------------- random weapons
// 1. The buy menu's "Random weapons" (F1). The menu (client.dll CBuySubMenu, 0x02936650) has a button for the mode's recommended
//    weapons (+0x1d4, "RecommendSetEquipBtn"; command RecommendSetEquip_FREE/_BUY, F1 sends it too): Nexon's server sent those
//    recommendations, nobody does now, and the button bought nothing. It buys a random primary, pistol, melee weapon and grenade
//    of the player's own instead: only what the menu itself would sell now (hw.dll's buy manager, vfunc +0xd4: 0) and the money pays.
//    0x0293fe40 lays the menu's buttons out: after it the button is shown, wherever something can be bought.
//    The recommended lists themselves (PopularInfoMgr, weapon_filter_menu.inl), empty for the same reason, get some of the player's
//    weapons each time a menu opens: Deathmatch's sets window has its "Recommend" set again, and "Check Weapon Recommendations" shows them.
// 2. The inventory's "Recommend Weapon Set" (GameUI 0x10474520, the window CRecommandWeaponByModeDlg had no recommendations
//    either) opens the server's page web/sets: six random sets for the kind of mode, one of them to pick.
static const DWORD CL_MENU_LAYOUT = 0x0293fe40, CL_MENU_COMMAND = 0x0293c920, CL_WEAPON_PRICE = 0x0291abf0, CL_MONEY = 0x03b48c44,
                   CL_BUYMGR_GET = 0x03a83bdc, CL_SERVERCMD = 0x03a839ec, CL_OWN_TEAM = 0x039e653c;
static const DWORD GAMEUI_RECOMMEND = 0x10474533, GAMEUI_RECOMMEND_END = 0x10474598;
typedef void(__fastcall* RwLayoutFn)(char* menu, void* edx);
typedef void(__fastcall* RwCommandFn)(char* menu, void* edx, const char* command);
static RwLayoutFn g_rwLayout;
static RwCommandFn g_rwCommand;
static DWORD g_rwDelta, g_rwUiEnd;
static bool g_rwReady;

struct RwOwned
{
    std::vector<int> slot[4]; // primary, secondary, melee, grenade
};

// what this PC's player has (their own server, a guest's too), asked again after 20 s
static RwOwned& RwRead()
{
    static RwOwned own;
    static DWORD at = 0;
    if (at && GetTickCount() - at < 20000)
        return own;
    at = GetTickCount() | 1;
    own = RwOwned();
    std::string json = HttpGet(L"/api/weaponsets");
    static const char* names[4] = { "primary", "secondary", "melee", "grenade" };
    for (int s = 0; s < 4; s++)
        for (int item : JsonInts(json, names[s]))
            own.slot[s].push_back(item);
    return own;
}

// whether an item is the other team's only (the menu's own question, 0x02938100: the item's vfunc +0x28; the manager's +0x2c: both
// teams buy everything)
static bool RwOtherTeams(void* mgr, int item)
{
    if ((*(char(__fastcall**)(void*, void*))(*(char**)mgr + 0x2c))(mgr, nullptr))
        return false;
    void* items = FmItems();
    void* it = items ? (*(void*(__fastcall**)(void*, void*, int))(*(char**)items + 0xc))(items, nullptr, item) : nullptr;
    if (!it)
        return true;
    int team = (*(int(__fastcall**)(void*, void*))(*(char**)it + 0x28))(it, nullptr);
    return team != 0 && team != *(int*)(CL_OWN_TEAM + g_rwDelta);
}

// one the menu sells now, for this money; 0: none
static int RwPick(const std::vector<int>& items, int money, bool pays, int& cost)
{
    static int last[8], at = 0;
    void* mgr = (*(void*(__cdecl**)())(CL_BUYMGR_GET + g_rwDelta))();
    int team = *(int*)(CL_TEAM_VAR + g_rwDelta);
    if (!mgr)
        return 0;
    auto state = *(int(__fastcall**)(void*, void*, int, int))(*(char**)mgr + 0xd4);
    std::vector<std::pair<int, int>> can, fresh;
    for (int item : items)
    {
        if (state(mgr, nullptr, item, team) != 0 || RwOtherTeams(mgr, item))
            continue;
        int weapon = FmWeaponOfItem(item);
        int price = pays && weapon > 0 ? ((int(__cdecl*)(int))(CL_WEAPON_PRICE + g_rwDelta))(weapon) : 0;
        if (weapon <= 0 || price > money)
            continue;
        can.push_back({ item, price });
        if (item != 3 && item != 6 && std::find(last, last + 8, item) == last + 8) // (3 and 6: the pistols everybody starts with)
            fresh.push_back(can.back());
    }
    if (can.empty())
        return 0;
    auto& from = fresh.empty() ? can : fresh;
    auto one = from[(GetTickCount() * 2654435761u >> 8 ^ (unsigned)rand()) % from.size()];
    last[at++ & 7] = one.first;
    cost = one.second;
    return one.first;
}

static void RwBuyFrom(char* menu, const RwOwned& own)
{
    auto send = [](const char* text) { (*(void(__cdecl**)(const char*))(CL_SERVERCMD + g_rwDelta))(text); };
    bool pays = menu[0x158] != 0;
    int money = pays ? *(int*)(CL_MONEY + g_rwDelta) : 0, bought[4] = {};
    char text[32];
    for (int s = 0; s < 4; s++)
    {
        int cost = 0;
        bought[s] = RwPick(own.slot[s], money, pays, cost);
        if (!bought[s])
            continue;
        money -= cost;
        snprintf(text, sizeof(text), "item_%d", bought[s]);
        send(text);
        if (s < 2)
            send(s ? "secammo" : "primammo");
    }
    Log("buy menu: random weapons %d, %d, %d, %d (%d can be had: money left %d)", bought[0], bought[1], bought[2], bought[3],
        (int)(own.slot[0].size() + own.slot[1].size() + own.slot[2].size() + own.slot[3].size()), pays ? money : -1);
}
static bool RwBuy(char* menu, const RwOwned* own)
{
    __try
    {
        RwBuyFrom(menu, *own);
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        Log("buy menu: the random weapons failed (exception 0x%08lX)", GetExceptionCode());
        return false;
    }
}
static void RwBuyNow(char* menu)
{
    RwBuy(menu, &RwRead());
}

// the recommended lists nobody filled: five of each kind the player has and the menu sells
static void RwFill(const RwOwned& own)
{
    void* pop = ((void*(__cdecl*)())(HW_POPULAR_GET + g_fmHwDelta))();
    void* mgr = *(void**)(HW_BUYMENU_MGR + g_fmHwDelta);
    if (!pop || !mgr)
        return;
    char* vt = *(char**)pop;
    for (int s = 0; s < 4; s++)
    {
        int** list = (*(int**(__fastcall**)(void*, void*, int))(vt + 0x44))(pop, nullptr, s);
        if (!list || !Readable(list, 12) || list[1] > list[0])
            continue;
        int cost = 0;
        std::set<int> added;
        for (int x = 0; x < 5; x++)
            if (int item = RwPick(own.slot[s], 0, false, cost))
                if (added.insert(item).second)
                    (*(void(__fastcall**)(void*, void*, int, int))(vt + 0x40))(pop, nullptr, s, item);
        (*(void(__fastcall**)(void*, void*, int, int))(vt + 0x50))(pop, nullptr, s, 0); // (chosen: the list's first)
    }
}
static void RwFillSafe(const RwOwned* own)
{
    __try
    {
        [](const RwOwned* o) { RwFill(*o); }(own);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        static bool told = false;
        if (!told)
            told = true, Log("buy menu: the recommended lists couldn't be filled (exception 0x%08lX)", GetExceptionCode());
    }
}
// "Check Weapon Recommendations" shows other lists: what Nexon's servers said people carried, that nobody sends now. Where there's
// nothing, the lists above. The manager gives them to a std::function, item by item: vfunc +0x34 (hw.dll 0x02070a60: slot, function;
// everywhere, for the modes where it isn't told apart), +0x3c (0x02070ba0: slot, function, mode) and +0x24 (0x02070b30: mode, slot,
// function; of the month). (The menu empties the lists before it fills them with these same functions, so they aren't added twice.)
static const DWORD RW_POPULAR_VT = 0x02b80080;
typedef void(__fastcall* RwEachFn)(void* pop, void* edx, int slot, void* each);
typedef void(__fastcall* RwEachModeFn)(void* pop, void* edx, int a, int b, int c); // (+0x3c and +0x24: each its own order)
static RwEachFn g_rwEach;
static RwEachModeFn g_rwEachMode, g_rwEachMonth;

static void RwGive(void* pop, int slot, void* each)
{
    int** list = (*(int**(__fastcall**)(void*, void*, int))(*(char**)pop + 0x44))(pop, nullptr, slot);
    void* what = *(void**)((char*)each + 0x24);
    if (!what || !list || !Readable(list, 12))
        return;
    std::vector<int> items(list[0], list[1]);
    for (int item : items)
        (*(void(__fastcall**)(void*, void*, int*))(*(char**)what + 8))(what, nullptr, &item);
}
static void __fastcall HookedRwEach(void* pop, void* edx, int slot, void* each)
{
    int* sets = *(int**)((char*)pop + 0x100);
    if (slot < 0 || slot > 3 || (sets != *(int**)((char*)pop + 0x104) && sets[2 * slot + 1]))
        return g_rwEach(pop, edx, slot, each);
    RwGive(pop, slot, each);
}
static void __fastcall HookedRwEachMode(void* pop, void* edx, int slot, int each, int mode)
{
    if (slot < 0 || slot > 3 || !((*(unsigned int(__fastcall**)(void*, void*, int))(*(char**)pop + 0x5c))(pop, nullptr, mode) & 0xff)) // (1: nothing for this mode)
        return g_rwEachMode(pop, edx, slot, each, mode);
    RwGive(pop, slot, (void*)each);
}
static void __fastcall HookedRwEachMonth(void* pop, void* edx, int mode, int slot, int each)
{
    if (slot < 0 || slot > 3 || (*(unsigned int(__fastcall**)(void*, void*, int))(*(char**)pop + 0x28))(pop, nullptr, mode) & 0xff) // (1: something for it)
        return g_rwEachMonth(pop, edx, mode, slot, each);
    RwGive(pop, slot, (void*)each);
}
static void RwHookEach()
{
    struct { DWORD at, was; void* hook; void** original; } all[] = {
        { 0x34, 0x02070a60, (void*)HookedRwEach, (void**)&g_rwEach },
        { 0x3c, 0x02070ba0, (void*)HookedRwEachMode, (void**)&g_rwEachMode },
        { 0x24, 0x02070b30, (void*)HookedRwEachMonth, (void**)&g_rwEachMonth },
    };
    for (auto& x : all)
    {
        DWORD* at = (DWORD*)(RW_POPULAR_VT + x.at + g_fmHwDelta);
        DWORD old;
        if (!Readable(at, 4) || *at != x.was + g_fmHwDelta || !VirtualProtect(at, 4, PAGE_READWRITE, &old))
        {
            Log("buy menu: \"Check Weapon Recommendations\" stays empty: hw.dll isn't the expected one");
            return;
        }
        *x.original = (void*)*at;
        *at = (DWORD)x.hook;
        VirtualProtect(at, 4, old, &old);
    }
}

static void RwFillPopular()
{
    if (g_rwReady)
        RwFillSafe(&RwRead());
}

static void __fastcall HookedRwCommand(char* menu, void* edx, const char* command)
{
    if (command && !_strnicmp(command, "RecommendSetEquip", 17))
    {
        RwBuyNow(menu);
        command = "vguicancel"; // (the menu's own Close)
    }
    g_rwCommand(menu, edx, command);
}

static void __fastcall HookedRwLayout(char* menu, void* edx)
{
    g_rwLayout(menu, edx);
    __try
    {
        void* button = *(void**)(menu + 0x1d4);
        if (!button)
            return;
        char** vt = *(char***)button;
        (*(void(__fastcall**)(void*, void*, const char*))((char*)vt + 0x288))(button, nullptr, "Random weapons (F1)");
        (*(void(__fastcall**)(void*, void*, int))((char*)vt + 0xac))(button, nullptr, 1);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

static void InstallRandomWeapons(HMODULE client)
{
    g_rwDelta = VcDelta(client);
    HMODULE hw = GetModuleHandleA("hw.dll");
    if (!hw)
        return;
    g_fmHwDelta = (DWORD)hw - HW_IMAGE_BASE; // (FmWeaponOfItem's)
    static const unsigned char layout[] = { 0x55, 0x8b, 0xec, 0x51, 0x53, 0x56, 0x8b, 0xf1, 0x57 }, command[] = { 0x55, 0x8b, 0xec, 0x6a, 0xff, 0x68 };
    static const unsigned char price[] = { 0x55, 0x8b, 0xec, 0x56, 0xff, 0x15 };
    unsigned char* p = (unsigned char*)(CL_WEAPON_PRICE + g_rwDelta);
    bool ok = Readable(p, 6) && !memcmp(p, price, 6) &&
              VcHook(CL_MENU_COMMAND + g_rwDelta, command, 6, 10, (void*)HookedRwCommand, (void**)&g_rwCommand) &&
              VcHook(CL_MENU_LAYOUT + g_rwDelta, layout, 9, 6, (void*)HookedRwLayout, (void**)&g_rwLayout);
    g_rwReady = ok;
    FmInstall(); // (the menus' recommended lists)
    if (ok)
        RwHookEach();
    Log(ok ? "buy menu: 'Random weapons' (F1) in the place of the recommended set" : "buy menu: unexpected code, no 'Random weapons'");
}

static void __cdecl OnRecommendSet() { OpenWebView("sets"); }
static __declspec(naked) void RecommendSetStub()
{
    __asm {
        pushad
        call OnRecommendSet
        popad
        jmp dword ptr [g_rwUiEnd]
    }
}

static void HookRecommendSet()
{
    unsigned char* at = (unsigned char*)(GAMEUI_RECOMMEND + g_gameUiDelta);
    static const unsigned char expect[] = { 0x39, 0x86, 0x88, 0x01, 0x00, 0x00, 0x74, 0x5d }, tail[] = { 0x5f, 0x5e, 0x5d, 0xc2, 0x04, 0x00 };
    g_rwUiEnd = GAMEUI_RECOMMEND_END + g_gameUiDelta;
    if (!Readable(at, 0x70) || at[0] == 0xe9)
        return;
    DWORD old;
    if (memcmp(at, expect, sizeof(expect)) || memcmp((void*)g_rwUiEnd, tail, sizeof(tail)) || !VirtualProtect(at, 5, PAGE_EXECUTE_READWRITE, &old))
    {
        Log("GameUI's 'Recommend Weapon Set' has unexpected code: left as it is");
        return;
    }
    at[0] = 0xe9;
    *(int*)(at + 1) = (int)((unsigned char*)RecommendSetStub - (at + 5));
    VirtualProtect(at, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), at, 5);
    Log("inventory: 'Recommend Weapon Set' opens the page of random sets");
}
