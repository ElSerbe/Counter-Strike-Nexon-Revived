// botassist: the running match seen from the navigation mesh editor (the launcher's More > Navigation mesh editor, launcher/NavEditor.cs,
// mod/web/nav). Included by botassist.cpp after nav_tools.inl. Only while the editor is open with its Live button on: it keeps
// Bin\botassist_nav\_editor fresh, and this looks at that file's date once a second and does nothing else without it.
//   - Bin\botassist_nav\_where.txt: the map's name, then "me|bot team x y z" for everyone alive, three times a second.
//   - the map's .nav, .navtxt, .rides, .links or .poi saved meanwhile: read again at once, for botassist's bots. The game's own AI keeps the mesh
//     it loaded with the map until the next one.
static const ULONGLONG NAVLIVE_OPEN = 10ULL * 10000000ULL; // the editor is there: _editor touched in the last 10 s (FILETIME units)

static ULONGLONG NavLiveDate(const std::string& path)
{
    WIN32_FILE_ATTRIBUTE_DATA d;
    if (!GetFileAttributesExA(path.c_str(), GetFileExInfoStandard, &d))
        return 0;
    return ((ULONGLONG)d.ftLastWriteTime.dwHighDateTime << 32) | d.ftLastWriteTime.dwLowDateTime;
}

static void NavLiveReload(const std::string& map)
{
    Log("navigation mesh of %s changed in the editor: reading it again", map.c_str());
    // everything kept per area or link (ladders, blocked links, hurt zones, gone floors, the modes' own lists) is made again, as in a new match
    EnterCriticalSection(&g_clockLock);
    g_levels++;
    LeaveCriticalSection(&g_clockLock);
    g_nav.map.clear();
    LoadNav();
    for (auto& b : g_bots)
    {
        b.path.clear();
        b.pathFlags.clear();
        b.pathIndex = 0;
        b.nextRepath = 0;
        b.jumpLink = -1;
        b.onLink = b.exitDone = 0;
        b.climbing = false;
        b.linkHoldUntil = b.rideUntil = 0;
    }
}

static void NavLiveFrame()
{
    static DWORD nextLook = 0, nextWrite = 0;
    static bool open = false;
    static std::string seenMap;
    static ULONGLONG seen[5];
    DWORD now = GetTickCount();
    if ((int)(now - nextLook) >= 0)
    {
        nextLook = now + 1000;
        FILETIME t;
        GetSystemTimeAsFileTime(&t);
        ULONGLONG clock = ((ULONGLONG)t.dwHighDateTime << 32) | t.dwLowDateTime, date = NavLiveDate(NavToolsDir() + "_editor");
        bool was = open;
        open = date && clock < date + NAVLIVE_OPEN;
        std::string map = CurrentMap();
        if (open && !map.empty() && g_gen.state == GEN_OFF)
        {
            static const char* const kinds[5] = { ".nav", ".navtxt", ".rides", ".links", ".poi" };
            ULONGLONG dates[5];
            bool changed = false;
            for (int i = 0; i < 5; i++)
            {
                dates[i] = NavLiveDate(NavToolsDir() + map + kinds[i]);
                changed |= dates[i] != seen[i];
            }
            bool known = was && map == seenMap;
            memcpy(seen, dates, sizeof(seen));
            seenMap = map;
            // (a file saved from the console, wp_add or bot_nav_save, is read again too: the same thing)
            if (known && changed && g_nav.ok)
                NavLiveReload(map);
        }
    }
    if (!open || (int)(now - nextWrite) < 0 || g_edictToVars < 0)
        return;
    nextWrite = now + 330;
    std::string map = CurrentMap();
    if (map.empty())
        return;
    std::string out = map + "\n";
    auto entOf = (EntityOfIndexFn)((void**)(MP_ENGFUNCS + g_mpDelta))[ENG_PENTITYOFENTINDEX];
    int maxClients = *(int*)((DWORD)*g_pGlobals + GV_MAXCLIENTS);
    void* me = YourEdict();
    for (int i = 1; i <= maxClients && i <= 64; i++)
    {
        void* e = entOf(i);
        if (!e || !PrivateOf(e) || !Alive(e))
            continue;
        V3 p = Origin(e);
        char line[96];
        snprintf(line, sizeof(line), "%s %d %.0f %.0f %.0f\n", e == me ? "me" : "bot", TeamOf(e), p.x, p.y, p.z);
        out += line;
    }
    // written whole under another name: the launcher never reads half of it
    std::string path = NavToolsDir() + "_where.txt", temp = path + ".new";
    FILE* f = fopen(temp.c_str(), "wb");
    if (!f)
        return;
    fwrite(out.data(), 1, out.size(), f);
    fclose(f);
    MoveFileExA(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
}
