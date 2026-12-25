// ---------------------------------------------------------------- the zombie modes' weapons in every mode (the room's Extra Settings)
// The Nata Knife, the Hammer, the Flame Grenade and the Holy Water Grenades are sold in the zombie modes only (user,
// 2026-12-13: they should be in the other modes too). The rule isn't in a game file: hw.dll has two tables of its own in
// .rdata, the melee weapons (0x02bf5ab8 to 0x02bf6f30, 40 bytes each) and the equipment (0x02bf56a0 to 0x02bf5ac0,
// 48 bytes each). An entry: +0 index, +4 in-game weapon id, +8 item id, +0x10 / +0x14 the modes it's sold in (bit n:
// mode n), +0x18 more flags. The buy menu manager (IGBuyMenuMgr, weapon_filter_menu.inl) keeps pointers to the entries
// (FUN_025439e0, FUN_02543ca0), and its weapon state (+0x50, 0x02542fd0) asks FUN_0254a480 (melee) / FUN_0254a2a0
// (equipment): the room's mode (manager + 8) not in the entry's bits gives 3, the weapon greyed. mp.dll asks the same
// state before a purchase, so the bits decide for the menus, the purchases and the bots' buys.
//
// Read from the game's hw.dll: the zombie weapons have bits 9, 11, 13, 14, 15, 24, 41, 45, 48, 54, 55, 58 (Nata Knife 164,
// Hammer 176, the three Holy Water Grenades 394, 8136, 9357), or the same without 15 and 48 (Nata Knife "d" 462, Flame
// Grenade 215). The other entries without every bit belong to one mode's own play (Beast, Manhunt, Standalone, Zombie
// Scenario's 420; Flashbang, Smoke Grenade, night vision and the defuser are left out of the zombie modes) and are
// left alone.
//
// Those bits weren't enough (#342): the modes without a weapon table of their own (0-7, team deathmatch...) take who may buy each weapon
// from hw.dll's general one ([0x03f23fc8], 0x387 rows of 48 bytes: +0 in-game weapon id, +0x28 / +0x2c the teams or characters, seven
// bits each, all ones: everybody). The Nata Knife, the Hammer and the Holy Water Grenades have none there, so they stayed grey for
// everyone and only the Flame Grenade could be bought. With the option on they're for everybody too.
//
// With the option on (the default, and what a PC without the room's options gets: a guest's menu shows them too), those
// entries get every bit; off, their own bits again. The menus' lists are made again at the next menu.
static const DWORD HW_ZW_MELEE = 0x02bf5ab8, HW_ZW_MELEE_END = 0x02bf6f30, HW_ZW_MELEE_SIZE = 40;
static const DWORD HW_ZW_EQUIP = 0x02bf56a0, HW_ZW_EQUIP_END = 0x02bf5ac0, HW_ZW_EQUIP_SIZE = 48;
static const int ZW_ITEMS[] = { 164, 176, 462, 215, 394, 8136, 9357 };
static const DWORD HW_ZW_WHO = 0x03f23fc8, HW_ZW_WHO_ROWS = 0x387, HW_ZW_WHO_SIZE = 48;

struct ZwEntry
{
    DWORD* modes; // the entry's two mode words
    DWORD lo, hi; // the game's own
    int item, weapon;
};
static std::vector<ZwEntry> g_zw;
static DWORD* g_zwRows = nullptr;
static std::vector<DWORD*> g_zwWho; // the general table's "nobody" of those weapons
static HMODULE g_zwHw = NULL;
static int g_zwOn = -1; // what the entries have now (-1: the game's, never changed)

