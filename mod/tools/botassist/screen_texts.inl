// ---------------------------------------------------------------- several texts of the server on the screen at once
// A server can write on the screen in four channels (TE_TEXTMESSAGE; AMX Mod X's set_hudmessage and show_hudmessage), and in
// Counter-Strike 1.6 the four are seen together. The engine here still keeps four messages, "__NETMESSAGE__1" to 4, but client.dll has
// room for one text (CHudMessage: message +0x14, font +0x18, how many arguments +0x21c, since when +0x220): each one took the last
// away, whatever its channel. A mode of the "Other" section that writes the clock every second left its other notices less than a
// second to be read. Here the texts of the channels have a place each and are drawn after the game's own, which stays as it was.
// The director's texts (set_dhudmessage: the big ones) come another way, with eight messages of their own, and had the same single place.
//   0x02a0cc50 the message HudText (cdecl name, size, bytes), 0x02a0b500 CHudMessage::Draw (thiscall, time),
//   0x02a0bc60 draws one (thiscall: the place with the message, how long it's been there, font), 0x03a83a00 pfnTextMessageGet,
//   0x02a0bbc0 a message straight to the screen (thiscall, message): the director's are named HUD_MESSAGE
static const DWORD SX_MESSAGE = 0x02a0cc50, SX_DRAW = 0x02a0b500, SX_SCAN = 0x02a0bc60, SX_GET = 0x03a83a00, SX_FONT = 0x039eb634, SX_BIG_FONT = 0x039eb638, SX_NOW = 0x03a83dbc,
    SX_HUD = 0x03b484f8,
    SX_DIRECT = 0x02a0bbc0;
static const char SX_NAME[] = "__NETMESSAGE__";
static const int SX_CHANNELS = 4, SX_PLACES = 12; // the server's, and those of the director after them

struct SxText // client_textmessage_t
{
    int effect;
    unsigned char color[8];
    float x, y, fadeIn, fadeOut, hold, fx;
    const char* name;
    const char* text;
};
struct SxPlace // as in CHudMessage, from +0x14
{
    SxText* message;
    int font;
    char args[4][0x80];
    int count;
    float since;
};
static_assert(sizeof(SxPlace) == 0x210, "SxPlace");
static SxPlace g_sxPlaces[SX_PLACES];

typedef void(__cdecl* SxMessageFn)(const char*, int, void*);
typedef int(__fastcall* SxDrawFn)(unsigned char* hud, void* edx, float now);
typedef void(__fastcall* SxDirectFn)(unsigned char* hud, void* edx, SxText* message);
typedef int*(__fastcall* SxScanFn)(unsigned char* hud, void* edx, SxPlace* place, float been, int font);
static SxMessageFn g_sxMessage;
static SxDrawFn g_sxDraw;
static SxDirectFn g_sxDirect;

static void SxPut(int place, SxText* m, int font)
{
    for (auto& p : g_sxPlaces) // (two in the same spot can't be read: the new one stays, as in Counter-Strike 1.6)
        if (p.message && fabsf(p.message->x - m->x) < 0.0001f && fabsf(p.message->y - m->y) < 0.0001f)
            p.message = nullptr;
    SxPlace& p = g_sxPlaces[place];
    p.message = m->text[0] ? m : nullptr;
    p.font = font;
    p.count = 0;
    p.since = VcC<float>(SX_NOW);
    *(int*)(SX_HUD + g_vcClient + 0x10) |= 1; // (HUD_ACTIVE: it's drawn)
}

// the player's own language (translation.inl): the engine points to its own text again with each message
static void SxTranslate(int place, SxText* m)
{
    static char own[SX_PLACES][512];
    if (!g_trTable || m->text == own[place])
        return;
    std::string to = TrInto(m->text, sizeof(own[0]) - 1);
    if (to.empty())
        return;
    strcpy_s(own[place], to.c_str());
    m->text = own[place];
}

