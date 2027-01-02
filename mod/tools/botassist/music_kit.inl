// ---------------------------------------------------------------- music kits: songs of the player's own for the moments of a round
// As in CS:GO (the user's idea, 2026-12-31). A kit is an item that its owner turns on in the inventory (2027-01-02): the project's own, made
// of the game's songs (Data/MusicKits.json of the server), or one of a mod ("musicKits" in mod.json). The server says who has which one on
// (GET /api/musickit). Its moments:
//   start     the round begins                win    your side wins it              lose   the other one does
//   mvp       somebody with a kit is the best of the side that won: everybody hears it
//   draw      nobody wins                     bomb   the bomb is planted            defused
//   death     you die                         lobby  in the lobby, instead of its theme (custom_files.inl asks for it here)
// An ordinary mod with music\match_start, match_win... (custom_files.inl), a file or a folder of them, is one that is always on for whoever
// has the mod and no kit of their own: only they hear it.
// The moments come from what the server tells every client (SendAudio, "%!MRAD_ctwin"), so it works
// in anybody's room. The engine has a single MP3 at a time: what the map or the mode had playing goes on from its beginning when ours ends,
// and a track the game starts meanwhile takes its place as always.
// hw.dll 0x02e0e0f0: the engine's MP3 player. vtable +0xc play(track number, loop), +0x10 play(name, loop), +0x20 fade away in so many seconds
// (a double) and stop, +0x34 its work of each frame, in the lobby too; +0x1d it works, +0x20 the track it has (-1 none), +0x24 playing,
// +0x26 loop. The names of its tracks (200 at most): 0x02f43598
static const DWORD KT_PLAYER = 0x02e0e0f0, KT_VTABLE = 0x02bc5edc, KT_NAMES = 0x02f43598, KT_UPDATE = 0x0232f2b0;
struct KtMessage
{
    const char* name;
    TrMessageFn game, ours;
};
static int g_ktFrags[65];         // at the round's start
static int g_ktOurs = -1;         // the number of our track while it plays
static int g_ktBefore = -1;       // the game's that it took the place of, and whether that one goes round
static bool g_ktLoop = false, g_ktAlive = false;
static float g_ktStartAt = -100, g_ktEndAt = -100; // the client's clock
static DWORD g_ktFrameAt = 0;     // the last picture of a match
static DWORD g_ktFadeAt = 0;      // when our track has been long enough

struct KtKit
{
    std::map<std::string, std::vector<std::string>> songs; // moment -> files
    std::map<std::string, float> seconds;                  // how long each lasts, 0: to its end
};
typedef std::shared_ptr<const KtKit> KtKitPtr;
static std::mutex g_ktLock;                   // of the next five
static KtKitPtr g_ktMine;
static std::string g_ktMineKey;
static std::map<std::string, KtKitPtr> g_ktOf; // by the player's name
static std::vector<std::string> g_ktFiles;     // "csnzkit<n>", the name the engine knows each song by
static int g_ktChanges = 0;                    // times this player has changed kits
static volatile LONG g_ktAsking = 0;

static float KtUsual(const std::string& moment)
{
    return moment == "start" ? 15.0f : moment == "defused" ? 10.0f : moment == "death" ? 6.0f : moment == "bomb" || moment == "lobby" ? 0.0f : 12.0f;
}

static const char* const KT_MOMENTS[] = { "start", "win", "lose", "draw", "mvp", "bomb", "defused", "death", "lobby" };

// the songs of a kit by its key: "7180", of the server's table, or "m:<id>", of a mod that this PC has
static KtKitPtr KtRead(const std::string& key, const Jv* table)
{
    auto kit = std::make_shared<KtKit>();
    for (const char* m : KT_MOMENTS)
        kit->seconds[m] = KtUsual(m);
    if (!key.compare(0, 2, "m:"))
    {
        if (g_miState != 2)
            return nullptr;
        std::string id = key.substr(2);
        for (auto& it : g_miItems)
        {
            const MiItem& m = it.second;
            if (m.kind != "music" || m.folder.empty() || (m.id != id && m.id != id + "_m"))
                continue;
            std::string dir = ModsRootDir() + "\\" + m.folder + "\\";
            for (const char* moment : KT_MOMENTS)
            {
                std::vector<std::string> songs = Mp3sIn(dir + moment);
                DWORD a = GetFileAttributesA((dir + moment + ".mp3").c_str());
                if (a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY))
                    songs.push_back(dir + moment + ".mp3");
                if (!songs.empty())
                    kit->songs[moment] = songs;
            }
            for (auto& s : m.seconds)
                kit->seconds[s.first] = s.second;
        }
    }
    else if (const Jv* k = table ? table->get(key.c_str()) : nullptr)
    {
        const Jv *music = k->get("music"), *seconds = k->get("seconds");
        for (const char* moment : KT_MOMENTS)
        {
            if (const Jv* list = music ? music->get(moment) : nullptr)
                for (auto& s : list->a)
                {
                    std::string file = std::string(g_dir) + s.s + ".mp3";
                    if (s.s.find_first_of("\\/:") == std::string::npos && GetFileAttributesA(file.c_str()) != INVALID_FILE_ATTRIBUTES)
                        kit->songs[moment].push_back(file);
                }
            if (const Jv* s = seconds ? seconds->get(moment) : nullptr)
                kit->seconds[moment] = (float)s->n;
        }
    }
    return kit->songs.empty() ? nullptr : kit;
}

