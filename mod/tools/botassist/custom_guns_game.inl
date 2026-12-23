// ---------------------------------------------------------------- custom guns on any weapon of the game (mods, #289)
// A mod's gun can ride on a weapon of the game that isn't a classic one ("carrier": "janus7", its name in Item.csv): the game does
// everything that weapon does (the Janus' second form, the Thanatos' scythe), and the mod changes its models, name, damage,
// magazine... as with the classics. What's different:
//   - the game's item comes with the mod's own in csnzmods/items.json (mod_items.inl, "base"), so a gun like this has to be one of
//     the launcher's items. In the hand it's found by its number in the match (weapon +0xe4, the item's InGameID: so in the code of
//     447 of the 670 looked at; a few of the later ones have another) or by its class (weapon_<the item's name>, all but some 25);
//     if it's neither, by what the purchase has just put in the slot (CgGameBought);
//   - some change their models while they're used: only the ones it's drawn with are replaced, the others stay the game's;
//   - no "shot": holding the attacks back is only known to work with the classics. An "altShot" takes the right button from the weapon
//     before the game sees it (CgTakeButton, ahead of the player's PreThink), whatever the weapon does with it;
//   - what it fires that flies by itself (rockets, blades) hits with the game's damage: "damage" is for its bullets.
//   - every melee weapon is a weapon_knife with the number 29, and every explosive grenade a weapon_hegrenade: which one it is, only the
//     player says (+0x2194, +0x219c). So those are known by the item the game gives for them (CgGameItemOf), and buying one with the
//     game's own of the same kind in hand only marks it. The plain knife isn't one of these: its attacks are the mod's (custom_weapons.inl).
// Untested in game (2026-12-22).
static const int CG_SPECIAL = 7; // g_cgGroups
static const int CG_KNIFE = 29, CG_HEGRENADE = 4; // their numbers in the match

static int MiNumberOf(const std::string& id);
static int MiBaseOf(const std::string& id); // mod_items.inl

// which of the Vipers a weapon_frostbite is (viper_looks.inl)
static int FvLookOf(void* weapon)
{
    const CgTag* t = CgTagOf(CgEdict((unsigned char*)weapon));
    return !t ? 0 : t->id == "frostbiteex" ? 1 : t->id == "frostbiteexle" ? 2 : 0;
}

// ---- "settings": the numbers a special weapon's code reads from its own table (<weapon>_prop, found at weapon + SF_WPN_PROP), those a
// mod's weapon has different. By their offset there: 56 bytes each, their names are in the comments of <weapon>_fixes.inl
static const CgDef* CgSettingsOf(void* weapon)
{
    const CgTag* t = weapon && !g_cgTags.empty() ? CgTagOf(CgEdict((unsigned char*)weapon)) : nullptr;
    if (t && !t->id.empty())
        for (const CgDef& g : g_cgDefs)
            if (g.base.id == t->id)
                return g.settings.empty() ? nullptr : &g;
    return nullptr;
}

static bool CgSetting(void* weapon, int offset, float* v)
{
    if (const CgDef* g = CgSettingsOf(weapon))
        for (auto& s : g->settings)
            if (s.first == offset)
            {
                *v = s.second;
                return true;
            }
    return false;
}

// the same for the game's own code: the table, which every weapon of the kind shares, has them only while this one's attack runs
static void CgSettingsOn(void* weapon, bool on)
{
    static std::vector<std::pair<float*, float>> before;
    if (!on)
    {
        for (auto& b : before)
            *b.first = b.second;
        before.clear();
        return;
    }
    const CgDef* g = CgSettingsOf(weapon);
    unsigned char* prop = g && Readable((unsigned char*)weapon + SF_WPN_PROP, 4) ? *(unsigned char**)((unsigned char*)weapon + SF_WPN_PROP) : nullptr;
    if (!prop || !before.empty())
        return;
    for (auto& s : g->settings)
        if (SfPropUsable(prop + s.first))
        {
            float* at = *(float**)(prop + s.first + 0x1c);
            before.push_back({ at, *at });
            *at = s.second;
        }
}

