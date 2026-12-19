// botassist: a navigation mesh for each Studio map. Included by botassist.cpp (one translation unit), before LoadNav.
//
// Every Studio map loads as "vxl_empty" (an empty .bsp; the blocks come from the map's .vxl, hw.dll's CVoxelWorld), so
// one name would give them all the same mesh. Their files in Bin\botassist_nav go by the map's own id instead:
// studio_<id>.nav, .links, .poi, .rides, like any other map's. The id is the Studio slot's, the same on every PC that
// has the map, and this PC's server knows it for the room the host started (/api/matchbots "studio", room.cpp
// g_LastMatchStudio). The launcher's Navigation mesh editor (mod\web\nav, vxl.js) makes those meshes from the blocks:
// 40 units each, block (0, 0, 0) at -7680 -7680 -3840.
// Asked when the game reads the map's mesh (nav_tools.inl HookedLoadFile) and when botassist sees a new match (LoadNav).
static std::string HttpGet(const wchar_t* path);
static std::string JsonStr(const std::string& obj, const char* key);

static std::string g_studioId;
static bool g_studioAsked;

static std::string g_studioBase; // the game's map this PC's match loaded under a Studio map's blocks (studio_base_map.inl), else empty

static bool StudioMapName(const std::string& map)
{
    return !_strnicmp(map.c_str(), "vxl_", 4) || (!g_studioBase.empty() && !_stricmp(map.c_str(), g_studioBase.c_str()));
}

static void StudioAsk()
{
    std::string id = JsonStr(HttpGet(L"/api/matchbots"), "studio");
    // (it goes into file names)
    bool ok = !id.empty() && id.size() <= 48;
    for (char c : id)
        ok = ok && (isalnum((unsigned char)c) || c == '_' || c == '-');
    if (!ok)
        id.clear();
    if (id != g_studioId || !g_studioAsked)
        Log(id.empty() ? "Studio map: the server gave no id for it, its mesh would be vxl_empty's%s" : "Studio map %s: its files in botassist_nav are studio_%s.*",
            id.c_str(), id.c_str());
    g_studioId = id;
    g_studioAsked = true;
}

// the name a map's files in botassist_nav go by: its own, or studio_<id> for a Studio map
static std::string NavNameOf(const std::string& map, bool ask = false)
{
    if (!StudioMapName(map))
        return map;
    if (ask || !g_studioAsked)
        StudioAsk();
    if (g_studioId.empty())
        return map;
    // blocks over one of the game's maps: that map's mesh until this Studio map has its own
    if (!g_studioBase.empty() && GetFileAttributesA((std::string(g_dir) + "botassist_nav\\studio_" + g_studioId + ".nav").c_str()) == INVALID_FILE_ATTRIBUTES)
        return map;
    return "studio_" + g_studioId;
}
