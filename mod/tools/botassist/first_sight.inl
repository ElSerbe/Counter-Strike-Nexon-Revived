// ---------------------------------------------------------------- what a frame needs at the first sight of somebody, read before it
// "Frame drop at the bomb's explosion, and sometimes the performance drops for no reason" (#356). Measured with hitch_ms 40, 2026-12-26,
// a USB hard disk: the engine loads a model or a sprite in the middle of the frame that draws it for the first time.
//   - a character: its .mdl and its 13 or 14 .seq, 4 to 8 MB, 130 to 320 ms with the picture standing still, each time an AI player
//     comes with one nobody had yet (R_StudioSetupPlayerModel, hw 0x0245a0a0: another name than the last frame's, Mod_ForName);
//   - the weapon in somebody's hands, p_*.mdl and its .seq: 40 to 65 ms;
//   - the bomb's explosion: fexplo.spr, eexplo.spr...: 95 ms, once.
// Nearly all of it is the disk. disk_ahead.inl learns what made this PC wait, for the next time; this is for the first one:
//   - where those files are in the game's archives is known, they're the same for everybody (botassist_disk_map.txt, mod/tools/gen_disk_map.py;
//     an archive of another size isn't used). A thread of ours reads those bytes the moment a player gets that character or that
//     weapon, nearly always seconds before they're seen, and Windows keeps them: the engine finds them in memory;
//   - somebody in sight before that's done is shown with the model they had, or not shown if they had none, SE_HOLD ms at most;
//   - the explosion's sprites, and what nearly every match shows (the notices' pictures, the weapons' in the HUD, shells, the first
//     pistol), are read when a map's first picture is drawn: 14 MB.
// With the bytes in memory a character takes 12 ms of a frame, and no frame of an explosion goes over 21.
// Only the numbers of the archives' bytes are used: the game's own file system isn't called from another thread.
// botassist.ini FirstSight=0 turns it off.
static const DWORD SE_SETUP = 0x0245a0a0, SE_SLOT = 0x0455a860 /* each player's: the name, 260; the path, 260; the model */;
static const int SE_SLOT_SIZE = 0x20c, SE_SLOT_MODEL = 0x208;
static const DWORD SE_HOLD = 1000; // ms

struct SePiece { int archive; unsigned offset, length; };
struct SeJob
{
    std::string what;
    std::vector<SePiece> pieces;
    volatile LONG state = 0; // 0: not asked for in this map, 1: asked for, 2: read
    DWORD askedAt = 0, readAt = 0;
    double sec = 0, mb = 0;
};
static std::map<std::string, SeJob> g_seJobs; // filled before the thread starts, and nothing added after
static std::vector<std::string> g_seArchives; // the whole path; empty: not the one known
static std::deque<SeJob*> g_seQueue;
static SRWLOCK g_seLock = SRWLOCK_INIT;
static HANDLE g_seWake = nullptr;
static bool g_seOn = false;
typedef void*(__cdecl* SeSetupFn)(int player);
static SeSetupFn g_seSetup = nullptr;

