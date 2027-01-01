// The "Other" section of the mode list: modes made by a server plugin (AMX Mod X, mod/amxx) over one of the game's own modes.
// Which there are is in Bin\cstrike\addons\amxmodx\configs\modes.txt, a line each, so anybody can add theirs:
//     <plugin, without .amxx> | <number of the game's mode it's played over> | <name> | <what it is, in a sentence> | <picture> | <maps> | <rounds>
// (the picture is that of another of the game's modes, by its number; the maps, how the names of those it's for are: "surf_*",
// "jail_* jb_*"; the rounds, for a mode won by them: other_rounds.inl. All three can be left out)
//
// The create-room window's grid gets one more tile, "Other", at the end. It turns the page: the plugins' modes, and the way
// back. A mode whose sides are "ffa" has no plugin: it's the game's own with everybody against everybody. Choosing one sets the game's mode under it and tells the server (POST /api/othermodes), which keeps it as an option of the
// room that is made next (CSNZ_Server's othermodes.h; the room's Extra Settings page shows it too). When the host's match
// starts, the room's plugin goes to configs\plugins-mode.ini, which AMX Mod X reads besides plugins.ini, just before the
// map loads. AMX Mod X itself is loaded then if it wasn't (amxx.inl): who doesn't play these modes never has it.
struct OtherMode
{
    std::string id, name, help;
    int mode, picture;
    std::string maps, roundText, sides;
    int rounds[4]; // least, most, usual, step (zeros: won by the points of the game's mode)
};
static std::vector<OtherMode> g_otherModes; // read once, before the threads that use it start
static void OrRead(const std::string& text, int* rounds); // other_rounds.inl
static void OrChosen(int which);
static const int OTHER_TILE = 900, OTHER_BACK = 901, OTHER_FIRST = 902; // the tiles' numbers in the window (the game's modes are below)

static const DWORD GAMEUI_TILE_INIT = 0x102e33a0;    // an empty tile (thiscall entry)
static const DWORD GAMEUI_TILE_MAKE = 0x102e5cc0;    // its panels (thiscall window, entry, x, y, row of the table of modes, place)
static const DWORD GAMEUI_TILE_ADD = 0x102e68e0;     // into the window's vector (thiscall vector, entry)
static const DWORD GAMEUI_TILE_CLICK = 0x102e4930;   // the create-room window's (thiscall window, panel)
static const DWORD GAMEUI_MODE_ROWS = 0x10b7fad4;    // the table: first, last (ModeRow)
struct ModeRow
{
    int id;
    char name[64], icon[64], tip[128];
};
typedef void(__fastcall* TileInitFn)(void* entry, void*);
typedef void(__fastcall* TileMakeFn)(void* dlg, void*, void* entry, int x, int y, int row, int slot);
typedef void(__fastcall* TileAddFn)(void* vec, void*, void* entry);
typedef void(__fastcall* TileClickFn)(unsigned char* dlg, void*, void* panel);
static TileClickFn g_tileClick;

static std::string OmPath(const char* rest)
{
    char path[MAX_PATH] = "";
    GetModuleFileNameA(NULL, path, MAX_PATH);
    std::string s = path;
    return s.substr(0, s.find_last_of('\\') + 1) + "cstrike\\addons\\amxmodx\\" + rest;
}

