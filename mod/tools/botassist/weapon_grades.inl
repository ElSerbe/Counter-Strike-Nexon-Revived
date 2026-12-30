// ---------------------------------------------------------------- a room without the high-grade weapons
// The room option "Ban high-grade weapons" (room_options.inl noTopWeapons; user, 2026-12-12: Epic, Transcendence and
// Unique weapons are far stronger than the rest): nobody of the room can buy them, people nor bots. Every purchase of a match
// goes through mp.dll's 0x113f21a0 (cdecl: player, command "item_<item id>" or a weapon's name; returns 0 when it isn't sold):
// the buy menu, the saved loadouts, the game's own bots and botassist's. The modes that give a weapon call it too, under the
// player's own-buy flag (+0x18b4) or with a text of mp.dll's own ("item_525"): those go on. The bots' weapons are drawn without them (RoomGradeOk in RoomAllowsWeapon).
// Which: botassist_weapon_grades.txt (gen_weapon_grades.py).
static const DWORD MP_BUY_ITEM = 0x113f21a0;
typedef int(__cdecl* BuyItemFn)(void* player, const char* cmd);
static BuyItemFn g_buyItem = nullptr;
static bool CgOn(); // custom_guns.inl
static bool MiAny(); // mod_items.inl: the weapons of the mods, sold as what they ride on
static int MiBuy(void* player, const char* cmd);
static int MiCarried(void* e, int slot, int weapon, int item);

// an item of the game's own table (mp.dll's copy): its in-game weapon, its kind (Item.csv's Category)
static bool MiGameItem(int item, int& weapon, int& category)
{
    typedef void*(__cdecl * GetFn)();
    typedef void*(__fastcall * ItemFn)(void*, void*, int);
    typedef int(__fastcall * NumFn)(void*, void*);
    void* items = (*(GetFn*)(0x121d3d04 + g_mpDelta))();
    void* it = items ? (*(ItemFn*)(*(char**)items + 0xc))(items, nullptr, item) : nullptr;
    if (!it)
        return false;
    weapon = (*(NumFn*)(*(char**)it + 0x30))(it, nullptr);
    category = (*(NumFn*)(*(char**)it + 0x44))(it, nullptr);
    return true;
}

// the item of a purchase, found the way the function itself does it; 0: not a weapon (ammo...)
static int GradeItemOf(const char* cmd)
{
    if (!strncmp(cmd, "item_", 5))
        return atoi(cmd + 5);
    typedef void*(__cdecl * GetFn)();
    typedef int(__fastcall * IdFn)(void*, void*, const char*);
    typedef void*(__fastcall * ItemFn)(void*, void*, int);
    typedef int(__fastcall * ItemIdFn)(void*, void*);
    void* names = (*(GetFn*)(0x121d3ce8 + g_mpDelta))();
    void* items = (*(GetFn*)(0x121d3d04 + g_mpDelta))();
    if (!names || !items)
        return 0;
    int id = (*(IdFn*)(*(char**)names + 0xb0))(names, nullptr, cmd);
    if (id <= 0)
        return 0;
    void* item = (*(ItemFn*)(*(char**)items + 0x10))(items, nullptr, id);
    return item ? (**(ItemIdFn**)item)(item, nullptr) & 0xffff : 0;
}

