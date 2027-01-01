// ---------------------------------------------------------------- the room's weapon filters in the buy menu
// The first version kept the filter only at the purchase (weapon_grades.inl): the buy menu still showed every weapon, and
// a saved set with a weapon the filter leaves out spawned the player without it (user, 2026-12-13). Its "recommended set"
// must be made from the weapons the filter allows, too.
//
// The client's buy menus (client.dll CBuySubMenu, CBuySubMenu_DM...) ask hw.dll's IGBuyMenuMgr (engine function
// [0x03a83bdc], the instance at hw [0x3f25314], vtable 0x02bfc9f8) about every weapon:
//   - +0x50 (0x02542fd0, thiscall in-game weapon id, team): its state, 0 can be bought; 1 is what the game's own limits
//     (a room's custom weapon list) give, the menus show it greyed (sets: "resource/Set/Cannotuse"). +0xd4 (item id,
//     team) is the same by item (it calls +0x50).
//   - +0x54 (0x02543440, thiscall weapon id, team): whether the weapon is on the lists of its kind at all.
//   - +0x38 (team, 0) makes the lists from those; it does nothing when its team is the one they were made for
//     (mgr + 0x1a63c), so botassist puts -1 there when the room's filter changes.
// The recommended set ("#CSO_RecommendSet", DM menu "Recommend_Set") comes from hw.dll's PopularInfoMgr (engine function
// [0x03a83cd8]): +0x48(-1) empties its four lists (primary, pistol, knife, grenade; vectors of item ids at +0xac + slot * 12),
// +0x40(slot, item) adds one, +0x44(slot) gives the list, +0x54(slot) / +0x50(slot, item) the one chosen (0: the list's first).
// The menus fill them in their vfunc +0x320 (CBuySubMenu 0x0293f4f0, CBuySubMenu_DM 0x0294f520, each time they open) with
// the mode's popular weapons the player has and may buy. After it, botassist adds the weapons of the room's "Only these
// weapons" the player has (a different order each map), and leaves out a chosen one the filter bans.
// "Ban high-grade weapons" (weapon_grades.inl) goes the same way since 2026-12-28: before, those weapons were in the menus and in the
// sets as if they could be bought, and only the purchase said no (user, #394).
// On the PC whose game runs the match (a server frame in the last 4 s), and on the guests': their own server knows nothing of the
// room's options, so the host's game tells each of them once a map (FmTellGuests, the console command csnz_arms). The lobby is left alone.
// mp.dll's own questions go to the game (the purchases are kept to the filter by weapon_grades.inl, and the modes' gifts
// must go on).
static const DWORD HW_BM_STATE = 0x02542fd0, HW_BM_LISTED = 0x02543440, HW_BM_ITEM_STATE = 0x025426e0, HW_BM_MADE_FOR = 0x1a63c, HW_ITEMS_GET = 0x02565900,
                   HW_POPULAR_GET = 0x02071730;
static const DWORD CL_MENU_POPULAR = 0x0293f4f0, CL_MENU_POPULAR_DM = 0x0294f520, CL_TEAM_VAR = 0x03a83f08;
typedef int(__fastcall* BmStateFn)(void* mgr, void* edx, int weapon, int team);
typedef void(__fastcall* MenuPopularFn)(void* menu, void* edx);
static BmStateFn g_bmState = nullptr, g_bmListed = nullptr, g_bmItemState = nullptr;
static MenuPopularFn g_menuPopular = nullptr, g_menuPopularDm = nullptr;
static DWORD g_fmHwDelta = 0, g_fmClDelta = 0;
static DWORD g_fmServerTick = 0; // the last server frame of this PC's game
static int g_fmFilterSeen = -1;  // g_filterVersion the allowed weapons were worked out for
static int g_fmRemade = -1;      // g_filterVersion the menus' lists were made again for
static std::set<int> g_fmAllowedWeapons; // in-game ids of the items "Only these" allows (some items share one)
static std::vector<int> g_fmOrder[3];    // the allowed items per slot, this map's order

static bool g_fmGuest = false; // what the room doesn't sell came from the host, in somebody else's match

static bool FmLimited()
{
    return !g_filterBanned.empty() || g_roomOpts.noTopWeapons;
}
static bool FmActive()
{
    return FmLimited() && (g_fmGuest || GetTickCount() - g_fmServerTick < 4000);
}

