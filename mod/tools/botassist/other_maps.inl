// The window of maps for a mode of the "Other" section that is for some maps only (other_modes.inl: the last field of its line,
// "surf_*"). The server knows the maps' files and tells their numbers (/api/othermodes).
//
// GameUI has a table with the column of MapList for each mode (0x109753c8, 61 numbers), and asks that list for the cell of each
// map: vfunc +0x3c (column, row, bool*) and +0x34 (column, row, int*), thiscall. While such a mode is chosen, the game's mode
// under it points to a column of ours (OM_COLUMN and up, that the game doesn't have): those two are answered with the maps of
// the mode, and everything else goes to the game's own. A mode for any map gets the game's own list without the maps of those
// others (a flag can't be taken in a jail with its cells shut).
static const DWORD GAMEUI_MODE_COLUMNS = 0x109753c8, GAMEUI_MAP_LIST = 0x10b8d04c;
static const int OM_COLUMN = 5000, OM_GAME_MODES = 61;
typedef bool(__fastcall* OmCellFn)(void* table, void*, int column, int row, void* out);
static OmCellFn g_omCellInt, g_omCellBool;
static std::map<std::string, std::set<int>> g_omMaps; // plugin -> its maps' numbers
static std::mutex g_omMapsLock;                       // (the answer comes in another thread)
static int g_omColumns[OM_GAME_MODES];                // the game's own
static bool g_omColumnsRead;
static int g_omShown = -1;                            // of ours, the one whose maps are shown now

// {"maps":{"other_surf":[440,441]},...}
static void OmTakeMaps(const std::string& reply)
{
    size_t at = reply.find("\"maps\":{");
    while (at != std::string::npos && at + 8 < reply.size() && reply[at + 8] == '{' && reply.compare(at + 9, 1, "\"") && reply[at + 9] != '}')
        at = reply.find("\"maps\":{", at + 1);
    if (at == std::string::npos)
        return;
    std::lock_guard<std::mutex> lock(g_omMapsLock);
    for (auto& m : g_otherModes)
    {
        size_t p = m.maps.empty() ? std::string::npos : reply.find("\"" + m.id + "\":[", at);
        if (p == std::string::npos)
            continue;
        std::set<int> ids;
        for (const char* s = reply.c_str() + p + m.id.size() + 4; *s && *s != ']';)
        {
            if (*s >= '0' && *s <= '9')
                ids.insert((int)strtol(s, (char**)&s, 10));
            else
                s++;
        }
        g_omMaps[m.id] = ids;
    }
}

// The mode's maps aren't here (the community's haven't been downloaded): over the game's own maps there'd be nothing to play
static bool OmNoMaps(const std::string& id)
{
    std::lock_guard<std::mutex> lock(g_omMapsLock);
    auto it = g_omMaps.find(id);
    return it != g_omMaps.end() && it->second.empty();
}

// 1: a map of the mode, 0: not, -1: whatever the game says
static int OmMapFits(int column, void* table, int row)
{
    int id = 0;
    if (!g_omCellInt(table, nullptr, 0, row, &id))
        return 0;
    std::lock_guard<std::mutex> lock(g_omMapsLock);
    size_t which = (size_t)(column - OM_COLUMN);
    if (which >= g_otherModes.size())
        return 0;
    if (!g_otherModes[which].maps.empty())
    {
        auto it = g_omMaps.find(g_otherModes[which].id);
        return it != g_omMaps.end() && it->second.count(id);
    }
    for (auto& m : g_omMaps)
        if (m.second.count(id))
            return 0;
    return -1;
}

// the game's own column of the mode under one of ours
static int OmGameColumn(int column)
{
    int mode = g_otherModes[column - OM_COLUMN].mode;
    return mode >= 0 && mode < OM_GAME_MODES ? g_omColumns[mode] : 0;
}

static bool __fastcall HookedOmCellInt(void* table, void*, int column, int row, void* out)
{
    if (column < OM_COLUMN || column >= OM_COLUMN + 100)
        return g_omCellInt(table, nullptr, column, row, out);
    int fits = OmMapFits(column, table, row);
    if (fits < 0)
        return g_omCellInt(table, nullptr, OmGameColumn(column), row, out);
    *(int*)out = fits;
    return true;
}

static bool __fastcall HookedOmCellBool(void* table, void*, int column, int row, void* out)
{
    if (column < OM_COLUMN || column >= OM_COLUMN + 100)
        return g_omCellBool(table, nullptr, column, row, out);
    int fits = OmMapFits(column, table, row);
    if (fits < 0)
        return g_omCellBool(table, nullptr, OmGameColumn(column), row, out);
    *(char*)out = (char)fits;
    return true;
}

// While the maps are those of one of ours, whether the room is still for it (or was left, or its mode changed in Extra Settings)
static DWORD WINAPI OmMapsThread(LPVOID)
{
    for (int which = g_omShown; which >= 0; which = g_omShown)
    {
        Sleep(3000);
        std::string reply = HttpGet(L"/api/othermodes");
        size_t at = reply.find("\"now\":\"");
        if (which != g_omShown || at == std::string::npos)
            continue;
        std::string now = reply.substr(at + 7, reply.find('"', at + 7) - at - 7);
        if (now != g_otherModes[which].id)
            OmShowMaps(g_otherModes[which].mode, -1);
    }
    return 0;
}

// a mode was chosen in the window: the game's number, and which of ours it is over it (-1: the game's own)
static void OmShowMaps(int mode, int which)
{
    int* columns = (int*)(GAMEUI_MODE_COLUMNS + g_gameUiDelta);
    void** table = *(void***)(GAMEUI_MAP_LIST + g_gameUiDelta);
    if (mode < 0 || mode >= OM_GAME_MODES || !Readable(columns, sizeof(g_omColumns)) || !Readable(table, 4))
        return;
    if (!g_omColumnsRead)
    {
        memcpy(g_omColumns, columns, sizeof(g_omColumns));
        g_omColumnsRead = true;
    }
    size_t maps = 0;
    if (which >= 0)
    {
        std::lock_guard<std::mutex> lock(g_omMapsLock);
        for (auto& m : g_omMaps)
            if (g_otherModes[which].maps.empty() || m.first == g_otherModes[which].id)
                maps += m.second.size();
    }
    if (maps && !g_omCellInt)
    {
        void** cells = (void**)*table;
        if (!Readable(cells + 0x34 / 4, 12))
            return;
        g_omCellInt = (OmCellFn)cells[0x34 / 4];
        g_omCellBool = (OmCellFn)cells[0x3c / 4];
        PatchSlot(cells + 0x34 / 4, (void*)HookedOmCellInt);
        PatchSlot(cells + 0x3c / 4, (void*)HookedOmCellBool);
    }
    int column = maps ? OM_COLUMN + which : g_omColumns[mode];
    if (columns[mode] != column)
    {
        DWORD old;
        VirtualProtect(&columns[mode], 4, PAGE_READWRITE, &old);
        columns[mode] = column;
        VirtualProtect(&columns[mode], 4, old, &old);
        bool watched = g_omShown >= 0;
        g_omShown = maps ? which : -1;
        if (maps && !watched)
            CloseHandle(CreateThread(NULL, 0, OmMapsThread, NULL, 0, NULL));
        if (which >= 0)
            Log(g_otherModes[which].maps.empty() ? "Other modes: %d maps of other modes left out for \"%s\"" : "Other modes: %d maps for \"%s\"",
                (int)maps, g_otherModes[which].name.c_str());
    }
}
