// ---------------------------------------------------------------- what a mod's gun costs in a match ("price" in its "gun")
// A mod's gun has the in-game number of the weapon it rides on, and the game's prices go by that number. Two places:
//   - the purchase (on the host): MiBuy (mod_items.inl) says which gun is being bought, and the rules' price (HookedItemPrice,
//     gun_fixes.inl) is that one's: what the money is compared with, and what is taken.
//   - the buy menu (on each PC, guests too): client.dll looks an item up (hw.dll's item list, vfunc 0xc) and then asks for the
//     price of its in-game number (IGBuyMenuMgr, vfunc 0xf0). The last item it looked up is remembered here, and the price is that
//     item's if it's of that number. The one that greys what can't be paid (client.dll 0x0292aef0) doesn't look it up: its row of
//     the menu, { in-game number, item, ... }, is the argument of its own.
typedef void*(__fastcall* IpItemFn)(void* items, void* edx, int item);
typedef int(__fastcall* IpPriceFn)(void* mgr, void* edx, int weapon);
static const DWORD IP_ITEMS_VT = 0x02c02ae8, IP_ITEM_FIND = 0x02562640, IP_MENU_VT = 0x02bfc9f8, IP_MENU_PRICE = 0x02542f40,
                   IP_GREY_PRICE = 0x0292b158, IP_CLIENT_BASE = 0x01900000;
static IpItemFn g_ipFind;
static IpPriceFn g_ipPrice;
static DWORD g_ipClient = 0, g_ipClientEnd = 0;
static int g_ipLast = 0; // the item client.dll looked up last

static bool IpFromClient(void* from)
{
    return (DWORD)from >= g_ipClient && (DWORD)from < g_ipClientEnd;
}

static void* __fastcall HookedIpFind(void* items, void* edx, int item)
{
    if (IpFromClient(_ReturnAddress()))
        g_ipLast = item;
    return g_ipFind(items, edx, item);
}

static int IpPriceOf(void* items, int item, int weapon)
{
    int price = MiPriceOf(item);
    void* it = price > 0 && items ? g_ipFind(items, nullptr, item) : nullptr;
    typedef int(__fastcall * NumFn)(void*, void*);
    return it && (*(NumFn*)(*(char**)it + 0x30))(it, nullptr) == weapon ? price : 0;
}

static int __fastcall HookedIpPrice(void* mgr, void* edx, int weapon)
{
    int price = g_ipPrice(mgr, edx, weapon);
    void* from = _ReturnAddress();
    if (price <= 0 || !IpFromClient(from))
        return price;
    int item = g_ipLast;
    if ((DWORD)from == g_ipClient + (IP_GREY_PRICE - IP_CLIENT_BASE))
    {
        // (its frame: our argument is taken at the end, then edi, esi, ebp, where it returns to, its argument)
        int* row = (int*)((void**)_AddressOfReturnAddress())[6];
        item = Readable(row, 8) && row[0] == weapon ? row[1] : 0;
    }
    static void* items = (void*)((DWORD)GetModuleHandleA("hw.dll") - HW_BASE + 0x03f24638);
    int own = item > 0 ? IpPriceOf(items, item, weapon) : 0;
    return own > 0 ? own : price;
}

// ---- Zombie Disaster Zone (mode 59)
// There a weapon costs what its grade says, from $100 to $50,000, and the game asks for the grade by the in-game number: a mod's
// gun cost what the weapon it rides on does (#353: Eclipse Shifter and K1A Deimos $100, not $50,000 and $20,000). The host's
// price is mp.dll 0x10762fe0, the one the menu shows client.dll 0x0291abf0; the one that greys what can't be paid goes by the
// item already.
static const DWORD MP_ZDZ_PRICE = 0x10762fe0, IP_SHOWN_PRICE = 0x0291abf0, IP_CLIENT_RULES = 0x03a83be8;
typedef int(__fastcall* ZdzPriceFn)(void* rules, void* edx, void* player, int weapon);
typedef int(__cdecl* IpShownFn)(int weapon);
static bool VcHook(DWORD at, const unsigned char* code, int size, int len, void* hook, void** original); // view_options.inl
static ZdzPriceFn g_zdzPrice;
static IpShownFn g_ipShown;