static bool FmFromMp(void* ret)
{
    static unsigned char *lo = nullptr, *hi = nullptr;
    static DWORD delta = 0;
    if (!lo || delta != g_mpDelta) // (mp.dll can come back at another address)
    {
        delta = g_mpDelta;
        HMODULE mp = GetModuleHandleA("mp.dll");
        if (!mp)
            return false;
        IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)((unsigned char*)mp + ((IMAGE_DOS_HEADER*)mp)->e_lfanew);
        lo = (unsigned char*)mp;
        hi = lo + nt->OptionalHeader.SizeOfImage;
    }
    return (unsigned char*)ret >= lo && (unsigned char*)ret < hi;
}

// hw.dll's item table (the engine's): item -> its object (vfunc 0xc), weapon id -> one of its items (vfunc 0x10); an item's
// vfunc 0 is its id, +0x30 its in-game weapon id
static void* FmItems()
{
    typedef void*(__cdecl * GetFn)();
    return ((GetFn)(HW_ITEMS_GET + g_fmHwDelta))();
}
static int FmItemOfWeapon(int weapon)
{
    typedef void*(__fastcall * ObjFn)(void*, void*, int);
    typedef int(__fastcall * IntFn)(void*, void*);
    void* items = FmItems();
    void* it = items ? (*(ObjFn*)(*(char**)items + 0x10))(items, nullptr, weapon) : nullptr;
    return it ? (**(IntFn**)it)(it, nullptr) & 0xffff : 0;
}
static int FmWeaponOfItem(int item)
{
    typedef void*(__fastcall * ObjFn)(void*, void*, int);
    typedef int(__fastcall * IntFn)(void*, void*);
    void* items = FmItems();
    void* it = items ? (*(ObjFn*)(*(char**)items + 0xc))(items, nullptr, item) : nullptr;
    return it ? (*(IntFn*)(*(char**)it + 0x30))(it, nullptr) : 0;
}

// a new filter: the weapon ids it allows, this map's order of its items
static void FmRefresh()
{
    if (g_fmFilterSeen == g_filterVersion)
        return;
    g_fmFilterSeen = g_filterVersion;
    g_fmAllowedWeapons.clear();
    const std::vector<int>* lists[3] = { &g_filterPrimary, &g_filterPistol, &g_filterMelee };
    for (int s = 0; s < 3; s++)
    {
        g_fmOrder[s] = *lists[s];
        for (size_t i = g_fmOrder[s].size(); i > 1; i--)
            std::swap(g_fmOrder[s][i - 1], g_fmOrder[s][rand() % i]);
        for (int item : g_fmOrder[s])
            if (int w = FmWeaponOfItem(item))
                g_fmAllowedWeapons.insert(w);
    }
}

// the server frame after a new filter: the menus' lists made again now (+0x38 for the player's team), else at the next
// menu (its +0x38 call). Not from the hooks: they run while the lists are being made.
static void FmRemakeLists()
{
    void* mgr = *(void**)(HW_BUYMENU_MGR + g_fmHwDelta);
    if (!mgr || !Readable((char*)mgr + HW_BM_MADE_FOR, 4))
        return;
    *(int*)((char*)mgr + HW_BM_MADE_FOR) = -1;
    int team = *(int*)(CL_TEAM_VAR + g_fmClDelta);
    typedef void(__fastcall * MakeFn)(void*, void*, int, int);
    if (team == 1 || team == 2)
        (*(MakeFn*)(*(char**)mgr + 0x38))(mgr, nullptr, team, 0);
}

static bool FmBannedWeapon(int weapon)
{
    int item = weapon > 0 ? FmItemOfWeapon(weapon) : 0;
    if (item <= 0 || RoomGradeOk(item))
        return false;
    // (some items are one weapon: one of the filter's goes on, unless its grade is banned)
    return !g_filterBanned.count(item) || !g_fmAllowedWeapons.count(weapon);
}