// the game's item that a melee weapon or a grenade is in its owner's hands (0: it can't be told)
static int CgGameItemOf(unsigned char* weapon)
{
    typedef int(__fastcall * ItemOfFn)(void* player, void* edx, int weapon);
    static const unsigned char code[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x08 };
    ItemOfFn itemOf = (ItemOfFn)(MP_ITEM_OF_WEAPON + g_mpDelta);
    unsigned char* p = weapon && Readable(weapon, 0x180) ? *(unsigned char**)(weapon + WPN_PLAYER) : nullptr;
    int number = p ? *(int*)(weapon + CG_WPN_ID) : 0;
    if (!p || (number != CG_KNIFE && number != CG_HEGRENADE) || !Readable(p, 0x21a0) || !Readable((void*)itemOf, sizeof(code)) || memcmp((void*)itemOf, code, sizeof(code)))
        return 0;
    return itemOf(p, nullptr, number) & 0xffff;
}

// ---- the right button of a special weapon with an "altShot"
static const DWORD MP_PRE_THINK = 0x114c5f20; // thiscall, no arguments
typedef void(__fastcall* CgPreThinkFn)(void* player, void* edx);
static CgPreThinkFn g_cgPreThink;

static void CgTakeButton(void* player)
{
    __try
    {
        unsigned char* pev = CgOn() ? *(unsigned char**)((unsigned char*)player + 8) : nullptr;
        void* e = pev ? *(void**)(pev + EV_CONTAINING_ENTITY) : nullptr;
        int i = e ? CwIndex(e) : 0;
        if (i < 1 || i > 64)
            return;
        CgPlayer& s = g_cgPlayers[i];
        if (s.def < 0 || s.def >= (int)g_cgDefs.size() || !g_cgDefs[s.def].shot[1] || !g_cgCarriers[g_cgDefs[s.def].carrier].weapon ||
            ItemHandle((unsigned char*)player + PLAYER_ACTIVE_ITEM) != s.weapon)
            return;
        int& buttons = F<int>(pev, CW_EV_BUTTON);
        s.raw = buttons;
        s.rawAt = Now();
        buttons &= ~CW_IN_ATTACK2;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

static void __fastcall HookedCgPreThink(void* player, void* edx)
{
    CgTakeButton(player);
    g_cgPreThink(player, edx);
}

// goes in with the first of those guns
static void CgHookButtons()
{
    static DWORD done = 0;
    if (done == g_mpDelta + 1)
        return;
    bool any = false;
    for (auto& g : g_cgDefs)
        any |= g.shot[1] && g_cgCarriers[g.carrier].weapon;
    if (!any)
        return;
    done = g_mpDelta + 1;
    static const unsigned char code[] = { 0x55, 0x8b, 0xec, 0x6a, 0xff, 0x68 }; // the first five are whole instructions
    unsigned char* fn = (unsigned char*)(MP_PRE_THINK + g_mpDelta);
    bool ok = Readable(fn, sizeof(code)) && !memcmp(fn, code, sizeof(code));
    if (ok)
        g_cgPreThink = (CgPreThinkFn)DetourCdecl(fn, 5, (void*)HookedCgPreThink);
    Log("custom guns: the right button of the special weapons with an \"altShot\" is %s", ok && g_cgPreThink ? "the mod's" : "still the weapon's: mp.dll isn't the expected one");
}

static int CgGameCarrier(const std::string& name)
{
    if (name.empty() || name.size() > 40 || name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-") != std::string::npos || g_cgCarriers.size() >= 1000)
        return -1;
    CgCarrier c = { CwIntern(name), CwIntern("weapon_" + name), 0, 1, CG_SPECIAL, "", "", -1 };
    g_cgCarriers.push_back(c);
    return (int)g_cgCarriers.size() - 1;
}

// The class that makes it. Seven guns' isn't their item's name (buffak: weapon_buffak47; buffm4: weapon_buffm4a1; scar, xm8...): the
// shortest of mp.dll's classes that starts with it. Until one had been bought, cw_give made nothing.
static const char* CgGameClass(const char* cls)
{
    char* mp = (char*)GetModuleHandleA("mp.dll");
    if (!mp || GetProcAddress((HMODULE)mp, cls))
        return cls;
    auto* nt = (IMAGE_NT_HEADERS*)(mp + ((IMAGE_DOS_HEADER*)mp)->e_lfanew);
    DWORD at = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT].VirtualAddress;
    if (!at)
        return cls;
    auto* ex = (IMAGE_EXPORT_DIRECTORY*)(mp + at);
    const DWORD* names = (const DWORD*)(mp + ex->AddressOfNames);
    const char* best = nullptr;
    size_t n = strlen(cls);
    for (DWORD i = 0; i < ex->NumberOfNames; i++)
    {
        const char* name = mp + names[i];
        if (!_strnicmp(name, cls, n) && (!best || strlen(name) < strlen(best)))
            best = name;
    }
    return best ? CwIntern(best) : cls; // (mp.dll is loaded again with each match)
}

// at the map's start: which weapon it is. False: not on this map
static bool CgGameReady(const CgDef& g)
{
    CgCarrier& c = g_cgCarriers[g.carrier];
    if (c.weapon >= 0)
        return true;
    int item = MiBaseOf(g.base.id), weapon = 0, category = 0;
    if (item <= 0 || !MiGameItem(item, weapon, category) || weapon <= 0 || !((category >= 1 && category <= 6 && weapon < 2000) || (category == 6 && weapon > 2006 && weapon < 3000) || category == 11))
    {
        Log("custom guns: '%s' (%s): its carrier '%s' isn't a gun of the game (item %d, weapon %d, kind %d): left out", g.base.id.c_str(), g.base.mod.c_str(), c.name,
            item, weapon, category);
        return false;
    }
    c.item = item;
    c.slot = category == 1 ? 2 : category == 11 ? 3 : weapon > 2000 ? 4 : 1;
    if (c.slot >= 3)
        c.cls = c.slot == 3 ? "weapon_knife" : "weapon_hegrenade";
    else
        c.cls = CgGameClass(c.cls);
    c.weapon = weapon;
    Log("custom guns: '%s' works like the game's %s (item %d, weapon %d, slot %d)", g.base.id.c_str(), c.name, item, weapon, c.slot);
    return true;
}

// its class as the game has it (a few aren't their item's name)
static void CgGameDrawn(void* e, int carrier)
{
    std::string cls = SlotClass(e, g_cgCarriers[carrier].slot);
    unsigned char* held = ItemHandle((unsigned char*)PrivateOf(e) + PLAYER_ITEMS + 16 * g_cgCarriers[carrier].slot);
    if (!cls.empty() && CgIsCarrier(held, carrier) && cls != g_cgCarriers[carrier].cls)
        g_cgCarriers[carrier].cls = CwIntern(cls);
}

// after a purchase: what's in its slot now, when it isn't known as the carrier's
static void CgGameBought(void* e, int carrier, unsigned char* before)
{
    CgCarrier& c = g_cgCarriers[carrier];
    unsigned char* now = ItemHandle((unsigned char*)PrivateOf(e) + PLAYER_ITEMS + 16 * c.slot);
    if (c.weapon <= 0 || c.slot >= 3 || !now || now == before || CgHeld(e, carrier))
        return;
    std::string cls = SlotClass(e, c.slot);
    Log("custom guns: the game's %s is a %s, number %d (%d in its item)", c.name, cls.c_str(), *(int*)(now + CG_WPN_ID), c.weapon);
    if (!cls.empty())
        c.cls = CwIntern(cls);
}

// whether ours goes in place of the model the game has just put in the hand
static bool CgGameModel(unsigned char* w, const CgDef& g, const char* model, char kind)
{
    const CgCarrier& c = g_cgCarriers[g.carrier];
    CgTag* tag = c.weapon ? CgTagOf(CgEdict(w)) : nullptr;
    if (!tag)
        return true;
    std::string& main = kind == 'v' ? tag->view : tag->third;
    if (main.empty() || !_stricmp(model, (std::string("models/") + kind + "_" + c.name + ".mdl").c_str()))
        main = model;
    return !_stricmp(model, main.c_str());
}