static std::string OmTrim(const std::string& s)
{
    size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

static void OmReadFile(const std::string& file)
{
    std::ifstream f(file);
    std::string line;
    while (std::getline(f, line) && g_otherModes.size() < 60)
    {
        if (!line.compare(0, 3, "\xef\xbb\xbf"))
            line.erase(0, 3);
        std::string part[8];
        size_t from = 0;
        for (int i = 0; i < 8 && from != std::string::npos; i++)
        {
            size_t bar = i < 7 ? line.find('|', from) : std::string::npos;
            part[i] = OmTrim(line.substr(from, bar == std::string::npos ? std::string::npos : bar - from));
            from = bar == std::string::npos ? bar : bar + 1;
        }
        if (part[0].empty() || part[0][0] == ';' || part[0][0] == '/' || part[1].empty() || part[2].empty())
            continue;
        bool plain = part[0].size() <= 40;
        for (char c : part[0])
            plain = plain && (isalnum((unsigned char)c) || c == '_');
        if (!plain || (part[7] != "ffa" && GetFileAttributesA(OmPath(("plugins\\" + part[0] + ".amxx").c_str()).c_str()) == INVALID_FILE_ATTRIBUTES))
        {
            Log("Other modes: \"%s\" left out (%s)", part[2].c_str(), plain ? "its plugin isn't in the plugins folder" : "its plugin's name can only have letters, digits and _");
            continue;
        }
        g_otherModes.push_back({ part[0], part[2], part[3], atoi(part[1].c_str()), atoi((part[4].empty() ? part[1] : part[4]).c_str()), part[5], part[6], part[7], {} });
        OrRead(part[6], g_otherModes.back().rounds);
    }
}

// ours (modes.txt, new with each version) first, then the player's own (modes-<name>.txt)
static void OmRead()
{
    OmReadFile(OmPath("configs\\modes.txt"));
    WIN32_FIND_DATAA found;
    HANDLE h = FindFirstFileA(OmPath("configs\\modes-*.txt").c_str(), &found);
    if (h != INVALID_HANDLE_VALUE)
    {
        do
            OmReadFile(OmPath((std::string("configs\\") + found.cFileName).c_str()));
        while (FindNextFileA(h, &found));
        FindClose(h);
    }
    if (!g_otherModes.empty())
        Log("Other modes: %d", (int)g_otherModes.size());
}

static std::string OmJson(const std::string& s)
{
    std::string out = "\"";
    for (char c : s)
    {
        if (c == '"' || c == '\\')
            out += '\\';
        if ((unsigned char)c >= ' ')
            out += c;
    }
    return out + "\"";
}

static void OmTakeMaps(const std::string& reply); // other_maps.inl
static void OmShowMaps(int mode, int which);
static bool OmNoMaps(const std::string& id);

// the list, and what was clicked if anything was
static bool OmTell(const std::string* pick)
{
    std::string body = "{\"modes\":[", reply;
    for (size_t i = 0; i < g_otherModes.size(); i++)
        body += (i ? ",{\"id\":" : "{\"id\":") + OmJson(g_otherModes[i].id) + ",\"name\":" + OmJson(g_otherModes[i].name) + ",\"help\":" +
                OmJson(g_otherModes[i].help) + ",\"maps\":" + OmJson(g_otherModes[i].maps) + ",\"rounds\":" + OmJson(g_otherModes[i].roundText) + ",\"sides\":" + OmJson(g_otherModes[i].sides) + ",\"mode\":" + std::to_string(g_otherModes[i].mode) + "}";
    body += "]" + (pick ? ",\"pick\":" + OmJson(*pick) : std::string()) + "}";
    if (!HttpPost(L"/api/othermodes", body.c_str(), &reply) || reply.find("\"modes\"") == std::string::npos)
        return false;
    OmTakeMaps(reply);
    return true;
}

static DWORD WINAPI OmPickThread(LPVOID p)
{
    std::string* pick = (std::string*)p;
    if (!OmTell(pick))
        Log("Other modes: the server didn't take the mode that was chosen");
    delete pick;
    return 0;
}

static void OmPick(const std::string& id)
{
    CloseHandle(CreateThread(NULL, 0, OmPickThread, new std::string(id), 0, NULL));
}

static DWORD WINAPI OmListThread(LPVOID)
{
    for (int i = 0; i < 400 && !OmTell(nullptr); i++) // (taken once a character is logged in)
        Sleep(5000);
    return 0;
}

static void OmStart()
{
    OmRead();
    if (!g_otherModes.empty())
        CloseHandle(CreateThread(NULL, 0, OmListThread, NULL, 0, NULL));
}

// ---- the window

static void OmCopy(char* to, size_t size, const std::string& s)
{
    strncpy_s(to, size, s.c_str(), _TRUNCATE);
}

// one more tile like the game's, with our number
static bool OmAddTile(unsigned char* dlg, int x, int y, int number, int picture, int mode, std::string name, const std::string& tip)
{
    ModeRow** rows = (ModeRow**)(GAMEUI_MODE_ROWS + g_gameUiDelta);
    ModeRow row = {};
    for (int id : { mode, picture })
        for (ModeRow* r = rows[0]; r < rows[1]; r++)
            if (r->id == id && r->icon[0])
                row = *r;
    if (!row.icon[0])
        return false;
    for (size_t i = 0; (i = name.find('&', i)) != std::string::npos; i += 2)
        name.insert(i, 1, '&'); // (one alone marks a letter)
    OmCopy(row.name, sizeof(row.name), name);
    OmCopy(row.tip, sizeof(row.tip), tip);
    unsigned char entry[0x34];
    ((TileInitFn)(GAMEUI_TILE_INIT + g_gameUiDelta))(entry, nullptr);
    ModeRow* was[2] = { rows[0], rows[1] };
    rows[0] = &row; // the game makes a tile from the table's row: this one, just for it
    rows[1] = &row + 1;
    ((TileMakeFn)(GAMEUI_TILE_MAKE + g_gameUiDelta))(dlg, nullptr, entry, x, y, 0, 0);
    rows[0] = was[0];
    rows[1] = was[1];
    *(int*)entry = number;
    ((TileAddFn)(GAMEUI_TILE_ADD + g_gameUiDelta))(dlg + 0x1bc, nullptr, entry);
    return true;
}

// after the game made its tiles. Only the create-room window (vtable 0) has a room to give the mode to (+0x1c8)
static void OmAddTiles(unsigned char* dlg, int x, int y)
{
    if (g_otherModes.empty() || ModeVtableIndex(dlg) || !*(void**)(dlg + 0x1c8))
        return;
    int look = g_otherModes[0].mode;
    if (!OmAddTile(dlg, x, y, OTHER_TILE, 102, look, "Other", "More modes, made with plugins"))
        return;
    OmAddTile(dlg, x, y, OTHER_BACK, look, look, "< Back", "The game's modes");
    std::string without;
    for (size_t i = 0; i < g_otherModes.size(); i++)
        if (OmNoMaps(g_otherModes[i].id))
            without += (without.empty() ? "" : ", ") + g_otherModes[i].name;
        else
            OmAddTile(dlg, x, y, OTHER_FIRST + (int)i, g_otherModes[i].picture, g_otherModes[i].mode, g_otherModes[i].name, g_otherModes[i].help);
    static std::string told;
    if (without != told)
        Log("Other modes: no maps here for %s: not in the window (the launcher downloads the community's maps)", (told = without).empty() ? "none" : without.c_str());
}

static void ModeTurnPage(int view);
static void __fastcall OmClick(unsigned char* dlg, void*, void* panel)
{
    int* entry = nullptr;
    unsigned char* begin = *(unsigned char**)(dlg + 0x1bc);
    for (unsigned char* e = begin; panel && e < *(unsigned char**)(dlg + 0x1c0); e += 0x34)
        if (*(void**)(e + 0x20) == panel || *(void**)(e + 0x24) == panel)
            entry = (int*)e;
    int number = entry ? *entry : 0;
    if (number == OTHER_TILE || number == OTHER_BACK)
    {
        ModeTurnPage(number == OTHER_TILE ? 1 : 0);
        return;
    }
    size_t which = (size_t)(number - OTHER_FIRST);
    if (number < OTHER_FIRST || which >= g_otherModes.size())
    {
        if (entry && *(unsigned char*)(entry + 1) && !g_otherModes.empty())
        {
            OmPick(""); // one of the game's: no plugin
            OrChosen(-1);
            OmShowMaps(number, -1);
        }
        g_tileClick(dlg, nullptr, panel);
        return;
    }
    OmPick(g_otherModes[which].id);
    OrChosen((int)which);
    Log("Other modes: \"%s\" chosen (over mode %d)", g_otherModes[which].name.c_str(), g_otherModes[which].mode);
    OmShowMaps(g_otherModes[which].mode, (int)which);
    *entry = g_otherModes[which].mode; // the window takes the game's mode of this tile, and closes
    g_tileClick(dlg, nullptr, panel);
    if (*(unsigned char**)(dlg + 0x1bc) == begin)
        *entry = number;
}

static void OmHookWindow()
{
    unsigned char* fn = (unsigned char*)(GAMEUI_TILE_CLICK + g_gameUiDelta);
    static const unsigned char code[] = { 0x55, 0x8b, 0xec, 0x51, 0x53, 0x8b, 0x5d, 0x08 };
    if (g_otherModes.empty() || !Readable(fn, sizeof(code)) || fn[0] == 0xe9)
        return;
    if (memcmp(fn, code, sizeof(code)))
    {
        Log("Other modes: the mode window has unexpected code, no \"Other\" tile");
        g_otherModes.clear();
        return;
    }
    g_tileClick = (TileClickFn)DetourCdecl(fn, 5, (void*)OmClick);
}

// ---- the match

// the host's match is about to load its map (studio_base_map.inl's hook, the game's thread): which plugin it plays with
// the modes that hand out the weapons say it in this variable (own_weapons() of csnz_modes.inc): the bots don't buy then
static void OmReadGoals(); // other_goals.inl
static void OmForgetGoals();

// Everybody on one side: the match object's "both teams have had people" (+0x27c) also says whether it waits for the other team and
// whether its time counts (0x1141a300, 0x1141c100). It's set by hand once somebody has been playing for a while with nobody at all on
// the other side: before that, the game's own start is what brings everybody in (set too early, nobody appeared).
//
// With it set, the game gives the match to the side that is left as soon as the other has nobody (0x114117a0; in a deathmatch, to
// the last player: 0x11426de0): those two do nothing in such a mode, nor where the plugin says who is on which side (nobody is on
// one of them until its first round).
typedef void(__fastcall* OmLeftAloneFn)(void* rules, void*);
static OmLeftAloneFn g_omLeftAlone, g_omLastPlayer;
static bool g_omOneSided;
static std::string g_omSides; // who says the sides of this match (modes.txt); empty: the room does
static void __fastcall HookedOmLeftAlone(void* rules, void*)
{
    if (!g_omPlaying || (!g_omOneSided && g_omSides.empty()))
        g_omLeftAlone(rules, nullptr);
}
static void __fastcall HookedOmLastPlayer(void* rules, void*)
{
    if (!g_omPlaying || (!g_omOneSided && g_omSides.empty()))
        g_omLastPlayer(rules, nullptr);
}

// Half way to the limit of points Team Deathmatch changes everybody's side and swaps the two scores (0x1081b170, a state each frame: -1
// waiting for it). It asks the room for the limit, not the field that a mode of rounds takes away (match_rounds of csnz_modes.inc:
// a million), so after the third of seven rounds of Deathrun seven people had the traps and one had to run. The modes with points
// count on it (other_domination.sma).
typedef void(__fastcall* OmHalfWayFn)(void* half, void*);
static OmHalfWayFn g_omHalfWay;
static void __fastcall HookedOmHalfWay(void* half, void*)
{
    auto match = *(unsigned char**)(MP_CSO_RULES + g_mpDelta);
    if (*(int*)((unsigned char*)half + 4) == -1 && g_omPlaying && match && *(int*)(match + 0x4fc) >= 1000000)
        return;
    g_omHalfWay(half, nullptr);
}

static void OmHookHalfWay()
{
    unsigned char* half = (unsigned char*)(0x1081b170 + g_mpDelta);
    if (g_omHalfWay)
        return;
    if (Readable(half, 16) && !memcmp(half, "\x55\x8b\xec\x51\x53\x8b\xd9\x56\x57", 9))
        g_omHalfWay = (OmHalfWayFn)DetourCdecl(half, 9, (void*)HookedOmHalfWay);
    static bool told;
    if (!g_omHalfWay && !told)
    {
        told = true;
        Log("Other modes: the change of sides half way isn't where it was: the modes of rounds have it too");
    }
}

static bool OmHookOneSide()
{
    static int state;
    if (state)
        return state > 0;
    state = -1;
    unsigned char *left = (unsigned char*)(0x114117a0 + g_mpDelta), *last = (unsigned char*)(0x11426de0 + g_mpDelta);
    if (!Readable(left, 16) || !Readable(last, 16) || memcmp(left, "\x56\x8b\xf1\x8b\x0d", 5) || memcmp(last, "\x56\x57\x8b\xf9\x8b\x0d", 6))
    {
        Log("Other modes: the rules about an empty side aren't where they were: a match with one side only will wait for the other");
        return false;
    }
    g_omLeftAlone = (OmLeftAloneFn)DetourCdecl(left, 9, (void*)HookedOmLeftAlone);
    g_omLastPlayer = (OmLeftAloneFn)DetourCdecl(last, 10, (void*)HookedOmLastPlayer);
    state = g_omLeftAlone && g_omLastPlayer ? 1 : -1;
    return state > 0;
}

static void OmOneSide()
{
    static float since;
    static int level = -1;
    auto match = *(unsigned char**)(MP_CSO_RULES + g_mpDelta);
    g_omOneSided = g_CVarGetFloat("csnz_one_side") != 0;
    if (!g_omOneSided || !Readable(match, 0x280) || !OmHookOneSide() || match[0x27c])
        return;
    bool sides[3] = {}, alive = false;
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        if (!(F<int>(Vars(e), EV_FLAGS) & (FL_CLIENT | FL_FAKECLIENT)) || !PrivateOf(e))
            return;
        int t = TeamOf(e);
        if (t == 1 || t == 2)
            sides[t] = true, alive |= Alive(e);
    });
    if (!alive || (sides[1] && sides[2]) || level != g_nav.level || Now() < since)
    {
        level = g_nav.level;
        since = Now();
        return;
    }
    if (Now() - since < 12.0f)
        return;
    Log("Other modes: everybody is on one side, the match goes on without the other");
    match[0x27c] = 1;
}

