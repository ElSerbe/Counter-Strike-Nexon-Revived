// ---------------------------------------------------------------- the console's bind, with any command (#388)
// hw.dll still has bind, unbind and unbindall, but the function that keeps a key's command (0x024292f0) only takes the ones in a list
// of its own (96, the game's: 0x02bda760, 20 letters each) and drops the rest without a word. So "bind f inspect" never did anything,
// nor did the ones in autoexec.cfg. The list stays as it is: a server can send commands to a player's game, and their keys aren't its.
// The binds that the player writes (in the console, in a .cfg of Bin run by us) with other commands are kept here, and put in the
// key's place only while the game deals with that key (HookedWkKeyEvent, wheel_keys.inl), so the game's own rules go on: menus, the
// chat, "+" ones let go with the key. The console's go to Bin\botassist_binds.txt and are there the next time; a .cfg's last until
// the game closes. "unbind <key>", or one of the game's own commands on it, takes them away.
static const DWORD KB_LIST = 0x02bda760, KB_LIST_END = 0x02bdaee0, KB_KEY_OF = 0x024293f0, KB_TABLE = 0x0458bf80, KB_STUB = 0x01d37b20,
                   KB_ADDTEXT = 0x023d8710;
static void Con(const char* fmt, ...);
static bool Readable(const void* p, size_t n);
static DWORD g_kbHw = 0;
static bool g_kbOk = false;
static char g_kbText[256][256]; // each key's command; "": the game's
static char g_kbName[256][24];
static bool g_kbKept[256];      // in the file

static bool KbGames(const char* command)
{
    for (const char* s = (const char*)(KB_LIST + g_kbHw); s < (const char*)(KB_LIST_END + g_kbHw); s += 0x14)
        if (*s && !strncmp(s, command, 0x14))
            return true;
    return false;
}

static void KbSave()
{
    FILE* f = fopen((std::string(g_dir) + "botassist_binds.txt").c_str(), "w");
    if (!f)
        return;
    fputs("// The keys you gave a command to with \"bind\" in the console. \"unbind <key>\" takes one away.\n", f);
    for (int k = 0; k < 256; k++)
        if (g_kbText[k][0] && g_kbKept[k])
            fprintf(f, "bind \"%s\" \"%s\"\n", g_kbName[k], g_kbText[k]);
    fclose(f);
}

// the words of a line, as the game takes them: between quotes or up to a space. false: there's a ";" outside them, several commands
static bool KbWords(const char* s, std::vector<std::string>& words)
{
    while (*s)
    {
        while (*s && (unsigned char)*s <= ' ')
            s++;
        if (!*s || (s[0] == '/' && s[1] == '/'))
            break;
        std::string w;
        if (*s == '"')
        {
            for (s++; *s && *s != '"'; s++)
                w += *s;
            if (*s)
                s++;
        }
        else
            for (; (unsigned char)*s > ' ' && *s != '"'; s++)
            {
                if (*s == ';')
                    return false;
                w += *s;
            }
        words.push_back(w);
    }
    return true;
}

