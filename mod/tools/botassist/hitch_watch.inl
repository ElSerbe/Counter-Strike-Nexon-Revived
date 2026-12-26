// ---------------------------------------------------------------- what a long frame was doing
// Nearly all the "hitch:" lines of 2.0.4 (271 of 273 in #292's log) are time spent neither in the server nor in botassist:
// drawing, or loading what is seen for the first time. The line now says which:
//   - the files the game's thread opened and read since the frame before: how many, how long, the longest one;
//   - where the thread was: a thread of ours looks 200 ms after the last frame, and again every 400 ms (3 times at most), and
//     keeps the calls on its stack (module+offset). The game's thread is stopped only while its stack is copied, only in a
//     frame that is already long.
//   - for botassist's own frame hook: its longest part.
// "hitch_ms 60" in the console: the shorter ones too, from that many ms (#356: a bomb's explosion, 106 ms). 250 again to stop.
static int g_hitchMs = 250;
static int HitchFirst() { return g_hitchMs < 250 ? g_hitchMs * 3 / 5 : 200; } // the samples: the first, and between one and the next
static int HitchStep() { return g_hitchMs < 250 ? g_hitchMs / 2 : 400; }
static void CmdHitchMs()
{
    const char* a = g_CmdArgv(1);
    if (a && atoi(a) >= 20)
        g_hitchMs = (std::min)(atoi(a), 2000);
    Con("hitch_ms %d: the log (Bin\\botassist.log) tells what the frames longer than that were doing\n", g_hitchMs);
}

static DWORD g_hwThread = 0; // the game's thread (0 until a match's first frame)
static volatile LONG g_hwFrame = 0, g_hwFrameAt = 0; // the server frame's number and GetTickCount(), 0 = don't look
static volatile LONG g_hwSampleFrame = -1;           // the frame the samples below are of
static char g_hwSamples[3][600];
static volatile LONG g_hwSampleCount = 0;

struct HwFiles { double sec, longest; int opened; double kb; char name[96], worst[96]; double worstSec; };
static HwFiles g_hwFiles = {};
static std::vector<std::pair<std::string, double>> g_hwNames; // hitch_ms: this frame's files, and what each took

static void HwFileTime(double sec, const char* opened, int bytes) // model_aliases.inl's hooks, the game's thread only
{
    HwFiles& f = g_hwFiles;
    if (opened)
    {
        f.opened++;
        lstrcpynA(f.name, opened, sizeof(f.name));
        f.longest = 0;
        if (g_hitchMs < 250 && g_hwNames.size() < 64)
            g_hwNames.push_back({ opened, 0.0 });
    }
    if (g_hitchMs < 250 && !g_hwNames.empty())
        g_hwNames.back().second += sec;
    f.sec += sec;
    f.longest += sec; // this file's so far
    f.kb += bytes > 0 ? bytes / 1024.0 : 0.0;
    if (f.longest > f.worstSec)
    {
        f.worstSec = f.longest;
        memcpy(f.worst, f.name, sizeof(f.worst));
    }
}

static bool HwGameThread() // (before a match's first frame, the first thread that opens a file: HitchWatch puts it right)
{
    if (!g_hwThread)
        g_hwThread = GetCurrentThreadId();
    return GetCurrentThreadId() == g_hwThread;
}

// a map's load, in one line: how much of it was files
static void HwLoadLine(double gap)
{
    const HwFiles& f = g_hwFiles;
    Log("load: %.0f s without a server frame; files: %d opened, %.0f MB read, %.1f s; the longest %s, %.0f ms", gap, f.opened,
        f.kb / 1024.0, f.sec, f.worst, f.worstSec * 1000.0);
}

