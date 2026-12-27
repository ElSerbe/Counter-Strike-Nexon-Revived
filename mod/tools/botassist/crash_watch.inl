// ---------------------------------------------------------------- what closes a match (diagnostics)
// 2026-11-20: the Gravity Repulsor's first shot sent the player back to the room ("the connection to the server was
// closed") twice; every step of botassist's shot finished and nothing was logged. Two watchers, for the log:
//  - hw.dll's Host_Error (0x2419150, cdecl fmt, ...; "Host_Error: %s"): its message goes to botassist.log before the
//    engine drops the match.
//  - a vectored exception handler, armed for a few seconds after a botassist gun shot (CrashWatchArm): every
//    exception then (first chance, even the ones the game catches) is logged with its module and offset, and the
//    return addresses on the stack that fall in game modules.
static const DWORD HW_HOST_ERROR = 0x02419150;
typedef void (*HostErrorFn)(const char* fmt, ...);
static HostErrorFn g_hostError;
static volatile DWORD g_crashWatchUntil = 0;
static volatile LONG g_crashWatchLogs = 0;

static void __cdecl HookedHostError(const char* fmt, ...)
{
    char msg[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof(msg), fmt ? fmt : "(null)", ap);
    va_end(ap);
    Log("Host_Error: %s", msg);
    g_hostError("%s", msg);
}

static bool ModuleOf(DWORD addr, char* name, size_t size, DWORD& offset)
{
    HMODULE m = nullptr;
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            (LPCSTR)addr, &m) ||
        !m)
        return false;
    char path[MAX_PATH];
    GetModuleFileNameA(m, path, sizeof(path));
    const char* base = strrchr(path, '\\');
    snprintf(name, size, "%s", base ? base + 1 : path);
    offset = addr - (DWORD)m;
    return true;
}

static LONG CALLBACK CrashWatchHandler(EXCEPTION_POINTERS* ep)
{
    DWORD code = ep->ExceptionRecord->ExceptionCode;
    if (GetTickCount() > g_crashWatchUntil || code == 0x406D1388 /* thread name */ || code == 0x40010006 ||
        code == 0x4001000A /* debug strings */ || InterlockedIncrement(&g_crashWatchLogs) > 12)
        return EXCEPTION_CONTINUE_SEARCH;
    DWORD at = (DWORD)ep->ExceptionRecord->ExceptionAddress, off = 0;
    char mod[64] = "?";
    ModuleOf(at, mod, sizeof(mod), off);
    DWORD info = ep->ExceptionRecord->NumberParameters >= 2 ? (DWORD)ep->ExceptionRecord->ExceptionInformation[1] : 0;
    char stack[512] = "";
    size_t used = 0;
    DWORD* sp = (DWORD*)ep->ContextRecord->Esp;
    for (int i = 0, found = 0; i < 256 && found < 8 && Readable(sp + i, 4); i++)
    {
        char m2[64];
        DWORD o2;
        DWORD v = sp[i];
        if (v > 0x10000 && ModuleOf(v, m2, sizeof(m2), o2) && (!_stricmp(m2, "mp.dll") || !_stricmp(m2, "hw.dll") ||
                                                              !_stricmp(m2, "client.dll") || !_stricmp(m2, "botassist.asi")))
        {
            used += snprintf(stack + used, sizeof(stack) - used, " %s+0x%lx", m2, o2);
            found++;
            if (used >= sizeof(stack) - 40)
                break;
        }
    }
    Log("exception watch: 0x%08lX at %s+0x%lx (address 0x%08lX); stack:%s", code, mod, off, info, stack);
    return EXCEPTION_CONTINUE_SEARCH;
}

static void CrashWatchArm()
{
    g_crashWatchUntil = GetTickCount() + 4000;
}

// ---------------------------------------------------------------- the game's own crashes and hangs (2026-11-26)
// Players' reports said only "the game closed" or "it stopped responding": the game writes nothing when it dies, and
// the watch above is armed only after botassist's own gun shots. Now, for the whole session:
//  - a vectored handler notes every serious exception (access violation, stack overflow, bad instruction, division by
//    zero, stack buffer overrun) raised in the game's modules, with the module and offset (and the address in the
//    module's own numbering, as the disassembler shows it), the registers and the return addresses on the stack; the
//    first one also gets a minidump. The game may catch some of them: the last ones before a crash are the cause.
//  - an unhandled-exception filter (put back every few seconds: the game sets its own) notes the fatal one, with a dump.
//  - a hang watch: when the game's window doesn't answer for 6 s (Windows' "not responding"), where its thread is, three
//    times in a stall, and once where all its threads are (hang_threads.inl). A map load (LoadingStall) gets one "loading"
//    line when it ends, unless it lasts 40 s.
// All of it goes to Bin\botassist_crash.log with plain Win32 calls (no CRT, no locks: the crash may have happened in
// them), the dumps to Bin\crash-<time>.dmp (the last 3 kept). The launcher adds both to problem reports.
typedef BOOL(WINAPI* MiniDumpWriteDumpFn)(HANDLE, DWORD, HANDLE, int, void*, void*, void*);
static MiniDumpWriteDumpFn g_miniDump;
static volatile LONG g_crashLogged = 0, g_crashDumps = 0;
static LPTOP_LEVEL_EXCEPTION_FILTER g_prevFilter;
static char g_crashLogPath[MAX_PATH];