// The code of the game and ours is a file too: Windows reads each piece of a DLL when it runs for the first time, or again when it has
// taken it out for lack of memory. With the game on a slow disk, one of our parts that had nothing to do took 94 ms of a frame (2.8 GB
// free of 32). Before each match it's all brought in from here.
static size_t SeTouch(HMODULE module)
{
    struct Range { void* at; size_t size; }; // (WIN32_MEMORY_RANGE_ENTRY)
    typedef BOOL(WINAPI * PrefetchFn)(HANDLE, ULONG_PTR, Range*, ULONG);
    static PrefetchFn prefetch = (PrefetchFn)GetProcAddress(GetModuleHandleA("kernel32.dll"), "PrefetchVirtualMemory"); // (Windows 8 on)
    size_t bytes = 0;
    __try
    {
        MEMORY_BASIC_INFORMATION m;
        for (unsigned char* at = (unsigned char*)module; VirtualQuery(at, &m, sizeof(m)) && m.AllocationBase == module; at += m.RegionSize)
        {
            const DWORD kind = m.Protect & ~(DWORD)(PAGE_NOCACHE | PAGE_WRITECOMBINE);
            if (m.State != MEM_COMMIT || m.Type != MEM_IMAGE || (kind != PAGE_READONLY && kind != PAGE_EXECUTE_READ &&
                kind != PAGE_EXECUTE_READWRITE && kind != PAGE_EXECUTE_WRITECOPY)) // (not the data: most of it is empty until it's used)
                continue;
            Range r = { at, m.RegionSize };
            if (prefetch)
                prefetch(GetCurrentProcess(), 1, &r, 0);
            for (size_t i = 0; i < m.RegionSize; i += 4096)
                (void)*(volatile unsigned char*)(at + i);
            bytes += m.RegionSize;
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
    return bytes;
}

static void SeTouchCode()
{
    HMODULE us = nullptr;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)&SeTouchCode, &us);
    double since = PerfNow(), mb = 0;
    for (HMODULE m : { us, GetModuleHandleA("mp.dll"), GetModuleHandleA("client.dll"), GetModuleHandleA("hw.dll") })
        if (m)
            mb += SeTouch(m) / 1048576.0;
    Log("first sight: the game's code and ours, %.0f MB, brought into memory in %.0f ms", mb, (PerfNow() - since) * 1000.0);
}

