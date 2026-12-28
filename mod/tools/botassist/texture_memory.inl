// The textures when the game is running out of memory. The game is a 32-bit program: it can't have more than 4 GB, whatever the PC
// has. A match takes some 1.7 GB with a modern graphics card, but the driver of an old Intel one (HD Graphics 3000) keeps every
// texture in the game's own memory: 4,046 of its 4,096 MB were in use, and it closed on the next thing it asked for (#323: ten
// times in one PC, 0xC0000017). From TM_SHORT MB left the textures still to come are uploaded at 256 pixels at most, and from
// TM_VERY_SHORT at 128: the engine has the setting (gl_max_size), but doesn't look at it with cards that take any size. Most of
// the memory is in the sprites of the weapons' effects, some 8,000 a match that come compressed: those are made smaller here
// (texture_blocks.inl), to half of that size.
#include "texture_blocks.inl"
static const DWORD TM_LOAD = 0x023f2f70, TM_TABLE = 0x051ec940, TM_COUNT = 0x031bf8b8, TM_ANY_SIZE = 0x031bf8bc, TM_MAX_SIZE = 0x02e1071c, TM_COMPRESSED = 0x02f2b120;
static const int TM_ENTRY = 0xa0, TM_NAME = 0x18, TM_KIND = 0x9c;
static const unsigned TM_SHORT = 1600, TM_VERY_SHORT = 900; // MB
typedef void(__stdcall* TmCompressedFn)(unsigned target, int level, unsigned format, int w, int h, int border, int size, const void* data);
typedef unsigned(__cdecl* TmLoadFn)(const char* name, int kind, int w, int h, void* data, int mips, int format, void* palette, int filter);
static TmLoadFn g_tmLoad = nullptr;
static DWORD g_tmHw = 0;                         // where hw.dll is, from where it was made for
static int g_tmForced = 0;                       // CSNZ_TEXTURES=<pixels>: always that size at most; negative: as if there were so many MB less (tests)
static int g_tmLimit = 0, g_tmAsked = 0;         // pixels now (0: as they come)
static unsigned g_tmKB[0x10000] = {};            // what each takes, by its number
static bool g_tmPacked[0x10000] = {};            // it came compressed
static unsigned g_tmSmaller = 0, g_tmSaved = 0;  // how many were made smaller, and KB saved

static int TmLimit()
{
    if (g_tmForced > 0)
        return g_tmForced;
    if (g_tmAsked++ % 16 == 0)
    {
        MEMORYSTATUSEX m = { sizeof(m) };
        unsigned left = GlobalMemoryStatusEx(&m) ? (unsigned)(m.ullAvailVirtual >> 20) : 4096;
        left -= (std::min)(left, (unsigned)-g_tmForced);
        int limit = left < TM_VERY_SHORT ? 128 : left < TM_SHORT ? 256 : 0;
        if (limit != g_tmLimit)
            Log("textures: %u MB left for the game, from here on they're %s", left, limit == 128 ? "128 pixels at most" : limit ? "256 pixels at most" : "as they come");
        g_tmLimit = limit;
    }
    return g_tmLimit;
}

// the engine's call to glCompressedTexImage2D, while a picture that has to be smaller is loaded
static TmCompressedFn g_tmCompressed = nullptr;
static int g_tmHalves = 0;
static void __stdcall TmSmallerCompressed(unsigned target, int level, unsigned format, int w, int h, int border, int size, const void* data)
{
    static std::vector<unsigned char> s_a, s_b;
    bool dxt1 = format == 0x83f0 || format == 0x83f1;
    if (level || !data || (!dxt1 && format != 0x83f3) || size != w * h / (dxt1 ? 2 : 1))
        return g_tmCompressed(target, level, format, w, h, border, size, data);
    for (int i = 0; i < g_tmHalves; i++)
    {
        s_b.resize(size / 4);
        TbHalf((const unsigned char*)data, w, h, dxt1, s_b.data());
        s_a.swap(s_b);
        data = s_a.data(), w /= 2, h /= 2, size /= 4;
    }
    g_tmCompressed(target, level, format, w, h, border, size, data);
}

static unsigned TmLoadPacked(int limit, const char* name, int kind, int& w, int& h, void* data, int mips, int format, void* palette, int filter)
{
    int own = w, tall = h;
    g_tmHalves = 0;
    while ((w > limit || h > limit) && w % 8 == 0 && h % 8 == 0 && w >= 16 && h >= 16)
        w /= 2, h /= 2, g_tmHalves++;
    TmCompressedFn* call = (TmCompressedFn*)(TM_COMPRESSED + g_tmHw);
    if (!g_tmHalves || !*call)
    {
        w = own, h = tall;
        return g_tmLoad(name, kind, w, h, data, mips, format, palette, filter);
    }
    g_tmCompressed = *call;
    *call = TmSmallerCompressed;
    unsigned tex = g_tmLoad(name, kind, own, tall, data, mips, format, palette, filter);
    *call = g_tmCompressed;
    g_tmSmaller++;
    g_tmSaved += (own * tall - w * h) / (format == 6 || format == 7 ? 2048 : 1024);
    return tex;
}

