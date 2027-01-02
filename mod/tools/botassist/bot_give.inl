// ---------------------------------------------------------------- console: bot_give
// bot_give <weapon or item id> [name] puts a weapon in the AI players' hands (all of them, or one), like "give" does in
// the player's. For trying how they do with it
static void CmdBotGive()
{
    if (!DebugConsoleTarget(true))
        return;
    const char *a = g_CmdArgv(1), *who = g_CmdArgv(2);
    std::string name = a ? a : "";
    for (auto& ch : name)
        ch = (char)tolower(ch);
    if (!name.compare(0, 7, "weapon_"))
        name.erase(0, 7);
    int item = atoi(name.c_str());
    for (auto& w : cfg.weaponModel)
        if (!item && w.second == "models/p_" + name + ".mdl")
            item = w.first;
    if (!cfg.weaponModel.count(item))
    {
        Con("Usage: bot_give <weapon> [AI player's name]: ak47, chainsaw... or an item's id. Not a weapon the AI players can carry: '%s'\n", name.c_str());
        return;
    }
    int given = 0;
    for (int i = 1; void* e = i <= 32 ? SfPlayerAt(i) : nullptr; i++)
        if (Alive(e) && (F<int>(Vars(e), EV_FLAGS) & FL_FAKECLIENT))
        {
            const char* n = String(F<int>(Vars(e), EV_NETNAME));
            if (who && *who && (!n || _stricmp(n, who)))
                continue;
            if (!GiveRoomPrimary(e, item))
                continue;
            BotState& st = StateFor(e); // (and it keeps it: it would buy its own again)
            st.loadoutPrimary = item;
            st.nextLoadoutCheck = 0;
            given++;
        }
    Con("bot_give: item %d (%s) for %d AI players\n", item, cfg.weaponModel[item].c_str(), given);
}