static DWORD WINAPI SeThread(LPVOID)
{
    const DWORD STEP = 256 * 1024;
    void* buf = VirtualAlloc(nullptr, STEP, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    std::vector<HANDLE> open(g_seArchives.size(), INVALID_HANDLE_VALUE);
    for (; buf;)
    {
        AcquireSRWLockExclusive(&g_seLock);
        SeJob* job = g_seQueue.empty() ? nullptr : g_seQueue.front();
        if (job)
            g_seQueue.pop_front();
        ReleaseSRWLockExclusive(&g_seLock);
        if (!job)
        {
            WaitForSingleObject(g_seWake, INFINITE);
            continue;
        }
        double since = PerfNow(), kb = 0;
        for (const SePiece& p : job->pieces)
        {
            HANDLE& h = open[p.archive];
            if (h == INVALID_HANDLE_VALUE)
                h = CreateFileA(g_seArchives[p.archive].c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                nullptr, OPEN_EXISTING, 0, nullptr);
            LARGE_INTEGER at;
            at.QuadPart = p.offset;
            if (h == INVALID_HANDLE_VALUE || !SetFilePointerEx(h, at, nullptr, FILE_BEGIN))
                continue;
            DWORD got = 0;
            for (unsigned done = 0; done < p.length && ReadFile(h, buf, (std::min)(STEP, (DWORD)(p.length - done)), &got, nullptr) && got; done += got)
                kb += got / 1024.0;
        }
        job->sec = (std::max)(job->sec, PerfNow() - since); // (asked for again in the next maps, from memory)
        job->mb = kb / 1024.0;
        job->readAt = GetTickCount();
        if (job->what == "match" || job->what == "explosion")
            Log("first sight: \"%s\", %.1f MB read in %.0f ms, %u ms after the map's first picture", job->what.c_str(), job->mb, (PerfNow() - since) * 1000.0, job->readAt - job->askedAt);
        if (job->what == "explosion")
            SeTouchCode();
        InterlockedExchange(&job->state, 2);
    }
    return 0;
}

static SeJob* SeFind(const char* kind, const char* name)
{
    char key[96];
    snprintf(key, sizeof(key), "%s%s", kind, name);
    CharLowerA(key);
    auto it = g_seJobs.find(key);
    return it == g_seJobs.end() ? nullptr : &it->second;
}

static void SeAsk(SeJob* job, bool first) // `first`: somebody is waiting to be seen
{
    if (!job || job->state == 2 || (job->state == 1 && !first))
        return;
    AcquireSRWLockExclusive(&g_seLock);
    if (job->state == 0)
    {
        job->askedAt = GetTickCount();
        InterlockedExchange(&job->state, 1);
        first ? g_seQueue.push_front(job) : g_seQueue.push_back(job);
    }
    else if (!g_seQueue.empty() && g_seQueue.front() != job)
    {
        auto it = std::find(g_seQueue.begin(), g_seQueue.end(), job);
        if (it != g_seQueue.end())
        {
            g_seQueue.erase(it);
            g_seQueue.push_front(job);
        }
    }
    ReleaseSRWLockExclusive(&g_seLock);
    SetEvent(g_seWake);
}

static std::set<std::string> g_seLoaded; // in this map: they stay in the engine's memory
static const double SE_APART = 0.05; // between one character loaded and the next: a round's start showed four in one frame, 282 ms

// what the engine calls for each player it's about to draw: the model of the name they have, loaded there and then
static void* __cdecl HookedSeSetup(int i)
{
    if (i < 0 || i >= 64)
        return g_seSetup(i);
    const char* name = &MhHw<char>(MH_MODEL + i * MH_PLAYER_SIZE);
    char* slot = &MhHw<char>(SE_SLOT + i * SE_SLOT_SIZE);
    if (!*name || !_stricmp(name, slot))
        return g_seSetup(i);
    static double last = 0;
    SeJob* job = g_seLoaded.count(name) ? nullptr : SeFind("c:", name);
    if (!job)
        return g_seSetup(i);
    SeAsk(job, true);
    static std::map<int, DWORD> held;
    DWORD now = GetTickCount();
    auto h = held.insert({ i, now }).first;
    if ((job->state != 2 || PerfNow() - last < SE_APART) && now - h->second < SE_HOLD)
        return *(void**)(slot + SE_SLOT_MODEL);
    DWORD waited = now - h->second;
    held.erase(h);
    g_seLoaded.insert(name);
    double since = PerfNow();
    void* model = g_seSetup(i);
    last = PerfNow();
    static int reports = 0;
    if (reports++ < 60)
        Log("first sight: '%s', %.1f MB read by our thread in %.0f ms%s; not shown for %u ms, and loading it took %.0f ms of a frame", name,
            job->mb, job->sec * 1000.0, job->state == 2 ? "" : " (not yet!)", waited, (PerfNow() - since) * 1000.0);
    return model;
}

// every picture of a match (frame_rate.inl); `first`: a map's first one
static void SeFrame(bool first)
{
    if (!g_seOn)
        return;
    if (first)
    {
        g_seLoaded.clear(); // (a new map forgets them: map_load.inl)
        for (auto& j : g_seJobs) // (asked for again: Windows may have needed the memory)
            InterlockedCompareExchange(&j.second.state, 0, 2);
        SeAsk(SeFind("", "match"), false);     // (the notices, the weapons' pictures, shells, what everybody appears with)
        SeAsk(SeFind("", "explosion"), false); // (a bomb's, and a grenade's)
    }
    static DWORD at = 0;
    DWORD now = GetTickCount();
    if (now - at < 30)
        return;
    at = now;
    // the characters, as soon as their name is known here
    for (int i = 0; i < 64; i++)
    {
        const char* name = &MhHw<char>(MH_MODEL + i * MH_PLAYER_SIZE);
        if (*name && _stricmp(name, &MhHw<char>(SE_SLOT + i * SE_SLOT_SIZE)))
            SeAsk(SeFind("c:", name), false);
    }
    // what they carry (weapon_x: models/p_x.mdl), as soon as they have it: only the host knows. Four players at a time, all of them in 0.3 s
    auto entOf = g_mpDelta ? (EntityOfIndexFn)((void**)(MP_ENGFUNCS + g_mpDelta))[ENG_PENTITYOFENTINDEX] : nullptr;
    if (!entOf || GameMode() < 0)
        return;
    static int turn = 0, was[33][6] = {};
    for (int n = 0; n < 4; n++)
    {
        turn = turn % 32 + 1;
        void* e = turn <= *(int*)((DWORD)*g_pGlobals + GV_MAXCLIENTS) ? entOf(turn) : nullptr;
        unsigned char* p = e ? (unsigned char*)PrivateOf(e) : nullptr;
        if (!p || !(F<int>(Vars(e), EV_FLAGS) & (FL_CLIENT | FL_FAKECLIENT)))
            continue;
        for (int s = 1; s < 6; s++)
        {
            unsigned char* w = ItemHandle(p + PLAYER_ITEMS + s * 16);
            void* we = CgEdict(w);
            int name = we ? F<int>(Vars(we), EV_CLASSNAME) : 0;
            const char* c = name ? String(name) : "";
            if (strncmp(c, "weapon_", 7))
                name = 0;
            int def = name ? CgDefOf(turn, w) : -1; // (a mod's gun, on one of the game's)
            if (def >= 0)
                name = -1 - def;
            if (name == was[turn][s])
                continue;
            was[turn][s] = name;
            if (def >= 0)
            {
                const char* file = strrchr(g_cgDefs[def].base.playerModel.c_str(), '/');
                std::string model = file ? file + 1 : "";
                SeAsk(SeFind("", model.substr(0, model.rfind('.')).c_str()), false);
            }
            else if (name)
                SeAsk(SeFind("p_", c + 7), false);
        }
    }
}

// a table's lines: "a <archive in Data> <its size>", "<what> <archive's number> <offset> <length>..."; the archives that aren't the ones known
static int SeRead(const char* path)
{
    FILE* f = fopen(path, "r");
    if (!f)
        return 0;
    static char line[16384];
    int unknown = 0, first = (int)g_seArchives.size();
    while (fgets(line, sizeof(line), f))
    {
        char what[96];
        int at = 0;
        if (sscanf(line, "%95s%n", what, &at) != 1)
            continue;
        if (!strcmp(what, "a"))
        {
            char name[96] = {};
            unsigned size = 0;
            sscanf(line + at, "%95s %u", name, &size);
            std::string archive = strchr(name, '.') && !strpbrk(name, "\\/:") ? std::string(g_dir) + "..\\Data\\" + name : "";
            WIN32_FILE_ATTRIBUTE_DATA d = {};
            bool same = !archive.empty() && GetFileAttributesExA(archive.c_str(), GetFileExInfoStandard, &d) && !d.nFileSizeHigh && d.nFileSizeLow == size;
            unknown += !same;
            g_seArchives.push_back(same ? archive : "");
            continue;
        }
        SeJob job;
        job.what = what;
        SePiece p;
        int n = 0;
        for (const char* s = line + at; sscanf(s, "%d %u %u%n", &p.archive, &p.offset, &p.length, &n) == 3; s += n)
        {
            p.archive += first;
            if (p.archive >= first && p.archive < (int)g_seArchives.size() && !g_seArchives[p.archive].empty() && p.length < (64u << 20))
                job.pieces.push_back(p);
        }
        if (!job.pieces.empty())
            g_seJobs[what] = job;
    }
    fclose(f);
    return unknown;
}

static void InstallFirstSight()
{
    if (g_seOn || !g_mhHw || !GetPrivateProfileIntA("BotAssist", "FirstSight", 1, (std::string(g_dir) + "botassist.ini").c_str()))
        return;
    int unknown = SeRead((std::string(g_dir) + "botassist_disk_map.txt").c_str());
    SeRead((std::string(g_dir) + "..\\Data\\custommods_disk_map.txt").c_str()); // the mods', written by the launcher (ModPack.cs)
    static const unsigned char code[] = { 0x55, 0x8b, 0xec, 0xf3, 0x0f, 0x10, 0x05 };
    g_seWake = CreateEventA(nullptr, FALSE, FALSE, nullptr);
    bool hold = !g_seJobs.empty() && VcHook(SE_SETUP + g_mhHw, code, sizeof(code), 11, (void*)HookedSeSetup, (void**)&g_seSetup);
    if (HANDLE t = g_seJobs.empty() ? nullptr : CreateThread(nullptr, 0, SeThread, nullptr, 0, nullptr))
    {
        CloseHandle(t);
        g_seOn = true;
    }
    Log("first sight: %d characters, weapons and effects can be read before they're seen%s%s", (int)g_seJobs.size(), hold ? "" : " (hw.dll isn't the one known: nobody waits)",
        unknown ? "; some of the game's archives aren't the ones known" : "");
}