static void CrashWrite(const char* text)
{
    HANDLE h = CreateFileA(g_crashLogPath, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE)
        return;
    DWORD n;
    WriteFile(h, text, lstrlenA(text), &n, NULL);
    CloseHandle(h);
}

// "mp.dll+0x1234 (0x11001234)": the second number in the module's own image base, as Ghidra shows it
static int CrashWhere(DWORD addr, char* out, int size)
{
    HMODULE m = nullptr;
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            (LPCSTR)addr, &m) ||
        !m)
        return wnsprintfA(out, size, "0x%08lX", addr);
    char path[MAX_PATH];
    GetModuleFileNameA(m, path, sizeof(path));
    const char* base = strrchr(path, '\\');
    DWORD off = addr - (DWORD)m, image = (DWORD)m;
    IMAGE_DOS_HEADER* dos = (IMAGE_DOS_HEADER*)m;
    if (Readable(dos, sizeof(*dos)) && dos->e_magic == IMAGE_DOS_SIGNATURE)
    {
        IMAGE_NT_HEADERS32* nt = (IMAGE_NT_HEADERS32*)((BYTE*)m + dos->e_lfanew);
        if (Readable(nt, sizeof(*nt)) && nt->Signature == IMAGE_NT_SIGNATURE)
            image = nt->OptionalHeader.ImageBase;
    }
    return wnsprintfA(out, size, "%s+0x%lx (0x%08lX)", base ? base + 1 : path, off, image + off);
}

// an exception botassist catches in its own code: where it was and what called it, the first 5 of each place. ("exception in the
// bot hook (ignored)" alone couldn't be looked into.)
static int ExceptNote(EXCEPTION_POINTERS* ep, const char* where, int& faults)
{
    if (faults++ >= 5)
        return EXCEPTION_EXECUTE_HANDLER;
    char at[160], from[600] = "";
    CrashWhere((DWORD)ep->ExceptionRecord->ExceptionAddress, at, sizeof(at));
    HMODULE self = nullptr;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)&ExceptNote, &self);
    const DWORD* sp = (const DWORD*)ep->ContextRecord->Esp;
    int n = 0;
    for (int i = 0, found = 0; i < 512 && found < 6 && n < 440 && Readable(sp + i, 4); i++)
    {
        // botassist's own calls: those tell which part of it was at work
        HMODULE m = nullptr;
        if (sp[i] < 0x10000 || !GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                                   (LPCSTR)sp[i], &m) || m != self)
            continue;
        n += wnsprintfA(from + n, sizeof(from) - n, " < +0x%lx", sp[i] - (DWORD)self);
        found++;
    }
    DWORD info = ep->ExceptionRecord->NumberParameters >= 2 ? (DWORD)ep->ExceptionRecord->ExceptionInformation[1] : 0;
    Log("exception 0x%08lX in %s (ignored) at %s, address 0x%08lX; botassist.asi%s", ep->ExceptionRecord->ExceptionCode, where, at,
        info, from);
    return EXCEPTION_EXECUTE_HANDLER;
}

static bool GameModule(DWORD addr)
{
    HMODULE m = nullptr;
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            (LPCSTR)addr, &m) ||
        !m)
        return true; // code outside any module (a jump into nowhere): worth noting
    char path[MAX_PATH];
    GetModuleFileNameA(m, path, sizeof(path));
    CharLowerA(path);
    // Windows' own and the browser's (CEF raises and catches its own) are left out
    return !strstr(path, "\\windows\\") && !strstr(path, "libcef") && !strstr(path, "chrome_elf");
}

static bool OwnCode(DWORD addr)
{
    HMODULE m = nullptr, self = nullptr;
    const DWORD how = GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT;
    return GetModuleHandleExA(how, (LPCSTR)addr, &m) && GetModuleHandleExA(how, (LPCSTR)&OwnCode, &self) && m == self;
}

// What the registers point to: 4 words each, those of a module's data with its name (an object's first word tells its class).
// It's what a dump was opened for, without the seconds that writing one takes
static void CrashPointed(const CONTEXT* c)
{
    static char buf[2048];
    const char* names[] = { "eax", "ebx", "ecx", "edx", "esi", "edi" };
    const DWORD at[] = { c->Eax, c->Ebx, c->Ecx, c->Edx, c->Esi, c->Edi };
    int n = 0;
    for (int i = 0; i < 6 && n < (int)sizeof(buf) - 400; i++)
    {
        bool same = false; // (two registers with the same address: once)
        for (int k = 0; k < i; k++)
            same |= at[k] == at[i];
        if (same || at[i] < 0x10000 || !Readable((void*)at[i], 16))
            continue;
        const DWORD* v = (const DWORD*)at[i];
        char first[160];
        CrashWhere(v[0], first, sizeof(first));
        n += wnsprintfA(buf + n, sizeof(buf) - n, "  at %s: %s %08lX %08lX %08lX\r\n", names[i], first, v[1], v[2], v[3]);
    }
    if (n)
        CrashWrite(buf);
}

