// ---------------------------------------------------------------- why a connection was lost
// When the game leaves a match by itself (a model that isn't there, another version of the map, the host not answering) the engine
// keeps the reason for a window CSNZ doesn't have (hw.dll 0x023dc000, COM_ExplainDisconnection), and the player only reads "Cannot
// establish connection to 127.0.0.1:27005". Here it goes to botassist.log, for the problem reports.
typedef void(__cdecl* ClExplainFn)(int print, const char* format, ...);
static ClExplainFn g_clExplain = nullptr;

static void __cdecl ClExplain(int print, const char* format, ...)
{
    char why[512];
    va_list args;
    va_start(args, format);
    _vsnprintf_s(why, _TRUNCATE, format, args);
    va_end(args);
    Log("connection lost: %s", why);
    g_clExplain(print, "%s", why);
}

// The host sends away whoever says nothing for sv_timeout (120 s, 0x0247e600), and a game that is loading says nothing: with a hard
// disk the first load of a map can take longer (157 s seen on a host, 2026-12-26). While somebody is loading it's 300. (From
// the engine's code: a guest sent away for it hasn't been seen.)
struct ClCvar { const char* name; const char* text; int flags; float value; };
static const DWORD CL_SV_TIMEOUT = 0x02e18144, CL_CLIENTS = 0x042862e4, CL_MAX_CLIENTS = 0x042862e8; // hw.dll, base 0x01d00000
static ClCvar* g_clSvTimeout = nullptr;
static DWORD g_clHw = 0;

static bool ClSomebodyLoading()
{
    static const int SIZE = 0x2bfc * 4, ACTIVE = 0, CONNECTED = 0xc, FAKE = 0x1290 * 4;
    __try
    {
        unsigned char* c = *(unsigned char**)(CL_CLIENTS + g_clHw);
        int n = *(int*)(CL_MAX_CLIENTS + g_clHw);
        for (int i = 0; c && i < n && i < 32; i++, c += SIZE)
            if (*(int*)(c + CONNECTED) && !*(int*)(c + ACTIVE) && !*(int*)(c + FAKE))
                return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
    return false;
}

static void ConnectionFrame() // each frame of the server
{
    static float kept = 0;
    static DWORD next = 0;
    DWORD now = GetTickCount();
    if (!g_clSvTimeout || now < next)
        return;
    next = now + 1000;
    if (ClSomebodyLoading())
    {
        if (g_clSvTimeout->value > 0 && g_clSvTimeout->value < 300)
        {
            kept = g_clSvTimeout->value;
            g_clSvTimeout->value = 300;
        }
    }
    else if (kept > 0)
    {
        if (g_clSvTimeout->value == 300) // (else somebody has written another in the console)
            g_clSvTimeout->value = kept;
        kept = 0;
    }
}

static void InstallConnectionLost()
{
    HMODULE hw = GetModuleHandleA("hw.dll");
    if (!hw || g_clExplain)
        return;
    g_clHw = VcDelta(hw);
    static const unsigned char code[] = { 0x55, 0x8b, 0xec, 0x53, 0x56, 0x8d, 0x45, 0x10, 0x50, 0x6a, 0x00, 0xff, 0x75, 0x0c };
    unsigned char* explain = (unsigned char*)(0x023dc000 + g_clHw);
    if (Readable(explain, sizeof(code)) && !memcmp(explain, code, sizeof(code)))
        g_clExplain = (ClExplainFn)DetourCdecl(explain, 5, (void*)ClExplain);
    ClCvar* c = (ClCvar*)(CL_SV_TIMEOUT + g_clHw);
    if (Readable(c, sizeof(*c)) && Readable(c->name, 12) && !strcmp(c->name, "sv_timeout"))
        g_clSvTimeout = c;
    if (!g_clExplain || !g_clSvTimeout)
        Log("connection lost: hw.dll isn't the expected one (reason %d, waiting time %d)", !!g_clExplain, !!g_clSvTimeout);
}
