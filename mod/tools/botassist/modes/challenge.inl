// botassist: Challenge (mode 12, EGM_CHALLENGE). Included by botassist.cpp after play_record.inl (one translation unit).
// Only runs in its own mode: ChFrame returns, and DriveChallenge isn't called, unless GameMode() == MODE_CHALLENGE.
//
// The mode (CSO_MaploadingTIP_Chall): a race over a jump course, cso_jump1/2 and cso_run1/2. The player with the
// shortest time between the start and the finish wins; falling sends you back to the last checkpoint, and after the
// finish a red line (chall_return) takes you back to the beginning. The course is brush entities: chall_start,
// chall_check0..8 (mp.dll CHall_Check<N>::ChallCheckTouch<N>), chall_finish, chall_return; respawns at
// chall_spawnct<N>/chall_spawntr<N> by the checkpoint passed; trigger_teleport (style 32) under the jumps puts a
// player who falls back at an info_teleport_destination near the last checkpoint.
//
// The stock bots can't run a jump course (the shipped meshes don't link the jumps, cso_jump1's is a placeholder), so
// they follow a person's run instead:
//   - Recording: the person on this PC (edict 1, like play_record.inl: never other people) is recorded from the moment
//     they leave the start to the finish, 20 points a second plus each jump: where, the keys (jump, duck), on the
//     ground, the speed. A fall (a teleport) cuts the run back to the point where it came back, and the time lost
//     isn't counted. A run faster than the saved one goes to Bin\botassist_nav\<map>.chall.mine. A file shipped with
//     the mod (tools/botassist/nav/<map>.chall) is used too; the faster of the two leads.
//   - Running (DriveChallenge): a bot finds the nearest point of the run it can see, goes from point to point at the
//     person's speed, jumps where the person jumped and ducks where they ducked. After a fall it finds the run again
//     from where it landed; stuck, it jumps, then looks for the run again. Past the end it walks into chall_return.
//     With no run for the map the bots keep the stock AI, and the log says so once.
static const int MODE_CHALLENGE = 12;
static const float CH_SAMPLE = 0.05f, CH_TELEPORT = 220.0f, CH_REJOIN = 160.0f, CH_FIND = 500.0f, CH_REACH = 34.0f, CH_JUMP_AT = 30.0f;
static const int CH_F_JUMP = 1, CH_F_DUCK = 2, CH_F_GROUND = 4;

struct ChPoint
{
    V3 p;
    float speed, t;
    int f;
};
struct ChBox
{
    V3 lo, hi;
    int kind; // 0 start, 1 finish, 2 return, 10+N check N
};
struct ChRacer
{
    int idx = -1, jumped = -1;
    float progressAt = 0, findAt = 0, stuckJump = 0;
    V3 progressPos{ 0, 0, 0 };
};

static std::vector<ChBox> g_chBoxes;
static std::vector<ChPoint> g_chRoute; // the run the bots follow
static float g_chRouteTime = 0;
static int g_chLevel = -1;
static std::map<void*, ChRacer> g_chRacers;

static bool ChActive() { return GameMode() == MODE_CHALLENGE; }

static bool ChInside(const ChBox& b, V3 p, float pad = 0)
{
    return p.x >= b.lo.x - pad && p.x <= b.hi.x + pad && p.y >= b.lo.y - pad && p.y <= b.hi.y + pad && p.z >= b.lo.z - 40 - pad &&
           p.z <= b.hi.z + 40 + pad;
}

static bool ChIn(int kind, V3 p)
{
    for (auto& b : g_chBoxes)
        if (b.kind == kind && ChInside(b, p))
            return true;
    return false;
}

static bool ChLoadRoute(const std::string& path, std::vector<ChPoint>& out, float& time)
{
    FILE* f = fopen(path.c_str(), "r");
    if (!f)
        return false;
    out.clear();
    char line[256];
    time = 0;
    while (fgets(line, sizeof(line), f))
    {
        ChPoint c{};
        if (!strncmp(line, "chall ", 6))
            sscanf(line + 6, "%f", &time);
        else if (sscanf(line, "%f %f %f %f %f %d", &c.p.x, &c.p.y, &c.p.z, &c.speed, &c.t, &c.f) == 6)
            out.push_back(c);
    }
    fclose(f);
    return out.size() >= 2 && time > 0;
}

static void ChSaveRoute(const std::string& path, const std::vector<ChPoint>& run, float time)
{
    FILE* f = fopen(path.c_str(), "w");
    if (!f)
        return;
    fprintf(f, "chall %.2f %d\n", time, (int)run.size()); // time in seconds, points: x y z speed t flags (1 jump 2 duck 4 ground)
    for (auto& c : run)
        fprintf(f, "%.1f %.1f %.1f %.0f %.2f %d\n", c.p.x, c.p.y, c.p.z, c.speed, c.t, c.f);
    fclose(f);
}