// The game begins a match, putting everybody back at their start, the first time it looks and finds people on both sides. Where the
// plugin says who is on which side, the room's people are on one of them until its first round, and the game looks when somebody
// dies: three seconds after the first death of the match everybody was back at the start, in the middle of the round (Deathrun, the
// AI players on their way through deathrun_crash_egypt). So it's begun as soon as somebody plays, while they wait for that first
// round (csnz_rounds.inc waits for longer than those three seconds). Only marked as begun, its time limit never came.
static void OmBegun()
{
    if (g_omSides.empty())
        return;
    auto match = *(unsigned char**)(MP_CSO_RULES + g_mpDelta);
    if (!Readable(match, 0x538) || match[0x534])
        return;
    int alive = 0;
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        if ((F<int>(Vars(e), EV_FLAGS) & (FL_CLIENT | FL_FAKECLIENT)) && PrivateOf(e) && (TeamOf(e) == 1 || TeamOf(e) == 2))
            alive += Alive(e);
    });
    if (!alive)
        return;
    bool begun = OmHookOneSide() && ZSRiftStart(match);
    Log("Other modes: the match %s, the mode says who is on which side (%d playing)", begun ? "begins in three seconds" : "couldn't be begun", alive);
    if (!begun)
        match[0x534] = 1;
}

