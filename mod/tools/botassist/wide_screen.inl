// ---------------------------------------------------------------- ultrawide screens (#404)
// The engine only takes the screen's sizes of 16:9, 16:10, 4:3, 5:4 and 2560x1080 (hw.dll 0x02309370, stdcall width, height), so on a
// 3440x1440 monitor the options never listed its own size. The rest of the game is ready for any: with the options' "New Widescreen" the
// view opens to the sides by the real shape of the screen (0x023fc880). Here every size at least twice as wide as tall is let in too.
// The list (up to 32 sizes of 16 bytes at +0x38 of the object at 0x02f2ddd8, how many at +0x248) is made before this file is loaded, so the
// monitor's own ones are added at the end of it; when the game makes it again, it asks the filter.
static const DWORD WS_FILTER = 0x02309370, WS_OBJECT = 0x02f2ddd8;
static const int WS_LIST = 0x38, WS_COUNT = 0x248, WS_MOST = 32;
typedef int(__stdcall* WsFilterFn)(int, int);
static WsFilterFn g_wsFilter;

static bool WsWide(int w, int h) { return h >= 720 && w >= h * 2 && w <= h * 4; }

static int __stdcall HookedWsFilter(int w, int h) { return WsWide(w, h) ? 1 : g_wsFilter(w, h) & 0xff; }

static void InstallWideScreen(HMODULE module)
{
    static const unsigned char code[] = { 0x55, 0x8b, 0xec, 0x8b, 0x55, 0x08 }; // push ebp; mov ebp, esp; mov edx, [ebp+8]
    DWORD hw = (DWORD)module - HW_IMAGE_BASE;
    if (!module || g_wsFilter || !VcHook(WS_FILTER + hw, code, sizeof(code), 6, (void*)HookedWsFilter, (void**)&g_wsFilter))
        return;
    unsigned char* o = Readable((void*)(WS_OBJECT + hw), 4) ? *(unsigned char**)(WS_OBJECT + hw) : nullptr;
    if (!o || !Readable(o, WS_COUNT + 4))
        return;
    int& count = *(int*)(o + WS_COUNT);
    int(*list)[4] = (int(*)[4])(o + WS_LIST);
    if (count < 1 || count > WS_MOST)
        return;
    DEVMODEA m;
    memset(&m, 0, sizeof(m));
    m.dmSize = sizeof(m);
    for (DWORD i = 0; count < WS_MOST && EnumDisplaySettingsA(nullptr, i, &m); i++)
    {
        int w = (int)m.dmPelsWidth, h = (int)m.dmPelsHeight;
        bool had = !WsWide(w, h) || m.dmBitsPerPel != 32;
        for (int k = 0; k < count && !had; k++)
            had = list[k][0] == w && list[k][1] == h;
        if (had)
            continue;
        memcpy(list[count], list[0], sizeof(list[0]));
        list[count][0] = w, list[count][1] = h;
        count++;
        Log("screen: %d x %d added to the options' sizes", w, h);
    }
}
