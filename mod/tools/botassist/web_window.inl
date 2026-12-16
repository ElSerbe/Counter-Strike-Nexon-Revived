// ---------------------------------------------------------------- the browser window's own Close button (#226)
// The shop, VIP, Missions and Craft pages open in the game's browser window (CWebEventDlg, made once on the main
// panel +0xef0). Its Close button (CreateWebViewPanel 0x103f5c60: "CloseButton", #CSO_ClosePopup, command
// "CloseModal") is only made when the "Enter Code" coupon button (+0x1cc) is hidden; the coupon button is shown, so
// the window has no close of its own and the page's Close button is the only way out. Under Wine, opening and closing
// the pages quickly left a page that never drew: an empty window over the lobby, nothing to click, and the game had
// to be killed. botassist adds the window's Close button next to "Enter Code" every time the window opens (its
// Activate, vtable 0x1090fb48 +0x364 = 0x103f5e80), so there is always a way out.
static const DWORD GAMEUI_WEBDLG_VTABLE = 0x1090fb48, WEBDLG_ACTIVATE = 0x364;
static const DWORD GAMEUI_OPERATOR_NEW = 0x107b1428, GAMEUI_BUTTON_CTOR = 0x1070c300, GAMEUI_SET_BOUNDS = 0x106f84e0,
    GAMEUI_SURFACE = 0x106f1250, GAMEUI_CLOSE_NAME = 0x108b5860, GAMEUI_CLOSE_TEXT = 0x1088d308,
    GAMEUI_CLOSEMODAL = 0x10885cf0;
static const int PANEL_SET_VISIBLE = 0xac, BUTTON_SET_COMMAND = 0x3e0, SURFACE_SCREEN_SIZE = 0x188;

typedef void(__fastcall* WebDlgActivateFn)(void* dlg, void* edx);
typedef void*(__cdecl* OperatorNewFn)(size_t size);
typedef void*(__fastcall* ButtonCtorFn)(void* mem, void* edx, void* parent, const char* name, const char* text);
typedef void(__fastcall* SetBoundsFn)(void* panel, void* edx, int x, int y, int w, int h);
typedef void*(__cdecl* SurfaceFn)();
typedef void(__fastcall* PanelBoolFn)(void* panel, void* edx, int value);
typedef void(__fastcall* PanelStrFn)(void* panel, void* edx, const char* text);
typedef void(__fastcall* ScreenSizeFn)(void* surface, void* edx, int* w, int* h);

static WebDlgActivateFn g_webDlgActivate;
static void* g_webDlgClose; // our button (the dialog's own +0x1d0 slot is hidden again by the game's code)
static void* g_webDlgCloseParent;

static void WebDlgAddClose(void* dlg)
{
    DWORD d = g_gameUiDelta;
    if (!g_webDlgClose || g_webDlgCloseParent != dlg)
    {
        void* mem = ((OperatorNewFn)(GAMEUI_OPERATOR_NEW + d))(0x1cc);
        if (!mem)
            return;
        g_webDlgClose = ((ButtonCtorFn)(GAMEUI_BUTTON_CTOR + d))(mem, nullptr, dlg, (const char*)(GAMEUI_CLOSE_NAME + d),
            (const char*)(GAMEUI_CLOSE_TEXT + d));
        g_webDlgCloseParent = dlg;
        if (!g_webDlgClose)
            return;
        void** vt = *(void***)g_webDlgClose;
        ((PanelStrFn)vt[BUTTON_SET_COMMAND / 4])(g_webDlgClose, nullptr, (const char*)(GAMEUI_CLOSEMODAL + d));
        Log("browser window: its own Close button added next to Enter Code (#226)");
    }
    int w = 0, h = 0;
    void* surface = ((SurfaceFn)(GAMEUI_SURFACE + d))();
    if (surface)
        ((ScreenSizeFn)(*(void***)surface)[SURFACE_SCREEN_SIZE / 4])(surface, nullptr, &w, &h);
    if (w <= 0)
        return;
    // "Enter Code" sits at (w - 0x8d, 0x11), 0x84 x 0x1c: Close goes just left of it, above the page
    ((SetBoundsFn)(GAMEUI_SET_BOUNDS + d))(g_webDlgClose, nullptr, w - 0x8d - 0x84 - 6, 0x11, 0x84, 0x1c);
    ((PanelBoolFn)(*(void***)g_webDlgClose)[PANEL_SET_VISIBLE / 4])(g_webDlgClose, nullptr, 1);
}

static void __fastcall WebDlgActivateHook(void* dlg, void* edx)
{
    g_webDlgActivate(dlg, edx);
    __try
    {
        WebDlgAddClose(dlg);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        static bool said;
        if (!said)
        {
            said = true;
            Log("browser window: adding its Close button failed (exception)");
        }
    }
}

static void HookWebDlgClose()
{
    if (g_webDlgActivate || !g_gameUiDelta)
        return;
    void** slot = (void**)(GAMEUI_WEBDLG_VTABLE + g_gameUiDelta + WEBDLG_ACTIVATE);
    void* expect = (void*)(0x103f5e80 + g_gameUiDelta);
    if (!Readable(slot, 4) || *slot != expect)
    {
        Log("browser window: Activate isn't the expected code, no extra Close button");
        g_webDlgActivate = (WebDlgActivateFn)1; // (don't try again)
        return;
    }
    g_webDlgActivate = (WebDlgActivateFn)*slot;
    DWORD old;
    VirtualProtect(slot, 4, PAGE_READWRITE, &old);
    *slot = (void*)WebDlgActivateHook;
    VirtualProtect(slot, 4, old, &old);
    Log("browser window: Close button hook on (#226)");
}
