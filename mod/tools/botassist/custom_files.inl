// ---------------------------------------------------------------- the player's own music and maps (issue #240)
// Every folder in <game>\Mods is a mod, laid out as the game's own files: maps, models, sound, sprites, gfx, music, and
// mod.json (its name, its weapons: custom_weapons.inl). A folder whose name starts with "_" or "." is left out.
// Music: the game plays its MP3s from Bin by name (hw.dll 0x0232fcc0: the file system's slot +0x40 says whether the file
// is there, +0x88 gives its path on disk). Both slots are answered for the mods' files:
//   music\<track>.mp3       instead of the game's <track>.mp3 (CSOnline, Zombi_Ambience, Scenario_Normal...)
//   music\<track>\*.mp3     one of them at random each time that track starts
//   music\Lobby\*.mp3       the same for the lobby's themes
// Several mods with songs for the same track: all of them take turns. The game's files aren't touched; the folders are
// read again each time a track starts.
// The rest (maps, models, sounds...): the launcher packs it into Data\custommods.nar (launcher/Mods.cs), mounted as
// /custommods/ after the game's folders, like the lost content's (lost_content.inl): the game's own files win. A mod that wants
// to change one of the game's says so in mod.json ("replace": { "models/v_ak47.mdl": "models/mods/x/v_ak47.mdl" }); the launcher
// gathers them in csnzmods/replace.json and the file system's Open gives the mod's instead (g_fileSwaps, model_aliases.inl).
typedef int(__fastcall* FsMp3ThereFn)(void*, void*, const char*);
typedef const char*(__fastcall* FsLocalPathFn)(void*, void*, const char*, char*, int);
static FsMp3ThereFn g_fsThere = nullptr;
static FsLocalPathFn g_fsLocalPath = nullptr;
static volatile LONG g_customMounted = 0;
static std::unordered_map<std::string, std::string> g_fileSwaps; // the game's file -> the mod's. Filled once, before g_fileSwapsRead
static volatile LONG g_fileSwapsRead = 0;
static void ReadFileSwaps(); // custom_weapons.inl (it has the reader)

static std::string GameRootDir()
{
    std::string root = g_dir; // ...\Bin\ -> the game folder
    while (!root.empty() && (root.back() == '\\' || root.back() == '/'))
        root.pop_back();
    size_t cut = root.find_last_of("\\/");
    return cut == std::string::npos ? std::string() : root.substr(0, cut);
}

// where the launcher keeps the player's mods (launcher/ModsFolder.cs): it leaves the folder's path in
// Bin\botassist_mods_folder.txt, UTF-8. <game>\Mods without it.
static const std::string& ModsRootDir()
{
    static const std::string root = [] {
        std::string own = GameRootDir() + "\\Mods";
        FILE* f = nullptr;
        if (fopen_s(&f, (std::string(g_dir) + "botassist_mods_folder.txt").c_str(), "rb") || !f)
            return own;
        char utf8[1200] = "";
        size_t n = fread(utf8, 1, sizeof(utf8) - 1, f);
        fclose(f);
        while (n && (utf8[n - 1] == '\r' || utf8[n - 1] == '\n' || utf8[n - 1] == ' ' || utf8[n - 1] == '\\'))
            utf8[--n] = 0;
        wchar_t wide[MAX_PATH], brief[MAX_PATH];
        if (!n || !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8, -1, wide, MAX_PATH))
            return own;
        char path[MAX_PATH * 2];
        BOOL lost = FALSE;
        if (WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, wide, -1, path, sizeof(path), nullptr, &lost) && !lost)
            return std::string(path);
        // letters this Windows' code page doesn't have: the folder's short name
        DWORD k = GetShortPathNameW(wide, brief, MAX_PATH);
        lost = FALSE;
        if (k && k < MAX_PATH && WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, brief, -1, path, sizeof(path), nullptr, &lost) && !lost)
            return std::string(path);
        Log("mods: their folder's path has letters the game can't open: keep them in the game's folder (launcher > Mods > Mods folder)");
        return own;
    }();
    return root;
}

// whether a folder of the Mods folder is in use: the ones turned off start with "_", but for those that are on for this session
// only (a room's, launcher/SessionMods.cs), listed in Bin\botassist_mods_session.txt, one a line
static bool ModFolderOn(const char* name)
{
    if (name[0] != '.' && name[0] != '_')
        return true;
    static const std::string session = [] {
        std::string all = "\n";
        FILE* f = nullptr;
        if (fopen_s(&f, (std::string(g_dir) + "botassist_mods_session.txt").c_str(), "rb") || !f)
            return all;
        char line[600];
        while (fgets(line, sizeof(line), f))
        {
            line[strcspn(line, "\r\n")] = 0;
            wchar_t wide[300];
            char own[600];
            if (*line && MultiByteToWideChar(CP_UTF8, 0, line, -1, wide, 300) && WideCharToMultiByte(CP_ACP, 0, wide, -1, own, sizeof(own), nullptr, nullptr))
                all += std::string(own) + "\n";
        }
        fclose(f);
        return all;
    }();
    return name[0] == '_' && session.find("\n" + std::string(name) + "\n") != std::string::npos;
}

static void MountCustomMods(void* fs)
{
    if (InterlockedCompareExchange(&g_customMounted, 1, 0) != 0)
        return;
    std::string root = GameRootDir(), nar = root + "\\Data\\custommods.nar", dir = root + "\\custommods";
    if (root.empty() || GetFileAttributesA(nar.c_str()) == INVALID_FILE_ATTRIBUTES)
        return;
    if (DWORD code = NarMountCalls(fs, nar.c_str(), "/custommods/", dir.c_str()))
        Log("mods: mounting Data\\custommods.nar crashed (0x%08lX)", code);
    else
    {
        Log("mods: Data\\custommods.nar mounted as /custommods/");
        ReadFileSwaps();
    }
}

