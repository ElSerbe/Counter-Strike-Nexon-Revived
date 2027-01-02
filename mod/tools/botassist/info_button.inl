// ---------------------------------------------------------------- the taskbar's Info button (#153, #415)
// CSOTaskbar::OnCommand "OpenStatisticDlg" (0x105977df) shows the main panel's page 0x12, the statistics window, and asks Nexon's servers
// for the player's record by name: offline that part stays empty (the profile page has it, in the VIP button). The window's last tab is the
// game's Encyclopedia: every weapon, character, costume and item, owned or not, each with how to get it, and the modes. The button opens it
// there, as the game itself does from an item (GameUI 0x10432570); our server answers what it asks (encyclopedia.cpp). The jump skips both
// calls: the page and the record (up to the epilogue).
static const DWORD GAMEUI_STATISTIC_PAGE = 0x105977fb, GAMEUI_STATISTIC_RETURN = 0x10597834, GAMEUI_MAIN_FRAME = 0x10b844fc;
static DWORD g_statisticReturn;

// What the Encyclopedia shows in grey is what its manager hasn't marked as the player's. It looks at the inventory when the table of items
// comes, at the login, and here the inventory comes after it: everything stayed grey, and nothing at all was left without "Display Unowned
// Weapons" (#457). So each time the window opens it looks again, with the function the game itself has for it.
static const DWORD HW_ENCYCLOPEDIA = 0x02ecb9a4, HW_ENCYCLOPEDIA_FILL = 0x02006ea0;
static void EncyclopediaOwned()
{
    static const BYTE code[] = { 0x55, 0x8b, 0xec, 0x6a, 0xff, 0x68 };
    BYTE* fill = (BYTE*)(HW_ENCYCLOPEDIA_FILL + g_trHw);
    if (!g_trHw || !Readable(fill, sizeof(code)) || memcmp(fill, code, sizeof(code)))
        return;
    void* manager = *(void**)(HW_ENCYCLOPEDIA + g_trHw);
    if (!Readable(manager, 0xd4))
        return;
    DWORD start = GetTickCount();
    ((void(__thiscall*)(void*))fill)(manager);
    Log("encyclopedia: what the player has, marked again (%u ms)", GetTickCount() - start);
}

static void __cdecl OnInfoButton()
{
    EncyclopediaOwned();
    typedef void*(__cdecl* PagesFn)();
    void* pages = ((PagesFn)(GAMEUI_PAGE_MANAGER + g_gameUiDelta))();
    typedef void(__thiscall* ShowPageFn)(void*, int);
    (*(ShowPageFn**)pages)[0x64 / 4](pages, 0x12);
    char* frame = *(char**)(GAMEUI_MAIN_FRAME + g_gameUiDelta);
    char* window = Readable(frame + 0xea8, 4) ? *(char**)(frame + 0xea8) : NULL;
    if (!Readable(window, 0x160) || !*(void**)(window + 0x158)) // (the tab's own panel)
        return;
    typedef void(__thiscall* TabFn)(void*, const char*);
    (*(TabFn**)window)[0x30c / 4](window, "Encyclopedia");
    // the other tabs only had what Nexon's servers counted: empty here, so they don't show
    typedef void*(__thiscall* ButtonFn)(void*, const char*);
    typedef void(__thiscall* ShowFn)(void*, int);
    typedef void(__thiscall* BoundsFn)(void*, int*, int*, int*, int*);
    typedef void(__thiscall* MoveFn)(void*, int, int);
    void* tabs = *(void**)(window + 0x148);
    if (!Readable(tabs, 0x50))
        return;
    ButtonFn button = (ButtonFn)(0x107544a0 + g_gameUiDelta);
    void *first = button(tabs, "PopularInfo"), *ours = button(tabs, "Encyclopedia");
    if (!first || !ours)
        return;
    for (const char* name : { "PopularInfo", "ZombieMode", "OriginalMode" })
        if (void* tab = button(tabs, name))
            (*(ShowFn**)tab)[0xac / 4](tab, 0);
    int x = 0, y = 0, wide = 0, tall = 0;
    ((BoundsFn)(0x106f3c80 + g_gameUiDelta))(first, &x, &y, &wide, &tall);
    ((MoveFn)(0x106f8a40 + g_gameUiDelta))(ours, x, y);
}

static __declspec(naked) void StatisticStub()
{
    __asm {
        pushad
        call OnInfoButton
        popad
        jmp dword ptr [g_statisticReturn]
    }
}
