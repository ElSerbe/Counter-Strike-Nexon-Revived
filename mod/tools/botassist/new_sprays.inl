// ---------------------------------------------------------------- the sprays of Nexon's last updates (Data/newcso.nar)
// The game reads its sprays' pictures from every spray\*.wad its file system finds, once, when it starts (hw.dll 0x023e3970).
// That search may not see an archive mounted by us, so ours are handed over after it. Handing one over twice does no harm: a
// picture with a name it has takes its place. The game closes itself when it can't open one (0x023e3690), so each is
// tried first. The rest of a spray is in resource/spray.csv (new_content.inl, NC_TABLES).
static const char* const NSP_WADS[] = { "spray/buffclass26s3.wad", "spray/buffclass26s4.wad", "spray/buffclasspass26s3ctspray.wad", "spray/frostbiteexspray.wad",
                                        "spray/p26s2spray.wad", "spray/pass26s2spray.wad", "spray/pass26s3spray.wad", "spray/y27shopitem_spray.wad" };
// The game's own archives of 2025 and 2026 (Idol Miho, Valley of Paradise, SD Gracia...: 34 sprays with a sound and no picture, #377):
// they are in its packs, which that search doesn't list (an archive opens by name, no pack tells its names), so these names were found
// by trying the sprays' own (2026-12-28). Muine's and Rock, Paper and Scissors 2 aren't in it under any name tried: NSP_DRAWN.
static const char* const NSP_GAME_WADS[] = { "spray/y25s3spray.wad", "spray/buffclass25s3.wad", "spray/heartbear.wad", "spray/bfmark.wad", "spray/request.wad",
                                             "spray/survmark.wad", "spray/soulreaper.wad", "spray/buffclass25s4.wad", "spray/sweetkiller.wad", "spray/chn17th.wad",
                                             "spray/2025lucky.wad", "spray/domshispray.wad", "spray/newyear2026.wad", "spray/surprise.wad", "spray/y26s1spray.wad",
                                             "spray/buffclass26s1.wad", "spray/dimecrack.wad", "spray/divineex.wad", "spray/buffclass26s2.wad", "spray/y26danospray.wad" };

typedef void(__cdecl* NspEachFn)(const char* file, const char* pathID);
typedef void(__cdecl* NspFindFn)(const char* folder, const char* pattern, int deep, NspEachFn each, const char* pathID);
static NspFindFn g_nspFind = nullptr;

// the ones with no archive: their picture is made from their drawing (drawn_sprays.inl). { drawing, name of the picture }
#include "drawn_sprays.inl"
static const char* const NSP_DRAWN[][2] = {
    { "muine_a_spray", "HHQ_muine_a" },   { "muine_b_spray", "HHQ_muine_b" },   { "muine_01_spray", "HHQ_muine_01" }, { "muine_03_spray", "HHQ_muine_03" },
    { "muine_15_spray", "HHQ_muine_15" }, { "muine_16_spray", "HHQ_muine_16" }, { "muine_17_spray", "HHQ_muine_17" }, { "muine_18_spray", "HHQ_muine_18" },
    { "muine_19_spray", "HHQ_muine_19" }, { "muine_20_spray", "HHQ_muine_20" }, { "muine_21_spray", "HHQ_muine_21" }, { "muine_22_spray", "HHQ_muine_22" },
    { "muine_23_spray", "HHQ_muine_23" }, { "muine_24_spray", "HHQ_muine_24" }, { "muine_25_spray", "HHQ_muine_25" }, { "muine_26_spray", "HHQ_muine_26" },
    { "rockspray2", "HHQ_rock2" },        { "paperspray2", "HHQ_paper2" },      { "scissorsspray2", "HHQ_scissors2" } };
static const int NSP_DRAWNS = sizeof(NSP_DRAWN) / sizeof(*NSP_DRAWN);
static std::vector<unsigned char> g_nspDrawn[NSP_DRAWNS]; // (kept: the game reads each picture again when it's first sprayed)

static std::string NspDrawnName(int i)
{
    return std::string("spray/csnzr_") + NSP_DRAWN[i][0] + ".wad";
}
static const std::vector<unsigned char>* NspDrawn(const char* name)
{
    if (!name || _strnicmp(name, "spray", 5) || _strnicmp(name + 6, "csnzr_", 6))
        return nullptr;
    for (int i = 0; i < NSP_DRAWNS; i++)
        if (!g_nspDrawn[i].empty() && !_stricmp(name + 6, NspDrawnName(i).c_str() + 6))
            return &g_nspDrawn[i];
    return nullptr;
}

static std::vector<unsigned char> NspRead(const char* name, unsigned int most)
{
    std::vector<unsigned char> file;
    void* h = g_fsSelf && g_fsOpen ? HookedFsOpenForward(g_fsSelf, name) : nullptr;
    if (!h)
        return file;
    unsigned int size = ((FsSizeFn)(*(void***)g_fsSelf)[0x44 / 4])(g_fsSelf, nullptr, h);
    if (size && size <= most)
        file.resize(size);
    if (!file.empty() && g_fsRead(g_fsSelf, nullptr, file.data(), (int)size, h) != (int)size)
        file.clear();
    g_fsClose(g_fsSelf, nullptr, h);
    return file;
}

