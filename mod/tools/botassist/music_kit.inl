// ---------------------------------------------------------------- music kits: songs of the player's own for the moments of a round
// As in CS:GO (the user's idea, 2026-12-31). A kit is the music of an ordinary mod (custom_files.inl), with a file or a folder of them for
// each moment it wants, in music\:
//   match_start     the round begins           match_win    your side wins it         match_lose   the other one does
//   match_mvp       ...yours does, and nobody killed more than you in it (without it, match_win)
//   match_draw      nobody wins                match_bomb   the bomb is planted       match_defused
//   match_death     you die
// Only whoever has it hears it. The moments come from what the server tells every client (SendAudio, "%!MRAD_ctwin"; TeamInfo), so it works
// in anybody's room. The engine has a single MP3 at a time: what the map or the mode had playing goes on from its beginning when ours ends,
// and a track the game starts meanwhile takes its place as always.
// hw.dll 0x02e0e0f0: the engine's MP3 player. vtable +0xc play(track number, loop), +0x10 play(name, loop); +0x1d it works, +0x20 the track
// it has (-1 none), +0x24 playing, +0x26 loop
static const DWORD KT_PLAYER = 0x02e0e0f0, KT_VTABLE = 0x02bc5edc;
struct KtMessage
{
    const char* name;
    TrMessageFn game, ours;
};
static int g_ktTeam[65];          // 1 terrorists, 2 counter-terrorists (the client's TeamInfo)
static int g_ktFrags[65];         // at the round's start
static int g_ktOurs = -1;         // the number of our track while it plays
static int g_ktBefore = -1;       // the game's that it took the place of, and whether that one goes round
static bool g_ktLoop = false, g_ktAlive = false;
static float g_ktStartAt = -100, g_ktEndAt = -100; // the client's clock

static unsigned char* KtPlayer()
{
    unsigned char* p = (unsigned char*)(KT_PLAYER + g_trHw);
    return Readable(p, 0x50) && *(DWORD*)p == KT_VTABLE + g_trHw && p[0x1d] ? p : nullptr;
}

static bool KtPlay(const char* moment)
{
    std::string track = std::string("match_") + moment;
    if (OwnMusic((track + ".mp3").c_str(), false).empty())
        return false;
    static int told = 0;
    unsigned char* p = KtPlayer();
    if (!p)
    {
        if (told++ < 40)
            Log("music kit: %s, but the game has no sound", track.c_str());
        return false;
    }
    int now = p[0x24] ? *(int*)(p + 0x20) : -1;
    if (g_ktOurs < 0 || now != g_ktOurs)
        g_ktBefore = now, g_ktLoop = p[0x26] != 0;
    ((void(__thiscall*)(void*, const char*, int))(*(void***)p)[4])(p, track.c_str(), 0);
    g_ktOurs = p[0x24] ? *(int*)(p + 0x20) : -1;
    if (told++ < 40)
        Log("music kit: %s%s", track.c_str(), g_ktOurs < 0 ? " didn't start" : "");
    return g_ktOurs >= 0;
}

static int KtKills(int i) { return *(const int*)(HC_SCORES + g_vcClient + i * 0x298); }

static void KtRoundEnd(int winner)
{
    const float now = VcC<float>(HC_TIME);
    if (now >= g_ktEndAt && now < g_ktEndAt + 3) // (said twice in some modes)
        return;
    g_ktEndAt = now;
    const int me = VcC<int>(HC_LOCAL), mine = me > 0 && me < 65 ? g_ktTeam[me] : 0;
    if (!winner)
        KtPlay("draw");
    else if (mine && winner != mine)
        KtPlay("lose");
    else if (mine)
    {
        int kills = KtKills(me) - g_ktFrags[me];
        bool best = kills > 0;
        for (int i = 1; i < 33 && best; i++)
            best = i == me || g_ktTeam[i] != mine || KtKills(i) - g_ktFrags[i] <= kills;
        if (!best || !KtPlay("mvp"))
            KtPlay("win");
    }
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

static void KtTake(int i, int size, const void* bytes)
{
    const char* b = (const char*)bytes;
    if (!b || size < 2 || size > 400)
        return;
    __try
    {
        if (i == 0)
            KtAudio(b + 1, size - 1);
        else if ((unsigned char)b[0] < 65)
            g_ktTeam[(unsigned char)b[0]] = b[1] == 'T' ? 1 : b[1] == 'C' ? 2 : 0;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

static KtMessage g_ktMessages[2];
template <int I> static int KtMessageOf(const char* name, int size, void* bytes)
{
    KtTake(I, size, bytes);
    return g_ktMessages[I].game(name, size, bytes);
}

// from the watcher
static void KtTick()
{
    if (!g_ktMessages[0].name)
    {
        g_ktMessages[0] = { "SendAudio", nullptr, KtMessageOf<0> };
        g_ktMessages[1] = { "TeamInfo", nullptr, KtMessageOf<1> };
    }
    if (!GetModuleHandleA("client.dll") || !GetModuleHandleA("hw.dll"))
        return;
    __try
    {
        int left = 512;
        for (TrMessage* m = *(TrMessage**)(TR_MESSAGES + g_trHw); m && left--; m = m->next)
            for (auto& t : g_ktMessages)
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

// each picture of a match: your own death, and what was playing before once ours has ended
static void KtFrame()
{
    __try
    {
        const bool alive = VcC<int>(HC_HEALTH) > 0;
        if (g_ktAlive && !alive)
            KtPlay("death");
        g_ktAlive = alive;
        unsigned char* p = g_ktOurs >= 0 ? KtPlayer() : nullptr;
        if (!p)
            return;
        const int now = *(int*)(p + 0x20);
        if (now == g_ktOurs && (p[0x24] || p[0x25])) // (+0x25: waiting, the game isn't in front)
            return;
        if ((now < 0 || now == g_ktOurs) && g_ktBefore >= 0 && g_ktLoop)
            ((void(__thiscall*)(void*, int, int))(*(void***)p)[3])(p, g_ktBefore, 1);
        g_ktOurs = g_ktBefore = -1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        g_ktOurs = -1;
    }
}
