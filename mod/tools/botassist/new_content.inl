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
                                         "costume.csv", "costume_variation.csv", "zombieskinitem.csv", "spray.csv", "weaponpaint_texture.csv" };
static void InstallNewCharacters(); // new_characters.inl
static void InstallNewSprays();     // new_sprays.inl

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
    // (the player can turn them off: launcher > More > Nexon's last updates)
    if (GetPrivateProfileIntA("Game", "NewContent", 1, ini.c_str()))
        g_ncTables = NcMount(fs, root, "newcso");
    else
        Log("new content: turned off in the launcher");
    if (g_ncTables)
    {
        InstallNewCharacters();
        InstallNewSprays();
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