static void ChNewLevel()
{
    if (g_chLevel == g_nav.level)
        return;
    g_chLevel = g_nav.level;
    g_chBoxes.clear();
    g_chRoute.clear();
    g_chRacers.clear();
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        const char* c = ClassName(e);
        if (!c || strncmp(c, "chall_", 6))
            return;
        int kind = !strcmp(c, "chall_start") ? 0 : !strcmp(c, "chall_finish") ? 1 : !strcmp(c, "chall_return") ? 2
                 : !strncmp(c, "chall_check", 11) ? 10 + atoi(c + 11) : -1;
        if (kind < 0)
            return;
        unsigned char* v = Vars(e);
        g_chBoxes.push_back({ Vec((float*)(v + EV_ABSMIN)), Vec((float*)(v + EV_ABSMAX)), kind });
    });
    std::vector<ChPoint> shipped, mine;
    float shippedTime = 0, mineTime = 0;
    bool s = ChLoadRoute(NavToolsDir() + g_nav.map + ".chall", shipped, shippedTime);
    bool m = ChLoadRoute(NavToolsDir() + g_nav.map + ".chall.mine", mine, mineTime);
    if (m && (!s || mineTime <= shippedTime))
        g_chRoute = mine, g_chRouteTime = mineTime;
    else if (s)
        g_chRoute = shipped, g_chRouteTime = shippedTime;
    bool mineLeads = m && (!s || mineTime <= shippedTime);
    if (g_chRoute.empty())
        Log("Challenge: map %s: %d course parts; no run to follow yet: run the course once and the bots follow the fastest run",
            g_nav.map.c_str(), (int)g_chBoxes.size());
    else
        Log("Challenge: map %s: %d course parts; the bots follow %s run of %.1f s (%d points)", g_nav.map.c_str(),
            (int)g_chBoxes.size(), mineLeads ? "your" : "the mod's", g_chRouteTime, (int)g_chRoute.size());
}

// the person on this PC: their run, to the finish
static void ChFrame()
{
    if (!ChActive() || g_nav.map.empty())
        return;
    ChNewLevel();
    static std::vector<ChPoint> run;
    static bool recording = false, wasJump = false;
    static float start = 0, lost = 0, nextAt = 0, lastAt = 0;
    static V3 last{ 0, 0, 0 };
    float now = Now();
    void* me = nullptr;
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        if (!me && (F<int>(Vars(e), EV_FLAGS) & FL_CLIENT) && PrIsMe(e))
            me = e;
    });
    if (!me || !Alive(me))
    {
        recording = false;
        return;
    }
    unsigned char* v = Vars(me);
    V3 pos = Origin(me);
    int buttons = F<int>(v, PR_EV_BUTTON), flags = F<int>(v, EV_FLAGS);
    if (ChIn(0, pos))
    {
        // at the start: the run begins when they leave it
        run.clear();
        recording = true;
        start = now;
        lost = 0;
        last = pos;
        lastAt = now;
        return;
    }
    if (!recording)
        return;
    if (Len(pos - last) > CH_TELEPORT && now - lastAt < 0.5f)
    {
        // fell (or used Retry): the run goes back to where they came back, the time between isn't counted
        int best = -1;
        float bestD = 200.0f;
        for (int i = 0; i < (int)run.size(); i++)
        {
            float d = Len(run[i].p - pos);
            if (d < bestD)
                bestD = d, best = i;
        }
        if (best < 0)
        {
            recording = false;
            return;
        }
        lost += (now - start - lost) - run[best].t;
        run.resize(best + 1);
    }
    bool jump = (buttons & IN_JUMP) && !wasJump && (flags & FL_ONGROUND);
    wasJump = (buttons & IN_JUMP) != 0;
    last = pos;
    lastAt = now;
    if (now >= nextAt || jump)
    {
        nextAt = now + CH_SAMPLE;
        V3 vel = Vec((float*)(v + EV_VELOCITY));
        run.push_back({ pos, Len2D(vel), now - start - lost,
                        (jump ? CH_F_JUMP : 0) | ((buttons & IN_DUCK) ? CH_F_DUCK : 0) | ((flags & FL_ONGROUND) ? CH_F_GROUND : 0) });
        if (run.size() > 40000)
            recording = false; // (over half an hour: not a run)
    }
    if (ChIn(1, pos))
    {
        recording = false;
        float time = now - start - lost;
        bool better = g_chRoute.empty() || time < g_chRouteTime;
        Log("Challenge: you finished %s in %.1f s (%d points)%s", g_nav.map.c_str(), time, (int)run.size(),
            better ? ": the bots follow this run now" : "");
        if (better && run.size() >= 2)
        {
            std::vector<ChPoint> mine;
            float mineTime = 0;
            if (!ChLoadRoute(NavToolsDir() + g_nav.map + ".chall.mine", mine, mineTime) || time < mineTime)
                ChSaveRoute(NavToolsDir() + g_nav.map + ".chall.mine", run, time);
            g_chRoute = run;
            g_chRouteTime = time;
            for (auto& kv : g_chRacers)
                kv.second.idx = -1;
        }
    }
}

