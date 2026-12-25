// ---------------------------------------------------------------- what a slow disk makes a match wait for, read before it
// The game reads a weapon's sprites, its picture in the buy menu, a sound... the first time each is needed, in the middle of the
// match and with the picture standing still. On a hard disk each piece costs a seek: 2026-12-23, a USB one, about 11 ms a file,
// 0.8 s the first time the buy menu opens and 0.5 s when a weapon hits for the first time. So:
//   - filesystem_nar.dll's ReadFile is timed. A read of the game's archives (Data\*.nar, *.pak) that takes over 3 ms came from
//     the disk: its piece (1 MB) goes to Bin\botassist_reads.txt, "file piece m" a line, m = in a match, l = while loading;
//   - the next time the game opens, a thread of the lowest priority (disk's too) reads those pieces once, a match's first. Windows
//     keeps them in the memory nobody uses, and gives it up the moment a program wants it. It starts when the lobby is there and
//     stops while the game reads: the lowest priority wasn't enough, each of its pieces took the disk's head away from the
//     game's own files, and the game itself opened in 229 s instead of 75 (2026-12-23).
// The loads: that PC's first match of a session took 55 to 79 s to load, waiting for the disk, and the next ones 17 s (2 GB, most
// of it the same weapons and models on every map).
// A solid state disk never takes that long: nothing is written, nothing is read.
// botassist.ini DiskAhead=0 turns it off.
static const double DA_SLOW = 0.003;                     // seconds
static const double DA_SLOW_ON = 0.0004;                 // once the disk is known to be slow: a big file's next parts, without a seek
static const size_t DA_PIECE = 1 << 20;
static const size_t DA_PIECES[2] = { 512, 2560 };        // MB at most, the last ones learnt: a match's, a load's
struct DaPiece { std::string file; unsigned piece; };    // file: under Data\, lower case
static std::vector<DaPiece> g_daPieces[2];               // oldest first
static std::set<std::pair<std::string, unsigned>> g_daKnown;
static SRWLOCK g_daLock = SRWLOCK_INIT;
static volatile bool g_daNew = false;
static volatile LONG g_daDrawnAt = 0; // GetTickCount() of the last picture of a match (frame_rate.inl), 0 = none yet
typedef BOOL(WINAPI* DaReadFn)(HANDLE, LPVOID, DWORD, LPDWORD, LPOVERLAPPED);
static DaReadFn g_daRead = nullptr;

static void DaAdd(int kind, const std::string& file, unsigned piece)
{
    if (!g_daKnown.insert({ file, piece }).second)
        return;
    std::vector<DaPiece>& list = g_daPieces[kind];
    list.push_back({ file, piece });
    if (list.size() > DA_PIECES[kind])
    {
        g_daKnown.erase({ list[0].file, list[0].piece });
        list.erase(list.begin());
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

// the same, without asking Windows for each of a load's thousands of reads
static const std::string& DaArchiveOf(HANDLE h)
{
    static HANDLE last = nullptr;
    static DWORD at = 0;
    static std::string name;
    DWORD now = GetTickCount();
    if (h != last || now - at > 1000)
    {
        name = DaArchive(h);
        last = h;
        at = now;
    }
    return name;
}

static DWORD g_daHooked = 0; // GetTickCount(): the game's own start isn't learnt (it can't be read before it)
static volatile LONG g_daGameAt = 0; // GetTickCount() of the game's last read that went to the disk
static volatile LONG g_daHeld = 0;   // ms spent out of its way
static BOOL WINAPI DaReadFile(HANDLE h, LPVOID to, DWORD size, LPDWORD got, LPOVERLAPPED ov)
{
    static int slow = 0; // reads that came from a disk with a seek
    DWORD now = GetTickCount();
    LONG drawn = g_daDrawnAt;
    int kind = drawn && (LONG)(now - (DWORD)drawn) <= 1500 ? 0 : 1;
    double since = PerfNow();
    BOOL ok = g_daRead(h, to, size, got, ov);
    double took = PerfNow() - since;
    if (took >= DA_SLOW_ON)
        g_daGameAt = (LONG)(GetTickCount() | 1);
    if (ov || (kind == 1 && now - g_daHooked < 30000) || !HwGameThread())
        return ok;
    if (took < (slow >= 20 ? DA_SLOW_ON : DA_SLOW) || !ok || !got || !*got)
        return ok;
    if (took >= DA_SLOW)
        slow++;
    DWORD error = GetLastError();
    LARGE_INTEGER none = {}, end = {};
    if (SetFilePointerEx(h, none, &end, FILE_CURRENT) && end.QuadPart >= *got)
    {
        const std::string& file = DaArchiveOf(h);
        if (!file.empty())
        {
            AcquireSRWLockExclusive(&g_daLock);
            for (LONGLONG p = (end.QuadPart - *got) / DA_PIECE; p <= (end.QuadPart - 1) / (LONGLONG)DA_PIECE; p++)
                DaAdd(kind, file, (unsigned)p);
            g_daNew = true;
            ReleaseSRWLockExclusive(&g_daLock);
        }
    }
    SetLastError(error);
    return ok;
}

// out of the way while the game reads from the disk, and for 0.6 s after
static bool DaWait()
{
    while (g_daGameAt && (int)(GetTickCount() - (DWORD)g_daGameAt) < 600)
    {
        Sleep(50);
        g_daHeld += 50;
    }
    return true;
}

// reads the pieces, in the disk's order, up to `room` of them (the newest); returns how many
static size_t DaReadAll(const char* what, const std::string& data, std::vector<DaPiece> pieces, size_t room)
{
    if (pieces.empty() || !room)
        return 0;
    if (pieces.size() > room)
        pieces.erase(pieces.begin(), pieces.end() - room);
    std::sort(pieces.begin(), pieces.end(),
              [](const DaPiece& a, const DaPiece& b) { return a.file != b.file ? a.file < b.file : a.piece < b.piece; });
    const DWORD STEP = 256 * 1024; // (a read under way holds up the game's: short ones)
    void* buf = VirtualAlloc(nullptr, STEP, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!buf)
        return 0;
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
            // the disk's lowest priority, on the file and not on the thread (THREAD_MODE_BACKGROUND_BEGIN), which would make what's
            // read the first thing Windows drops from memory too
            __declspec(align(8)) FILE_IO_PRIORITY_HINT_INFO low = { IoPriorityHintVeryLow };
            if (h != INVALID_HANDLE_VALUE)
                SetFileInformationByHandle(h, FileIoPriorityHintInfo, &low, sizeof(low));
        }
        LARGE_INTEGER at;
        at.QuadPart = (LONGLONG)p.piece * DA_PIECE;
        if (h == INVALID_HANDLE_VALUE || !SetFilePointerEx(h, at, nullptr, FILE_BEGIN))
            continue;
        DWORD got = 0;
        for (size_t done = 0; done < DA_PIECE && DaWait() && ReadFile(h, buf, STEP, &got, nullptr) && got; done += got)
            kb += got / 1024.0;
    }
    if (h != INVALID_HANDLE_VALUE)
        CloseHandle(h);
    VirtualFree(buf, 0, MEM_RELEASE);
    Log("disk: what made %s wait before, read ahead: %.0f MB in %.1f s (%.1f of them out of the game's way)", what, kb / 1024.0,
        PerfNow() - since, InterlockedExchange(&g_daHeld, 0) / 1000.0);
    return pieces.size();
}