static DWORD WINAPI KtAskThread(LPVOID)
{
    std::string text = HttpGet(L"/api/musickit");
    Jv root;
    const char* at = text.c_str();
    if (!text.empty() && JvParse(at, text.c_str() + text.size(), root, 0) && root.get("players"))
    {
        static std::map<std::string, KtKitPtr> read; // by key
        auto kit = [&](const std::string& key) {
            if (key.empty())
                return KtKitPtr();
            auto it = read.find(key);
            if (it != read.end() && it->second)
                return it->second;
            return read[key] = KtRead(key, root.get("kits")); // (a mod's: the list of the mods' items may not be read yet)
        };
        std::map<std::string, KtKitPtr> of;
        for (auto& p : root.get("players")->o)
            if (KtKitPtr k = kit(p.second.s))
                of[p.first] = k;
        const std::string key = root.str("mine");
        KtKitPtr mine = kit(key);
        std::lock_guard<std::mutex> hold(g_ktLock);
        if (mine != g_ktMine)
        {
            g_ktMine = mine;
            g_ktChanges++;
            Log("music kit: %s", mine ? key.c_str() : key.empty() ? "off" : (key + " isn't in this PC").c_str());
        }
        g_ktOf.swap(of);
    }
    InterlockedExchange(&g_ktAsking, 0);
    return 0;
}

// custom_files.inl: the files behind a name of ours, and the lobby's songs of the kit that's on
static bool KtOwnSongs(const std::string& track, bool lobby, std::vector<std::string>& songs)
{
    std::lock_guard<std::mutex> hold(g_ktLock);
    if (!track.compare(0, 7, "csnzkit"))
    {
        size_t n = (size_t)atoi(track.c_str() + 7);
        if (n < g_ktFiles.size())
            songs.push_back(g_ktFiles[n]);
        return true;
    }
    if (!lobby || !g_ktMine)
        return false;
    auto it = g_ktMine->songs.find("lobby");
    if (it == g_ktMine->songs.end())
        return false;
    songs = it->second;
    return true;
}

// one of a kit's songs for a moment: the name it goes by ("": none), another than the last time if there are several
static std::string KtSong(const KtKitPtr& kit, const std::string& moment)
{
    auto it = kit ? kit->songs.find(moment) : std::map<std::string, std::vector<std::string>>::const_iterator();
    if (!kit || it == kit->songs.end() || it->second.empty())
        return "";
    static std::map<std::string, size_t> turn;
    size_t& n = turn[moment];
    const std::string& file = it->second[n++ % it->second.size()];
    std::lock_guard<std::mutex> hold(g_ktLock);
    size_t k = std::find(g_ktFiles.begin(), g_ktFiles.end(), file) - g_ktFiles.begin();
    if (k == g_ktFiles.size())
    {
        if (k >= 100) // (the engine keeps 200 names in all)
            return "";
        g_ktFiles.push_back(file);
    }
    return "csnzkit" + std::to_string(k);
}

static unsigned char* KtPlayer()
{
    unsigned char* p = (unsigned char*)(KT_PLAYER + g_trHw);
    return Readable(p, 0x50) && *(DWORD*)p == KT_VTABLE + g_trHw && p[0x1d] ? p : nullptr;
}

