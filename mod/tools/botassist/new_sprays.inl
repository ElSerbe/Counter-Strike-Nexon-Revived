// ---------------------------------------------------------------- the sprays of Nexon's last updates (Data/newcso.nar)
// The game reads its sprays' pictures from every spray\*.wad its file system finds, once, when it starts (hw.dll 0x023e3970).
// That search may not see an archive mounted by us, so ours are handed over after it. Handing one over twice does no harm: a
// picture with a name it has takes its place. The game closes itself when it can't open one (0x023e3690), so each is
// tried first. The rest of a spray is in resource/spray.csv (new_content.inl, NC_TABLES).
static const char* const NSP_WADS[] = { "spray/buffclass26s3.wad", "spray/buffclass26s4.wad", "spray/buffclasspass26s3ctspray.wad", "spray/frostbiteexspray.wad",
                                        "spray/p26s2spray.wad", "spray/pass26s2spray.wad", "spray/pass26s3spray.wad", "spray/y27shopitem_spray.wad" };
typedef void(__cdecl* NspEachFn)(const char* file, const char* pathID);
typedef void(__cdecl* NspFindFn)(const char* folder, const char* pattern, int deep, NspEachFn each, const char* pathID);
static NspFindFn g_nspFind = nullptr;

static bool NspIsOurs(const char* name)
{
    if (!name || !g_ncTables || _strnicmp(name, "spray", 5))
        return false;
    for (const char* w : NSP_WADS)
        if (!_stricmp(name + 6, w + 6) && (name[5] == '/' || name[5] == '\\'))
            return true;
    return false;
}

static void __cdecl HookedNspFind(const char* folder, const char* pattern, int deep, NspEachFn each, const char* pathID)
{
    g_nspFind(folder, pattern, deep, each, pathID);
    if (!folder || !pattern || !each || strcmp(folder, "spray") || strcmp(pattern, "*.wad"))
        return;
    int n = 0;
    for (const char* w : NSP_WADS)
        if (GameFileExists(w)) // (opened with any path: NspIsOurs in FsOpenRemapped)
        {
            each(w, pathID);
            n++;
        }
    Log("new sprays: %d of %d archives read", n, (int)(sizeof(NSP_WADS) / sizeof(*NSP_WADS)));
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