static DWORD WINAPI DaThread(LPVOID)
{
    std::string list = std::string(g_dir) + "botassist_reads.txt", data = std::string(g_dir) + "..\\Data\\";
    std::vector<DaPiece> pieces[2];
    if (FILE* f = fopen(list.c_str(), "r"))
    {
        char file[128], kind;
        unsigned piece;
        AcquireSRWLockExclusive(&g_daLock);
        while (fscanf(f, "%127s %u %c", file, &piece, &kind) == 3)
            if (!strstr(file, "..") && !strchr(file, ':')) // (only the game's Data folder)
                DaAdd(kind == 'l', file, piece);
        pieces[0] = g_daPieces[0];
        pieces[1] = g_daPieces[1];
        ReleaseSRWLockExclusive(&g_daLock);
        fclose(f);
    }
    // the game's own start first: until its menus are in memory and it hasn't read for 6 s (5 minutes at most)
    for (int i = 0, quiet = 0; i < 300 && quiet < 6; i++)
    {
        Sleep(1000);
        bool reads = g_daGameAt && (int)(GetTickCount() - (DWORD)g_daGameAt) < 1000;
        quiet = GetModuleHandleA("GameUI.dll") && !reads ? quiet + 1 : 0;
    }
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_IDLE);
    MEMORYSTATUSEX m = { sizeof(m) };
    if (GlobalMemoryStatusEx(&m))
    {
        size_t room = (size_t)(m.ullAvailPhys / 4 / DA_PIECE); // a quarter of the PC's free memory at most
        room -= DaReadAll("a match", data, pieces[0], room);
        DaReadAll("a map's load", data, pieces[1], room);
    }
    for (;;) // what this session learns
    {
        Sleep(15000);
        if (!g_daNew)
            continue;
        AcquireSRWLockExclusive(&g_daLock);
        pieces[0] = g_daPieces[0];
        pieces[1] = g_daPieces[1];
        g_daNew = false;
        ReleaseSRWLockExclusive(&g_daLock);
        if (FILE* f = fopen(list.c_str(), "w"))
        {
            for (int kind = 0; kind < 2; kind++)
                for (const DaPiece& p : pieces[kind])
                    fprintf(f, "%s %u %c\n", p.file.c_str(), p.piece, kind ? 'l' : 'm');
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
    g_daHooked = GetTickCount();
    *slot = (void*)DaReadFile;
    VirtualProtect(slot, 4, old, &old);
    if (HANDLE t = CreateThread(nullptr, 0, DaThread, nullptr, 0, nullptr))
        CloseHandle(t);
}