static unsigned __cdecl HookedTmLoad(const char* name, int kind, int w, int h, void* data, int mips, int format, void* palette, int filter)
{
    NspReadAgain(); // new_sprays.inl
    // models (3), the map's (4) and sprites (5); the menus' and the HUD's pictures stay
    bool packed = format >= 5, can = kind >= 3 && kind <= 5 && (packed ? w > 64 || h > 64 : w > 128 || h > 128) && name && _strnicmp(name, "resource", 8) != 0;
    int limit = can ? TmLimit() : 0, w1 = w, h1 = h;
    unsigned tex;
    if (packed && limit)
        tex = TmLoadPacked(limit / 2, name, kind, w1, h1, data, mips, format, palette, filter);
    else if (!limit || (w <= limit && h <= limit))
        tex = g_tmLoad(name, kind, w, h, data, mips, format, palette, filter);
    else
    {
        float* maxSize = (float*)(TM_MAX_SIZE + g_tmHw);
        int* anySize = (int*)(TM_ANY_SIZE + g_tmHw);
        float ownSize = *maxSize;
        int ownAny = *anySize;
        *maxSize = (float)limit;
        *anySize = 0;
        tex = g_tmLoad(name, kind, w, h, data, mips, format, palette, filter);
        *maxSize = ownSize;
        *anySize = ownAny;
        w1 = (std::min)(w, limit), h1 = (std::min)(h, limit);
        g_tmSmaller++;
        g_tmSaved += (w * h - w1 * h1) / 256;
    }
    // (6 and 7 are DXT1, half a byte a pixel; 5 and 8, a whole one; the smaller copies, a third more)
    unsigned kb = w1 * h1 * (packed ? 1 : 4) / (format == 6 || format == 7 ? 2 : 1) / 1024;
    g_tmKB[tex & 0xffff] = mips ? kb * 4 / 3 : kb;
    g_tmPacked[tex & 0xffff] = packed;
    return tex;
}

// what the textures take, by kind, and with little left also where the rest of the memory is
static void TextureReport()
{
    static int s_last = 0;
    static DWORD s_shortAt = 0;
    __try
    {
        int n = *(int*)(TM_COUNT + g_tmHw);
        MEMORYSTATUSEX m = { sizeof(m) };
        bool little = GlobalMemoryStatusEx(&m) && (m.ullAvailVirtual >> 20) < TM_SHORT;
        if (n <= 0 || n > 32000 || (abs(n - s_last) < 200 && !(little && GetTickCount() - s_shortAt > 300000)))
            return;
        s_last = n;
        unsigned kb[4] = {}, packed = 0;
        int count[4] = {}, packedCount = 0;
        for (int i = 0; i < n; i++)
        {
            unsigned char* t = (unsigned char*)(TM_TABLE + g_tmHw) + i * TM_ENTRY;
            int kind = *(int*)(t + TM_KIND), at = kind == 3 ? 0 : kind == 4 ? 1 : kind == 5 ? 2 : 3;
            unsigned short tex = *(unsigned short*)t;
            if (!t[TM_NAME])
                continue;
            kb[at] += g_tmKB[tex];
            count[at]++;
            if (g_tmPacked[tex])
                packed += g_tmKB[tex], packedCount++;
        }
        Log("textures: models %d, %u MB; the map's %d, %u MB; sprites and pictures %d, %u MB; others %d, %u MB; of them compressed %d, %u MB; made smaller %u, %u MB less",
            count[0], kb[0] >> 10, count[1], kb[1] >> 10, count[2], kb[2] >> 10, count[3], kb[3] >> 10, packedCount, packed >> 10, g_tmSmaller, g_tmSaved >> 10);
        if (!little)
            return;
        s_shortAt = GetTickCount();
        unsigned long long used[3][2] = {}; // private, files, programs; in use, only set aside
        MEMORY_BASIC_INFORMATION b;
        for (char* at = nullptr; VirtualQuery(at, &b, sizeof(b)) == sizeof(b);)
        {
            if (b.State != MEM_FREE)
                used[b.Type == MEM_PRIVATE ? 0 : b.Type == MEM_MAPPED ? 1 : 2][b.State == MEM_RESERVE] += b.RegionSize;
            char* next = (char*)b.BaseAddress + b.RegionSize;
            if (next <= at)
                break;
            at = next;
        }
        Log("the game's memory by kind: its own %u MB and %u set aside; files %u and %u; programs %u", (unsigned)(used[0][0] >> 20), (unsigned)(used[0][1] >> 20),
            (unsigned)(used[1][0] >> 20), (unsigned)(used[1][1] >> 20), (unsigned)((used[2][0] + used[2][1]) >> 20));
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

static void InstallTextureMemory()
{
    static const unsigned char code[] = { 0x55, 0x8b, 0xec, 0xb8, 0x34, 0x43, 0x00, 0x00 };
    HMODULE hw = GetModuleHandleA("hw.dll");
    if (g_tmLoad || !hw)
        return;
    g_tmHw = VcDelta(hw);
    char v[16] = {};
    if (GetEnvironmentVariableA("CSNZ_TEXTURES", v, sizeof(v)))
        g_tmForced = atoi(v);
    if (!VcHook(TM_LOAD + g_tmHw, code, sizeof(code), 8, (void*)HookedTmLoad, (void**)&g_tmLoad))
        Log("textures: hw.dll isn't the expected one");
}