// a line the player wrote. true: it was a bind of ours, and the game has nothing to do with it
static bool KbLine(const char* line, bool keep, bool tell)
{
    std::vector<std::string> w;
    if (!g_kbOk || !line || !KbWords(line, w) || w.empty())
        return false;
    if (!_stricmp(w[0].c_str(), "unbindall"))
    {
        memset(g_kbText, 0, sizeof(g_kbText));
        if (keep)
            KbSave();
        return false; // (the game's go too)
    }
    bool take = !_stricmp(w[0].c_str(), "unbind");
    if ((!take && _stricmp(w[0].c_str(), "bind")) || w.size() < 2 || w[1].empty() || w[1].size() >= sizeof(g_kbName[0]))
        return false;
    int k = ((int (*)(const char*))(KB_KEY_OF + g_kbHw))(w[1].c_str());
    if (k >= 'A' && k <= 'Z') // (the game's keys are the small ones: "bind F" was a key that nobody can press)
        k += 'a' - 'A';
    if (k < 0 || k > 255 || k == 0x1b || k == '`' || k == '~') // (Escape and the console's: they always have to be there)
        return false;
    if (!take && w.size() == 2) // what it has
    {
        if (!g_kbText[k][0])
            return false;
        if (tell)
            Con("\"%s\" = \"%s\"\n", w[1].c_str(), g_kbText[k]);
        return true;
    }
    // (without quotes the game says how it's written; here "bind f say hello" is what it seems)
    std::string command;
    for (size_t n = 2; n < w.size(); n++)
        command += (n > 2 ? " " : "") + w[n];
    if (take || command.empty() || KbGames(command.c_str()))
    {
        bool had = g_kbText[k][0] != 0;
        g_kbText[k][0] = 0;
        if (had && keep)
            KbSave();
        return false;
    }
    if (command.size() >= sizeof(g_kbText[0]))
    {
        if (tell)
            Con("bind: that's too long (up to %d letters)\n", (int)sizeof(g_kbText[0]) - 1);
        return true;
    }
    strcpy_s(g_kbName[k], w[1].c_str());
    strcpy_s(g_kbText[k], command.c_str());
    g_kbKept[k] = keep;
    if (keep)
        KbSave();
    if (tell)
        Con("\"%s\" = \"%s\"\n", w[1].c_str(), g_kbText[k]);
    static int told = 0;
    if (told++ < 40)
        Log("key binds: %s = %.80s%s", g_kbName[k], g_kbText[k], keep ? "" : " (until the game closes)");
    return true;
}

// the console's line, in the place of the first Cbuf_AddText of its stub (apply_patches.py, _CONSOLE_STUB)
static void KbConsoleLine(const char* line)
{
    if (!KbLine(line, true, true))
        ((void (*)(const char*))(KB_ADDTEXT + g_kbHw))(line);
}

// the key's command while the game deals with it
// what a key does when nothing is bound to it: F7 (the engine's number) shows the missions (mission_panel.inl)
static const char* KbOurs(int key)
{
    static const int KEY_F7 = 141;
    if (key != KEY_F7)
        return nullptr;
    const char* game = ((const char**)(KB_TABLE + g_kbHw))[key];
    return game && *game ? nullptr : "missions";
}

struct KbKey
{
    const char** at = nullptr;
    const char* was = nullptr;
    explicit KbKey(int key)
    {
        if (!g_kbOk || key < 0 || key > 255)
            return;
        const char* ours = g_kbText[key][0] ? g_kbText[key] : KbOurs(key);
        if (!ours)
            return;
        at = (const char**)(KB_TABLE + g_kbHw) + key;
        was = *at;
        *at = ours;
    }
    ~KbKey()
    {
        if (at && *at != was)
            *at = was;
    }
};

static void InstallKeyBinds(DWORD hw)
{
    g_kbHw = hw;
    static const unsigned char keyOf[] = { 0x55, 0x8b, 0xec };
    unsigned char* stub = (unsigned char*)(KB_STUB + hw);
    g_kbOk = Readable((void*)(KB_LIST + hw), KB_LIST_END - KB_LIST) &&
             KbGames("+attack") && KbGames("+showscores") && Readable((void*)(KB_KEY_OF + hw), 3) && !memcmp((void*)(KB_KEY_OF + hw), keyOf, 3) &&
             Readable(stub, 24) && stub[7] == 0xe8 && (DWORD)(stub + 12) + *(int*)(stub + 8) == KB_ADDTEXT + hw;
    if (g_kbOk)
    {
        DWORD old = 0;
        g_kbOk = VirtualProtect(stub + 8, 4, PAGE_EXECUTE_READWRITE, &old) != 0;
        if (g_kbOk)
        {
            *(int*)(stub + 8) = (int)((DWORD)&KbConsoleLine - (DWORD)(stub + 12));
            VirtualProtect(stub + 8, 4, old, &old);
            FlushInstructionCache(GetCurrentProcess(), stub, 24);
        }
    }
    int n = 0;
    if (FILE* f = g_kbOk ? fopen((std::string(g_dir) + "botassist_binds.txt").c_str(), "r") : nullptr)
    {
        char line[400];
        while (fgets(line, sizeof(line), f))
            n += KbLine(line, false, false);
        fclose(f);
        for (int k = 0; k < 256; k++)
            g_kbKept[k] = g_kbText[k][0] != 0;
    }
    Log("key binds: %s, %d kept", g_kbOk ? "ok" : "NOT on (this hw.dll is another)", n);
}