static int ZdzPriceOf(int item, int weapon) // 0: not one of the mods'
{
    HMODULE hw = GetModuleHandleA("hw.dll");
    if (item <= 0 || !hw || !g_ipFind || !MiFind(item))
        return 0;
    void* it = g_ipFind((void*)((DWORD)hw - HW_BASE + 0x03f24638), nullptr, item);
    typedef int(__fastcall * NumFn)(void*, void*);
    if (!it || (*(NumFn*)(*(char**)it + 0x30))(it, nullptr) != weapon)
        return 0;
    static const int cost[] = { 100, 100, 300, 1000, 5000, 10000, 50000, 0, 20000 }; // by the item's grade
    int grade = (*(NumFn*)(*(char**)it + 0xb4))(it, nullptr);
    return grade >= 0 && grade < 9 ? cost[grade] : 0;
}

static int __fastcall HookedZdzPrice(void* rules, void* edx, void* player, int weapon)
{
    int price = g_zdzPrice(rules, edx, player, weapon);
    int own = price > 0 && g_dealItem > 0 && weapon == g_dealWeapon ? ZdzPriceOf(g_dealItem, weapon) : 0;
    static int logs = 0;
    if (own > 0 && own != price && logs++ < 20)
        Log("prices: item %d costs $%d here, by its grade (the weapon it's on: $%d)", g_dealItem, own, price);
    return own > 0 ? own : price;
}

static int __cdecl HookedIpShown(int weapon)
{
    int price = g_ipShown(weapon), item = g_ipLast;
    if (item <= 0 || !MiFind(item))
        return price;
    typedef void*(__cdecl * GetFn)();
    typedef int(__fastcall * NumFn)(void*, void*);
    void* rules = (*(GetFn*)(IP_CLIENT_RULES - IP_CLIENT_BASE + g_ipClient))();
    if (!rules || (*(NumFn*)(*(char**)rules + 0x188))(rules, nullptr) != 59)
        return price;
    int own = ZdzPriceOf(item, weapon);
    return own > 0 ? own : price;
}

static void ZdzFixPrice() // mp.dll loaded
{
    static const unsigned char code[] = { 0x55, 0x8b, 0xec, 0x53, 0x56, 0x57, 0x8b, 0xf9 };
    if (!g_zdzPrice)
        g_zdzPrice = (ZdzPriceFn)DetourChecked(MP_ZDZ_PRICE, code, sizeof(code), (void*)HookedZdzPrice, "Zombie Disaster Zone's prices");
}

static void IpHookMenu() // Watcher thread
{
    static bool done = false;
    HMODULE hw = GetModuleHandleA("hw.dll"), cl = GetModuleHandleA("client.dll");
    if (done || !hw || !cl)
        return;
    done = true;
    DWORD delta = (DWORD)hw - HW_BASE;
    void **find = (void**)(IP_ITEMS_VT + 0xc + delta), **price = (void**)(IP_MENU_VT + 0xf0 + delta);
    if (!Readable(find, 4) || !Readable(price, 4) || *find != (void*)(IP_ITEM_FIND + delta) || *price != (void*)(IP_MENU_PRICE + delta))
    {
        Log("item prices: hw.dll isn't the expected one: the buy menu shows the price of the weapon each mod's gun is on");
        return;
    }
    IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)((unsigned char*)cl + ((IMAGE_DOS_HEADER*)cl)->e_lfanew);
    g_ipClient = (DWORD)cl;
    g_ipClientEnd = g_ipClient + nt->OptionalHeader.SizeOfImage;
    g_ipFind = (IpItemFn)*find;
    g_ipPrice = (IpPriceFn)*price;
    DWORD old;
    VirtualProtect(find, 4, PAGE_READWRITE, &old);
    *find = (void*)HookedIpFind;
    VirtualProtect(find, 4, old, &old);
    VirtualProtect(price, 4, PAGE_READWRITE, &old);
    *price = (void*)HookedIpPrice;
    VirtualProtect(price, 4, old, &old);
    static const unsigned char shown[] = { 0x55, 0x8b, 0xec, 0x56, 0xff, 0x15 }; // (then the address of what it calls)
    bool zone = VcHook(IP_SHOWN_PRICE - IP_CLIENT_BASE + g_ipClient, shown, sizeof(shown), 10, (void*)HookedIpShown, (void**)&g_ipShown);
    Log("item prices: the buy menu shows the mods' own%s", zone ? "" : " (but not in Zombie Disaster Zone)");
}
