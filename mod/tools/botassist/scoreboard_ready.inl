// The scoreboard at the top (1st / limit / mine and the time) of a match whose mode the client didn't know yet as it prepared it.
// client 0x02a781d0 (base 0x01900000), once a map: it looks the match's mode (0x03b45a68, valid once 0x03b45a38 isn't null) up in its
// table (+0x88: mode, its second value or -1, layout) and leaves the layout in 0x03df3f50, which its pieces read only as they are
// prepared, right after. With no mode, or the last match's, the layout is none or another mode's for the whole match: no score, no
// time (a player saw none in Hidden, 2026-12-29, after 38 s of loading; the fault was only seen with the mode taken away on purpose). Prepared again once the mode is there.
static const DWORD SR_PREPARE = 0x02a781d0, SR_LAYOUT = 0x03df3f50, SR_GAME = 0x03b45a38, SR_MODE = 0x03b45a68;
typedef int(__fastcall* SrPrepareFn)(unsigned char* board, void* edx);
static SrPrepareFn g_srPrepare;
static unsigned char* g_srBoard;
static int g_srMode = -1, g_srTries;

static int SrMode() { return *(void**)(SR_GAME + g_vcClient) ? *(int*)(SR_MODE + g_vcClient) : -1; }

static int __fastcall HookedSrPrepare(unsigned char* board, void* edx)
{
    int r = g_srPrepare(board, edx);
    g_srBoard = board;
    g_srMode = SrMode();
    g_srTries = 0;
    Log("scoreboard: prepared for mode %d, layout %x", g_srMode, *(int*)(SR_LAYOUT + g_vcClient));
    return r;
}

static void SrFrame() // each frame of the match's view (view_options.inl)
{
    int mode;
    if (!g_srBoard || g_srTries > 2 || (mode = SrMode()) < 0 || mode == g_srMode)
        return;
    int was = g_srMode;
    g_srTries++;
    g_srMode = mode;
    g_srPrepare(g_srBoard, nullptr);
    Log("scoreboard: it was prepared for mode %d and the match is mode %d: prepared again, layout %x", was, mode, *(int*)(SR_LAYOUT + g_vcClient));
}

static void InstallScoreboardReady()
{
    static const unsigned char code[] = { 0x55, 0x8b, 0xec, 0x51, 0x53, 0x8b, 0xd9, 0xc7, 0x05 };
    if (!g_srPrepare && !VcHook(SR_PREPARE + g_vcClient, code, sizeof(code), 7, (void*)HookedSrPrepare, (void**)&g_srPrepare))
        Log("scoreboard: client.dll's preparation isn't the expected code: not watched");
}
