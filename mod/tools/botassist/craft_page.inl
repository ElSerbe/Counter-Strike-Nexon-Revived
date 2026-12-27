// ---------------------------------------------------------------- inventory "Craft" on blueprints, Durables and recipes
// GameUI's item "go to the make page" handler (0x104546d0, ret 8, in a vtable at 0x109222b0) takes the item's ClassName
// and runs "move_to_make_page_WeaponAssem" (FabPlanItem, FabEnduranceItem) or "..._FabExtra<n>" (FabExtraItem). This client's
// ItemFarm has no Crafting / Material Assembly tab any more, so for those three classes it now opens CSNZ_Server's Craft
// page (web/craft, manager/crafting.cpp) instead (the points vouchers are of the first class: they're used, #372). Holding Shift, or the server not answering, does what the game did.
static const DWORD GAMEUI_MAKEPAGE = 0x104546d0;              // 55 8b ec 6a ff  push ebp / mov ebp,esp / push -1
static const DWORD GAMEUI_MAKEPAGE_NEXT = 0x104546d5;         // after those three instructions
static DWORD g_makePageNext, g_makePageOpened;

// the Craft page over the game; false: the server isn't there
static bool OpenCraftPage(const char* from)
{
    bool told = HttpPost(L"/api/openview", "{\"view\":\"craft\"}");
    Log("%s: %s", from, told ? "opening the Craft page" : "server not reachable, the Craft page can't open");
    void* panel = told ? *(void**)(GAMEUI_MAINPANEL + g_gameUiDelta) : nullptr;
    if (panel)
        ((OpenWebEventFn)(GAMEUI_OPENWEBEVENT + g_gameUiDelta))(panel, nullptr);
    return panel != nullptr;
}

// a click takes no more than one: the answer (and the item's new count) needs a moment
static bool UsePointsVoucher(int item)
{
    static DWORD last = 0;
    if ((int)(GetTickCount() - last) < 500 && last)
        return true;
    char body[40];
    sprintf_s(body, "{\"item\":%d}", item);
    std::string reply;
    bool used = HttpPost(L"/api/usevoucher", body, &reply) && reply.find("true") != std::string::npos;
    last = GetTickCount() | 1;
    Log("inventory: points voucher %d %s", item, used ? "used" : "not used");
    return used;
}

static int __stdcall OnMakePage(int item, const char* className)
{
    if (item >= 5224 && item <= 5227 && UsePointsVoucher(item)) // SKULL, BALROG, JANUS and Maverick points (#372)
        return 1;
    if (!className || !Readable(className, 4))
        return 0;
    if (strcmp(className, "FabPlanItem") && strcmp(className, "FabEnduranceItem") && strcmp(className, "FabExtraItem"))
        return 0;
    if (GetKeyState(VK_SHIFT) & 0x8000)
        return 0;
    return OpenCraftPage("inventory craft") ? 1 : 0;
}

static __declspec(naked) void MakePageStub()
{
    __asm {
        pushad
        push dword ptr [esp + 32 + 8] // the class name (2nd argument, above pushad's 32 bytes and the return address)
        push dword ptr [esp + 36 + 4] // the item's number (1st)
        call OnMakePage
        mov g_makePageOpened, eax
        popad
        cmp g_makePageOpened, 0
        jne opened
        push ebp // the instructions the jump replaced
        mov ebp, esp
        push -1
        jmp dword ptr [g_makePageNext]
    opened:
        ret 8
    }
}

static void HookMakePage()
{
    unsigned char* site = (unsigned char*)(GAMEUI_MAKEPAGE + g_gameUiDelta);
    static const unsigned char expect[5] = { 0x55, 0x8b, 0xec, 0x6a, 0xff };
    if (!Readable(site, 5) || memcmp(site, expect, 5))
    {
        Log("GameUI make-page handler has unexpected code: inventory Craft left as it is");
        return;
    }
    g_makePageNext = GAMEUI_MAKEPAGE_NEXT + g_gameUiDelta;
    DWORD old;
    VirtualProtect(site, 5, PAGE_EXECUTE_READWRITE, &old);
    site[0] = 0xe9;
    *(int*)(site + 1) = (int)((unsigned char*)MakePageStub - (site + 5));
    VirtualProtect(site, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), site, 5);
    Log("inventory Craft on blueprints / Durables / recipes opens the Craft page (Shift: the game's own page)");
}

