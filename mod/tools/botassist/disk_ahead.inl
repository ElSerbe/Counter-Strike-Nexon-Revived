// ---------------------------------------------------------------- what a slow disk makes a match wait for, read before it
// The game reads a weapon's sprites, its picture in the buy menu, a sound... the first time each is needed, in the middle of the
// match and with the picture standing still. On a hard disk each piece costs a seek: 2026-12-23, a USB one, about 11 ms a file,
// 0.8 s the first time the buy menu opens and 0.5 s when a weapon hits for the first time. So:
//   - filesystem_nar.dll's ReadFile is timed. A read of the game's archives (Data\*.nar, *.pak) that comes during a match and
//     takes over 3 ms came from the disk: its piece (1 MB) goes to Bin\botassist_reads.txt, "file piece" a line;
//   - the next time the game opens, a thread of the lowest priority (disk's too) reads those pieces once. Windows keeps them in the
//     memory nobody uses, and gives it up the moment a program wants it.
// A solid state disk never takes that long: nothing is written, nothing is read. A map's load isn't counted (2 GB of it).
// botassist.ini DiskAhead=0 turns it off.
static const double DA_SLOW = 0.003;                     // seconds
static const size_t DA_PIECE = 1 << 20, DA_PIECES = 512; // at most 512 MB, the last ones learnt
struct DaPiece { std::string file; unsigned piece; };    // file: under Data\, lower case
static std::vector<DaPiece> g_daPieces;                  // oldest first
static std::set<std::pair<std::string, unsigned>> g_daKnown;
static SRWLOCK g_daLock = SRWLOCK_INIT;
static volatile bool g_daNew = false;
static volatile LONG g_daDrawnAt = 0; // GetTickCount() of the last picture of a match (frame_rate.inl), 0 = none yet
typedef BOOL(WINAPI* DaReadFn)(HANDLE, LPVOID, DWORD, LPDWORD, LPOVERLAPPED);
static DaReadFn g_daRead = nullptr;

static void DaAdd(const std::string& file, unsigned piece)
{
    if (!g_daKnown.insert({ file, piece }).second)
        return;
    g_daPieces.push_back({ file, piece });
    if (g_daPieces.size() > DA_PIECES)
    {
        g_daKnown.erase({ g_daPieces[0].file, g_daPieces[0].piece });
        g_daPieces.erase(g_daPieces.begin());
    }
}

// the archive's name under Data\ ("packer\common_00000.pak"), or empty
static std::string DaArchive(HANDLE h)
{
    char path[MAX_PATH * 2];
    DWORD n = GetFinalPathNameByHandleA(h, path, sizeof(path), 0);
    if (!n || n >= sizeof(path))
        return "";
    CharLowerA(path);
    const char* data = nullptr;
    for (const char* at = path; (at = strstr(at, "\\data\\")) != nullptr; at++)
        data = at + 6;
    const char* dot = strrchr(path, '.');
    return data && dot && (!strcmp(dot, ".nar") || !strcmp(dot, ".pak")) ? data : "";
}

static BOOL WINAPI DaReadFile(HANDLE h, LPVOID to, DWORD size, LPDWORD got, LPOVERLAPPED ov)
{
    LONG drawn = g_daDrawnAt;
    if (ov || !drawn || (LONG)(GetTickCount() - (DWORD)drawn) > 1500 || !HwGameThread())
        return g_daRead(h, to, size, got, ov);
    double since = PerfNow();
    BOOL ok = g_daRead(h, to, size, got, ov);
    if (PerfNow() - since < DA_SLOW || !ok || !got || !*got)
        return ok;
    DWORD error = GetLastError();
    LARGE_INTEGER none = {}, end = {};
    if (SetFilePointerEx(h, none, &end, FILE_CURRENT) && end.QuadPart >= *got)
    {
        std::string file = DaArchive(h);
        if (!file.empty())
        {
            AcquireSRWLockExclusive(&g_daLock);
            for (LONGLONG p = (end.QuadPart - *got) / DA_PIECE; p <= (end.QuadPart - 1) / (LONGLONG)DA_PIECE; p++)
                DaAdd(file, (unsigned)p);
            g_daNew = true;
            ReleaseSRWLockExclusive(&g_daLock);
        }
    }
    SetLastError(error);
    return ok;
}