// The last round has been played and the plugin asks for the end (match_ends of csnz_modes.inc): the time is over. But the game looks at
// the time only in a match that has begun, with people on both sides at least once: with everybody on one, it went on for ever.
static void OmEnds()
{
    static DWORD since;
    auto match = *(unsigned char**)(MP_CSO_RULES + g_mpDelta);
    if (!Readable(match, 0x500) || match[0x27c] || *(int*)(match + 0x4fc) < 1000000 || g_CVarGetFloat("mp_timelimit") != 1.0f)
    {
        since = 0;
        return;
    }
    if (!since)
        since = GetTickCount() | 1;
    if ((int)(GetTickCount() - since) < 6000 || !OmHookOneSide())
        return;
    since = 0;
    match[0x27c] = 1;
    Log("Other modes: the last round of a match with one side only: it ends");
}

static void OmFrame()
{
    static DWORD next;
    if (!g_omPlaying || !g_CVarGetFloat || !g_CVarGetString || (int)(GetTickCount() - next) < 0)
        return;
    next = GetTickCount() + 300;
    OmReadGoals();
    bool own = g_CVarGetFloat("csnz_own_weapons") != 0;
    if (own && !g_omWeapons)
        Log("Other modes: the plugin gives the weapons, the AI players don't buy");
    g_omWeapons = own;
    OmHookHalfWay();
    OmOneSide();
    OmBegun();
    OmEnds();
}

