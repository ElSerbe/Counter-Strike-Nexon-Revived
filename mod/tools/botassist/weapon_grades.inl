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

// whether that purchase isn't allowed here
static bool GradeRefuses(void* player, const char* cmd)
{
    __try
    {
        if ((!g_roomOpts.noTopWeapons && g_filterBanned.empty()) || !cmd || !player || ((unsigned char*)player)[0x18b4])
            return false;
        int item = GradeItemOf(cmd);
        if (item <= 0 || RoomGradeOk(item))
            return false;
        // (texts written in mp.dll itself are the mode giving a weapon: in its read-only image; the typed commands aren't)
        MEMORY_BASIC_INFORMATION m;
        if (VirtualQuery(cmd, &m, sizeof(m)) && m.Type == MEM_IMAGE && !(m.Protect & (PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READWRITE)))
            return false;
        unsigned char* pev = *(unsigned char**)((unsigned char*)player + 8);
        void* edict = pev ? *(void**)(pev + EV_CONTAINING_ENTITY) : nullptr;
        bool filter = g_filterBanned.count(item) != 0;
        if (edict && IsHuman(edict))
            ShPrint(edict, filter ? "This room's weapon filter doesn't allow that weapon" : "This room doesn't allow Unique, Transcendence or Epic weapons");
        static int reports = 0;
        if (reports++ < 40)
            Log("room options: '%s' can't buy %s (%s)", edict ? String(F<int>(Vars(edict), EV_NETNAME)) : "?", cmd, filter ? "the room's weapon filter" : "a high-grade weapon");
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}
static int __cdecl HookedBuyItem(void* player, const char* cmd)
{
    return GradeRefuses(player, cmd) ? 0 : g_buyItem(player, cmd);
}

// the item id of the pistol somebody carries, 0: none
static int FilterPistolOf(void* e)
{
    __try
    {
        unsigned char* pl = (unsigned char*)PrivateOf(e);
        unsigned char* it = pl ? ItemHandle(pl + PLAYER_ITEMS + 16 * 2) : nullptr;
        return it ? *(int*)(it + 0xe4) : 0;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

// the detour goes in with the first room that has the option
static void GradeHookFrame()
{
    static DWORD done = 0;
    if (done == g_mpDelta + 1 || (!g_roomOpts.noTopWeapons && g_filterBanned.empty()))
        return;
    done = g_mpDelta + 1;
    unsigned char* fn = (unsigned char*)(MP_BUY_ITEM + g_mpDelta);
    const unsigned char code[] = { 0x55, 0x8b, 0xec, 0x6a, 0xff, 0x68 }; // push ebp; mov ebp, esp; push -1; push imm32
    if (!Readable(fn, 10) || memcmp(fn, code, sizeof(code)))
    {
        Log("room options: the buy function has unexpected code: the room's banned weapons can be bought");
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
        int id = FilterPistolOf(e);
        if (id <= 0 || !g_filterBanned.count(id))
            continue;
        std::string had = SlotClass(e, 2);
        bool gone = FreeSlot(e, 2);
        static int reports = 0;
        if (reports++ < 40)
            Log("room weapon filter: '%s' starts without %s (item %d)%s", String(F<int>(Vars(e), EV_NETNAME)), had.c_str(), id, gone ? "" : " - it stayed");
    }
}