static int __fastcall HookedBmState(void* mgr, void* edx, int weapon, int team)
{
    if (FmActive() && !FmFromMp(_ReturnAddress()))
        __try
        {
            FmRefresh();
            if (FmBannedWeapon(weapon))
                return 1;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
        }
    return g_bmState(mgr, edx, weapon, team);
}
// by item: a weapon that was added (Nexon's last ones, the mods') is another one's in-game weapon, so only its item tells (#451)
static int __fastcall HookedBmItemState(void* mgr, void* edx, int item, int team)
{
    if (FmActive() && g_filterBanned.count(item) && !FmFromMp(_ReturnAddress()))
        return 2; // (what the game answers for a weapon its room's limits leave out)
    return g_bmItemState(mgr, edx, item, team);
}
static int __fastcall HookedBmListed(void* mgr, void* edx, int weapon, int team)
{
    if (FmActive() && !FmFromMp(_ReturnAddress()))
        __try
        {
            FmRefresh();
            if (FmBannedWeapon(weapon))
                return 0;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
        }
    return g_bmListed(mgr, edx, weapon, team);
}

static void RwFillPopular(); // random_weapons.inl: nothing recommended, some of the player's own
// after a menu filled the recommended set's lists: the filter's weapons added, a banned choice dropped
static void FmFixPopular()
{
    if (!FmActive())
        return;
    __try
    {
        FmRefresh();
        typedef void*(__cdecl * GetFn)();
        typedef void(__fastcall * AddFn)(void*, void*, int, int);
        typedef int**(__fastcall * ListFn)(void*, void*, int); // a std::vector<int> of hw.dll's: first, last, end
        typedef int(__fastcall * ChosenFn)(void*, void*, int);
        typedef void(__fastcall * ChooseFn)(void*, void*, int, int);
        typedef int(__fastcall * StateFn)(void*, void*, int, int);
        void* pop = ((GetFn)(HW_POPULAR_GET + g_fmHwDelta))();
        void* mgr = *(void**)(HW_BUYMENU_MGR + g_fmHwDelta);
        if (!pop || !mgr)
            return;
        char* vt = *(char**)pop;
        int team = *(int*)(CL_TEAM_VAR + g_fmClDelta);
        StateFn state = *(StateFn*)(*(char**)mgr + 0xd4); // by item; it asks +0x50 (the filter's answer above)
        int added[3] = { 0, 0, 0 };
        for (int s = 0; s < 3; s++)
        {
            int** list = (*(ListFn*)(vt + 0x44))(pop, nullptr, s);
            if (!list || !Readable(list, 12) || list[1] < list[0])
                continue;
            // the game's own picks the filter bans (the menus asked with the filter on: this is in case)
            for (int* x = list[1]; x-- > list[0];)
                if (!RoomGradeOk(*x))
                    memmove(x, x + 1, (list[1] - x - 1) * sizeof(int)), list[1]--;
            auto has = [&](int item) { return std::find(list[0], list[1], item) != list[1]; };
            for (int item : g_fmOrder[s])
            {
                if (list[1] - list[0] >= 12)
                    break;
                if (has(item) || state(mgr, nullptr, item, team) != 0)
                    continue; // (not the player's, or the game won't sell it here)
                (*(AddFn*)(vt + 0x40))(pop, nullptr, s, item);
                added[s]++;
            }
            int chosen = (*(ChosenFn*)(vt + 0x54))(pop, nullptr, s);
            if (chosen && !has(chosen))
                (*(ChooseFn*)(vt + 0x50))(pop, nullptr, s, 0); // (0: the list's first)
        }
        static int reports = 0;
        if (reports++ < 6)
            Log("room weapon filter: the recommended set gets %d primaries, %d pistols, %d melee of the filter", added[0], added[1],
                added[2]);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        static bool told = false;
        if (!told)
            told = true, Log("room weapon filter: the recommended set couldn't be changed (exception 0x%08lX)", GetExceptionCode());
    }
}
static void __fastcall HookedMenuPopular(void* menu, void* edx)
{
    g_menuPopular(menu, edx);
    FmFixPopular();
    RwFillPopular();
}
static void __fastcall HookedMenuPopularDm(void* menu, void* edx)
{
    g_menuPopularDm(menu, edx);
    FmFixPopular();
    RwFillPopular();
}