static bool KtPlay(const char* moment, KtKitPtr kit)
{
    std::string track = KtSong(kit, moment);
    const bool own = !kit;
    if (own)
    {
        track = std::string("match_") + moment;
        if (OwnMusic((track + ".mp3").c_str(), false).empty())
            return false;
    }
    if (track.empty())
        return false;
    static int told = 0;
    unsigned char* p = KtPlayer();
    if (!p)
    {
        if (told++ < 40)
            Log("music kit: %s (%s), but the game has no sound", moment, track.c_str());
        return true;
    }
    int now = p[0x24] ? *(int*)(p + 0x20) : -1;
    if (g_ktOurs < 0 || now != g_ktOurs)
        g_ktBefore = now, g_ktLoop = p[0x26] != 0;
    ((void(__thiscall*)(void*, const char*, int))(*(void***)p)[4])(p, track.c_str(), 0);
    g_ktOurs = p[0x24] ? *(int*)(p + 0x20) : -1;
    const float seconds = own ? 0.0f : kit->seconds.find(moment)->second;
    g_ktFadeAt = seconds > 0 ? (GetTickCount() + (DWORD)(seconds * 1000)) | 1 : 0;
    if (told++ < 40)
        Log("music kit: %s (%s)%s", moment, track.c_str(), g_ktOurs < 0 ? " didn't start" : "");
    return g_ktOurs >= 0;
}

static KtKitPtr KtMine()
{
    std::lock_guard<std::mutex> hold(g_ktLock);
    return g_ktMine;
}
static bool KtPlay(const char* moment) { return KtPlay(moment, KtMine()); }

// 1 terrorists, 2 counter-terrorists (where the client keeps what TeamInfo says, beside the score)
static int KtTeam(int i) { return *(const short*)(HC_SCORES + g_vcClient + i * 0x298 + 0x2a); }
static int KtKills(int i) { return *(const int*)(HC_SCORES + g_vcClient + i * 0x298); }

static void KtRoundEnd(int winner)
{
    const float now = VcC<float>(HC_TIME);
    if (now >= g_ktEndAt && now < g_ktEndAt + 3) // (said twice in some modes)
        return;
    g_ktEndAt = now;
    const int me = VcC<int>(HC_LOCAL), mine = me > 0 && me < 65 ? KtTeam(me) : 0;
    if (!winner)
    {
        KtPlay("draw");
        return;
    }
    // the best of the side that won (of several with the same, you)
    int best = 0, most = 0;
    for (int i = 1; i < 65; i++)
        if (KtTeam(i) == winner)
        {
            const int kills = KtKills(i) - g_ktFrags[i];
            if (kills > most || (kills == most && kills > 0 && i == me))
                best = i, most = kills;
        }
    if (best && best != me && Vc().mvpMusic)
    {
        KtKitPtr theirs;
        {
            const char* name = (const char*)(HC_SCORES + g_vcClient + best * 0x298 + 0x2c);
            std::lock_guard<std::mutex> hold(g_ktLock);
            auto it = g_ktOf.find(std::string(name, strnlen(name, 64)));
            if (it != g_ktOf.end())
                theirs = it->second;
        }
        if (theirs && KtPlay("mvp", theirs))
            return;
    }
    if (best && best == me && KtPlay("mvp"))
        return;
    if (mine)
        KtPlay(winner == mine ? "win" : "lose");
}

static void KtAudio(const char* text, int size)
{
    std::string s(text, strnlen(text, size));
    if (s.compare(0, 7, "%!MRAD_"))
        return;
    s.erase(0, 7);
    auto is = [&](const char* name) { return !_stricmp(s.c_str(), name); };
    const float now = VcC<float>(HC_TIME);
    if (is("ctwin"))
        KtRoundEnd(2);
    else if (is("terwin"))
        KtRoundEnd(1);
    else if (is("rounddraw"))
        KtRoundEnd(0);
    else if (is("BOMBPL"))
        KtPlay("bomb");
    else if (is("BOMBDEF"))
        KtPlay("defused");
    else if ((is("LETSGO") || is("LOCKNLOAD") || is("MOVEOUT")) && (now > g_ktStartAt + 20 || now < g_ktStartAt) && (now > g_ktEndAt + 2 || now < g_ktEndAt))
    { // (what somebody says at the radio is another)
        g_ktStartAt = now;
        for (int i = 1; i < 65; i++)
            g_ktFrags[i] = KtKills(i);
        KtPlay("start");
    }
}