// reads the pieces, in the disk's order; how many MB, and how long it took
static void DaReadAll(const std::string& data, std::vector<DaPiece> pieces)
{
    MEMORYSTATUSEX m = { sizeof(m) };
    if (pieces.empty() || !GlobalMemoryStatusEx(&m))
        return;
    size_t room = (size_t)(m.ullAvailPhys / 4 / DA_PIECE); // a quarter of the PC's free memory at most: the newest pieces
    if (pieces.size() > room)
        pieces.erase(pieces.begin(), pieces.end() - room);
    std::sort(pieces.begin(), pieces.end(),
              [](const DaPiece& a, const DaPiece& b) { return a.file != b.file ? a.file < b.file : a.piece < b.piece; });
    const DWORD STEP = 256 * 1024; // (a read under way holds up the game's: short ones)
    void* buf = VirtualAlloc(nullptr, STEP, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!buf)
        return;
    double since = PerfNow(), kb = 0;
    std::string open;
    HANDLE h = INVALID_HANDLE_VALUE;
    for (const DaPiece& p : pieces)
    {
        if (p.file != open)
        {
            if (h != INVALID_HANDLE_VALUE)
                CloseHandle(h);
            open = p.file;
            h = CreateFileA((data + open).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                            OPEN_EXISTING, 0, nullptr);
        }
        LARGE_INTEGER at;
        at.QuadPart = (LONGLONG)p.piece * DA_PIECE;
        if (h == INVALID_HANDLE_VALUE || !SetFilePointerEx(h, at, nullptr, FILE_BEGIN))
            continue;
        DWORD got = 0;
        for (size_t done = 0; done < DA_PIECE && ReadFile(h, buf, STEP, &got, nullptr) && got; done += got)
            kb += got / 1024.0;
    }
    if (h != INVALID_HANDLE_VALUE)
        CloseHandle(h);
    VirtualFree(buf, 0, MEM_RELEASE);
    Log("disk: %d pieces of the game's files that made a match wait before, read ahead: %.0f MB in %.1f s", (int)pieces.size(),
        kb / 1024.0, PerfNow() - since);
}

static DWORD WINAPI DaThread(LPVOID)
{
    std::string list = std::string(g_dir) + "botassist_reads.txt", data = std::string(g_dir) + "..\\Data\\";
    std::vector<DaPiece> pieces;
    if (FILE* f = fopen(list.c_str(), "r"))
    {
        char file[128];
        unsigned piece;
        AcquireSRWLockExclusive(&g_daLock);
        while (fscanf(f, "%127s %u", file, &piece) == 2)
            if (!strstr(file, "..") && !strchr(file, ':')) // (only the game's Data folder)
                DaAdd(file, piece);
        pieces = g_daPieces;
        ReleaseSRWLockExclusive(&g_daLock);
        fclose(f);
    }
    Sleep(5000); // the game's own start first
    SetThreadPriority(GetCurrentThread(), THREAD_MODE_BACKGROUND_BEGIN);
    DaReadAll(data, pieces);
    SetThreadPriority(GetCurrentThread(), THREAD_MODE_BACKGROUND_END);
    for (;;) // what this session learns
    {
        Sleep(15000);
        if (!g_daNew)
            continue;
        AcquireSRWLockExclusive(&g_daLock);
        pieces = g_daPieces;
        g_daNew = false;
        ReleaseSRWLockExclusive(&g_daLock);
        if (FILE* f = fopen(list.c_str(), "w"))
        {
            for (const DaPiece& p : pieces)
                fprintf(f, "%s %u\n", p.file.c_str(), p.piece);
            fclose(f);
        }
    }
}

static void DiskAheadHook() // Watcher thread, until it's in
{
    static bool done = false;
    HMODULE fs = done ? nullptr : GetModuleHandleA("filesystem_nar.dll");
    if (!fs)
        return;
    done = true;
    if (!GetPrivateProfileIntA("BotAssist", "DiskAhead", 1, (std::string(g_dir) + "botassist.ini").c_str()))
        return;
    void** slot = (void**)((char*)fs + 0x1ea064); // its import of ReadFile
    if (IsBadReadPtr(slot, 4) || *slot != (void*)GetProcAddress(GetModuleHandleA("kernel32.dll"), "ReadFile"))
    {
        Log("disk: filesystem_nar.dll isn't the one known: no reading ahead");
        return;
    }
    g_daRead = (DaReadFn)*slot;
    DWORD old;
    if (!VirtualProtect(slot, 4, PAGE_READWRITE, &old))
        return;
    *slot = (void*)DaReadFile;
    VirtualProtect(slot, 4, old, &old);
    if (HANDLE t = CreateThread(nullptr, 0, DaThread, nullptr, 0, nullptr))
        CloseHandle(t);
}