static void OmBeforeMap()
{
    if (g_otherModes.empty())
        return;
    std::string json = HttpGet(L"/api/matchbots"), id = JsonStr(json, "plugin");
    const OtherMode* m = nullptr;
    for (auto& o : g_otherModes)
        if (o.id == id && o.mode == JsonInt(json, "mode", -1))
            m = &o;
    if (!m && (!id.empty() || json.empty()))
        Log("Other modes: no plugin for this match (the room's: \"%s\", mode %d, %d bytes)", id.c_str(), JsonInt(json, "mode", -1), (int)json.size());
    if (m && m->sides == "ffa") // (the game's own mode without its teams: no plugin. modes/gun_deathmatch_ffa.inl)
    {
        Log("Other modes: this match plays \"%s\"", m->name.c_str());
        m = nullptr;
    }
    static bool written = false;
    g_omPlaying = m != nullptr;
    g_omId = m ? m->id : "";
    g_omSides = m ? m->sides : "";
    g_omWeapons = false;
    OmForgetGoals();
    if (!m && !written && !g_amxOn)
        return;
    written = true;
    std::ofstream f(OmPath("configs\\plugins-mode.ini"), std::ios::binary | std::ios::trunc);
    f << "; written by the game before each match: the plugin of the mode chosen in the \"Other\" section\r\n";
    if (m)
        f << m->id << ".amxx\r\n";
    f.close();
    if (!m)
        return;
    Log("Other modes: this match plays \"%s\"", m->name.c_str());
    if (!g_amxOn)
        AmxAttachNow();
}