// the longest part of botassist's frame hook this frame
static const char* g_hwPart = "", *g_hwWorstPart = "";
static double g_hwPartAt = 0, g_hwWorstPartSec = 0;
struct HwSum { const char* name; double sec; };
static HwSum g_hwSums[96] = {}; // each part's time since the last "perf:" lines
static void HwPart(const char* name) // the part that begins ("" = the hook's end)
{
    double now = PerfNow();
    if (*g_hwPart)
        for (HwSum& s : g_hwSums)
            if (s.name == g_hwPart || !s.name)
            {
                s.name = g_hwPart;
                s.sec += now - g_hwPartAt;
                break;
            }
    if (*g_hwPart && now - g_hwPartAt > g_hwWorstPartSec)
    {
        g_hwWorstPartSec = now - g_hwPartAt;
        g_hwWorstPart = g_hwPart;
    }
    g_hwPart = name;
    g_hwPartAt = now;
}

// the parts that took the most of those `span` seconds, and back to 0: "play record 9.1, weapon fixes 3.0, ..." (ms/s)
static std::string HwPartsText(double span)
{
    std::string text;
    for (int n = 0; n < 5; n++)
    {
        HwSum* most = nullptr;
        for (HwSum& s : g_hwSums)
            if (s.name && s.sec > 0 && (!most || s.sec > most->sec))
                most = &s;
        if (!most)
            break;
        char b[80];
        snprintf(b, sizeof(b), "%s%s %.1f", n ? ", " : "", most->name, most->sec * 1000.0 / span);
        text += b;
        most->sec = 0;
    }
    for (HwSum& s : g_hwSums)
        s.sec = 0;
    return text;
}

// a return address: code, after a call
static bool HwCallBefore(DWORD v)
{
    MEMORY_BASIC_INFORMATION mbi;
    if (v < 0x10000 || !VirtualQuery((void*)(v - 7), &mbi, sizeof(mbi)) || mbi.State != MEM_COMMIT || mbi.Type != MEM_IMAGE ||
        !(mbi.Protect & (PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)) ||
        v > (DWORD)mbi.BaseAddress + mbi.RegionSize)
        return false;
    const unsigned char* p = (const unsigned char*)v;
    return p[-5] == 0xe8 || (p[-2] == 0xff && (p[-1] & 0x38) == 0x10) || (p[-3] == 0xff && (p[-2] & 0x38) == 0x10) ||
           (p[-6] == 0xff && (p[-5] & 0x38) == 0x10);
}

static DWORD WINAPI HitchSampler(LPVOID)
{
    static DWORD stack[2048];
    LONG frame = -1;
    int taken = 0;
    for (;;)
    {
        Sleep(g_hitchMs < 250 ? 5 : 50);
        LONG n = g_hwFrame, at = g_hwFrameAt;
        if (!at)
            continue;
        if (n != frame)
            frame = n, taken = 0;
        DWORD late = GetTickCount() - (DWORD)at;
        if (taken >= 3 || late < (DWORD)(HitchFirst() + HitchStep() * taken) || late > 5000)
            continue;
        CONTEXT c = {};
        DWORD words = 0;
        if (!CaptureThread(g_hwThread, c, stack, 2048, words) || g_hwFrame != n)
            continue;
        char line[600];
        int len = CrashWhere(c.Eip, line, 60);
        if (char* image = strstr(line, " (")) // (module+offset is enough here)
            *image = 0, len = (int)(image - line);
        for (DWORD i = 0, found = 0; i < words && found < (g_hitchMs < 250 ? 16u : 5u) && len < (g_hitchMs < 250 ? 540 : 150); i++)
            if (HwCallBefore(stack[i]))
            {
                char where[80];
                CrashWhere(stack[i], where, sizeof(where));
                if (char* image = strstr(where, " ("))
                    *image = 0;
                len += wnsprintfA(line + len, (int)sizeof(line) - len, " < %s", where);
                found++;
            }
        if (taken == 0)
        {
            g_hwSampleCount = 0;
            g_hwSampleFrame = n;
        }
        memcpy(g_hwSamples[taken], line, sizeof(line));
        g_hwSampleCount = ++taken;
    }
}