static void FmRefreshSafe()
{
    __try
    {
        g_fmRemade = g_filterVersion;
        FmRefresh();
        FmRemakeLists();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}
static void FmNewMap()
{
    std::string json = HttpGet(L"/api/matchbots");
    g_fmGuest = false;
    g_roomOpts.noTopWeapons = JsonInt(json, "noTopWeapons", 0); // (the other options come with the bots' list)
    SetRoomFilter(json);
}

// ---- the guests. "csnz_arms <piece> <pieces> <banned grades> <data>": the banned items' ids as bits, six in each letter
static const char FM_LETTERS[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
static const int FM_PIECE = 180, FM_PIECES = 40;
static const DWORD MP_CLIENT_COMMAND = 0x121d3b08; // the engine's, in mp.dll's table: edict, text, ...

static void FmTellGuests()
{
    static int version = -1, told[33], next[33];
    static float seenAt[33], nextAt = 0;
    static std::vector<std::string> pieces;
    float now = Now();
    if (now < nextAt && nextAt - now < 1.0f)
        return;
    nextAt = now + 0.25f;
    if (version != g_filterVersion)
    {
        version = g_filterVersion;
        int top = g_filterBanned.empty() ? -1 : (std::min)(*g_filterBanned.rbegin(), FM_PIECE * FM_PIECES * 6 - 1);
        std::string bits((top + 6) / 6, 'A');
        std::vector<unsigned char> six(bits.size());
        for (int id : g_filterBanned)
            if (id >= 0 && id <= top)
                six[id / 6] |= 1 << id % 6;
        for (size_t x = 0; x < bits.size(); x++)
            bits[x] = FM_LETTERS[six[x]];
        pieces.clear();
        for (size_t x = 0; x == 0 || x < bits.size(); x += FM_PIECE)
            pieces.push_back(bits.empty() ? "A" : bits.substr(x, FM_PIECE));
        for (int p = 1; p <= 32; p++)
            next[p] = 0;
    }
    auto run = *(void(__cdecl**)(void*, const char*, ...))(MP_CLIENT_COMMAND + g_mpDelta);
    if (!run)
        return;
    void* own = YourEdict();
    for (int p = 1; p <= 32; p++)
    {
        void* e = SfPlayerAt(p);
        if (!e || e == own || !(F<int>(Vars(e), EV_FLAGS) & FL_CLIENT) || !IsHuman(e))
        {
            told[p] = next[p] = 0;
            seenAt[p] = 0;
            continue;
        }
        if (!seenAt[p] || now < seenAt[p])
            seenAt[p] = now, next[p] = told[p] = 0; // (a new map: their game forgot it)
        if (now - seenAt[p] < 1.0f || (!FmLimited() && !told[p]))
            continue;
        for (int k = 0; k < 2 && next[p] < (int)pieces.size(); k++, next[p]++)
        {
            run(e, "csnz_arms %d %d %d %s\n", next[p], (int)pieces.size(), g_roomOpts.noTopWeapons, pieces[next[p]].c_str());
            if (next[p] + 1 == (int)pieces.size())
            {
                told[p] = 1;
                Log("room weapon filter: '%s' was told what the room doesn't sell (%d pieces)", String(F<int>(Vars(e), EV_NETNAME)), (int)pieces.size());
            }
        }
    }
}

static void FmInstall();
static void FmGuestForget()
{
    if (!g_fmGuest)
        return;
    g_fmGuest = false;
    g_roomOpts.noTopWeapons = 0;
    SetRoomFilter("");
}

// what the host says, on a guest's PC
static void FmCommand()
{
    static std::vector<std::string> pieces;
    HMODULE hw = GetModuleHandleA("hw.dll"), client = GetModuleHandleA("client.dll");
    if (!hw || !client)
        return;
    char* at = (char*)client - 0x01900000;
    auto argv = *(const char* (**)(int))(at + 0x03a83a38); // (view_weapon.inl's VW_ARGV, VW_ARGC)
    int count = (*(int (**)())(at + 0x03a83a34))();
    if (count < 5 || *(int*)((char*)hw + 0x22b5ee0)) // (0x03fb5ee0: this PC runs the match)
        return;
    int piece = atoi(argv(1)), all = atoi(argv(2)), grades = atoi(argv(3));
    if (all < 1 || all > FM_PIECES || piece < 0 || piece >= all)
        return;
    if (piece == 0)
        pieces.clear();
    if (piece != (int)pieces.size())
        return;
    pieces.push_back(argv(4));
    if ((int)pieces.size() < all)
        return;
    SetRoomFilter("");
    int id = 0;
    for (auto& text : pieces)
        for (char c : text)
        {
            const char* letter = c ? strchr(FM_LETTERS, c) : nullptr;
            for (int bit = 0; letter && bit < 6; bit++)
                if ((letter - FM_LETTERS) >> bit & 1)
                    g_filterBanned.insert(id + bit);
            id += 6;
        }
    pieces.clear();
    g_roomOpts.noTopWeapons = (std::max)(0, (std::min)(3, grades));
    g_fmGuest = true;
    Log("room weapon filter: the host says %d weapons aren't sold here, high grades: %s", (int)g_filterBanned.size(), TopWeaponsText(g_roomOpts.noTopWeapons));
    FmInstall();
    if (g_bmState)
        FmRefreshSafe();
}

// every server frame (the game's thread, the one the menus run in): the hooks go in with the first room that has a filter
static void FilterMenuFrame()
{
    g_fmServerTick = GetTickCount();
    // a new map: the room's filter read now, before the first menu opens (the bots' list, which has it too, comes later)
    static float lastNow = -1;
    float now = Now();
    if (lastNow < 0 || now < lastNow - 1.0f)
        FmNewMap();
    lastNow = now;
    static int grades = 0;
    if (grades != g_roomOpts.noTopWeapons)
        grades = g_roomOpts.noTopWeapons, g_filterVersion++;
    FmTellGuests();
    if (g_bmState && g_fmRemade != g_filterVersion)
        FmRefreshSafe(); // (the menus' lists made again, with the filter or without it)
    if (FmLimited())
        FmInstall();
}

static void FmInstall()
{
    static bool done = false;
    if (done)
        return;
    done = true;
    HMODULE hw = GetModuleHandleA("hw.dll"), client = GetModuleHandleA("client.dll");
    if (!hw || !client)
    {
        Log("room weapon filter: hw.dll or client.dll not found: the buy menu shows every weapon");
        return;
    }
    g_fmHwDelta = (DWORD)hw - HW_IMAGE_BASE;
    IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)((unsigned char*)client + ((IMAGE_DOS_HEADER*)client)->e_lfanew);
    g_fmClDelta = (DWORD)client - nt->OptionalHeader.ImageBase;
    unsigned char* state = (unsigned char*)(HW_BM_STATE + g_fmHwDelta);
    unsigned char* listed = (unsigned char*)(HW_BM_LISTED + g_fmHwDelta);
    unsigned char* pop = (unsigned char*)(CL_MENU_POPULAR + g_fmClDelta);
    unsigned char* popDm = (unsigned char*)(CL_MENU_POPULAR_DM + g_fmClDelta);
    static const unsigned char kState[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x0c };
    static const unsigned char kListed[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x08 };
    static const unsigned char kPop[] = { 0x55, 0x8b, 0xec, 0x6a, 0xff, 0x68 };
    unsigned char* popGet = (unsigned char*)(HW_POPULAR_GET + g_fmHwDelta);
    if (!Readable(state, 6) || memcmp(state, kState, 6) || !Readable(listed, 6) || memcmp(listed, kListed, 6))
    {
        Log("room weapon filter: hw.dll isn't the expected one: the buy menu shows every weapon");
        return;
    }
    g_bmState = (BmStateFn)DetourCdecl(state, 6, (void*)HookedBmState);
    g_bmListed = (BmStateFn)DetourCdecl(listed, 6, (void*)HookedBmListed);
    unsigned char* byItem = (unsigned char*)(HW_BM_ITEM_STATE + g_fmHwDelta);
    static const unsigned char kByItem[] = { 0x55, 0x8b, 0xec, 0x51, 0x53, 0x57 };
    if (Readable(byItem, 6) && !memcmp(byItem, kByItem, 6))
        g_bmItemState = (BmStateFn)DetourCdecl(byItem, 6, (void*)HookedBmItemState);
    else
        Log("room weapon filter: the menu's question by item isn't where it was: an added weapon looks free where it can't be bought");
    bool popOk = Readable(popGet, 5) && popGet[0] == 0xa1 && *(DWORD*)(popGet + 1) == 0x02edea10 + g_fmHwDelta && // mov eax, [its instance]
                  Readable(pop, 10) && !memcmp(pop, kPop, 6) &&
                 Readable(popDm, 10) && !memcmp(popDm, kPop, 6);
    if (popOk)
    {
        g_menuPopular = (MenuPopularFn)DetourCdecl(pop, 10, (void*)HookedMenuPopular);
        g_menuPopularDm = (MenuPopularFn)DetourCdecl(popDm, 10, (void*)HookedMenuPopularDm);
    }
    Log("room weapon filter: the buy menu hides what the filter leaves out%s",
        popOk ? ", the recommended set takes the filter's weapons" : "; the recommended set is the game's (client.dll isn't the expected one)");
}
