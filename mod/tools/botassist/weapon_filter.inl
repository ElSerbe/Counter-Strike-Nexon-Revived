// ---------------------------------------------------------------- the room's weapon filters
// The Extra Settings page's "Only these weapons" and "Banned weapons" (a player's suggestion, 2026-12-13): two of the host's weapon
// filters (the AI players page's) for everybody in the room. CSNZ_Server works out what they leave unsold
// (CWarbondManager::WeaponFilterMatch) and sends it with the match: /api/matchbots "weaponFilter" {banned: [item ids], none: bits of
// the slots with nothing left, 1 primary, 2 pistol, 4 melee, allowPrimary, allowSecondary, allowMelee: what "only these" has}.
// Kept to by RoomGradeOk: every purchase of people and bots (weapon_grades.inl), what botassist draws for the bots
// (RoomAllowsWeapon), Fight Yard's guns (modes/fight_yard.inl), the starting pistol in the modes where people buy (FilterFrame),
// and the buy menu: what the filter leaves out isn't on its lists, the recommended set takes the filter's weapons
// (weapon_filter_menu.inl).
// What a mode gives by itself (Gun Deathmatch's draws, supply boxes, heroes' weapons...) isn't touched.
static std::set<int> g_filterBanned;
static std::vector<int> g_filterPrimary, g_filterPistol, g_filterMelee;
static std::vector<int> g_filterEquipment; // what "only these" has of the Equipment's main weapons (equipment_guns.inl)
static int g_filterNone = 0;
static int g_filterVersion = 0; // one more at each SetRoomFilter (weapon_filter_menu.inl makes the buy menu's lists again)

static void SetRoomFilter(const std::string& json)
{
    g_filterBanned.clear();
    g_filterPrimary.clear();
    g_filterPistol.clear();
    g_filterMelee.clear();
    g_filterEquipment.clear();
    g_filterNone = 0;
    g_filterVersion++;
    size_t at = json.find("\"weaponFilter\":{");
    if (at == std::string::npos)
        return;
    size_t end = json.find('}', at);
    std::string obj = json.substr(at, end == std::string::npos ? std::string::npos : end - at + 1);
    for (int id : JsonInts(obj, "banned"))
        g_filterBanned.insert(id);
    g_filterPrimary = JsonInts(obj, "allowPrimary");
    g_filterPistol = JsonInts(obj, "allowSecondary");
    g_filterMelee = JsonInts(obj, "allowMelee");
    EqMerge(g_filterEquipment, JsonInts(obj, "allowEquipment"));
    g_filterNone = JsonInt(obj, "none", 0);
    if (!g_filterBanned.empty())
        Log("room weapon filter: %d weapons aren't sold in this match; only these: %d primaries, %d pistols (0: not limited, or none left), %d of the Equipment; "
            "slots with nothing left: %d (1 primary, 2 pistol, 4 melee)", (int)g_filterBanned.size(), (int)g_filterPrimary.size(),
            (int)g_filterPistol.size(), (int)g_filterEquipment.size(), g_filterNone);
}

// What a bot with nothing chosen draws its primary from: the bots' list, and what the room's "only these" has of the Equipment
static const std::vector<int>& AnyPrimary()
{
    static std::vector<int> all;
    static int version = -1;
    if (g_filterEquipment.empty())
        return cfg.primaries;
    if (version != g_filterVersion)
    {
        version = g_filterVersion;
        all = cfg.primaries;
        all.insert(all.end(), g_filterEquipment.begin(), g_filterEquipment.end());
    }
    return all;
}