static std::vector<std::string> Mp3sIn(const std::string& dir)
{
    std::vector<std::string> files;
    WIN32_FIND_DATAA f;
    HANDLE h = FindFirstFileA((dir + "\\*.mp3").c_str(), &f);
    if (h == INVALID_HANDLE_VALUE)
        return files;
    do
        if (!(f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && (f.nFileSizeLow || f.nFileSizeHigh) && !strchr(f.cFileName, '?'))
            files.push_back(dir + "\\" + f.cFileName);
    while (FindNextFileA(h, &f));
    FindClose(h);
    return files;
}

// the mods' folders: <the Mods folder>\<mod>
static std::vector<std::string> ModFolders()
{
    std::vector<std::string> mods;
    static const std::string root = ModsRootDir() + "\\";
    WIN32_FIND_DATAA f;
    HANDLE h = FindFirstFileA((root + "*").c_str(), &f);
    if (h == INVALID_HANDLE_VALUE)
        return mods;
    do
        if ((f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && ModFolderOn(f.cFileName) && !strchr(f.cFileName, '?'))
            mods.push_back(root + f.cFileName);
    while (FindNextFileA(h, &f));
    FindClose(h);
    return mods;
}

// the lobby's tracks (sound/lobbybgm.cso of the game)
static bool LobbyTrack(const std::string& track)
{
    static const char* const names[] = { "csonline", "csonline_studio", "lobby_studio_bgm", "lobby_studio_old_bgm",
        "village1_studio_bgm", "village2_studio_bgm" };
    for (const char* n : names)
        if (track == n)
            return true;
    return false;
}

static bool KtOwnSongs(const std::string& track, bool lobby, std::vector<std::string>& songs); // music_kit.inl: the kit that's on

// the player's file for a track of the game ("" = none). pick: a track is starting (a folder's next song is drawn)
static std::string OwnMusic(const char* name, bool pick)
{
    size_t len = name ? strlen(name) : 0;
    if (len < 5 || len > 200 || _stricmp(name + len - 4, ".mp3"))
        return "";
    std::string track(name, len - 4);
    size_t cut = track.find_last_of("\\/:");
    if (cut != std::string::npos)
        track.erase(0, cut + 1);
    for (auto& c : track)
        c = (char)tolower((unsigned char)c);
    if (track.empty() || track.find("..") != std::string::npos)
        return "";
    std::vector<std::string> songs, lobby;
    if (!KtOwnSongs(track, LobbyTrack(track), songs))
    for (const std::string& mod : ModFolders())
    {
        std::string file = mod + "\\music\\" + track + ".mp3";
        DWORD a = GetFileAttributesA(file.c_str());
        if (a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY))
            songs.push_back(file);
        for (auto& s : Mp3sIn(mod + "\\music\\" + track))
            songs.push_back(s);
        if (LobbyTrack(track))
            for (auto& s : Mp3sIn(mod + "\\music\\Lobby"))
                lobby.push_back(s);
    }
    if (songs.empty())
        songs = lobby;
    if (songs.empty())
        return "";
    if (!pick)
        return songs[0];
    static std::string last;
    if (songs.size() > 1)
        for (size_t i = 0; i < songs.size(); i++)
            if (songs[i] == last)
            {
                songs.erase(songs.begin() + i);
                break;
            }
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t); // (the game's rand() is left alone)
    last = songs[(size_t)((unsigned long long)t.QuadPart / 7 % songs.size())];
    return last;
}

static int __fastcall HookedFsThere(void* self, void* edx, const char* name)
{
    int r = g_fsThere(self, edx, name);
    return r == -1 && !OwnMusic(name, false).empty() ? 1 : r;
}

static const char* __fastcall HookedFsLocalPath(void* self, void* edx, const char* name, char* out, int size)
{
    std::string own = OwnMusic(name, true);
    if (!own.empty() && out && (int)own.size() < size)
    {
        static int told = 0;
        if (told++ < 40)
            Log("music: %s -> %s", name, own.c_str() + (own.compare(0, ModsRootDir().size(), ModsRootDir()) ? 0 : ModsRootDir().size() + 1));
        strcpy_s(out, size, own.c_str());
        return out;
    }
    return g_fsLocalPath(self, edx, name, out, size);
}

// called by InstallModelAliases with the file system's table, checked there
static void HookOwnMusic(void** vt, DWORD lo, DWORD hi)
{
    void** there = vt + 0x40 / 4; void** path = vt + 0x88 / 4;
    if ((DWORD)*there < lo || (DWORD)*there >= hi || (DWORD)*path < lo || (DWORD)*path >= hi)
    {
        Log("music: the file system isn't the expected one, the player's own music is off");
        return;
    }
    g_fsThere = (FsMp3ThereFn)*there;
    g_fsLocalPath = (FsLocalPathFn)*path;
    DWORD old;
    VirtualProtect(there, sizeof(void*), PAGE_READWRITE, &old);
    *there = (void*)HookedFsThere;
    VirtualProtect(there, sizeof(void*), old, &old);
    VirtualProtect(path, sizeof(void*), PAGE_READWRITE, &old);
    *path = (void*)HookedFsLocalPath;
    VirtualProtect(path, sizeof(void*), old, &old);
}