// whether that purchase isn't allowed here (0 it is, 1 the high-grade ban, 2 the room's filter; *slot: the item's, 1 primary,
// 2 pistol, 3 melee, 0 other)
static int GradeRefuses(void* player, const char* cmd, int* slot)
{
    *slot = 0;
    __try
    {
        if ((!g_roomOpts.noTopWeapons && g_filterBanned.empty()) || !cmd || !player || ((unsigned char*)player)[0x18b4])
            return false;
        int item = GradeItemOf(cmd);
        if (item <= 0 || RoomGradeOk(item))
            return 0;
        // (texts written in mp.dll itself are the mode giving a weapon: in its read-only image; the typed commands aren't)
        MEMORY_BASIC_INFORMATION m;
        if (VirtualQuery(cmd, &m, sizeof(m)) && m.Type == MEM_IMAGE && !(m.Protect & (PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READWRITE)))
            return 0;
        unsigned char* pev = *(unsigned char**)((unsigned char*)player + 8);
        void* edict = pev ? *(void**)(pev + EV_CONTAINING_ENTITY) : nullptr;
        bool filter = g_filterBanned.count(item) != 0;
        if (filter)
        {
            auto m = cfg.weaponModel.find(item);
            auto c = m != cfg.weaponModel.end() ? cfg.weaponCategory.find(m->second) : cfg.weaponCategory.end();
            int cat = c != cfg.weaponCategory.end() ? c->second : 0;
            int weapon = 0;
            if (!cat) // (a mod's)
                MiGameItem(item, weapon, cat);
            *slot = cat == 1 ? 2 : MainGun(cat) ? 1 : cat == 11 ? 3 : 0;
        }
        if (edict && IsHuman(edict) && !filter)
            ShPrint(edict, g_roomOpts.noTopWeapons == 3 ? "This room doesn't allow Epic weapons" :
                           g_roomOpts.noTopWeapons == 2 ? "This room doesn't allow Transcendence or Epic weapons" :
                                                          "This room doesn't allow Unique, Transcendence or Epic weapons");
        static int reports = 0;
        if (reports++ < 40)
            Log("room options: '%s' can't buy %s (%s)", edict ? String(F<int>(Vars(edict), EV_NETNAME)) : "?", cmd, filter ? "the room's weapon filter" : "a high-grade weapon");
        return filter ? 2 : 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

// the item id of what somebody carries in a slot (1 primary, 2 pistol, 3 melee), 0: nothing. The weapon's own number (+0xe4) is the
// in-game one (Item.csv's InGameID; 29 for every melee), not the item's: mp.dll 0x114b8a10 (thiscall player, that number)
// gives the item, a melee's by the player's chosen one (+0x2194). Where a few items are one weapon (MG3 148, 6002, 6006, a
// mod's gun on its carrier) it's the first of them: the mod's, or the last one bought (+0x1c1c, +0x1c20), is the real one.
static const DWORD MP_ITEM_OF_WEAPON = 0x114b8a10;
static int FilterSlotItem(void* player, int slot)
{
    typedef int(__fastcall * ItemOfFn)(void* player, void* edx, int weapon);
    static const unsigned char code[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x08 };
    __try
    {
        unsigned char* it = ItemHandle((unsigned char*)player + PLAYER_ITEMS + 16 * slot);
        ItemOfFn itemOf = (ItemOfFn)(MP_ITEM_OF_WEAPON + g_mpDelta);
        if (!it || !Readable((void*)itemOf, sizeof(code)) || memcmp((void*)itemOf, code, sizeof(code)))
            return 0;
        int weapon = *(int*)(it + 0xe4), item = weapon > 0 ? itemOf(player, nullptr, weapon) & 0xffff : 0;
        unsigned char* pev = *(unsigned char**)((unsigned char*)player + 8);
        int mod = MiCarried(pev ? *(void**)(pev + EV_CONTAINING_ENTITY) : nullptr, slot, weapon, item);
        if (mod != item || (slot != 1 && slot != 2))
            return mod;
        int bought = *(int*)((unsigned char*)player + (slot == 1 ? 0x1c1c : 0x1c20)), its = 0, category = 0;
        return bought > 0 && bought != item && MiGameItem(bought, its, category) && its == weapon ? bought : item;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

// A purchase the room's filter refuses (a saved set, the buy menu's rebuy...): the player gets one of the weapons "Only these
// weapons" has for that slot instead, unless they already carry one it allows (user, 2026-12-13: people spawned without the
// weapon). Weapons the player doesn't have or can't pay for are refused by the game: the next one is tried.
static bool g_filterSwapping = false;
static bool FilterSwap(void* player, int slot)
{
    const std::vector<int>& list = slot == 1 ? g_filterPrimary : slot == 2 ? g_filterPistol : g_filterMelee;
    int have = FilterSlotItem(player, slot);
    if (list.empty() || (have > 0 && !g_filterBanned.count(have)))
        return false;
    std::vector<int> order = list;
    for (size_t i = order.size(); i > 1; i--)
        std::swap(order[i - 1], order[rand() % i]);
    g_filterSwapping = true;
    bool got = false;
    char cmd[32];
    for (size_t i = 0; i < order.size() && i < 8 && !got; i++)
    {
        snprintf(cmd, sizeof(cmd), "item_%d", order[i]);
        got = MiBuy(player, cmd) != 0;
    }
    g_filterSwapping = false;
    return got;
}

// the weapon's number of what they carry in any slot is that one
static bool ZhcCarries(void* player, int weapon)
{
    __try
    {
        for (int slot = 1; slot <= 5; slot++)
            for (unsigned char* it = ItemHandle((unsigned char*)player + PLAYER_ITEMS + 16 * slot); it && Readable(it, 0xe8); it = nullptr)
                if (*(int*)(it + 0xe4) == weapon)
                    return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
    return false;
}

// Zombie Hero Classic's version of a weapon, for somebody who has the normal one. The game's answer says "sold" also when it gives
// nothing (an item that isn't in their inventory), so what they carry is looked at; then once more as the game's own purchase,
// which doesn't ask for that, at its price
static bool ZhcBuy(void* player, int item)
{
    int weapon = 0, category = 0;
    if (!MiGameItem(item, weapon, category) || weapon <= 0)
        return false;
    char cmd[32];
    snprintf(cmd, sizeof(cmd), "item_%d", item);
    MiBuy(player, cmd);
    if (category == 11 ? FilterSlotItem(player, 3) == item : ZhcCarries(player, weapon)) // (every melee has the same number)
        return true;
    unsigned char* pl = (unsigned char*)player;
    unsigned char was = pl[0x18b4];
    __try
    {
        pl[0x18b4] = 1;
        g_buyItem(player, cmd);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
    pl[0x18b4] = was;
    return category == 11 ? FilterSlotItem(player, 3) == item : ZhcCarries(player, weapon);
}

static int __cdecl HookedBuyItem(void* player, const char* cmd)
{
    if (g_filterSwapping)
        return MiBuy(player, cmd);
    int slot = 0, why = GradeRefuses(player, cmd, &slot);
    if (!why)
    {
        // Zombie Hero Classic: its own version of that weapon; the normal one if the game doesn't sell it to them
        int item = ZhcMode() && cmd && player && !((unsigned char*)player)[0x18b4] ? GradeItemOf(cmd) : 0, own = ZhcOf(item);
        if (own != item)
        {
            if (ZhcBuy(player, own))
                return 1;
            static int reports = 0;
            if (reports++ < 20)
                Log("Zombie Hero Classic: %s isn't sold as item_%d here: the normal one", cmd, own);
        }
        return MiBuy(player, cmd);
    }
    if (why == 2)
    {
        bool swapped = slot && FilterSwap(player, slot);
        __try
        {
            unsigned char* pev = *(unsigned char**)((unsigned char*)player + 8);
            void* edict = pev ? *(void**)(pev + EV_CONTAINING_ENTITY) : nullptr;
            if (edict && IsHuman(edict))
                ShPrint(edict, swapped ? "This room's weapon filter doesn't allow that weapon: you get one it allows"
                                       : "This room's weapon filter doesn't allow that weapon");
            static int reports = 0;
            if (swapped && reports++ < 40)
                Log("room weapon filter: '%s' gets weapon %d of the filter instead of %s", edict ? String(F<int>(Vars(edict), EV_NETNAME)) : "?",
                    FilterSlotItem(player, slot), cmd);
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
        }
    }
    return 0;
}

// The console's "give <item id>": the game's own purchase of that item, free and whatever the room's filter says. It hands over
// exactly the item (a knife or a mod's weapon too), which a weapon's name can't always say. False: the mode doesn't let it
static bool GiveItemNumber(void* player, int item)
{
    unsigned char* pl = (unsigned char*)player;
    if (!pl || !Readable(pl + 0x18b4, 1))
        return false;
    char cmd[32];
    snprintf(cmd, sizeof(cmd), "item_%d", item);
    bool got = false;
    int* money = (int*)(pl + 0xca8);
    int had = *money;
    unsigned char own = pl[0x18b4];
    __try
    {
        pl[0x18b4] = 1; // (the game's own purchases: no buy zone, no buy time)
        *money = 16000;
        g_filterSwapping = true;
        got = ((BuyItemFn)(MP_BUY_ITEM + g_mpDelta))(pl, cmd) != 0;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        Log("give %d: exception %08lx", item, GetExceptionCode());
        got = false;
    }
    g_filterSwapping = false;
    pl[0x18b4] = own;
    *money = had;
    for (int slot = 1; slot <= 3; slot++)
        if (FilterSlotItem(player, slot) == item)
            return true;
    return got && !cfg.weaponModel.count(item); // (grenades, armor... aren't in those places)
}

// the detour goes in with the first room that has the option, or with mods that have weapons
static void GradeHookFrame()
{
    static DWORD done = 0;
    if (done == g_mpDelta + 1 || (!g_roomOpts.noTopWeapons && g_filterBanned.empty() && !MiAny() && !CgOn() && !ZhcMode()))
        return;
    done = g_mpDelta + 1;
    unsigned char* fn = (unsigned char*)(MP_BUY_ITEM + g_mpDelta);
    const unsigned char code[] = { 0x55, 0x8b, 0xec, 0x6a, 0xff, 0x68 }; // push ebp; mov ebp, esp; push -1; push imm32
    if (!Readable(fn, 10) || memcmp(fn, code, sizeof(code)))
    {
        Log("room options: the buy function has unexpected code: the room's banned weapons can be bought, and the mods' can't from the buy menu");
        return;
    }
    RoomGradeOk(0); // (reads the list)
    g_buyItem = (BuyItemFn)DetourCdecl(fn, 10, (void*)HookedBuyItem);
    Log("room options: the room's banned weapons aren't sold (%d by grade, %d by filter)", (int)g_topWeapons.size(), (int)g_filterBanned.size());
}

// the room's weapon filter and the pistol everyone starts with, in the modes where people buy (0-7): one the filter leaves out is
// taken away once, right after the spawn
static void FilterFrame()
{
    struct Life { float seen = -100, checkAt = 0; };
    static std::map<void*, Life> lives;
    static int level = -1;
    static float nextAt = 0;
    int mode = GameMode();
    if (g_filterBanned.empty() || mode < 0 || mode > 7)
        return;
    float now = Now();
    if (level != g_nav.level)
        level = g_nav.level, lives.clear(), nextAt = 0;
    if (now < nextAt && nextAt - now < 1.0f)
        return;
    nextAt = now + 0.1f;
    std::vector<void*> due;
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        if (!(F<int>(Vars(e), EV_FLAGS) & FL_CLIENT) || !Alive(e) || (TeamOf(e) != 1 && TeamOf(e) != 2))
            return;
        Life& l = lives[e];
        if (now - l.seen > 0.5f)
            l.checkAt = now + 0.3f;
        l.seen = now;
        if (l.checkAt && now >= l.checkAt)
            l.checkAt = 0, due.push_back(e);
    });
    for (void* e : due)
    {
        void* pl = PrivateOf(e);
        int id = pl ? FilterSlotItem(pl, 2) : 0;
        if (id <= 0 || !g_filterBanned.count(id))
            continue;
        std::string had = SlotClass(e, 2);
        bool gone = FreeSlot(e, 2);
        static int reports = 0;
        if (reports++ < 40)
            Log("room weapon filter: '%s' starts without %s (item %d)%s", String(F<int>(Vars(e), EV_NETNAME)), had.c_str(), id, gone ? "" : " - it stayed");
    }
}

// The melee of the player's weapon set is handed over at the spawn without the buy function (issue #225: Hauteclere, a
// Unique melee, in the zombie modes with the ban on; switching to another melee and back was refused as it should). Right
// after each spawn a melee the room bans is swapped: for one of "Only these weapons" for melee, else the default knife.
static bool GradeTryMelee(void* pl, int item, int had)
{
    char cmd[32];
    snprintf(cmd, sizeof(cmd), "item_%d", item);
    __try
    {
        return MiBuy(pl, cmd) != 0 && FilterSlotItem(pl, 3) != had;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

static void GradeMeleeFrame()
{
    struct Life { float seen = -100, checkAt = 0; };
    static std::map<void*, Life> lives;
    static int level = -1;
    static float nextAt = 0;
    if ((!g_roomOpts.noTopWeapons && g_filterBanned.empty()) || !g_buyItem)
        return;
    float now = Now();
    if (level != g_nav.level)
        level = g_nav.level, lives.clear(), nextAt = 0;
    if (now < nextAt && nextAt - now < 1.0f)
        return;
    nextAt = now + 0.1f;
    std::vector<void*> due;
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        if (!(F<int>(Vars(e), EV_FLAGS) & FL_CLIENT) || !Alive(e) || (TeamOf(e) != 1 && TeamOf(e) != 2))
            return;
        Life& l = lives[e];
        if (now - l.seen > 0.5f)
            l.checkAt = now + 0.3f;
        l.seen = now;
        if (l.checkAt && now >= l.checkAt)
            l.checkAt = 0, due.push_back(e);
    });
    for (void* e : due)
    {
        void* pl = PrivateOf(e);
        int id = pl && !((unsigned char*)pl)[0x2166] ? FilterSlotItem(pl, 3) : 0; // (a zombie has no melee to change)
        if (id <= 0 || RoomGradeOk(id) || (id == 161 && g_filterMelee.empty()))
            continue;
        std::vector<int> order = g_filterMelee;
        for (size_t i = order.size(); i > 1; i--)
            std::swap(order[i - 1], order[rand() % i]);
        order.push_back(161); // the default knife
        bool got = false;
        g_filterSwapping = true;
        for (size_t i = 0; i < order.size() && i < 9 && !got; i++)
            got = GradeTryMelee(pl, order[i], id);
        g_filterSwapping = false;
        if (got && IsHuman(e))
            ShPrint(e, "This room doesn't allow that melee weapon: you get another one");
        static int reports = 0;
        if (reports++ < 40)
            Log("room options: '%s' spawned with melee %d, which the room bans: %s %d", String(F<int>(Vars(e), EV_NETNAME)), id,
                got ? "swapped for" : "no other melee could be given, still", FilterSlotItem(pl, 3));
    }
}