// the registers and up to 16 return addresses (stack words that point into a module's code)
static void CrashDescribe(const char* what, DWORD code, DWORD at, DWORD info, const CONTEXT* c, const DWORD* stackCopy = nullptr)
{
    static char buf[4096];
    SYSTEMTIME t;
    GetLocalTime(&t);
    char where[160];
    CrashWhere(at, where, sizeof(where));
    int n = stackCopy ? wnsprintfA(buf, sizeof(buf), "[%04d-%02d-%02d %02d:%02d:%02d] %s %s\r\n", t.wYear, t.wMonth,
                                   t.wDay, t.wHour, t.wMinute, t.wSecond, what, where)
                      : wnsprintfA(buf, sizeof(buf), "[%04d-%02d-%02d %02d:%02d:%02d] %s: 0x%08lX at %s, address 0x%08lX, thread %lu\r\n",
                                   t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, what, code, where, info,
                                   GetCurrentThreadId());
    n += wnsprintfA(buf + n, sizeof(buf) - n,
                    "  eax=%08lX ebx=%08lX ecx=%08lX edx=%08lX esi=%08lX edi=%08lX ebp=%08lX esp=%08lX\r\n  stack:", c->Eax,
                    c->Ebx, c->Ecx, c->Edx, c->Esi, c->Edi, c->Ebp, c->Esp);
    // a stopped thread's stack is read from its copy (2048 words at most)
    const DWORD* sp = stackCopy ? stackCopy : (const DWORD*)c->Esp;
    for (int i = 0, found = 0; i < (stackCopy ? 2048 : 1024) && found < 16 && n < (int)sizeof(buf) - 200 && Readable(sp + i, 4); i++)
    {
        DWORD v = sp[i];
        MEMORY_BASIC_INFORMATION mbi;
        if (v < 0x10000 || !VirtualQuery((void*)v, &mbi, sizeof(mbi)) || mbi.Type != MEM_IMAGE ||
            !(mbi.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)))
            continue;
        n += wnsprintfA(buf + n, sizeof(buf) - n, "\r\n    ");
        n += CrashWhere(v, buf + n, sizeof(buf) - n);
        found++;
    }
    lstrcpynA(buf + n, "\r\n", sizeof(buf) - n);
    CrashWrite(buf);
}

static void CrashDump(EXCEPTION_POINTERS* ep, const char* why)
{
    if (!g_miniDump || InterlockedIncrement(&g_crashDumps) > 2)
        return;
    // the last 3 dumps are kept
    char pattern[MAX_PATH];
    wnsprintfA(pattern, sizeof(pattern), "%scrash-*.dmp", g_dir);
    WIN32_FIND_DATAA fd;
    char oldest[MAX_PATH] = "";
    int count = 0;
    HANDLE f = FindFirstFileA(pattern, &fd);
    if (f != INVALID_HANDLE_VALUE)
    {
        do
        {
            count++;
            if (!oldest[0] || lstrcmpA(fd.cFileName, oldest) < 0)
                lstrcpynA(oldest, fd.cFileName, sizeof(oldest));
        } while (FindNextFileA(f, &fd));
        FindClose(f);
    }
    if (count >= 3 && oldest[0])
    {
        char p[MAX_PATH];
        wnsprintfA(p, sizeof(p), "%s%s", g_dir, oldest);
        DeleteFileA(p);
    }
    SYSTEMTIME t;
    GetLocalTime(&t);
    char path[MAX_PATH];
    wnsprintfA(path, sizeof(path), "%scrash-%04d%02d%02d-%02d%02d%02d-%s.dmp", g_dir, t.wYear, t.wMonth, t.wDay, t.wHour,
               t.wMinute, t.wSecond, why);
    HANDLE h = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE)
        return;
    struct
    {
        DWORD ThreadId;
        EXCEPTION_POINTERS* ExceptionPointers;
        BOOL ClientPointers;
    } info = { GetCurrentThreadId(), ep, FALSE };
    // MiniDumpWithIndirectlyReferencedMemory: the stacks and the memory they point to (a few MB; the modules' data
    // sections would make it tens of MB). MiniDumpWithFullMemoryInfo: what each piece of the 4 GB is used for (#323)
    g_miniDump(GetCurrentProcess(), GetCurrentProcessId(), h, 0x40 | 0x800, ep ? &info : nullptr, nullptr, nullptr);
    CloseHandle(h);
    char line[MAX_PATH + 32];
    wnsprintfA(line, sizeof(line), "  dump: %s\r\n", path);
    CrashWrite(line);
}

static bool SeriousException(DWORD code)
{
    return code == EXCEPTION_ACCESS_VIOLATION || code == EXCEPTION_STACK_OVERFLOW || code == EXCEPTION_ILLEGAL_INSTRUCTION ||
           code == EXCEPTION_INT_DIVIDE_BY_ZERO || code == EXCEPTION_PRIV_INSTRUCTION || code == 0xC0000409 /* fast fail */ ||
           code == EXCEPTION_IN_PAGE_ERROR;
}