static void KtTake(int size, const void* bytes)
{
    const char* b = (const char*)bytes;
    if (!b || size < 2 || size > 400)
        return;
    __try
    {
        KtAudio(b + 1, size - 1);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

static KtMessage g_ktAudio;
static int KtAudioMessage(const char* name, int size, void* bytes)
{
    KtTake(size, bytes);
    return g_ktAudio.game(name, size, bytes);
}

static bool KtInMatch() { return g_ktFrameAt && GetTickCount() - g_ktFrameAt < 3000; }
static void KtHookPlayer();

// every few seconds in the lobby, where kits are turned on and off, and now and then in a match
static void KtAsk()
{
    static DWORD next = 0;
    if ((int)(GetTickCount() - next) < 0 || InterlockedCompareExchange(&g_ktAsking, 1, 0) != 0)
        return;
    next = GetTickCount() + (KtInMatch() ? 20000 : 4000);
    HANDLE t = CreateThread(nullptr, 0, KtAskThread, nullptr, 0, nullptr);
    if (t)
        CloseHandle(t);
    else
        InterlockedExchange(&g_ktAsking, 0);
}

// what was playing before goes on once ours has ended; and the lobby's theme changes with the kit
static bool KtLobbyName(const char* name);
static void KtAfter(unsigned char* p)
{
    const int now = *(int*)(p + 0x20);
    void** vt = *(void***)p;
    if (g_ktOurs >= 0)
    {
        if (now == g_ktOurs && (p[0x24] || p[0x25])) // (+0x25: waiting, the game isn't in front)
        {
            if (g_ktFadeAt && (int)(GetTickCount() - g_ktFadeAt) >= 0 && p[0x24])
            {
                g_ktFadeAt = 0;
                ((void(__thiscall*)(void*, double))vt[8])(p, 2.0);
            }
            return;
        }
        if ((now < 0 || now == g_ktOurs) && g_ktBefore >= 0 && g_ktLoop)
            ((void(__thiscall*)(void*, int, int))vt[3])(p, g_ktBefore, 1);
        g_ktOurs = g_ktBefore = -1;
        return;
    }
    static int changes = 0;
    if (changes == g_ktChanges || now < 0 || now >= 200 || !p[0x24])
        return;
    changes = g_ktChanges;
    const char* name = ((const char**)(KT_NAMES + g_trHw))[now];
    if (KtLobbyName(name))
        ((void(__thiscall*)(void*, int, int))vt[3])(p, now, p[0x26]);
}

static bool KtLobbyName(const char* name)
{
    std::string track = name && Readable(name, 4) ? std::string(name, strnlen(name, 100)) : "";
    for (auto& c : track)
        c = (char)tolower((unsigned char)c);
    size_t cut = track.find_last_of("\\/");
    if (cut != std::string::npos)
        track.erase(0, cut + 1);
    return track.size() > 4 && LobbyTrack(track.substr(0, track.size() - 4));
}

typedef void(__fastcall* KtUpdateFn)(unsigned char*, void*);
static KtUpdateFn g_ktUpdate = nullptr;
static void __fastcall HookedKtUpdate(unsigned char* self, void* edx)
{
    g_ktUpdate(self, edx);
    __try
    {
        if (self[0x1d])
            KtAfter(self);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        g_ktOurs = -1;
    }
}

static void KtHookPlayer()
{
    static bool tried = false;
    void** slot = (void**)(KT_VTABLE + g_trHw + 0x34);
    if (tried || !g_trHw || !Readable(slot, 4))
        return;
    tried = true;
    if (*slot != (void*)(KT_UPDATE + g_trHw))
    {
        Log("music kit: hw.dll's player isn't the expected one: songs aren't cut short and the lobby's doesn't change at once");
        return;
    }
    DWORD old;
    VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &old);
    g_ktUpdate = (KtUpdateFn)*slot;
    *slot = (void*)HookedKtUpdate;
    VirtualProtect(slot, sizeof(void*), old, &old);
}

// from the watcher
static void KtTick()
{
    KtMessage& t = g_ktAudio;
    if (!t.name)
        t = { "SendAudio", nullptr, KtAudioMessage };
    if (!GetModuleHandleA("client.dll") || !GetModuleHandleA("hw.dll"))
        return;
    KtAsk();
    KtHookPlayer();
    __try
    {
        int left = 512;
        for (TrMessage* m = *(TrMessage**)(TR_MESSAGES + g_trHw); m && left--; m = m->next)
            if (m->fn && m->fn != t.ours && !_strnicmp(m->name, t.name, 16))
            {
                t.game = m->fn;
                m->fn = t.ours;
            }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

// each picture of a match: your own death
static void KtFrame()
{
    __try
    {
        g_ktFrameAt = GetTickCount() | 1;
        const bool alive = VcC<int>(HC_HEALTH) > 0;
        if (g_ktAlive && !alive)
            KtPlay("death");
        g_ktAlive = alive;
        unsigned char* p = !g_ktUpdate && g_ktOurs >= 0 ? KtPlayer() : nullptr;
        if (p)
            KtAfter(p);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        g_ktOurs = -1;
    }
}
