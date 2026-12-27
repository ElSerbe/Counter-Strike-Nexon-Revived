// ---------------------------------------------------------------- the Equipment's main weapons in the AI players' hands (#373)
// Item.csv's category 6 mixes two things: grenades, mines and turrets, and weapons that take the primary's place (Arbalest, Ripper,
// Heaven Splitter, Salamander, M32, RPG-7...). The bots' list (botassist_weapons.txt) had neither, so a filter with the Arbalest in
// it left them with any other gun, and with every primary deselected too. Now the list has the ones of the primary's slot, as
// category 6 (read from its always renewed copy, botassist_weapon_database.txt: an update keeps the player's own list): a bot buys
// one when its room player, its weapon filter or the room's "Only these weapons" says so. A bot with nothing chosen draws among the pistols' to machine guns' pages, as before.
// How they get close enough with the short ones: close_guns.inl. By hand: bot_give.inl.
static bool MainGun(int category) { return category >= 2 && category <= 6; }

static std::set<int> g_eqMains; // the list's category 6: filled once, read from the thread that reads the room too

// what a filter has of them goes with its primaries; "None" alone among the primaries was about those: these are its primaries now
static void EqMerge(std::vector<int>& primaries, const std::vector<int>& equipment)
{
    std::vector<int> mains;
    for (int id : equipment)
        if (g_eqMains.count(id))
            mains.push_back(id);
    if (mains.empty())
        return;
    if (std::all_of(primaries.begin(), primaries.end(), [](int x) { return x == -1; }))
        primaries.clear();
    primaries.insert(primaries.end(), mains.begin(), mains.end());
}
