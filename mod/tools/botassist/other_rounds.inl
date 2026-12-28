// ---------------------------------------------------------------- the rounds of the "Other" modes in the windows of the lobby
// Many of those modes are won by rounds, but they're played over a deathmatch, whose limit is in points: 80 at least in Team
// Deathmatch. That's what the windows offered, so a Deathrun was to forty rounds or more, which nobody finishes (the event of
// 2026-12-27). Their line in modes.txt has the rounds now ("least most usual step"), and here the list of points becomes that one, with
// "Rounds" instead of "Kills". The server takes them (othermodes.cpp), and the plugin counts them (csnz_modes.inc's match_rounds).
//
// The host's windows know which mode was clicked. A guest only gets the number, but less than the least of the points can't be
// anything but rounds.
static const DWORD GAMEUI_LIMIT_LIST = 0x105c5b80;  // fills a list: cdecl (combo, 3 win 4 kills 5 time 6 rounds, value, mode, room's, bool)
static const DWORD GAMEUI_LIMIT_WORDS = 0x105c1e20; // "40" -> "40 Kills": cdecl (wchar_t*, mode)
static const DWORD GAMEUI_LIMITS = 0x10b8d048;      // the object with the ranges: vfunc 0x58 (out[4]: step, usual, most, least; mode; 0 win 1 kills)
static const DWORD GAMEUI_ROOM_WINDOW = 0x105b96a0, GAMEUI_ROOM_WINDOW_SIZE = 7446;
typedef void(__cdecl* LimitListFn)(void*, int, int, int, int, int);
typedef void(__cdecl* LimitWordsFn)(wchar_t*, int);
typedef void*(__fastcall* LimitRangeFn)(void*, void*, int*, int, int);
static LimitListFn g_limitList;
static LimitWordsFn g_limitWords;
static LimitRangeFn g_limitRange;
static int g_orChosen = -1;    // the tile that was clicked last (of g_otherModes)
static bool g_orFresh = false; // and no room has it yet
static bool g_orRoom = false;  // a room's window was filled since
static const int* g_orList;    // the list being filled now: least, most, usual, step

static bool OrFits(const int* r, int n) { return n >= r[0] && n <= r[1] && (n - r[0]) % r[3] == 0; }

// how many points the game's mode asks for at least, for the two that rounds are played over
static int OrLeast(int mode) { return mode == 1 ? 20 : mode == 2 ? 80 : 0; }

static void OrRead(const std::string& text, int* r)
{
    if (sscanf_s(text.c_str(), "%d %d %d %d", &r[0], &r[1], &r[2], &r[3]) != 4 || r[0] < 1 || r[1] <= r[0] || r[1] > 99 || r[2] < r[0] || r[2] > r[1] || r[3] < 1)
        r[0] = r[1] = r[2] = r[3] = 0;
}

static void OrChosen(int which) // (-1: one of the game's modes)
{
    g_orChosen = which;
    g_orFresh = which >= 0;
}

static void* __fastcall HookedLimitRange(void* self, void*, int* out, int mode, int kind)
{
    void* r = g_limitRange(self, nullptr, out, mode, kind);
    if (g_orList && kind == 1 && Readable(out, 16))
    {
        out[0] = g_orList[3];
        out[1] = g_orList[2];
        out[2] = g_orList[1];
        out[3] = g_orList[0];
    }
    return r;
}

static bool OrHookRange()
{
    if (g_limitRange)
        return true;
    void** object = *(void***)(GAMEUI_LIMITS + g_gameUiDelta);
    DWORD old;
    if (!Readable(object, 4) || !Readable(*object, 0x5c))
        return false;
    void** at = (void**)((unsigned char*)*object + 0x58);
    if (!Readable(*at, 16) || !VirtualProtect(at, 4, PAGE_EXECUTE_READWRITE, &old))
        return false;
    g_limitRange = (LimitRangeFn)*at;
    *at = (void*)HookedLimitRange;
    VirtualProtect(at, 4, old, &old);
    return true;
}

static void __cdecl HookedLimitList(void* combo, int kind, int value, int mode, int a, int b)
{
    if (kind != 4 || !combo || !OrLeast(mode) || !OrHookRange())
    {
        g_limitList(combo, kind, value, mode, a, b);
        return;
    }
    DWORD from = (DWORD)_ReturnAddress() - g_gameUiDelta;
    bool room = from >= GAMEUI_ROOM_WINDOW && from < GAMEUI_ROOM_WINDOW + GAMEUI_ROOM_WINDOW_SIZE;
    if (!room && g_orRoom && !g_orFresh)
        g_orChosen = -1; // (the window to make another room: nothing was clicked for it yet)
    const int* r = g_orChosen >= 0 && g_orChosen < (int)g_otherModes.size() && g_otherModes[g_orChosen].mode == mode ? g_otherModes[g_orChosen].rounds : nullptr;
    int only[4] = { value, value, value, 0 };
    if (r && !r[3])
        r = nullptr;
    if (r && room && !g_orFresh && !OrFits(r, value))
        r = nullptr;
    if (room)
    {
        g_orRoom = true;
        if (r && OrFits(r, value))
            g_orFresh = false;
        if (!r && value > 0 && value < OrLeast(mode))
            r = only; // (somebody else's room)
    }
    else
        g_orRoom = false;
    g_orList = r;
    g_limitList(combo, kind, r && r[3] && !OrFits(r, value) ? r[2] : value, mode, a, b);
    g_orList = nullptr;
}

static void __cdecl HookedLimitWords(wchar_t* text, int mode)
{
    int n = text ? _wtoi(text) : 0;
    g_limitWords(text, n > 0 && n < OrLeast(mode) ? 8 : mode); // (8: Zombie Mode, whose limit says "Rounds")
}

static void HookOtherRounds()
{
    unsigned char *list = (unsigned char*)(GAMEUI_LIMIT_LIST + g_gameUiDelta), *words = (unsigned char*)(GAMEUI_LIMIT_WORDS + g_gameUiDelta);
    if (g_otherModes.empty())
        return;
    bool ok = Readable(list, 10) && Readable(words, 9) && !memcmp(list, "\x55\x8b\xec\x6a\xff\x68", 6) && !memcmp(words, "\x55\x8b\xec\x81\xec\x0c\x02", 7);
    if (ok)
    {
        g_limitList = (LimitListFn)DetourCdecl(list, 10, (void*)HookedLimitList);
        g_limitWords = (LimitWordsFn)DetourCdecl(words, 9, (void*)HookedLimitWords);
    }
    Log("Other modes: rounds in the lobby's windows %s", ok ? "ok" : "NOT done");
}
