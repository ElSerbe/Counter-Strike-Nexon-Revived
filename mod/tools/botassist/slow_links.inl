// ---------------------------------------------------------------- a person whose link stalls isn't thrown out
// What a player must receive for sure waits in a buffer of 8186 bytes until their game answers. A map or a weapon that takes long
// to load, or a few seconds of bad connection, and the match's own traffic fills it: hw.dll clears it, sends the player away
// ("Reliable channel overflowed", 0x02486a06) and notes it in Bin\FatalError.log ("bufferName:netchan->message", #390). Seen in
// the event of 2026-12-27: that note and a guest leaving the match are of the same second. The bots' never fills (nothing is
// written there for them).
// The engine can also send long things in pieces, which wait in line for as long as it takes, and does so with this very buffer
// when it finds it big while other pieces are on their way (0x02430fc0). Here it's done before it's full, always between two
// messages: what's waiting goes to the end of the line, in order, and the buffer is empty again. Whoever doesn't answer at all still
// leaves by sv_timeout.
typedef void(__cdecl* SlPiecesFn)(int server, unsigned char* channel, void* buffer);
static const DWORD SL_PIECES = 0x02430000; // hw.dll, base 0x01d00000 (Netchan_CreateFragments_)
static const int SL_CLIENT = 0x2bfc * 4, SL_CONNECTED = 0xc, SL_FAKE = 0x1290 * 4, SL_NAME = 0x28f8 * 4, SL_CHANNEL = 10 * 4;
static const int SL_BUFFER = 0x1a * 4, SL_WAITING = 0x1e * 4, SL_SIZE = 0x1d * 4, SL_FLAGS = 0x1b * 4; // in the channel
static const int SL_LINE = 0x111e * 4, SL_PIECE = 0x1124 * 4;                                        // the pieces waiting, the one on its way
static const int SL_FULL = 8186, SL_FROM = 4000, SL_MOST = 512 * 1024;
static SlPiecesFn g_slPieces = nullptr;
static int g_slFrom = SL_FROM; // (another with CSNZ_SLOWLINK, for the tests)
static struct { int bytes; DWORD since; bool given; } g_slOf[33];

// i: the client's place, 0 to 31
static void SlLook(int i)
{
    auto& s = g_slOf[i];
    __try
    {
        unsigned char* c = *(unsigned char**)(CL_CLIENTS + g_clHw);
        if (!c || i >= *(int*)(CL_MAX_CLIENTS + g_clHw))
            return;
        c += i * SL_CLIENT;
        unsigned char* n = c + SL_CHANNEL;
        if ((!*(int*)c && !*(int*)(c + SL_CONNECTED)) || *(int*)(c + SL_FAKE) || *(int*)(n + SL_SIZE) != SL_FULL)
        {
            s = {};
            return;
        }
        if (s.bytes && !*(int*)(n + SL_LINE) && !*(int*)(n + SL_PIECE))
        {
            Log("slow link: '%.31s' has everything again, %d bytes sent in pieces, %.1f s after the first", (char*)c + SL_NAME, s.bytes,
                (GetTickCount() - s.since) / 1000.0);
            s = {};
        }
        int waiting = *(int*)(n + SL_WAITING);
        if (waiting < g_slFrom || (*(unsigned short*)(n + SL_FLAGS) & 2) /* full already */)
            return;
        if (s.bytes + waiting > SL_MOST)
        {
            if (!s.given)
                Log("slow link: '%.31s' is %d bytes behind: too far, the engine will send them away", (char*)c + SL_NAME, s.bytes);
            s.given = true;
            return;
        }
        if (!s.bytes)
        {
            s.since = GetTickCount();
            Log("slow link: '%.31s' isn't answering and %d bytes are waiting: they go in pieces, in line",
                (char*)c + SL_NAME, waiting);
        }
        g_slPieces(1, n, n + SL_BUFFER);
        *(int*)(n + SL_WAITING) = 0;
        s.bytes += waiting;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

static void SlowLinksFrame() // each frame of the server
{
    if (g_slPieces)
        for (int i = 0; i < 32; i++)
            SlLook(i);
}

static void SlBeforeMessage(int dest, void* ed) // HookedMessageBegin (modes/zombie_giant.inl): many can go to somebody in a frame
{
    if (g_slPieces && dest == MSG_ONE && ed)
    {
        int i = g_IndexOfEdict(ed) - 1;
        if (i >= 0 && i < 32)
            SlLook(i);
    }
}

static void InstallSlowLinks(HMODULE hw)
{
    static const unsigned char CODE[] = { 0x55, 0x8b, 0xec };
    unsigned char* at = (unsigned char*)(SL_PIECES + VcDelta(hw));
    bool ok = Readable(at, sizeof(CODE)) && !memcmp(at, CODE, sizeof(CODE));
    if (ok)
        g_slPieces = (SlPiecesFn)at;
    char from[16];
    if (GetEnvironmentVariableA("CSNZ_SLOWLINK", from, sizeof(from)) && atoi(from) > 0)
        g_slFrom = atoi(from);
    Log("slow links: %s", ok ? "ok" : "another hw.dll, as the engine does");
}