// ---------------------------------------------------------------- the craft menu's "Crafting" tab
// The craft menu (GameUI CItemFarmLeftDlg, constructor 0x10538150) has eight tabs, made by 0x105ee590; the classic Crafting isn't
// one of them in this client. The menu is made while GameUI starts, before botassist is there, so AddCraftTab adds a ninth button
// to it later, as 0x105ee590 makes each of them, with the text the game still has ("Crafting"); the tab group places it by itself.
// A click on a tab arrives at the dialog's vfunc 0x304 (the button): ours opens the Craft page and the tab that was selected
// stays selected, so the game never has to show a page for it.
static const DWORD GAMEUI_LOBBYPANEL = 0x10b844fc;            // the lobby's panel: +0xe78 CItemFarmDlg, whose +0x140 is the left dialog
static const DWORD GAMEUI_OPNEW = 0x107b1428;                   // cdecl operator new
static const DWORD GAMEUI_TABBUTTON = 0x10751de0;             // thiscall constructor (parent, name, text, 1, group, 0), 0x228 bytes
static const DWORD GAMEUI_PANEL_BOUNDS = 0x106f84e0;             // thiscall (x, y, wide, tall)
static const DWORD GAMEUI_TABBYNAME = 0x107544a0;             // thiscall (group, name) -> the button, 0 if there is none
static const DWORD GAMEUI_SELECTTAB = 0x10756330;             // thiscall (group, button)
static const DWORD GAMEUI_FARMDLG_VT = 0x10958dd8;            // CItemFarmLeftDlg: +0x140 the tab group
static const DWORD GAMEUI_FARMDLG_CLICK = 0x10548df0;         // its vfunc 0x304
static const char CRAFT_TAB[] = "ClassicCraft";
typedef void*(__cdecl* GameNewFn)(size_t size);
typedef void*(__fastcall* TabButtonFn)(void* button, void* edx, void* parent, const char* name, const char* text, int type, void* group, const char* image);
typedef void(__fastcall* SetBoundsFn)(void* panel, void* edx, int x, int y, int wide, int tall);
typedef void*(__fastcall* TabByNameFn)(void* group, void* edx, const char* name);
typedef void(__fastcall* SelectTabFn)(void* group, void* edx, void* button);
typedef void(__fastcall* SetTextFn)(void* button, void* edx, const char* text);
typedef bool(__fastcall* IsSelectedFn)(void* button, void* edx);
typedef void(__fastcall* TabClickFn)(void* dlg, void* edx, void* button);
static bool g_farmTabs; // the click is hooked: without it the tab would show an empty page

// (the game's thread)
static void AddCraftTab()
{
    if (!g_farmTabs)
        return;
    char* lobby = *(char**)(GAMEUI_LOBBYPANEL + g_gameUiDelta);
    char* farm = lobby && Readable(lobby + 0xe78, 4) ? *(char**)(lobby + 0xe78) : nullptr;
    char* dlg = farm && Readable(farm + 0x140, 4) ? *(char**)(farm + 0x140) : nullptr;
    if (!dlg || !Readable(dlg, 0x144) || *(DWORD*)dlg != GAMEUI_FARMDLG_VT + g_gameUiDelta)
        return;
    void* group = *(void**)(dlg + 0x140);
    if (!group || ((TabByNameFn)(GAMEUI_TABBYNAME + g_gameUiDelta))(group, nullptr, CRAFT_TAB))
        return;
    void* button = ((GameNewFn)(GAMEUI_OPNEW + g_gameUiDelta))(0x228);
    if (!button)
        return;
    ((TabButtonFn)(GAMEUI_TABBUTTON + g_gameUiDelta))(button, nullptr, dlg, CRAFT_TAB, CRAFT_TAB, 1, group, nullptr);
    ((SetBoundsFn)(GAMEUI_PANEL_BOUNDS + g_gameUiDelta))(button, nullptr, 0, 0, 0, 0x17);
    ((SetTextFn)(*(void***)button)[0x288 / 4])(button, nullptr, "#CSO_WeaponAssem_Tab");
    Log("craft menu: Crafting tab added");
}

static void __fastcall FarmTabClick(void* dlg, void* edx, void* button)
{
    void* group = *(void**)((char*)dlg + 0x140);
    void* ours = group ? ((TabByNameFn)(GAMEUI_TABBYNAME + g_gameUiDelta))(group, nullptr, CRAFT_TAB) : nullptr;
    if (!ours || button != ours)
    {
        ((TabClickFn)(GAMEUI_FARMDLG_CLICK + g_gameUiDelta))(dlg, edx, button);
        return;
    }
    void** first = *(void***)((char*)group + 0x48);
    void** end = *(void***)((char*)group + 0x4c);
    void* keep = nullptr;
    for (void** t = first; t != end && !keep; t++)
        if (*t != ours && ((IsSelectedFn)(*(void***)*t)[0x380 / 4])(*t, nullptr))
            keep = *t;
    if (keep)
        ((SelectTabFn)(GAMEUI_SELECTTAB + g_gameUiDelta))(group, nullptr, keep);
    else if (first != end && *first != ours) // no tab is selected: the first one, with its page
        ((TabClickFn)(GAMEUI_FARMDLG_CLICK + g_gameUiDelta))(dlg, edx, *first);
    OpenCraftPage("craft menu");
}

static void HookFarmTabs()
{
    void** slot = (void**)(GAMEUI_FARMDLG_VT + 0x304 + g_gameUiDelta);
    static const unsigned char prologue[5] = { 0x55, 0x8b, 0xec, 0x6a, 0xff };
    if (!Readable(slot, 4) || *slot != (void*)(GAMEUI_FARMDLG_CLICK + g_gameUiDelta) ||
        memcmp((void*)(GAMEUI_TABBUTTON + g_gameUiDelta), prologue, 5))
    {
        Log("GameUI craft menu has unexpected code: no Crafting tab");
        return;
    }
    DWORD old;
    VirtualProtect(slot, 4, PAGE_READWRITE, &old);
    *slot = (void*)FarmTabClick;
    VirtualProtect(slot, 4, old, &old);
    g_farmTabs = true;
}