static int NspDraw(NspEachFn each, const char* pathID)
{
    int n = 0;
    if (!g_fsRead || !g_fsClose || NspRead(NSP_CARRIER, NSD_SIZE).size() != NSD_SIZE)
        return 0;
    for (int i = 0; i < NSP_DRAWNS; i++)
    {
        if (g_nspDrawn[i].empty() && !WadFromDrawing(NspRead((std::string("logos/") + NSP_DRAWN[i][0] + ".tga").c_str(), 1 << 16), NSP_DRAWN[i][1], g_nspDrawn[i]))
            continue;
        each(NspDrawnName(i).c_str(), pathID);
        n++;
    }
    return n;
}

static bool NspIsOurs(const char* name)
{
    if (!name || _strnicmp(name, "spray", 5) || (name[5] != '/' && name[5] != '\\'))
        return false;
    for (const char* w : NSP_GAME_WADS)
        if (!_stricmp(name + 6, w + 6))
            return true;
    if (!g_ncTables)
        return false;
    for (const char* w : NSP_WADS)
        if (!_stricmp(name + 6, w + 6))
            return true;
    return false;
}

// what the game's own search finds is passed on and noted: an archive isn't read twice
static NspEachFn g_nspEach = nullptr;
static std::vector<std::string> g_nspFound;
static void __cdecl NspEach(const char* file, const char* pathID)
{
    if (file)
        g_nspFound.push_back(file);
    g_nspEach(file, pathID);
}

static bool g_nspAsked = false; // the game has read its sprays with us here

static void __cdecl HookedNspFind(const char* folder, const char* pattern, int deep, NspEachFn each, const char* pathID)
{
    if (!folder || !pattern || !each || strcmp(folder, "spray") || strcmp(pattern, "*.wad"))
    {
        g_nspFind(folder, pattern, deep, each, pathID);
        return;
    }
    g_nspAsked = true;
    g_nspEach = each;
    g_nspFound.clear();
    g_nspFind(folder, pattern, deep, NspEach, pathID);
    auto read = [&](const char* w) {
        for (const std::string& f : g_nspFound)
            if (f.size() >= 6 && !_stricmp(f.c_str() + f.find_last_of("/\\") + 1, w + 6))
                return 0;
        if (!GameFileExists(w)) // (opened with any path: NspIsOurs in FsOpenRemapped)
            return 0;
        each(w, pathID);
        return 1;
    };
    int own = 0, n = 0;
    for (const char* w : NSP_GAME_WADS)
        own += read(w);
    for (const char* w : NSP_WADS)
        n += g_ncTables ? read(w) : 0;
    int drawn = NspDraw(each, pathID);
    Log("new sprays: the game found %d archives, %d more of its own read (of %d), %d made from their drawings (of %d) and %d of Nexon's last updates (of %d)", (int)g_nspFound.size(), own,
        (int)(sizeof(NSP_GAME_WADS) / sizeof(*NSP_GAME_WADS)), drawn, NSP_DRAWNS, n, (int)(sizeof(NSP_WADS) / sizeof(*NSP_WADS)));
}

static void InstallNewSprays()
{
    HMODULE hw = GetModuleHandleA("hw.dll");
    static const unsigned char code[] = { 0x53, 0x8b, 0xdc, 0x83, 0xec, 0x08, 0x83, 0xe4, 0xf0, 0x83, 0xc4, 0x04, 0x55 };
    if (!hw || g_nspFind)
        return;
    unsigned char* fn = (unsigned char*)(0x023ef6f0 + NchDelta(hw));
    if (Readable(fn, sizeof(code)) && !memcmp(fn, code, sizeof(code)))
        g_nspFind = (NspFindFn)DetourCdecl(fn, 6, (void*)HookedNspFind);
    if (!g_nspFind)
        Log("new sprays: hw.dll isn't the expected one, their pictures are left out");
}

// The game reads its marks and sprays once, as it starts, and sometimes before we see the files it opens: then neither its own 2025
// and 2026 sprays nor our bullet holes were there for the whole session. So with the first picture that is loaded after that (the main
// thread, no map yet), it's told to read them again, which it does as the first time: it lets go of the old list first.
static void NspReadAgain()
{
    static const DWORD READ_ALL = 0x023e3970, LIST = 0x031bf3dc;
    static const unsigned char code[] = { 0x55, 0x8b, 0xec, 0x83, 0xec };
    static bool done = false;
    HMODULE hw = done ? nullptr : GetModuleHandleA("hw.dll");
    if (!hw || !*(void**)(LIST + NchDelta(hw)))
        return; // (not read yet)
    done = true;
    unsigned char* fn = (unsigned char*)(READ_ALL + NchDelta(hw));
    if (g_nspAsked || !g_nspFind || !Readable(fn, sizeof(code)) || memcmp(fn, code, sizeof(code)))
        return;
    ((void(__cdecl*)())fn)();
    Log("new sprays: the game had read its sprays before we were there: read again");
}