static LONG CALLBACK GameExceptionWatch(EXCEPTION_POINTERS* ep)
{
    DWORD code = ep->ExceptionRecord->ExceptionCode;
    DWORD at = (DWORD)ep->ExceptionRecord->ExceptionAddress;
    if (!SeriousException(code) || !GameModule(at))
        return EXCEPTION_CONTINUE_SEARCH;
    // botassist's own are caught where they happen and noted in botassist.log; the same place is noted once
    static DWORD seen[64];
    static volatile LONG seenCount = 0;
    for (LONG i = 0; i < seenCount && i < 64; i++)
        if (seen[i] == at)
            return EXCEPTION_CONTINUE_SEARCH;
    LONG slot = InterlockedIncrement(&seenCount) - 1;
    if (slot >= 64)
        return EXCEPTION_CONTINUE_SEARCH;
    seen[slot] = at;
    DWORD info = ep->ExceptionRecord->NumberParameters >= 2 ? (DWORD)ep->ExceptionRecord->ExceptionInformation[1] : 0;
    CrashDescribe("exception (the game may still catch it)", code, at, info, ep->ContextRecord);
    CrashPointed(ep->ContextRecord);
    // Not for botassist's own, which it catches: writing the dump stopped the game for 5 s on a slow PC, and that was the only
    // thing its player could notice of a fault that had done nothing (#363). If one isn't caught, the crash writes its own.
    static bool dumped = false;
    if (!dumped && !OwnCode(at))
    {
        dumped = true;
        CrashDump(ep, "first");
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

static volatile DWORD g_frameTick = 0;             // when the last server frame began (hitch_watch.inl)
static volatile DWORD g_stopMs = 0, g_stopTick = 0; // the last time the game stood still for a second or more, and when it went on

static LONG WINAPI GameCrashFilter(EXCEPTION_POINTERS* ep)
{
    // A library that set its own filter after ours (the game's voice_miles.dll) calls ours in turn, and ours called it again:
    // round and round until the stack was used up, on top of the crash (issue 316)
    static volatile DWORD inside = 0;
    if (inside == GetCurrentThreadId())
        return EXCEPTION_CONTINUE_SEARCH;
    if (InterlockedIncrement(&g_crashLogged) == 1)
    {
        DWORD code = ep->ExceptionRecord->ExceptionCode;
        DWORD info = ep->ExceptionRecord->NumberParameters >= 2 ? (DWORD)ep->ExceptionRecord->ExceptionInformation[1] : 0;
        CrashDescribe("THE GAME CRASHED", code, (DWORD)ep->ExceptionRecord->ExceptionAddress, info, ep->ContextRecord);
        MEMORYSTATUSEX m = { sizeof(m) };
        if (GlobalMemoryStatusEx(&m)) // (a 32-bit game out of memory crashes anywhere)
        {
            // The PC's too, and the biggest piece the game has left: Intel's driver crashed writing in a buffer it hadn't got
            // after 5 to 15 s frozen (#297, #301, #302), and nothing said whether there was memory for it
            SIZE_T biggest = 0;
            MEMORY_BASIC_INFORMATION b;
            for (char* at = nullptr; VirtualQuery(at, &b, sizeof(b)) == sizeof(b);)
            {
                if (b.State == MEM_FREE && b.RegionSize > biggest)
                    biggest = b.RegionSize;
                char* next = (char*)b.BaseAddress + b.RegionSize;
                if (next <= at)
                    break;
                at = next;
            }
            char line[256];
            wnsprintfA(line, sizeof(line),
                       "  the game's memory: %u MB used, %u MB free (%u MB in one piece)\r\n"
                       "  the PC's memory: %u of %u MB free, %u MB with the page file\r\n",
                       (unsigned)((m.ullTotalVirtual - m.ullAvailVirtual) >> 20), (unsigned)(m.ullAvailVirtual >> 20),
                       (unsigned)(biggest >> 20), (unsigned)(m.ullAvailPhys >> 20), (unsigned)(m.ullTotalPhys >> 20),
                       (unsigned)(m.ullAvailPageFile >> 20));
            CrashWrite(line);
        }
        GpuMemory g = g_gpuMemory;
        if (g.at)
        {
            char line[320];
            wnsprintfA(line, sizeof(line),
                       "  the graphics card's memory (%s), %u s before: %u of %u MB allowed, and %u of %u MB of the PC's; the most so far %u of %u MB\r\n",
                       g.name, (unsigned)((GetTickCount() - g.at) / 1000), g.own, g.ownMax, g.shared, g.sharedMax, g.peak, g.peakMax);
            CrashWrite(line);
        }
        if (g_vfxMap[0]) // vfx_guard.inl (the launcher looks for this line)
        {
            char line[160];
            wnsprintfA(line, sizeof(line), "  VFX were on, and %s has them\r\n", g_vfxMap);
            CrashWrite(line);
        }
        // (a graphics card that stops answering: the game stands still for 5 to 15 s and its driver crashes right after)
        if (DWORD frame = g_frameTick)
        {
            char line[200];
            DWORD now = GetTickCount();
            wnsprintfA(line, sizeof(line), "  the last server frame began %u ms before", (unsigned)(now - frame));
            if (g_stopMs)
                wnsprintfA(line + lstrlenA(line), 120, "; the last time the game stood still: %u ms, %u s before", (unsigned)g_stopMs, (unsigned)((now - g_stopTick) / 1000));
            CrashWrite(line);
            CrashWrite("\r\n");
        }
        g_crashDumps = 0; // the fatal one always gets its dump
        CrashDump(ep, "crash");
    }
    if (!g_prevFilter)
        return EXCEPTION_CONTINUE_SEARCH;
    inside = GetCurrentThreadId();
    LONG answer = g_prevFilter(ep);
    inside = 0;
    return answer;
}

// the game's main window (the biggest visible top-level window of this process) and the thread that runs it
static BOOL CALLBACK FindGameWindow(HWND w, LPARAM out)
{
    DWORD pid = 0;
    GetWindowThreadProcessId(w, &pid);
    RECT r;
    if (pid == GetCurrentProcessId() && IsWindowVisible(w) && !GetWindow(w, GW_OWNER) && GetWindowRect(w, &r) &&
        r.right - r.left >= 320)
    {
        *(HWND*)out = w;
        return FALSE;
    }
    return TRUE;
}

// Every match start stalls the game's window 7-16 s while the map loads (19 "hangs" in two days' log, nearly all of
// them that): the engine's model loading reads the .nar archives (studio models and their sequence groups 0x23f64a0,
// the map 0x23f8eb0, both through the file system's vfunc 0x5c, 0x23ef570), uploads textures (0x23f2f70) and registers
// the match's resources (CL_RegisterResources 0x23c3560). A stall whose thread is in that code or in
// filesystem_nar.dll is a load: one line when it ends, no stack, no dump; one still loading at 40 s is a hang after
// all. The studio loader keeps a 176 KB buffer on its stack (0x23f64a3), so the copy (8 KB) never reaches the frames
// above it: the loaders' own return addresses are the sign, not the match start's. 0: not a load, 1: models and
// textures, 2: the game's files.
static const DWORD HW_MODEL_CODE_LO = 0x023f2f70, HW_MODEL_CODE_HI = 0x023fb700;    // texture upload .. Mod_PointInLeaf
static const DWORD HW_REGISTER_LO = 0x023c1d20, HW_REGISTER_HI = 0x023c3a00;        // CL_RegisterResources(OnHostCrash)
static const DWORD HW_STUDIO_LOAD = 0x023f64a0;                                     // the build check: its prologue

static bool InModule(DWORD v, DWORD lo, DWORD size)
{
    return lo && v - lo < size;
}

// a module's code: its start and size (0 when the headers can't be read)
static DWORD ModuleCode(HMODULE m, DWORD& size)
{
    size = 0;
    IMAGE_DOS_HEADER* dos = (IMAGE_DOS_HEADER*)m;
    if (!m || !Readable(dos, sizeof(*dos)) || dos->e_magic != IMAGE_DOS_SIGNATURE)
        return 0;
    IMAGE_NT_HEADERS32* nt = (IMAGE_NT_HEADERS32*)((BYTE*)m + dos->e_lfanew);
    if (!Readable(nt, sizeof(*nt)) || nt->Signature != IMAGE_NT_SIGNATURE)
        return 0;
    size = nt->OptionalHeader.SizeOfCode;
    return (DWORD)m + nt->OptionalHeader.BaseOfCode;
}

static int LoadingStall(DWORD eip, const DWORD* stack, DWORD words)
{
    static DWORD hw = 0, fs = 0, fsSize = 0; // fs: filesystem_nar.dll's code (return addresses, not pointers to data)
    static int hwKnown = -1; // -1 not checked yet, 0 another build (its addresses aren't these), 1 this build
    if (hwKnown < 0)
    {
        hw = (DWORD)GetModuleHandleA("hw.dll");
        static const unsigned char studio[] = { 0x55, 0x8b, 0xec, 0xb8, 0x24, 0xc0, 0x02, 0x00 }; // mov eax,0x2c024
        unsigned char* p = (unsigned char*)(hw + HW_STUDIO_LOAD - HW_BASE);
        hwKnown = hw && Readable(p, sizeof(studio)) && !memcmp(p, studio, sizeof(studio)) ? 1 : 0;
        fs = ModuleCode(GetModuleHandleA("filesystem_nar.dll"), fsSize);
    }
    int kind = InModule(eip, fs, fsSize) ? 2 : 0;
    for (DWORD i = 0; i <= words; i++)
    {
        DWORD v = i < words ? stack[i] : eip;
        if (hwKnown == 1)
        {
            DWORD a = v - hw + HW_BASE; // in hw.dll's own numbering
            if ((a >= HW_MODEL_CODE_LO && a < HW_MODEL_CODE_HI) || (a >= HW_REGISTER_LO && a < HW_REGISTER_HI))
                return 1;
        }
        if (!kind && InModule(v, fs, fsSize))
            kind = 2;
    }
    return kind;
}

static bool CaptureThread(DWORD tid, CONTEXT& c, DWORD* stackCopy, DWORD capWords, DWORD& words)
{
    words = 0;
    HANDLE th = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, tid);
    if (!th)
        return false;
    // the thread is stopped only while its registers and stack are copied: it may hold the heap's or the CRT's
    // locks, so nothing here allocates or logs until it runs again
    c = {};
    c.ContextFlags = CONTEXT_CONTROL | CONTEXT_INTEGER;
    bool got = false;
    if (SuspendThread(th) != (DWORD)-1)
    {
        got = GetThreadContext(th, &c) != 0;
        if (got)
        {
            MEMORY_BASIC_INFORMATION mbi;
            if (VirtualQuery((void*)c.Esp, &mbi, sizeof(mbi)) && mbi.State == MEM_COMMIT)
            {
                DWORD avail = ((DWORD)mbi.BaseAddress + mbi.RegionSize - c.Esp) / 4;
                words = avail < capWords ? avail : capWords;
                memcpy(stackCopy, (void*)c.Esp, words * 4);
            }
        }
        ResumeThread(th);
    }
    CloseHandle(th);
    return got;
}

#include "hang_threads.inl" // where every thread is, without a dump

static bool CaptureWindowThread(HWND window, CONTEXT& c, DWORD* stackCopy, DWORD capWords, DWORD& words)
{
    words = 0;
    return window && CaptureThread(GetWindowThreadProcessId(window, nullptr), c, stackCopy, capWords, words);
}

struct WatchdogNoticeArgs
{
    char title[128];
    char text[512];
};

static DWORD WINAPI WatchdogNoticeThread(LPVOID param)
{
    WatchdogNoticeArgs* a = (WatchdogNoticeArgs*)param;
    MessageBoxA(NULL, a->text, a->title, MB_OK | MB_ICONERROR | MB_SETFOREGROUND | MB_TOPMOST);
    HeapFree(GetProcessHeap(), 0, a);
    return 0;
}

static void ShowWatchdogNotice(const char* title, const char* text, bool terminateAfter)
{
    if (terminateAfter)
    {
        MessageBoxA(NULL, text, title, MB_OK | MB_ICONERROR | MB_SETFOREGROUND | MB_TOPMOST);
        TerminateProcess(GetCurrentProcess(), 1);
        return;
    }
    WatchdogNoticeArgs* a = (WatchdogNoticeArgs*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(WatchdogNoticeArgs));
    if (!a)
        return;
    lstrcpynA(a->title, title, sizeof(a->title));
    lstrcpynA(a->text, text, sizeof(a->text));
    HANDLE th = CreateThread(NULL, 0, WatchdogNoticeThread, a, 0, NULL);
    if (th)
        CloseHandle(th);
    else
        HeapFree(GetProcessHeap(), 0, a);
}

static DWORD FindProcessPid(const char* exeName)
{
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE)
        return 0;
    PROCESSENTRY32 pe = {};
    pe.dwSize = sizeof(pe);
    DWORD pid = 0;
    if (Process32First(snap, &pe))
    {
        do
        {
            if (lstrcmpiA(pe.szExeFile, exeName) == 0)
            {
                pid = pe.th32ProcessID;
                break;
            }
        } while (Process32Next(snap, &pe));
    }
    CloseHandle(snap);
    return pid;
}

