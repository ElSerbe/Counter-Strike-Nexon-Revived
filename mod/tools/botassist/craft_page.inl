// ---------------------------------------------------------------- inventory "Craft" on blueprints, Durables and recipes
// GameUI's item "go to the make page" handler (0x104546d0, ret 8, in a vtable at 0x109222b0) takes the item's ClassName
// and runs "move_to_make_page_WeaponAssem" (FabPlanItem, FabEnduranceItem) or "..._FabExtra<n>" (FabExtraItem). This client's
// ItemFarm has no Crafting / Material Assembly tab any more, so for those three classes it now opens CSNZ_Server's Craft
// page (web/craft, manager/crafting.cpp) instead. Holding Shift, or the server not answering, does what the game did.
static const DWORD GAMEUI_MAKEPAGE = 0x104546d0;              // 55 8b ec 6a ff  push ebp / mov ebp,esp / push -1
static const DWORD GAMEUI_MAKEPAGE_NEXT = 0x104546d5;         // after those three instructions
static DWORD g_makePageNext, g_makePageOpened;

static int __stdcall OnMakePage(const char* className)
{
    if (!className || !Readable(className, 4))
        return 0;
    if (strcmp(className, "FabPlanItem") && strcmp(className, "FabEnduranceItem") && strcmp(className, "FabExtraItem"))
        return 0;
    if (GetKeyState(VK_SHIFT) & 0x8000)
        return 0;
    bool told = HttpPost(L"/api/openview", "{\"view\":\"craft\"}");
    Log("inventory craft (%s): %s", className, told ? "opening the Craft page" : "server not reachable, the game's own page");
    void* panel = told ? *(void**)(GAMEUI_MAINPANEL + g_gameUiDelta) : nullptr;
    if (!panel)
        return 0;
    ((OpenWebEventFn)(GAMEUI_OPENWEBEVENT + g_gameUiDelta))(panel, nullptr);
    return 1;
}

static __declspec(naked) void MakePageStub()
{
    __asm {
        pushad
        push dword ptr [esp + 32 + 8] // the class name (2nd argument, above pushad's 32 bytes and the return address)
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
