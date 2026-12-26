// ---------------------------------------------------------------- Nexon's last updates (Data/newcso.nar, Data/newvoice_*.nar)
// Maps and voices Nexon made after the version everybody has. The launcher builds these archives on each PC from gaz's
// repository (launcher/NewContent.cs, tools/gen_new_content.py). Mounted like the lost content (lost_content.inl): after the
// game's folders, so the game's own files win. Two exceptions, opened under other names (NcFile):
//   - tables with the game's rows and the new things': the loading screens' and the characters' (NC_TABLES)
//   - the voices in Chinese or Korean, when the player chose them (botassist.ini [Game] VoiceLanguage, launcher > More):
//     sound/<x> is read from voz/sound/<x> when the language has it, else it's the game's
static volatile LONG g_newMounted = 0;
static bool g_ncTables = false, g_ncVoice = false;
static const char* const NC_TABLES[] = { "maploading.csv", "maploadingtip.csv", "zbs_message.cso", "emotion.csv", "costume_class.csv", "tattoo.cso", "buffweapon.cso",
                                         "classmodpreset.csv", "shop_class_animation.csv", "zbs_class.cso",
                                         "costume.csv", "costume_variation.csv", "zombieskinitem.csv", "spray.csv", "weaponpaint_texture.csv",
                                         "v_emotion1.mdl", "titles.txt" }; // (everybody's emotes in first person and their menus: Nexon added the new characters', #351)
static void InstallNewCharacters(); // new_characters.inl
static void InstallNewSprays();     // new_sprays.inl
static DWORD NchDelta(HMODULE m);   // new_characters.inl

// models/ZombieSkinItem.csv (which model an item of zombie look gives) is read when the game starts, and a row whose item the game
// doesn't know is skipped (hw.dll 0x02591dd0). The items of the last updates come later, with the server's list, when one logs in:
// their looks were left out, and whoever wore one turned into the ordinary zombie (issue 313). Every row counts now.
static void InstallNewZombieLooks()
{
    HMODULE hw = GetModuleHandleA("hw.dll");
    static const unsigned char code[] = { 0x85, 0xc0, 0x0f, 0x84, 0x61, 0x01, 0x00, 0x00, 0x8b, 0x85, 0x68, 0xfe, 0xff, 0xff }; // (test eax,eax; je next row)
    unsigned char* at = hw ? (unsigned char*)(0x02591fb2 + NchDelta(hw)) : nullptr;
    DWORD old = 0;
    if (!at || !Readable(at, sizeof(code)) || memcmp(at, code, sizeof(code)) || !VirtualProtect(at + 2, 6, PAGE_EXECUTE_READWRITE, &old))
    {
        Log("new zombie looks: hw.dll isn't the expected one, they are left out");
        return;
    }
    memset(at + 2, 0x90, 6);
    VirtualProtect(at + 2, 6, old, &old);
    FlushInstructionCache(GetCurrentProcess(), at, sizeof(code));
}

static bool NcMount(void* fs, const std::string& root, const char* name)
{
    std::string nar = root + "\\Data\\" + name + ".nar", as = std::string("/") + name + "/", dir = root + "\\" + name;
    if (GetFileAttributesA(nar.c_str()) == INVALID_FILE_ATTRIBUTES)
        return false;
    if (DWORD code = NarMountCalls(fs, nar.c_str(), as.c_str(), dir.c_str()))
    {
        Log("new content: mounting Data\\%s.nar crashed (0x%08lX)", name, code);
        return false;
    }
    Log("new content: Data\\%s.nar mounted as %s", name, as.c_str());
    return true;
}

static void MountNewContent(void* fs)
{
    if (InterlockedCompareExchange(&g_newMounted, 1, 0) != 0)
        return;
    std::string root = GameRootDir();
    if (root.empty())
        return;
    std::string ini = root + "\\Bin\\botassist.ini";
    g_ncTables = NcMount(fs, root, "newcso");
    if (g_ncTables)
    {
        InstallNewCharacters();
        InstallNewSprays();
        InstallNewZombieLooks();
        // No Way Out's last boss has music nobody has (the game plays Bin/<name>.mp3): the episode before's
        CopyFileA((root + "\\Bin\\Scen_S9E3_boss.mp3").c_str(), (root + "\\Bin\\Scen_S9E4_boss.mp3").c_str(), TRUE);
    }
    char voice[8] = "";
    GetPrivateProfileStringA("Game", "VoiceLanguage", "", voice, sizeof(voice), ini.c_str());
    if (!strcmp(voice, "zh") || !strcmp(voice, "ko"))
    {
        g_ncVoice = NcMount(fs, root, (std::string("newvoice_") + voice).c_str());
        if (!g_ncVoice)
            Log("new content: the voices chosen (%s) aren't here, the game's own are heard", voice);
    }
}

// the other name a file is read under, or ""
static std::string NcFile(const char* name)
{
    if (!name || (!g_ncTables && !g_ncVoice))
        return "";
    if (g_ncVoice && !_strnicmp(name, "sound", 5) && (name[5] == '/' || name[5] == '\\'))
    {
        std::string n = std::string("voz/") + name;
        for (auto& ch : n)
            ch = ch == '\\' ? '/' : (char)tolower((unsigned char)ch);
        return n;
    }
    size_t len = strlen(name);
    for (const char* table : NC_TABLES)
    {
        size_t n = strlen(table);
        if (g_ncTables && len >= n && !_stricmp(name + len - n, table) && (len == n || name[len - n - 1] == '/' || name[len - n - 1] == '\\') && _strnicmp(name, "newcso_tables", 13))
            return std::string("newcso_tables/") + table;
    }
    return "";
}
