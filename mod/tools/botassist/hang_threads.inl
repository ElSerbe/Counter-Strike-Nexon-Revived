// botassist: where every thread of the game is when it hangs, in Bin\botassist_crash.log. Included by crash_watch.inl. A hang
// used to get a dump (Windows' MiniDumpWriteDump on ourselves): that stops all the other threads and then asks for memory, and
// when one of them was stopped while it held the heap's lock, nobody ever went on. The game loading slowly (the disk busy with
// something else, 15 s without an answer) was so frozen for good, with a crash-...-hang.dmp of 0 bytes (seen 2026-12-27: 48
// threads stopped, the 49th waiting in RtlAllocateHeap). Here each thread is stopped only while its registers and stack are
// copied (CaptureThread: no memory asked for, no log), and everything else is done with all of them running.
static const int HT_FRAMES = 9, HT_THREADS = 256, HT_LINES = 64, HT_TIMES = 4;

// the word is where a call in some module's code comes back to
static bool HangReturn(DWORD v)
{
    MEMORY_BASIC_INFORMATION mbi;
    if (v < 0x10000 || !VirtualQuery((void*)v, &mbi, sizeof(mbi)) || mbi.State != MEM_COMMIT || mbi.Type != MEM_IMAGE ||
        !(mbi.Protect & (PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)) || v - (DWORD)mbi.BaseAddress < 7)
        return false;
    const BYTE* p = (const BYTE*)v;
    return p[-5] == 0xe8 || p[-6] == 0xff || p[-2] == 0xff || p[-3] == 0xff || p[-7] == 0xff;
}

static void HangThreads()
{
    static int times = 0;
    static DWORD ids[HT_THREADS], stack[1024];
    static char lines[HT_LINES][480];
    static int count[HT_LINES];
    if (times++ >= HT_TIMES)
        return;
    int n = 0, used = 0;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snap == INVALID_HANDLE_VALUE)
        return;
    THREADENTRY32 te = {};
    te.dwSize = sizeof(te);
    for (BOOL ok = Thread32First(snap, &te); ok && n < HT_THREADS; ok = Thread32Next(snap, &te))
        if (te.th32OwnerProcessID == GetCurrentProcessId() && te.th32ThreadID != GetCurrentThreadId())
            ids[n++] = te.th32ThreadID;
    CloseHandle(snap);
    for (int i = 0; i < n; i++)
    {
        CONTEXT c = {};
        DWORD words = 0;
        if (!CaptureThread(ids[i], c, stack, 1024, words))
            continue;
        char line[480];
        int len = CrashWhere(c.Eip, line, 100);
        for (DWORD k = 0, found = 0; k < words && found < (DWORD)HT_FRAMES && len < 420; k++)
            if (HangReturn(stack[k]))
            {
                len += wnsprintfA(line + len, sizeof(line) - len, " < ");
                len += CrashWhere(stack[k], line + len, sizeof(line) - len);
                found++;
            }
        int at = 0; // (most of them wait in the same few places: said once)
        while (at < used && lstrcmpA(lines[at], line))
            at++;
        if (at == used)
        {
            if (used == HT_LINES)
                continue;
            lstrcpynA(lines[used], line, sizeof(lines[used]));
            count[used++] = 0;
        }
        count[at]++;
    }
    char head[96];
    wnsprintfA(head, sizeof(head), "  the game's %d other threads (nearest call first):\r\n", n);
    CrashWrite(head);
    for (int i = 0; i < used; i++)
    {
        char out[520];
        wnsprintfA(out, sizeof(out), "    %dx %s\r\n", count[i], lines[i]);
        CrashWrite(out);
    }
}