static bool SxTake(const char* name, int size)
{
    __try
    {
        size_t n = sizeof(SX_NAME) - 1;
        if (!name || size < (int)n + 1 || memcmp(name, SX_NAME, n) || name[n] < '1' || name[n] > '4' || name[n + 1])
            return false;
        auto get = VcC<SxText*(__cdecl*)(const char*)>(SX_GET);
        SxText* m = get ? get(name) : nullptr;
        if (!m || !m->text)
            return false;
        SxTranslate(name[n] - '1', m);
        SxPut(name[n] - '1', m, VcC<int>(SX_FONT));
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

static void __cdecl HookedSxMessage(const char* name, int size, void* bytes)
{
    if (!SxTake((const char*)bytes, size))
        g_sxMessage(name, size, bytes);
}

static bool SxTakeDirect(SxText* m)
{
    __try
    {
        if (!m || !m->name || strcmp(m->name, "HUD_MESSAGE") || !m->text || !strcmp(m->text, "#Spec_Duck")) // (that one is for some views only)
            return false;
        int place = -1; // its own from before, a free one, or the oldest
        for (int i = SX_CHANNELS; i < SX_PLACES && (place < 0 || g_sxPlaces[place].message != m); i++)
            if (place < 0 || g_sxPlaces[i].message == m || (g_sxPlaces[place].message && (!g_sxPlaces[i].message || g_sxPlaces[i].since < g_sxPlaces[place].since)))
                place = i;
        SxTranslate(place, m);
        SxPut(place, m, VcC<int>(SX_BIG_FONT));
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

static void __fastcall HookedSxDirect(unsigned char* hud, void* edx, SxText* message)
{
    if (!SxTakeDirect(message))
        g_sxDirect(hud, edx, message);
}

static void SxDrawAll(unsigned char* hud, float now)
{
    __try
    {
        bool any = false;
        for (auto& p : g_sxPlaces)
        {
            SxText* m = p.message;
            if (!m)
                continue;
            if (p.since > now) // (another map: the clock began again)
                p.since = now;
            float lasts = m->fadeIn * (m->effect == 2 ? (float)strlen(m->text) : 1.0f) + m->fadeOut + m->hold;
            if (p.since + lasts < now)
            {
                p.message = nullptr;
                continue;
            }
            ((SxScanFn)(SX_SCAN + g_vcClient))(hud, nullptr, &p, now - p.since, p.font);
            any = true;
        }
        if (any)
        {
            *(float*)(hud + 0x228) = VcC<float>(SX_NOW);
            *(int*)(hud + 0x10) |= 1;
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        memset(g_sxPlaces, 0, sizeof(g_sxPlaces));
        static int reports = 0;
        if (reports++ < 3)
            Log("texts on the screen: an error drawing them");
    }
}

static int __fastcall HookedSxDraw(unsigned char* hud, void* edx, float now)
{
    int r = g_sxDraw(hud, edx, now);
    SxDrawAll(hud, now);
    return r;
}

// The menus of the new characters' emotes are in the newer titles.txt (new_content.inl, NC_TABLES), and the engine reads that file as it starts,
// before our archives are there: "#CSO_EmotionBF" was all one saw of the menu (#364). Read again, once, from the first picture of a match.
// 0x024a1df0 reads it (cdecl), 0x03ec3c4c its texts: the old ones aren't freed, somebody may still be showing one.
static const DWORD SX_HW_TITLES = 0x024a1df0, SX_HW_TEXTS = 0x03ec3c4c;
static void SxNewMenus()
{
    static bool done = false;
    if (done || !g_ncTables || !g_vcHwKnown)
        return;
    done = true;
    static const unsigned char code[] = { 0x55, 0x8b, 0xec, 0x51, 0xa1 };
    auto get = VcC<SxText*(__cdecl*)(const char*)>(SX_GET);
    if (!get || get("CSO_EmotionBF") || !Readable((void*)(SX_HW_TITLES + g_vcHw), sizeof(code)) || memcmp((void*)(SX_HW_TITLES + g_vcHw), code, sizeof(code)))
        return;
    void*& texts = *(void**)(SX_HW_TEXTS + g_vcHw);
    void* old = texts;
    texts = nullptr;
    ((void(__cdecl*)())(SX_HW_TITLES + g_vcHw))();
    if (!texts)
        texts = old;
    Log("new content: the menus of the new characters' emotes: %s", get("CSO_EmotionBF") ? "read" : "not in the archive");
}

static void InstallScreenTexts() // (g_vcClient is set)
{
    static const unsigned char message[] = { 0x55, 0x8b, 0xec, 0x56, 0xff, 0x75, 0x0c, 0xff, 0x75, 0x10, 0xe8 }, draw[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x14, 0x0f, 0x57 },
        scan[] = { 0x55, 0x8b, 0xec, 0x81, 0xec, 0x24, 0x0b, 0x00, 0x00 };
    bool ok = Readable((void*)(SX_SCAN + g_vcClient), sizeof(scan)) && !memcmp((void*)(SX_SCAN + g_vcClient), scan, sizeof(scan)) &&
        VcHook(SX_DRAW + g_vcClient, draw, sizeof(draw), 6, (void*)HookedSxDraw, (void**)&g_sxDraw) &&
        VcHook(SX_MESSAGE + g_vcClient, message, sizeof(message), 7, (void*)HookedSxMessage, (void**)&g_sxMessage);
    static const unsigned char direct[] = { 0x55, 0x8b, 0xec, 0x56, 0x57, 0x8b, 0xf1, 0xff, 0x15 };
    if (ok && !VcHook(SX_DIRECT + g_vcClient, direct, sizeof(direct), 5, (void*)HookedSxDirect, (void**)&g_sxDirect))
        Log("texts on the screen: the director's are still one at a time");
    Log("texts on the screen: %s", ok ? "one for each of the server's four channels" : "client.dll isn't the expected one, only the last one is seen");
}
