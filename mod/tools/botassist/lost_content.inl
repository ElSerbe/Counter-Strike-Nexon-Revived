// ---------------------------------------------------------------- lost content (Data/lostcso.nar)
// Files the game no longer has (Attack on Titan's map, titans, knife, sounds: https://archive.org/details/lost-cso-content).
// Nexon's file system reads no loose files (a file in <game>/cstrike/ isn't found), only .nar archives, so the launcher
// builds <game>/Data/lostcso.nar from the downloaded zip (gen_lost_content.py: virtual folder /lostcso/). botassist
// mounts it the way hw.dll mounts its own: AddNar(nar, "/lostcso/") (vtable +0xe0), then <game>/lostcso as a "GAME"
// search path (+0x10, after the game's folders: the game's own files win). Checked with nartool (NAR_EXTRA).
// Done from the first file opened through the hook (the game's thread, after hw.dll set up its folders), once.
static volatile LONG g_lostMounted = 0;

// 0 done, else the exception code (no C++ objects here: __try)
static DWORD NarMountCalls(void* fs, const char* nar, const char* as, const char* dir)
{
    void** vt = *(void***)fs;
    typedef void(__fastcall * Str2Fn)(void*, void*, const char*, const char*);
    __try
    {
        ((Str2Fn)vt[0xe0 / 4])(fs, nullptr, nar, as);
        ((Str2Fn)vt[0x10 / 4])(fs, nullptr, dir, "GAME");
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return GetExceptionCode();
    }
    return 0;
}

static void MountLostContent(void* fs)
{
    if (InterlockedCompareExchange(&g_lostMounted, 1, 0) != 0)
        return;
    std::string root = g_dir; // ...\Bin\ -> the game folder
    while (!root.empty() && (root.back() == '\\' || root.back() == '/'))
        root.pop_back();
    size_t cut = root.find_last_of("\\/");
    if (cut == std::string::npos)
        return;
    root.resize(cut);
    std::string nar = root + "\\Data\\lostcso.nar";
    if (GetFileAttributesA(nar.c_str()) == INVALID_FILE_ATTRIBUTES)
    {
        Log("lost content: Data\\lostcso.nar isn't there (the launcher makes it): Attack on Titan's files are missing");
        return;
    }
    std::string dir = root + "\\lostcso";
    if (DWORD code = NarMountCalls(fs, nar.c_str(), "/lostcso/", dir.c_str()))
    {
        Log("lost content: mounting Data\\lostcso.nar crashed (0x%08lX)", code);
        return;
    }
    Log("lost content: Data\\lostcso.nar mounted as /lostcso/");
}
