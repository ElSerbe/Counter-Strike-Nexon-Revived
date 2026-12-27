// botassist: a menu of the match left open as it ends doesn't lock the windows of the lobby. Included by botassist.cpp (one translation unit).
//
// The buy menu and the class menu take the mouse for themselves (vgui2's modal window: only it and what's in it get clicks). When the match
// ended with one of them open nobody let go of it: it wasn't drawn any more and every click still went to it. The results window's OK did
// nothing, nor anything else, until the game was closed. (Found in the hidden game, 2026-12-27: "BuyMenuVer2" was the modal window on the
// results of a Zombie Conquest match, and OK worked as soon as it was let go.)
//
// vgui2's question "may this window have the mouse?" (0x1000d0b0) goes through here: with no picture of a match for 1.5 s, a modal window of
// client.dll's is let go, as the game's own ReleaseAppModalSurface (0x1000dd90) does. The lobby's own windows are GameUI.dll's.
static const DWORD VG_MODAL_CHILD = 0x1000d0b0;
static const int VG_MODAL = 0x428, VG_CONTEXT = 0x434, VG_CLIENT_PANEL = 0x1c;
typedef bool(__fastcall* ModalChildFn)(unsigned char* input, void*, void* panel);
static ModalChildFn g_modalChild;

static void LetGoOfMenu(unsigned char* input)
{
    static unsigned seen = 0;
    static DWORD since = 0;
    DWORD now = GetTickCount();
    if (seen != g_vcViews || !since)
        seen = g_vcViews, since = now | 1;
    if ((int)(now - since) < 1500 || *(int*)(input + VG_CONTEXT) != -1)
        return;
    __try
    {
        unsigned char* modal = *(unsigned char**)(input + VG_MODAL);
        void* panel = modal ? *(void**)(modal + VG_CLIENT_PANEL) : nullptr;
        HMODULE whose = nullptr;
        if (!panel || !GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, *(char**)panel, &whose) || whose != GetModuleHandleA("client.dll"))
            return;
        *(void**)(input + VG_MODAL) = nullptr;
        Log("a menu of the match was still open after it: let go, the lobby's windows get the mouse again");
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
}

static bool __fastcall HookedModalChild(unsigned char* input, void* edx, void* panel)
{
    if (*(void**)(input + VG_MODAL))
        LetGoOfMenu(input);
    return g_modalChild(input, edx, panel);
}

static void InstallMenuLeftOpen()
{
    HMODULE vgui = GetModuleHandleA("vgui2.dll");
    static const unsigned char CODE[] = { 0x55, 0x8b, 0xec, 0x8b, 0x55, 0x08, 0x85, 0xd2, 0x74 };
    Log("a menu left open as the match ends: %s", vgui && VcHook(VG_MODAL_CHILD + VcDelta(vgui), CODE, sizeof(CODE), 6, (void*)&HookedModalChild, (void**)&g_modalChild) ? "ok" : "NOT in");
}
