// Whether memory can be read, asked before nearly every read of the game's objects: hundreds of times per bot move.
// Not with VirtualQuery alone: it walks all the pages in use from the address to the end of its region, so in the
// game's heap it takes longer the more has been loaded (measured: 0.08 ms with 16 MB ahead, 2.5 ms with 256 MB, 13 ms
// with 700 MB), and the bots' moves took up to 85% of the server's time after some matches (#243, #258, #273).
// QueryWorkingSetEx looks at one page, always as fast; only a page that isn't in memory now goes to VirtualQuery. What
// can be read is remembered per page for READABLE_KEEP_MS (per thread): the game's memory doesn't go away that fast,
// and the risky reads are under __try anyway.
static const DWORD READABLE_KEEP_MS = 100;
static bool PageReadable(const char* page)
{
    typedef BOOL(WINAPI * WsFn)(HANDLE, PVOID, DWORD);
    static WsFn ws = (WsFn)GetProcAddress(GetModuleHandleA("kernel32.dll"), "K32QueryWorkingSetEx");
    struct
    {
        const void* address;
        ULONG_PTR flags; // bit 0: in memory, 4-14: its protection
    } info = { page, 0 };
    if (ws && ws(GetCurrentProcess(), &info, sizeof(info)) && (info.flags & 1))
    {
        DWORD protect = (DWORD)(info.flags >> 4) & 0x7ff;
        // (bits 0-2 of the protection: 0 and 0 with the rest, no access; 0x10, a guard page)
        if ((protect & 7) && !(protect & 0x18))
            return true;
    }
    MEMORY_BASIC_INFORMATION mbi;
    return VirtualQuery(page, &mbi, sizeof(mbi)) && mbi.State == MEM_COMMIT &&
           !(mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS));
}

static bool Readable(const void* p, size_t n)
{
    struct Page
    {
        size_t page; // its number, 0 none
        DWORD at;
    };
    static thread_local Page known[1024] = {};
    size_t first = (size_t)p >> 12, last = ((size_t)p + (n ? n - 1 : 0)) >> 12;
    if (first < 16 || last < first) // (Windows gives nobody the first 64 KB)
        return false;
    DWORD now = GetTickCount();
    for (size_t i = first; i <= last; i++)
    {
        Page& k = known[(i ^ (i >> 10)) & 1023];
        if (k.page == i && now - k.at < READABLE_KEEP_MS)
            continue;
        if (!PageReadable((const char*)(i << 12)))
            return false;
        k = { i, now };
    }
    return true;
}
