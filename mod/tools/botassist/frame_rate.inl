// ---------------------------------------------------------------- the frame rate in the log
// "The FPS drop" (#288) couldn't be looked into: the "perf:" and "hitch:" lines are the server's, so a guest's log had nothing,
// and frames of 14 ms instead of 1 left no trace. Counted at each picture the client draws in a match (view_options.inl's hook
// of V_CalcNormalRefdef), hosting or as a guest, and logged every 30 s:
//   fps: 212 on average, worst second 71; frames over 33 ms: 4, over 100 ms: 1, longest 180 ms; botassist 6% of the time, 9% of
//   the slow frames' ...
// A slow frame: one that takes over twice the average and over 8 ms. Botassist's part is its bots' moves and its frame hook,
// so 0 as a guest.
static const double FR_EVERY = 30.0, FR_GAP = 3.0; // (longer without a picture: a map loading, not a frame)

static std::string MemoryUsed(); // botassist.cpp

// The game's own option "hardware acceleration" (Options > Video; r_hwaccel, kept in the registry as "hwaccel", on unless changed).
// Off, the map is drawn polygon by polygon: the frames of 300 ms of 2026-12-23 were all there (No Way Out, 13 fps with a card that
// can do everything). Which parts of it the card does: AccelFlag, 255 = all.
static const char* HwAccel()
{
    HMODULE hw = GetModuleHandleA("hw.dll");
    if (!hw)
        return "unknown";
    static char b[24];
    snprintf(b, sizeof(b), *(float*)((char*)hw + 0x0111552c) != 0 ? "on (%u)" : "OFF", *(unsigned*)((char*)hw + 0x0122c230));
    return b;
}

static void SeFrame(bool first);
static void FrameRateTick()
{
    static double last = 0, since = 0, secondAt = 0, ours = 0, oursSlow = 0, slowTime = 0, longest = 0, marked = 0, time = 0;
    static int frames = 0, second = 0, worst = 0, over33 = 0, over100 = 0, slow = 0, away = 0, reports = 0;
    double now = PerfNow(), gap = now - last;
    // (PerfReport sets the two sums back to 0 every 30 s)
    double sum = g_perfMoveSec + g_perfFrameSec, mine = sum >= marked ? sum - marked : sum;
    marked = sum;
    g_daDrawnAt = (LONG)(GetTickCount() | 1); // disk_ahead.inl
    bool first = !last || gap > FR_GAP;
    SeFrame(first); // first_sight.inl
    last = now;
    if (first)
    {
        since = secondAt = now;
        ours = oursSlow = slowTime = longest = time = 0;
        frames = second = over33 = over100 = slow = away = 0;
        worst = 1 << 30;
        return;
    }
    if (gap < 0.0001)
        return; // the same picture drawn from another place
    double average = frames ? time / frames : gap;
    frames++, second++;
    time += gap;
    ours += mine;
    longest = (std::max)(longest, gap);
    over33 += gap > 0.033;
    over100 += gap > 0.1;
    if (frames > 30 && gap > 0.008 && gap > average * 2)
        slow++, slowTime += gap, oursSlow += mine;
    if (now - secondAt >= 1.0)
    {
        worst = (std::min)(worst, (int)(second / (now - secondAt) + 0.5));
        second = 0;
        secondAt = now;
        DWORD pid = 0;
        GetWindowThreadProcessId(GetForegroundWindow(), &pid);
        away += pid != GetCurrentProcessId();
    }
    if (now - since < FR_EVERY)
        return;
    if (reports++ < 600)
        Log("fps: %.0f on average, worst second %d; frames over 33 ms: %d, over 100 ms: %d, longest %.0f ms; slow frames %d (%.0f ms/s); "
            "botassist %.1f%% of the time, %.1f%% of the slow frames'; %d s with another window in front; mode %d; hardware acceleration %s; %s",
            frames / time, worst, over33, over100, longest * 1000.0, slow, slowTime * 1000.0 / time, ours * 100.0 / time,
            slowTime > 0 ? oursSlow * 100.0 / slowTime : 0.0, away, GameMode(), HwAccel(), MemoryUsed().c_str());
    since = now;
    ours = oursSlow = slowTime = longest = time = 0;
    frames = over33 = over100 = slow = away = 0;
    worst = 1 << 30;
}
