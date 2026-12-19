// ---------------------------------------------------------------- the tutorial window's "Go to Mission Chain" button
// The button (GameUI's tutorial dialog 0x1064c8e0, command "startstage" -1), and everything else that shows the Mission
// Chain window, calls one function of the main panel, 0x105a89d0: if the server has feature 0x13 (Mission Chain) on,
// it opens CGuideQuestDlg (+0xee4). The offline server has neither the feature nor that window's missions (packet 120),
// so the button did nothing at all (#155). Its missions here are the requests of CSNZ_Server's missions page, where the
// window's "Mission Chain" reward also comes from (a request done): the function now opens that page.
static const DWORD GAMEUI_SHOW_GUIDEQUEST = 0x105a89d0;

static void __cdecl OnMissionChainButton()
{
    OpenWebView("missions");
}

static __declspec(naked) void MissionChainStub()
{
    __asm {
        pushad
        call OnMissionChainButton
        popad
        ret // (thiscall without arguments, nothing on the stack yet)
    }
}

static void HookMissionChainButton()
{
    unsigned char* fn = (unsigned char*)(GAMEUI_SHOW_GUIDEQUEST + g_gameUiDelta);
    // mov eax, [the interfaces] / push esi / mov esi, ecx / mov eax, [eax + 0x2d0] (the address moves with the dll)
    static const unsigned char expect[] = { 0x56, 0x8b, 0xf1, 0x8b, 0x80, 0xd0, 0x02, 0x00, 0x00 };
    if (!Readable(fn, 5 + sizeof(expect)) || fn[0] == 0xe9)
        return;
    if (fn[0] != 0xa1 || memcmp(fn + 5, expect, sizeof(expect)))
    {
        Log("GameUI's Mission Chain function has unexpected code: the button is left as it is");
        return;
    }
    DWORD old;
    if (!VirtualProtect(fn, 5, PAGE_EXECUTE_READWRITE, &old))
        return;
    fn[0] = 0xe9;
    *(int*)(fn + 1) = (int)((unsigned char*)MissionChainStub - (fn + 5));
    VirtualProtect(fn, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), fn, 5);
    Log("tutorial window: Go to Mission Chain opens the missions page (#155)");
}
