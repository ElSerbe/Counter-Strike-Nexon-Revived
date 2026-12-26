// ---------------------------------------------------------------- the host isn't thrown out for standing still (included by view_options.inl)
// client.dll 0x02a70cb0 counts the time since the last key, and at 900 s leaves the room (reason 10: "You have been kicked out because
// of your inactivity for a long time."). That's for Nexon's servers: here the match runs in the PC of whoever made the room, so it ended
// for everybody in it, and for somebody alone who left the AI players fighting for a while (2026-12-26). Guests are still thrown out, and
// so are the tournament's modes at their 180 s. Its number is read from one of ours instead: without end while a match runs here.
static const DWORD HI_READS = 0x02a70cdd, HI_LIMIT = 0x031657e0; // movss xmm0, [limit]
static volatile LONG g_hiHostAt = 0; // GetTickCount() of the match's last frame in this PC (the server's frame hook)
static float g_hiLimit = 900.0f;

static void HostIdleHere() { g_hiHostAt = (LONG)(GetTickCount() | 1); }

static void HostIdleView() // every picture of a match
{
    static bool tried = false;
    LONG at = g_hiHostAt;
    g_hiLimit = at && (int)(GetTickCount() - (DWORD)at) < 5000 ? 1e9f : 900.0f;
    if (tried || !g_vcClient)
        return;
    tried = true;
    unsigned char* code = (unsigned char*)(HI_READS + g_vcClient);
    static const unsigned char read[] = { 0xf3, 0x0f, 0x10, 0x05 };
    DWORD old;
    if (!Readable(code, 8) || memcmp(code, read, 4) || *(DWORD*)(code + 4) != HI_LIMIT + g_vcClient ||
        !VirtualProtect(code + 4, 4, PAGE_EXECUTE_READWRITE, &old))
    {
        Log("the host's idle time: not the code expected, left as it is");
        return;
    }
    *(float**)(code + 4) = &g_hiLimit;
    VirtualProtect(code + 4, 4, old, &old);
    FlushInstructionCache(GetCurrentProcess(), code, 8);
}
