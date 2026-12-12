// The room's weapon type (CRoomSettings::weaponRestrict: "Knife match", "AWP match"...; dm_moonlight, dm_champ, awp_ruin,
// awp_greesia and dm_trainfactory bring their own, user 2026-12-12). botassist's purchases keep to it (RoomAllowsWeapon); the
// game's own bots also buy by themselves, by the bot_allow_* cvars: in the modes where people buy (0-5) those follow the type,
// and go back to what they were in any other room.
static std::map<std::string, std::string> g_typeCvars; // name -> its value before
static void RoomTypeFrame()
{
    static float nextAt = 0;
    float now = Now();
    if (now < nextAt && nextAt - now < 2.0f)
        return;
    nextAt = now + 1.0f;
    static const struct { const char* name; int types[3]; } ALLOW[] = { // the types that leave it on
        { "bot_allow_pistols", { 3, 4, 7 } }, { "bot_allow_snipers", { 3, 7, 0 } }, { "bot_allow_shotguns", { 13, 0, 0 } },
        { "bot_allow_grenades", { 8, 0, 0 } }, { "bot_allow_sub_machine_guns", { 0, 0, 0 } }, { "bot_allow_rifles", { 0, 0, 0 } },
        { "bot_allow_machine_guns", { 0, 0, 0 } }, { "bot_allow_shield", { 0, 0, 0 } } };
    int mode = GameMode(), type = (int)g_roomWeaponType;
    bool one = mode >= 0 && mode <= 5 && (type == 3 || type == 4 || type == 5 || type == 7 || type == 8 || type == 13);
    for (auto& c : ALLOW)
    {
        bool off = one && type != c.types[0] && type != c.types[1] && type != c.types[2];
        auto it = g_typeCvars.find(c.name);
        if (off && it == g_typeCvars.end())
        {
            const char* was = g_CVarGetString(c.name);
            if (!was || !*was || !strcmp(was, "0"))
                continue;
            g_typeCvars[c.name] = was;
            SetCvar(c.name, "0");
        }
        else if (!off && it != g_typeCvars.end())
        {
            std::string was = it->second;
            g_typeCvars.erase(it);
            SetCvar(c.name, was.c_str());
        }
    }
}