static int ChFind(void* bot, V3 pos, int from)
{
    int best = -1;
    float bestD = CH_FIND;
    V3 eye = Eye(bot);
    for (int i = from < 0 ? 0 : from; i < (int)g_chRoute.size(); i++)
    {
        V3 d = g_chRoute[i].p - pos;
        float dist = Len(d) + fabsf(d.z) * 2.0f; // (another floor of the course is further than it looks)
        if (dist >= bestD)
            continue;
        TraceResult tr;
        if (!Trace(eye, g_chRoute[i].p, bot, 1, tr) && tr.flFraction < 0.97f)
            continue;
        bestD = dist;
        best = i;
    }
    return best;
}

static bool DriveChallenge(void* bot, BotState& st, float& yaw, float& pitch, float& fwd, float& side, unsigned short& buttons)
{
    if (!ChActive() || g_chRoute.empty())
        return false;
    unsigned char* v = Vars(bot);
    if (F<float>(v, EV_MAXSPEED) <= 1.0f || (F<int>(v, EV_FLAGS) & FL_FROZEN))
        return false;
    ChRacer& r = g_chRacers[bot];
    float now = Now();
    V3 pos = Origin(bot);
    int flags = F<int>(v, EV_FLAGS);
    bool ground = (flags & FL_ONGROUND) != 0;
    int n = (int)g_chRoute.size();
    if (r.idx >= 0 && r.idx < n && Len(g_chRoute[r.idx].p - pos) > CH_REJOIN && ground)
        r.idx = -1; // fell or was sent back: find the run again
    if (r.idx < 0 || r.idx >= n)
    {
        if (now < r.findAt)
            return false;
        r.findAt = now + 0.5f;
        r.idx = ChFind(bot, pos, -1);
        r.jumped = -1;
        r.progressAt = now;
        r.progressPos = pos;
        if (r.idx < 0)
        {
            static int told = 0;
            if (told++ < 20)
                Log("Challenge: bot %d at (%.0f %.0f %.0f) sees no point of the run: the stock AI for now", st.slot, pos.x, pos.y, pos.z);
            return false;
        }
    }
    // the next point: reached (close enough, or passed it along the run)
    while (r.idx < n - 1)
    {
        V3 a = g_chRoute[r.idx].p, b = g_chRoute[r.idx + 1].p;
        V3 d = pos - a;
        bool close = Len2D(d) < CH_REACH && fabsf(d.z) < 60.0f;
        V3 ab = b - a;
        bool passed = Len2D(d) < 90.0f && fabsf(d.z) < 60.0f && d.x * ab.x + d.y * ab.y > 0;
        if (!close && !passed)
            break;
        r.idx++;
        r.progressAt = now;
    }
    const ChPoint& c = g_chRoute[r.idx];
    V3 target = c.p;
    bool atEnd = r.idx >= n - 1 && Len2D(pos - c.p) < CH_REACH;
    if (atEnd)
    {
        // past the finish: into the red line, back to the start
        for (auto& b : g_chBoxes)
            if (b.kind == 2)
                target = (b.lo + b.hi) * 0.5f;
    }
    V3 d = target - pos;
    yaw = atan2f(d.y, d.x) * RAD;
    pitch = 0;
    float maxSpeed = F<float>(v, EV_MAXSPEED);
    float speed = c.speed < 60.0f ? 120.0f : c.speed;
    fwd = speed > maxSpeed ? maxSpeed : speed;
    side = 0;
    buttons &= ~(IN_ATTACK | IN_JUMP | IN_DUCK | IN_RELOAD);
    // jumps where the person jumped (the nearest one ahead, once), ducks where they ducked
    if (ground)
        for (int i = r.idx > 0 ? r.idx - 1 : 0; i < n && i <= r.idx + 3; i++)
            if ((g_chRoute[i].f & CH_F_JUMP) && i != r.jumped && Len2D(g_chRoute[i].p - pos) < CH_JUMP_AT &&
                fabsf(g_chRoute[i].p.z - pos.z) < 40.0f)
            {
                buttons |= IN_JUMP;
                r.jumped = i;
                break;
            }
    if (c.f & CH_F_DUCK)
        buttons |= IN_DUCK;
    // stuck: a jump, then the run again from here
    if (Len(pos - r.progressPos) > 24.0f)
    {
        r.progressPos = pos;
        r.progressAt = now;
    }
    else if (now - r.progressAt > 5.0f)
        r.idx = -1;
    else if (now - r.progressAt > 1.5f && ground && now > r.stuckJump)
    {
        buttons |= IN_JUMP;
        r.stuckJump = now + 1.0f;
    }
    return true;
}
