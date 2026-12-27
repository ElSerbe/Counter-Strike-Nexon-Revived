// ---------------------------------------------------------------- the lobby's banner: Patreon first, the Season Pass on the next page
// GameUI's CSeasonSystemBanner (the lobby's lower right corner) draws the season's picture and rank and does nothing when it's clicked.
// Two pages in it now: Yuri's Patreon picture (gen_patreon_banner.py; the launcher packs it for the game), which opens the page in the
// player's browser, and the season as it was. The strip with the arrows turns the page. The banner's own functions for "think" and the
// mouse are taken from its vtable; the season's parts keep being shown and hidden by the game, and ours are put over that every think.
static const DWORD PB_VTABLE = 0x1093fce4, PB_THINK = 0x104d4b60, PB_SHOW = 0x104d4bc0;
static const DWORD PB_NEW = 0x107b1428, PB_IMAGE = 0x10710d50, PB_BOUNDS = 0x106f84e0; // new(size), ImagePanel(parent, name), SetBounds
static const DWORD PB_MOVED = 0x106f5df0, PB_PRESSED = 0x106f68a0, PB_RELEASED = 0x106f68b0;
static const char* const PB_URL = "https://patreon.com/ltsYuri"; // (the launcher's; the first letter is an l)
static const int PB_LEFT = 10, PB_TOP = 12, PB_WIDTH = 188, PB_STRIP = 148, PB_STRIP_TALL = 22;
struct PbBanner
{
    void* self = nullptr;
    void* picture = nullptr;
    void* strip[2] = {};
    int page = 0, shown = -1, x = 0, y = 0;
    bool down = false;
};
static PbBanner g_pb;

static void PbShow(void* panel, bool on)
{
    ((void(__thiscall*)(void*, int))(*(DWORD**)panel)[0xac / 4])(panel, on); // SetVisible
}

static void PbNoMouse(void* panel)
{
    ((void(__thiscall*)(void*, int))(*(DWORD**)panel)[0x218 / 4])(panel, 0);
    ((void(__thiscall*)(void*, int))(*(DWORD**)panel)[0x21c / 4])(panel, 0);
}

static void* PbPicture(void* parent, const char* name, const char* file, int y, int tall)
{
    void* mem = ((void*(__cdecl*)(unsigned))(PB_NEW + g_gameUiDelta))(0x104);
    if (!mem)
        return nullptr;
    void* p = ((void*(__thiscall*)(void*, void*, const char*))(PB_IMAGE + g_gameUiDelta))(mem, parent, name);
    ((void(__thiscall*)(void*, const char*, int))(*(DWORD**)p)[0x280 / 4])(p, file, (int)strlen(file)); // SetImage
    ((void(__thiscall*)(void*, int, int, int, int))(PB_BOUNDS + g_gameUiDelta))(p, PB_LEFT, y, PB_WIDTH, tall);
    PbNoMouse(p); // (the click is the banner's)
    return p;
}

static void __fastcall PbThink(void* self, void*)
{
    if (g_pb.self != self)
    {
        g_pb = PbBanner();
        g_pb.self = self;
        for (int i = 0x58; i <= 0x61; i++)
            if (void* part = ((void**)self)[i])
                PbNoMouse(part);
        g_pb.picture = PbPicture(self, "CsnzrPatreon", "resource/lobby/csnzr_patreon", PB_TOP, 231);
        g_pb.strip[0] = PbPicture(self, "CsnzrPage1", "resource/lobby/csnzr_page1", PB_STRIP, PB_STRIP_TALL);
        g_pb.strip[1] = PbPicture(self, "CsnzrPage2", "resource/lobby/csnzr_page2", PB_STRIP, PB_STRIP_TALL);
        if (!g_pb.picture || !g_pb.strip[0] || !g_pb.strip[1])
            g_pb.page = 1;
        Log("lobby: the banner has a Patreon page and the Season Pass on the next one");
    }
    ((void(__thiscall*)(void*))(PB_THINK + g_gameUiDelta))(self);
    if (g_pb.shown != g_pb.page)
    {
        g_pb.shown = g_pb.page;
        if (g_pb.page == 1)
            ((void(__thiscall*)(void*, int))(PB_SHOW + g_gameUiDelta))(self, ((unsigned char*)self)[0x18c]);
        if (g_pb.picture)
            PbShow(g_pb.picture, g_pb.page == 0);
        for (int i = 0; i < 2; i++)
            if (g_pb.strip[i])
                PbShow(g_pb.strip[i], g_pb.page == i);
    }
    if (g_pb.page == 0)
        for (int i = 0x58; i <= 0x62; i++)
            if (void* part = ((void**)self)[i])
                PbShow(part, false);
}

static void __fastcall PbMoved(void* self, void*, int x, int y)
{
    if (self == g_pb.self)
        g_pb.x = x, g_pb.y = y;
}

static void __fastcall PbPressed(void* self, void*, int)
{
    if (self == g_pb.self)
        g_pb.down = true;
}

static DWORD WINAPI PbOpen(void*)
{
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    INT_PTR r = (INT_PTR)ShellExecuteA(nullptr, "open", PB_URL, nullptr, nullptr, SW_SHOWNORMAL);
    Log("lobby: Patreon's page in the browser: %s (%d)", r > 32 ? "ok" : "it didn't open", (int)r);
    CoUninitialize();
    return 0;
}

static void __fastcall PbReleased(void* self, void*, int)
{
    if (self != g_pb.self || !g_pb.down)
        return;
    g_pb.down = false;
    if (g_pb.y >= PB_STRIP - 3 && g_pb.y < PB_STRIP + PB_STRIP_TALL + 3)
    {
        g_pb.page ^= 1;
        return;
    }
    static DWORD last;
    if (g_pb.page != 0 || (last && GetTickCount() - last < 2000)) // (a double click is one)
        return;
    last = GetTickCount() | 1;
    if (GetPrivateProfileIntA("BotAssist", "OpenLinks", 1, (std::string(g_dir) + "botassist.ini").c_str()) == 0)
        Log("lobby: Patreon's page not opened (OpenLinks=0)");
    else if (HANDLE t = CreateThread(nullptr, 0, PbOpen, nullptr, 0, nullptr))
        CloseHandle(t);
}

static void HookPatreonBanner()
{
    struct { DWORD slot, was; void* now; } list[] = { { 0x1a0, PB_THINK, (void*)PbThink }, { 0x1bc, PB_MOVED, (void*)PbMoved },
        { 0x1c8, PB_PRESSED, (void*)PbPressed }, { 0x1d0, PB_RELEASED, (void*)PbReleased } };
    DWORD* table = (DWORD*)(PB_VTABLE + g_gameUiDelta);
    bool ok = Readable(table, 0x320);
    for (auto& l : list)
        ok = ok && table[l.slot / 4] == l.was + g_gameUiDelta;
    DWORD old;
    if (ok && (ok = VirtualProtect(table, 0x320, PAGE_READWRITE, &old) != 0))
    {
        for (auto& l : list)
            table[l.slot / 4] = (DWORD)l.now;
        VirtualProtect(table, 0x320, old, &old);
    }
    Log("lobby: the banner's Patreon page %s", ok ? "ok" : "NOT added (unexpected GameUI.dll)");
}
