// ---------------------------------------------------------------- the "Other" modes' names in the lobby
// A room that plays one of them is a room of the game's mode it's made over, and that's what the game wrote: "Deathmatch" for a Battle
// Royale, in the list of rooms and in the room's own window (the user, 2026-12-28).
//   - The list: this PC's server puts the name behind the room's, after a 2 (transfer.cpp's WithModeName), for the rooms of here and the
//     ones of other PCs. It's taken off before the game reads the entry, and put back after it: the same entry is read again when the
//     list is sorted or searched.
//   - The room's window: the server says it (/api/roommode), a guest's own server too (it knows which room they went to).
static const DWORD GAMEUI_LIST_ENTRY = 0x10441450; // cdecl (KeyValues*, room): one line of the list. The room's name, wchar_t[256], at +0x5c
typedef void(__cdecl* ListEntryFn)(void**, unsigned char*);
typedef void(__fastcall* RoomWindowFn)(unsigned char*, void*);
static ListEntryFn g_listEntry;
static RoomWindowFn g_roomWindow;
static unsigned char* g_onWindow;
static void* g_onWindowTable;
static volatile LONG g_onAsking;
static CRITICAL_SECTION g_onLock;
static std::wstring g_onName, g_onShown; // the server's answer; what the window says
static UINT_PTR g_onTimer;
static int g_onTicks;

static void __cdecl HookedListEntry(void** line, unsigned char* room)
{
    wchar_t* mark = nullptr;
    if (line && Readable(room + 0x5c, 512))
        for (wchar_t* c = (wchar_t*)(room + 0x5c); c < (wchar_t*)(room + 0x5c) + 255 && *c; c++)
            if (*c == 2)
            {
                mark = c;
                *c = 0;
                break;
            }
    g_listEntry(line, room);
    if (!mark)
        return;
    typedef void(__fastcall * SetTextFn)(void*, void*, const char*, const wchar_t*);
    SetTextFn set = *(SetTextFn*)((unsigned char*)*line + 0x44); // KeyValues::SetWString
    set(line, nullptr, "RoomMode", mark + 1);
    set(line, nullptr, "RoomMode2", mark + 1);
    *mark = 2;
}

// the label of the mode in the room's window (+0x3c)
static void OnShow(const std::wstring& name)
{
    __try
    {
        void** label = g_onWindow && Readable(g_onWindow, 0x40) && *(void**)g_onWindow == g_onWindowTable ? *(void***)(g_onWindow + 0x3c) : nullptr;
        if (label && Readable(label, 4) && Readable(*label, 0x28c))
            (*(void(__fastcall**)(void*, void*, const wchar_t*))((unsigned char*)*label + 0x288))(label, nullptr, name.c_str());
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

static DWORD WINAPI OnAskThread(LPVOID)
{
    Sleep(250); // (the server may be giving the mode to the room right now)
    std::string name = JsonStr(HttpGet(L"/api/roommode"), "name");
    wchar_t wide[64] = L"";
    MultiByteToWideChar(CP_UTF8, 0, name.c_str(), -1, wide, 63);
    EnterCriticalSection(&g_onLock);
    g_onName = wide;
    LeaveCriticalSection(&g_onLock);
    InterlockedExchange(&g_onAsking, 0);
    return 0;
}

static void OnAsk()
{
    if (!InterlockedExchange(&g_onAsking, 1))
        CloseHandle(CreateThread(NULL, 0, OnAskThread, NULL, 0, NULL));
}

static void OnRefill();
static void CALLBACK OnTimer(HWND, UINT, UINT_PTR id, DWORD)
{
    g_onTicks++;
    if (g_onTicks == 5 || g_onTicks == 12) // (and once more: a guest's server hears of a change some seconds later)
        OnAsk();
    if (g_onTicks >= 16 || !g_onWindow || !Readable(g_onWindow, 4) || *(void**)g_onWindow != g_onWindowTable)
    {
        KillTimer(nullptr, id);
        g_onTimer = 0;
        return;
    }
    EnterCriticalSection(&g_onLock);
    std::wstring name = g_onName;
    LeaveCriticalSection(&g_onLock);
    if (name == g_onShown)
        return;
    g_onShown = name;
    if (name.empty())
        OnRefill(); // (the game's own name again)
    else
        OnShow(name);
}

static void __fastcall HookedRoomWindow(unsigned char* self, void* edx)
{
    g_roomWindow(self, edx);
    if (!self || !Readable(self, 0x40))
        return;
    g_onWindow = self;
    g_onWindowTable = *(void**)self;
    if (!g_onShown.empty())
        OnShow(g_onShown);
    g_onTicks = 0;
    if (!g_onTimer)
        g_onTimer = SetTimer(nullptr, 0, 400, OnTimer);
    OnAsk();
}

static void OnRefill()
{
    __try
    {
        g_roomWindow(g_onWindow, nullptr);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

static void HookOtherNames()
{
    static const unsigned char start[] = { 0x55, 0x8b, 0xec, 0x6a, 0xff };
    unsigned char *entry = (unsigned char*)(GAMEUI_LIST_ENTRY + g_gameUiDelta), *window = (unsigned char*)(GAMEUI_ROOM_WINDOW + g_gameUiDelta);
    if (g_otherModes.empty() || g_listEntry)
        return;
    bool ok = Readable(entry, 5) && Readable(window, 5) && !memcmp(entry, start, 5) && !memcmp(window, start, 5);
    if (ok)
    {
        InitializeCriticalSection(&g_onLock);
        g_listEntry = (ListEntryFn)DetourCdecl(entry, 5, (void*)HookedListEntry);
        g_roomWindow = (RoomWindowFn)DetourCdecl(window, 5, (void*)HookedRoomWindow);
    }
    Log("Other modes: their names in the lobby %s", ok ? "ok" : "NOT done");
}