static void RecordWatchdogStack(HWND window, const char* what, bool threads)
{
    static DWORD stackCopy[2048];
    CONTEXT c = {};
    DWORD words = 0;
    if (CaptureWindowThread(window, c, stackCopy, 2048, words) && words)
        CrashDescribe(what, 0, c.Eip, 0, &c, stackCopy);
    if (threads)
        HangThreads();
}

static void CheckSteamAndBridgeWatchdog(HWND window)
{
    HMODULE api = GetModuleHandleA("steam_api.dll");
    if (api)
    {
        static bool steamWasUp = false, steamLostLogged = false;
        typedef int(__cdecl * PipeFn)();
        typedef bool(__cdecl * RunningFn)();
        PipeFn pipe = (PipeFn)GetProcAddress(api, "SteamAPI_GetHSteamPipe");
        RunningFn running = (RunningFn)GetProcAddress(api, "SteamAPI_IsSteamRunning");
        if (!steamWasUp)
        {
            if (pipe && pipe() && (!running || running()))
                steamWasUp = true;
        }
        else if (!steamLostLogged && running && !running())
        {
            steamLostLogged = true;
            SYSTEMTIME t;
            GetLocalTime(&t);
            char line[256];
            wnsprintfA(line, sizeof(line),
                       "[%04d-%02d-%02d %02d:%02d:%02d] STEAM LOST: Steam exited or restarted while the game was "
                       "running (SteamAPI_IsSteamRunning=0)\r\n",
                       t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
            CrashWrite(line);
            Log("STEAM LOST: Steam exited or restarted while the game was running");
            RecordWatchdogStack(window, "STEAM LOST: Steam exited or restarted; game thread at", true);
            ShowWatchdogNotice("Counter-Strike Nexon: Revived - Steam Disconnected",
                               "Steam was closed or restarted while the game was running.\n\n"
                               "The game cannot continue without Steam and will close now instead of freezing.\n\n"
                               "Details and stack trace were saved to Bin\\botassist_crash.log.",
                               true);
            return;
        }
    }

    static DWORD bridgePid = 0, nextBridgeCheck = 0;
    static bool bridgeDownLogged = false;
    DWORD now = GetTickCount();
    if (now < nextBridgeCheck)
        return;
    nextBridgeCheck = now + 2000;
    DWORD curPid = FindProcessPid("CSNZ-SteamBridge.exe");
    if (curPid != 0 && bridgePid == 0)
    {
        bridgePid = curPid;
        bridgeDownLogged = false;
    }
    else if (bridgePid != 0 && curPid == 0 && !bridgeDownLogged)
    {
        bridgeDownLogged = true;
        SYSTEMTIME t;
        GetLocalTime(&t);
        char line[256];
        wnsprintfA(line, sizeof(line),
                   "[%04d-%02d-%02d %02d:%02d:%02d] STEAMBRIDGE DOWN: CSNZ-SteamBridge.exe (PID %lu) stopped while "
                   "the game was running\r\n",
                   t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, bridgePid);
        CrashWrite(line);
        Log("STEAMBRIDGE DOWN: CSNZ-SteamBridge.exe (PID %lu) stopped while the game was running", bridgePid);
        RecordWatchdogStack(window, "STEAMBRIDGE DOWN: CSNZ-SteamBridge.exe stopped; game thread at", true);
        ShowWatchdogNotice("Counter-Strike Nexon: Revived - SteamBridge Stopped",
                           "CSNZ-SteamBridge.exe stopped while the game was running.\n\n"
                           "Online Steam/lobby rooms may freeze or stop updating.\n"
                           "Details and stack trace were saved to Bin\\botassist_crash.log.",
                           false);
    }
    else if (bridgePid != 0 && curPid != 0 && curPid != bridgePid)
    {
        DWORD oldPid = bridgePid;
        bridgePid = curPid;
        bridgeDownLogged = false;
        SYSTEMTIME t;
        GetLocalTime(&t);
        char line[256];
        wnsprintfA(line, sizeof(line),
                   "[%04d-%02d-%02d %02d:%02d:%02d] STEAMBRIDGE RESTARTED: CSNZ-SteamBridge.exe restarted during play "
                   "(PID %lu -> %lu)\r\n",
                   t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, oldPid, curPid);
        CrashWrite(line);
        Log("STEAMBRIDGE RESTARTED: CSNZ-SteamBridge.exe restarted during play (PID %lu -> %lu)", oldPid, curPid);
        RecordWatchdogStack(window, "STEAMBRIDGE RESTARTED: CSNZ-SteamBridge.exe restarted; game thread at", false);
        ShowWatchdogNotice("Counter-Strike Nexon: Revived - SteamBridge Restarted",
                           "CSNZ-SteamBridge.exe was restarted while the game was running.\n\n"
                           "Online Steam/lobby rooms may be disrupted.\n"
                           "Details were saved to Bin\\botassist_crash.log.",
                           false);
    }
}

// The engine's fatal errors (Sys_Error 0x24988c0: a map without one of its files, a limit passed...): it writes
// Bin\FatalError.log, destroys the game's window and waits in a message box, which can be left behind other windows:
// the game then looks frozen, with nothing in our logs. The box goes to the front, and its text to the crash log.
static void FatalErrorBox()
{
    static HWND seen = nullptr;
    HWND box = FindWindowA("#32770", "Fatal Error");
    DWORD pid = 0;
    if (!box || box == seen || !GetWindowThreadProcessId(box, &pid) || pid != GetCurrentProcessId())
        return;
    seen = box;
    char text[700] = "";
    GetDlgItemTextA(box, 0xFFFF, text, sizeof(text)); // (a message box's text)
    SYSTEMTIME t;
    GetLocalTime(&t);
    char line[900];
    wnsprintfA(line, sizeof(line), "[%04d-%02d-%02d %02d:%02d:%02d] THE GAME STOPPED WITH AN ERROR: %s\r\n", t.wYear, t.wMonth,
               t.wDay, t.wHour, t.wMinute, t.wSecond, text);
    CrashWrite(line);
    SetWindowPos(box, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
    SetForegroundWindow(box);
}

// called every half second by the Watcher thread
static void CrashWatchTick()
{
    FatalErrorBox();
    // the game (or a library it loads) sets its own filter: ours goes back in front, the other one is called after it
    LPTOP_LEVEL_EXCEPTION_FILTER prev = SetUnhandledExceptionFilter(GameCrashFilter);
    if (prev && prev != GameCrashFilter)
        g_prevFilter = prev;

    static HWND window = nullptr;
    static DWORD nextFind = 0, stallSince = 0;
    static int stallSamples = 0;
    static int stallLoad = 0;         // the stall's samples so far were all a load (LoadingStall's kind), 0 if not
    static bool stallReported = false; // a HANG was written for this stall
    DWORD now = GetTickCount();
    if ((!window || !IsWindow(window)) && now >= nextFind)
    {
        window = nullptr;
        EnumWindows(FindGameWindow, (LPARAM)&window);
        nextFind = now + 5000;
    }
    CheckSteamAndBridgeWatchdog(window);
    if (!window)
        return;
    DWORD_PTR result;
    if (SendMessageTimeoutA(window, WM_NULL, 0, 0, SMTO_ABORTIFHUNG | SMTO_BLOCK, 1500, &result))
    {
        if (stallSince && stallReported)
        {
            char line[128];
            wnsprintfA(line, sizeof(line), "  the game answered again after %lu s\r\n", (now - stallSince) / 1000);
            CrashWrite(line);
        }
        else if (stallSince && stallSamples && stallLoad > 0)
        {
            // a load: when and how long, nothing more
            SYSTEMTIME t;
            GetLocalTime(&t);
            char line[192];
            wnsprintfA(line, sizeof(line),
                       "[%04d-%02d-%02d %02d:%02d:%02d] loading: the game's window didn't answer for %lu s while it "
                       "loaded %s\r\n",
                       t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, (now - stallSince) / 1000,
                       stallLoad == 1 ? "models and textures" : "the game's files");
            CrashWrite(line);
        }
        stallSince = 0;
        stallSamples = 0;
        stallLoad = 0;
        stallReported = false;
        return;
    }
    if (!stallSince)
    {
        stallSince = now;
        stallLoad = -1; // no sample yet
    }
    // samples at 6, 15 and 40 s: the same place each time is where it hangs
    static const DWORD at[] = { 6000, 15000, 40000 };
    if (stallSamples >= 3 || now - stallSince < at[stallSamples])
        return;
    stallSamples++;
    static DWORD stackCopy[2048];
    CONTEXT c = {};
    DWORD words = 0;
    if (!CaptureWindowThread(window, c, stackCopy, 2048, words))
        return;
    // a load stays quiet until the last sample (40 s): a load that long, or a stall that was something else, is a hang
    int load = LoadingStall(c.Eip, stackCopy, words);
    if (stallLoad != 0) // still a load while every sample is one; models and textures if any sample was
        stallLoad = !load ? 0 : stallLoad < 0 ? load : (stallLoad == 1 || load == 1) ? 1 : 2;
    if (stallLoad > 0 && stallSamples < 3)
        return;
    char what[128];
    wnsprintfA(what, sizeof(what), "HANG: the game's window hasn't answered for %lu s%s; its thread is at",
               (now - stallSince) / 1000, stallLoad > 0 ? " (still loading)" : "");
    if (words)
        CrashDescribe(what, 0, c.Eip, 0, &c, stackCopy); // the copied stack: same values, read after the thread runs again
    stallReported = true;
    // every thread once per stall: at the 15 s sample, or at the first one written after it
    static DWORD dumpedFor = 0;
    if (stallSamples >= 2 && dumpedFor != stallSince)
    {
        dumpedFor = stallSince;
        HangThreads();
    }
}

// Where the game runs, for the logs and problem reports: "Windows", or Wine/Proton on Linux (a Steam Deck, Winlator...).
// Wine's ntdll.dll has exports Windows' doesn't (wine_get_version); SteamOS's Steam sets SteamDeck=1 on a Deck.
static void PlatformText(char* out, int size)
{
    typedef const char* (__cdecl* WineVersionFn)();
    typedef void (__cdecl* WineHostFn)(const char**, const char**);
    HMODULE nt = GetModuleHandleA("ntdll.dll");
    WineVersionFn ver = nt ? (WineVersionFn)GetProcAddress(nt, "wine_get_version") : nullptr;
    if (!ver)
    {
        wnsprintfA(out, size, "Windows");
        return;
    }
    const char* sys = "?";
    const char* rel = "?";
    WineHostFn host = (WineHostFn)GetProcAddress(nt, "wine_get_host_version");
    if (host)
        host(&sys, &rel);
    char deck[8] = "";
    GetEnvironmentVariableA("SteamDeck", deck, sizeof(deck));
    wnsprintfA(out, size, "Wine/Proton %s on %s %s%s", ver(), sys ? sys : "?", rel ? rel : "?",
               deck[0] == '1' ? " (Steam Deck)" : "");
}

// Wine/Proton only (#242, a crash on Linux 0xE06D7363): with the advanced renderer on, hw.dll's OpenGL check (0x022b7440)
// throws a C++ exception at any OpenGL error and nothing catches it, so one call the Linux driver doesn't like (seen:
// glBindFramebuffer, sprites) closes the game. Here the check returns the error instead, as it does without that renderer:
// the jne that skips to the throw becomes nothing. On Windows the game is left as it is.
static void WineGlErrors()
{
    HMODULE nt = GetModuleHandleA("ntdll.dll"), hw = GetModuleHandleA("hw.dll");
    static bool done = false;
    if (done || !nt || !hw || !GetProcAddress(nt, "wine_get_version"))
        return;
    done = true;
    unsigned char* p = (unsigned char*)hw + (0x022B74C8 - 0x01D00000);
    DWORD old;
    if (!Readable(p, 2) || p[0] != 0x75 || p[1] != 0x07 || !VirtualProtect(p, 2, PAGE_EXECUTE_READWRITE, &old))
    {
        Log("Wine: hw.dll's OpenGL check isn't the one expected, left alone");
        return;
    }
    p[0] = p[1] = 0x90;
    VirtualProtect(p, 2, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, 2);
    Log("Wine: an OpenGL error doesn't close the game");
}

static void InstallGameCrashWatch()
{
    WineGlErrors();
    static bool done = false;
    if (done)
        return;
    done = true;
    wnsprintfA(g_crashLogPath, sizeof(g_crashLogPath), "%sbotassist_crash.log", g_dir);
    HMODULE dbg = LoadLibraryA("dbghelp.dll");
    g_miniDump = dbg ? (MiniDumpWriteDumpFn)GetProcAddress(dbg, "MiniDumpWriteDump") : nullptr;
    AddVectoredExceptionHandler(0, GameExceptionWatch); // after the game's own vectored handlers
    g_prevFilter = SetUnhandledExceptionFilter(GameCrashFilter);
    SYSTEMTIME t;
    GetLocalTime(&t);
    char line[320], platform[160];
    PlatformText(platform, sizeof(platform));
    wnsprintfA(line, sizeof(line), "\r\n[%04d-%02d-%02d %02d:%02d:%02d] ===== game started, crash watch on (botassist %s, %s)\r\n",
               t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, __DATE__, platform);
    CrashWrite(line);
    Log("crash watch: the game's crashes and hangs go to botassist_crash.log%s", g_miniDump ? " (with dumps)" : "");
    if (HANDLE t = CreateThread(nullptr, 0, GpuMemoryThread, nullptr, 0, nullptr))
        CloseHandle(t);
}

static void InstallCrashWatch()
{
    static bool done = false;
    if (done)
        return;
    done = true;
    AddVectoredExceptionHandler(1, CrashWatchHandler);
    if (!g_hwLo)
        ModuleRange("hw.dll", g_hwLo, g_hwHi);
    unsigned char* fn = g_hwLo ? (unsigned char*)(g_hwLo + HW_HOST_ERROR - HW_BASE) : nullptr;
    const unsigned char code[] = { 0x55, 0x8b, 0xec, 0x81, 0xec, 0x04, 0x04, 0x00, 0x00 }; // push ebp; ...; sub esp, 0x404
    if (fn && Readable(fn, sizeof(code)) && !memcmp(fn, code, sizeof(code)))
    {
        g_hostError = (HostErrorFn)DetourCdecl(fn, sizeof(code), (void*)HookedHostError);
        Log("crash watch: Host_Error messages and the exceptions after botassist's gun shots go to this log");
    }
    else
        Log("crash watch: hw.dll isn't the expected one, Host_Error not watched");
}