static void ZwFind(DWORD delta)
{
    g_zw.clear();
    struct Table { DWORD from, to, size, idLo, idHi; } tables[] = {
        { HW_ZW_MELEE, HW_ZW_MELEE_END, HW_ZW_MELEE_SIZE, 4000, 4999 },
        { HW_ZW_EQUIP, HW_ZW_EQUIP_END, HW_ZW_EQUIP_SIZE, 2000, 2999 },
    };
    for (auto& t : tables)
        for (DWORD a = t.from + delta; a + 0x18 <= t.to + delta; a += t.size)
        {
            DWORD* e = (DWORD*)a;
            if (!Readable(e, 0x18))
                return;
            if (e[1] < t.idLo || e[1] > t.idHi) // (not a table of weapon entries: another hw.dll)
                return;
            int item = (int)e[2];
            if (std::find(std::begin(ZW_ITEMS), std::end(ZW_ITEMS), item) == std::end(ZW_ITEMS))
                continue;
            if (e[4] == 0xffffffff && e[5] == 0xffffffff)
                continue; // (sold everywhere already)
            g_zw.push_back({ e + 4, e[4], e[5], item, (int)e[1] });
        }
}

// the general table is made in memory while the game starts, later than this looks for the first time
static bool ZwFindWho(DWORD delta)
{
    DWORD* rows = *(DWORD**)(HW_ZW_WHO + delta);
    if (rows == g_zwRows)
        return false;
    g_zwRows = rows;
    g_zwWho.clear();
    if (!Readable(rows, HW_ZW_WHO_ROWS * HW_ZW_WHO_SIZE))
        return false;
    for (DWORD i = 0; i < HW_ZW_WHO_ROWS; i++)
    {
        DWORD* r = rows + i * (HW_ZW_WHO_SIZE / 4);
        for (auto& z : g_zw)
            if ((int)r[0] == z.weapon && !r[10] && !r[11])
                g_zwWho.push_back(r + 10);
    }
    return !g_zwWho.empty();
}

static void ZombieWeaponsTick()
{
    HMODULE hw = GetModuleHandleA("hw.dll");
    if (!hw)
        return;
    if (hw != g_zwHw)
    {
        g_zwHw = hw;
        g_zwOn = -1;
        __try
        {
            ZwFind((DWORD)hw - HW_IMAGE_BASE);
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            g_zw.clear();
        }
        if (g_zw.size() != sizeof(ZW_ITEMS) / sizeof(ZW_ITEMS[0]))
            Log("zombie weapons: %d of the %d zombie mode weapons found in hw.dll's tables%s", (int)g_zw.size(),
                (int)(sizeof(ZW_ITEMS) / sizeof(ZW_ITEMS[0])), g_zw.empty() ? ": they stay in the zombie modes" : "");
    }
    if (g_zw.empty())
        return;
    int want = g_roomOpts.zombieWeapons ? 1 : 0;
    bool more = false;
    __try
    {
        more = ZwFindWho((DWORD)hw - HW_IMAGE_BASE);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        g_zwWho.clear();
    }
    if (more ? !want : want == g_zwOn || (g_zwOn == -1 && !want))
        return;
    int changed = 0;
    for (auto& z : g_zw)
    {
        DWORD old;
        if (!VirtualProtect(z.modes, 8, PAGE_READWRITE, &old))
            continue;
        z.modes[0] = want ? 0xffffffff : z.lo;
        z.modes[1] = want ? 0xffffffff : z.hi;
        VirtualProtect(z.modes, 8, old, &old);
        changed++;
    }
    for (DWORD* who : g_zwWho)
    {
        DWORD old;
        if (!VirtualProtect(who, 8, PAGE_READWRITE, &old))
            continue;
        who[0] = who[1] = want ? 0xffffffff : 0;
        VirtualProtect(who, 8, old, &old);
    }
    g_zwOn = want;
    // the menus' lists made again when they next open (weapon_filter_menu.inl: +0x38 does nothing for the team they're for)
    __try
    {
        void* mgr = *(void**)(HW_BUYMENU_MGR + (DWORD)hw - HW_IMAGE_BASE);
        if (mgr && Readable((char*)mgr + HW_BM_MADE_FOR, 4))
            *(int*)((char*)mgr + HW_BM_MADE_FOR) = -1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
    Log("zombie weapons: %d weapons (Nata Knife, Hammer, Flame and Holy Water Grenades; %d were for nobody) %s", changed, (int)g_zwWho.size(),
        want ? "can be bought in every mode" : "back to the zombie modes only");
}