// what a mode did last that could cost a frame (a bot on a turret, ...), for the hitch report
static char g_hitchNote[160] = "";
static double g_hitchNoteAt = 0;
static void HitchNote(const char* what)
{
    snprintf(g_hitchNote, sizeof(g_hitchNote), "%s", what);
    g_hitchNoteAt = PerfNow();
}

// a server frame that came over 250 ms after the one before: logged with botassist's share of the frame before it
static double g_lastHookSec = 0; // botassist's frame hook, the frame before
static void HitchWatch(double start, double gameTook)
{
    static double last = 0, movesMark = 0, pathsMark = 0;
    static int reports = 0, level = -1;
    double gap = last ? start - last : 0;
    double moves = g_perfMoveSec - movesMark, paths = (std::max)(0.0, g_perfPathSec - pathsMark);
    if (moves < 0)
        moves = 0; // (the perf report just reset it)
    LONG frame = g_hwFrame;
    bool match = GameMode() >= 0;
    g_frameTick = GetTickCount(); // (for the crash report)
    if (gap >= 1.0 && gap < 60.0 && match && g_hwFiles.opened <= 20)
        g_stopMs = (DWORD)(gap * 1000.0), g_stopTick = g_frameTick;
    if (gap >= 5.0 && gap < 600.0 && match && g_hwFiles.opened > 20)
        HwLoadLine(gap);
    else if (gap * 1000.0 > g_hitchMs && gap < 30.0 && match)
    {
        if (level != g_nav.level)
            level = g_nav.level, reports = 0;
        bool note = g_hitchNote[0] && start - g_hitchNoteAt < 2.0;
        if (reports++ < (g_hitchMs < 250 ? 600 : 60))
        {
            Log("hitch: %.0f ms between server frames (the game's StartFrame %.1f ms now; botassist in the frame before: bot "
                "moves %.1f ms (path searches %.1f), frame hook %.1f ms)%s%s", gap * 1000.0, gameTook * 1000.0, moves * 1000.0, paths * 1000.0, g_lastHookSec * 1000.0,
                note ? "; last: " : "", note ? g_hitchNote : "");
            const HwFiles& f = g_hwFiles;
            if (f.opened || f.sec > 0.005)
                Log("hitch:   files: %d opened, %.0f KB read, %.0f ms; the longest %s, %.0f ms", f.opened, f.kb, f.sec * 1000.0,
                    f.worst, f.worstSec * 1000.0);
            std::string names;
            for (auto& n : g_hwNames)
                names += " " + n.first + " " + std::to_string((int)(n.second * 1000.0 + 0.5));
            if (!names.empty())
                Log("hitch:   ms:%s", names.substr(0, 900).c_str());
            if (g_lastHookSec > 0.05 && g_hwWorstPartSec > 0)
                Log("hitch:   botassist's longest part: %s, %.0f ms", g_hwWorstPart, g_hwWorstPartSec * 1000.0);
            if (g_hwSampleFrame == frame)
                for (LONG i = 0; i < g_hwSampleCount && i < 3; i++)
                    Log("hitch:   at %d ms: %s", HitchFirst() + HitchStep() * (int)i, g_hwSamples[i]);
        }
    }
    last = start;
    movesMark = g_perfMoveSec;
    pathsMark = g_perfPathSec;
    g_hwFiles = {};
    g_hwNames.clear();
    g_hwWorstPartSec = 0;
    g_hwWorstPart = "";
    g_hwThread = GetCurrentThreadId();
    static bool sampler = false;
    if (!sampler)
    {
        sampler = true;
        if (HANDLE t = CreateThread(nullptr, 0, HitchSampler, nullptr, 0, nullptr))
            CloseHandle(t);
    }
    InterlockedIncrement(&g_hwFrame);
    g_hwFrameAt = match ? (LONG)(GetTickCount() | 1) : 0;
}
