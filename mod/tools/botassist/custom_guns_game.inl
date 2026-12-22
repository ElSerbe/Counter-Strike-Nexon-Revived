// ---------------------------------------------------------------- custom guns on any weapon of the game (mods, #289)
// A mod's gun can ride on a weapon of the game that isn't a classic one ("carrier": "janus7", its name in Item.csv): the game does
// everything that weapon does (the Janus' second form, the Thanatos' scythe), and the mod changes its models, name, damage,
// magazine... as with the classics. What's different:
//   - the game's item comes with the mod's own in csnzmods/items.json (mod_items.inl, "base"), so a gun like this has to be one of
//     the launcher's items. In the hand it's found by its number in the match (weapon +0xe4, the item's InGameID: so in the code of
//     447 of the 670 looked at; a few of the later ones have another) or by its class (weapon_<the item's name>, all but some 25);
//     if it's neither, by what the purchase has just put in the slot (CgGameBought);
//   - some change their models while they're used: only the ones it's drawn with are replaced, the others stay the game's;
//   - no "shot"/"altShot": holding the attacks back is only known to work with the classics;
//   - what it fires that flies by itself (rockets, blades) hits with the game's damage: "damage" is for its bullets.
// Melee weapons and grenades aren't in: every melee has the same number, and so do the mods' knives (custom_weapons.inl).
// Untested in game (2026-12-22).
static const int CG_SPECIAL = 7; // g_cgGroups

static int MiNumberOf(const std::string& id);
static int MiBaseOf(const std::string& id); // mod_items.inl

static int CgGameCarrier(const std::string& name)
{
    if (name.empty() || name.size() > 40 || name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-") != std::string::npos || g_cgCarriers.size() >= 1000)
        return -1;
    CgCarrier c = { CwIntern(name), CwIntern("weapon_" + name), 0, 1, CG_SPECIAL, "", "", -1 };
    g_cgCarriers.push_back(c);
    return (int)g_cgCarriers.size() - 1;
}

// at the map's start: which weapon it is. False: not on this map
static bool CgGameReady(const CgDef& g)
{
    CgCarrier& c = g_cgCarriers[g.carrier];
    if (c.weapon >= 0)
        return true;
    int item = MiBaseOf(g.base.id), weapon = 0, category = 0;
    if (item <= 0 || !MiGameItem(item, weapon, category) || weapon <= 0 || weapon >= 2000 || category < 1 || category > 6)
    {
        Log("custom guns: '%s' (%s): its carrier '%s' isn't a gun of the game (item %d, weapon %d, kind %d): left out", g.base.id.c_str(), g.base.mod.c_str(), c.name,
            item, weapon, category);
        return false;
    }
    c.item = item;
    c.slot = category == 1 ? 2 : 1;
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
    if (c.weapon <= 0 || !now || now == before || CgHeld(e, carrier))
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
