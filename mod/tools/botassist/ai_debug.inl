// The bots' AI debugger (console: ai_debug). Players reported bots that can't climb the first ladder of Blood Castle
// (Zombie Escape), can't make basic jumps, and 2 or 3 bots standing still up the stairs of Italy until the zombies come
// (Discord, 2026-11-27/29). The ordinary log keeps only the first few reports of each kind per map; this one records,
// for every bot (botassist's and the game's own), what it tried and how it went, so a report says where and why:
// - stuck: its body ran into something on its path (what, where it was going);
// - idle: it hasn't moved 48 units in 6 s though it has somewhere to go (its goal, its path, the next point, its area,
//   on the ground or a ladder, its speed): the "stands still on the stairs" reports;
// - ladder: each climb, up or down, from where to where, and how it ended (at the top / bottom, let go halfway, more
//   than 12 s on it);
// - jump: each jump (why: a ledge, a gap, a drawn link) and how high it got, or that it fell back;
// - fall: down more than 160 units in a second;
// - no path: a goal it has no way to;
// - unstuck: put somewhere else after ~20 s stuck (co-op modes).
// Level 2 adds each bot's state every second, level 3 also draws each bot's path near you (beams).
// ai_debug_report writes the map's worst places (stuck, idle, ladders that fail, jumps that fail) and ai_debug_dump
// each bot's state now. Everything goes to Bin/botassist_ai.log (up to 64 MB a session); the report also to the console.

static int g_aiDebug = 0;
static FILE* g_aiFile = nullptr;
static long g_aiBytes = 0;
static const long AI_LOG_MAX = 64L * 1024 * 1024;

static void Con(const char* fmt, ...);
static void Beam(V3 a, V3 b, int r, int g, int bl, int life);
static void* YourEdict();
static bool HeldStill(void* e);
static int GameMode();
static bool NoTeams(); // everybody for himself: Deathmatch, and Gun Deathmatch without teams

static void AiLog(const char* fmt, ...)
{
    if (!g_aiDebug)
        return;
    if (!g_aiFile)
    {
        char path[MAX_PATH];
        snprintf(path, sizeof(path), "%sbotassist_ai.log", g_dir);
        g_aiFile = fopen(path, "a");
        if (!g_aiFile)
            return;
    }
    if (g_aiBytes > AI_LOG_MAX)
        return;
    SYSTEMTIME t;
    GetLocalTime(&t);
    char line[1200];
    int n = snprintf(line, sizeof(line), "[%02d:%02d:%02d.%03d] ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    va_list a;
    va_start(a, fmt);
    vsnprintf(line + n, sizeof(line) - n - 2, fmt, a);
    va_end(a);
    strcat(line, "\n");
    fputs(line, g_aiFile);
    fflush(g_aiFile);
    g_aiBytes += (long)strlen(line);
    if (g_aiBytes > AI_LOG_MAX)
        fputs("(botassist_ai.log: 64 MB this session, no more lines)\n", g_aiFile);
}

static std::string AiName(void* bot)
{
    const char* n = String(F<int>(Vars(bot), EV_NETNAME));
    return n && *n ? n : "?";
}

// ---- the map's places: what happened where (128-unit squares), for the report
struct AiSpot
{
    int count = 0;
    V3 at{};
    std::string last;
};
static std::map<std::string, AiSpot> g_aiSpots; // "kind x y" -> spot
static int g_aiSpotsLevel = -1;
static std::string g_aiSpotsMap;

static void AiCount(const char* kind, V3 at, const std::string& what)
{
    int gx = (int)floorf(at.x / 128.0f), gy = (int)floorf(at.y / 128.0f), gz = (int)floorf(at.z / 96.0f);
    char key[96];
    snprintf(key, sizeof(key), "%s %d %d %d", kind, gx, gy, gz);
    AiSpot& s = g_aiSpots[key];
    s.count++;
    s.at = at;
    s.last = what;
}

static void AiReport(bool toConsole)
{
    if (g_aiSpots.empty())
    {
        if (toConsole)
            Con("ai_debug: nothing recorded on this map yet\n");
        return;
    }
    // by kind, the places with the most events first
    static const char* const kinds[] = { "stuck", "idle", "ladder-fail", "jump-fail", "fall", "no-path", "unstuck" };
    AiLog("==== report for %s ====", g_aiSpotsMap.c_str());
    if (toConsole)
        Con("ai_debug report for %s (also in botassist_ai.log):\n", g_aiSpotsMap.c_str());
    for (const char* k : kinds)
    {
        std::vector<std::pair<int, const AiSpot*>> list;
        size_t kl = strlen(k);
        for (auto& kv : g_aiSpots)
            if (!kv.first.compare(0, kl, k) && kv.first[kl] == ' ')
                list.push_back({ kv.second.count, &kv.second });
        if (list.empty())
            continue;
        std::sort(list.begin(), list.end(), [](auto& a, auto& b) { return a.first > b.first; });
        int total = 0;
        for (auto& e : list)
            total += e.first;
        AiLog("%s: %d times in %d places", k, total, (int)list.size());
        if (toConsole)
            Con("  %s: %d times in %d places\n", k, total, (int)list.size());
        for (size_t i = 0; i < list.size() && i < 10; i++)
        {
            const AiSpot& s = *list[i].second;
            AiLog("  %3dx at (%.0f %.0f %.0f): %s", s.count, s.at.x, s.at.y, s.at.z, s.last.c_str());
            if (toConsole && i < 5)
                Con("    %dx at (%.0f %.0f %.0f): %s\n", s.count, s.at.x, s.at.y, s.at.z, s.last.c_str());
        }
    }
}

// a new map: the last one's report, then a clean slate
static void AiNewMap()
{
    if (g_aiSpotsLevel == g_nav.level)
        return;
    if (g_aiSpotsLevel >= 0 && g_aiDebug)
        AiReport(false);
    g_aiSpots.clear();
    g_aiSpotsLevel = g_nav.level;
    g_aiSpotsMap = g_nav.map;
    AiLog("==== map %s (mode %d), %d nav areas, %d ladders ====", g_nav.map.c_str(), GameMode(), (int)g_nav.areas.size(),
          (int)g_ladders.size());
}

static void AiEvent(void* bot, BotState& st, const char* kind, V3 at, const char* fmt, ...)
{
    if (!g_aiDebug)
        return;
    AiNewMap();
    char what[700];
    va_list a;
    va_start(a, fmt);
    vsnprintf(what, sizeof(what), fmt, a);
    va_end(a);
    AiLog("%-11s bot %d '%s' at (%.0f %.0f %.0f) area %d: %s", kind, st.slot, AiName(bot).c_str(), at.x, at.y, at.z, AreaAt(at), what);
    AiCount(kind, at, what);
}

// ---- each bot, a few times a second
struct AiBot
{
    V3 anchor{};
    float anchorAt = -1;
    float idleNext = 0;
    bool idle = false;
    // the ladder it's on: index (-1 a drawn link, -2 none), since, where from, which way, the target height
    int ladder = -2;
    float ladderAt = 0, ladderFromZ = 0, ladderToZ = 0;
    bool ladderUp = false;
    bool ladderLong = false;
    // its last jump: when, from what height, why
    float jumpAt = -100, jumpZ = 0, jumpBest = 0;
    std::string jumpWhy;
    V3 jumpFrom{};
    bool jumpOpen = false;
    // falls
    float zAt = -1, z = 0;
    float snapAt = 0, beamAt = 0, noPathAt = 0;
};
static std::map<void*, AiBot> g_aiBots;

static void AiJump(void* bot, BotState& st, const char* why, V3 pos)
{
    if (!g_aiDebug || !bot)
        return;
    AiBot& a = g_aiBots[bot];
    a.jumpAt = Now();
    a.jumpZ = pos.z;
    a.jumpBest = pos.z;
    a.jumpWhy = why;
    a.jumpFrom = pos;
    a.jumpOpen = true;
}

static void AiLadderStart(void* bot, BotState& st, int ladder, bool up, V3 pos, V3 to)
{
    if (!g_aiDebug)
        return;
    AiBot& a = g_aiBots[bot];
    a.ladder = ladder;
    a.ladderAt = Now();
    a.ladderFromZ = pos.z;
    a.ladderToZ = to.z;
    a.ladderUp = up;
    a.ladderLong = false;
    AiEvent(bot, st, "ladder", pos, "%s %s %d to (%.0f %.0f %.0f), %.0f units %s", up ? "up" : "down",
            ladder >= 0 ? "ladder" : "a drawn ladder link", ladder, to.x, to.y, to.z, fabsf(to.z - pos.z), up ? "up" : "down");
}

static void AiStuck(void* bot, BotState& st, V3 pos, V3 goal, V3 wp, const char* what)
{
    AiEvent(bot, st, "stuck", pos, "%d in a row, going to (%.0f %.0f %.0f) by (%.0f %.0f %.0f): %s", st.navStuck, goal.x, goal.y, goal.z,
            wp.x, wp.y, wp.z, what);
}

static void AiTick(void* bot, BotState& st)
{
    if (!g_aiDebug || !bot)
        return;
    AiNewMap();
    float now = Now();
    AiBot& a = g_aiBots[bot];
    unsigned char* v = Vars(bot);
    V3 pos = Origin(bot);
    bool alive = Alive(bot);
    bool onLadder = F<int>(v, 0x118 /* movetype */) == 5 /* MOVETYPE_FLY */;
    bool onGround = (F<int>(v, EV_FLAGS) & (1 << 9) /* FL_ONGROUND */) != 0;
    V3 vel = Vec((float*)(v + EV_VELOCITY));
    if (!alive)
    {
        a.anchorAt = -1;
        a.ladder = -2;
        a.jumpOpen = false;
        a.idle = false;
        return;
    }

    // ---- the jump's outcome: the height it reached, once it's back on the ground (or after 1.5 s)
    if (a.jumpOpen)
    {
        a.jumpBest = pos.z > a.jumpBest ? pos.z : a.jumpBest;
        if ((onGround && now - a.jumpAt > 0.35f) || now - a.jumpAt > 1.5f)
        {
            a.jumpOpen = false;
            float gained = pos.z - a.jumpZ;
            bool up = !strcmp(a.jumpWhy.c_str(), "onto a ledge") || strstr(a.jumpWhy.c_str(), "ledge");
            bool failed = up ? gained < 12.0f : Len2D(pos - a.jumpFrom) < 40.0f;
            AiEvent(bot, st, failed ? "jump-fail" : "jump", a.jumpFrom, "%s: %s (ended %.0f units %s, %.0f across, top +%.0f)",
                    a.jumpWhy.c_str(), failed ? "didn't make it" : "made it", fabsf(gained), gained >= 0 ? "higher" : "lower",
                    Len2D(pos - a.jumpFrom), a.jumpBest - a.jumpZ);
        }
    }

    // ---- the ladder's outcome
    if (a.ladder != -2)
    {
        if (!st.climbing && !onLadder)
        {
            bool reached = a.ladderUp ? pos.z >= a.ladderToZ - 40.0f : pos.z <= a.ladderToZ + 40.0f;
            AiEvent(bot, st, reached ? "ladder-ok" : "ladder-fail", pos, "%s ladder %d after %.1f s: %s (wanted z %.0f, is at %.0f, from %.0f)",
                    a.ladderUp ? "up" : "down", a.ladder, now - a.ladderAt, reached ? "made it" : onGround ? "back on the ground short of it" : "let go",
                    a.ladderToZ, pos.z, a.ladderFromZ);
            a.ladder = -2;
        }
        else if (!a.ladderLong && now - a.ladderAt > 12.0f)
        {
            a.ladderLong = true;
            AiEvent(bot, st, "ladder-fail", pos, "on ladder %d for 12 s (%s, wanted z %.0f, is at %.0f, speed %.0f, on it %s)", a.ladder,
                    a.ladderUp ? "up" : "down", a.ladderToZ, pos.z, Len(vel), onLadder ? "yes" : "no: walking at it");
        }
    }

    // ---- falls
    if (a.zAt < 0 || now - a.zAt > 1.0f || now < a.zAt)
    {
        if (a.zAt >= 0 && now - a.zAt < 2.0f && a.z - pos.z > 160.0f)
            AiEvent(bot, st, "fall", pos, "down %.0f units in %.1f s", a.z - pos.z, now - a.zAt);
        a.z = pos.z;
        a.zAt = now;
    }

    // ---- standing still with somewhere to go
    bool hasWay = !st.path.empty() && Len(st.pathGoal - pos) > 90.0f;
    if (a.anchorAt < 0 || Len2D(pos - a.anchor) > 48.0f || fabsf(pos.z - a.anchor.z) > 40.0f || now < a.anchorAt)
    {
        if (a.idle)
            AiEvent(bot, st, "moving", pos, "moves again after %.0f s", now - a.anchorAt);
        a.anchor = pos;
        a.anchorAt = now;
        a.idle = false;
    }
    else if (hasWay && !HeldStill(bot) && now - a.anchorAt > 6.0f && now >= a.idleNext && now >= st.ladderWaitUntil && now >= st.rideUntil)
    {
        a.idle = true;
        a.idleNext = now + 15.0f;
        V3 wp = st.pathIndex < st.path.size() ? st.path[st.pathIndex] : st.pathGoal;
        int here = AreaAt(pos);
        AiEvent(bot, st, "idle", pos,
                "hasn't moved 48 units in %.0f s: goal (%.0f %.0f %.0f) %.0f away, path point %d of %d at (%.0f %.0f %.0f) %.0f away "
                "(%.0f up), %s, speed %.0f, %s, stuck count %d%s",
                now - a.anchorAt, st.pathGoal.x, st.pathGoal.y, st.pathGoal.z, Len(st.pathGoal - pos), (int)st.pathIndex,
                (int)st.path.size(), wp.x, wp.y, wp.z, Len2D(wp - pos), wp.z - (pos.z - 36.0f),
                onLadder ? "on a ladder" : onGround ? "on the ground" : "in the air", Len2D(vel),
                st.driven ? "driven by botassist" : "the game's own AI", st.navStuck, here < 0 ? ", not on the nav mesh" : "");
    }

    // ---- a goal with no way to it
    if (st.driven && st.path.size() <= 1 && Len(st.pathGoal - pos) > 300.0f && now - a.noPathAt > 20.0f && g_nav.ok &&
        AreaAt(st.pathGoal) >= 0 && AreaAt(st.pathGoal) != AreaAt(pos))
    {
        a.noPathAt = now;
        AiEvent(bot, st, "no-path", pos, "no way on the nav mesh to (%.0f %.0f %.0f), %.0f away (areas %d -> %d)", st.pathGoal.x, st.pathGoal.y,
                st.pathGoal.z, Len(st.pathGoal - pos), AreaAt(pos), AreaAt(st.pathGoal));
    }

    // ---- level 2: its state every second
    if (g_aiDebug >= 2 && now - a.snapAt >= 1.0f)
    {
        a.snapAt = now;
        V3 wp = st.pathIndex < st.path.size() ? st.path[st.pathIndex] : st.pathGoal;
        AiLog("state      bot %d '%s' at (%.0f %.0f %.0f) area %d speed %.0f %s | goal (%.0f %.0f %.0f) | point %d/%d (%.0f %.0f %.0f) | "
              "stuck %d, %s%s",
              st.slot, AiName(bot).c_str(), pos.x, pos.y, pos.z, AreaAt(pos), Len2D(vel), onLadder ? "ladder" : onGround ? "ground" : "air",
              st.pathGoal.x, st.pathGoal.y, st.pathGoal.z, (int)st.pathIndex, (int)st.path.size(), wp.x, wp.y, wp.z, st.navStuck,
              st.driven ? "botassist" : "game AI", st.climbing ? ", climbing" : "");
    }
    // ---- level 3: its path drawn near you
    if (g_aiDebug >= 3 && now - a.beamAt >= 1.0f && st.path.size() > 1)
    {
        a.beamAt = now;
        void* you = YourEdict();
        if (you && Len(Origin(you) - pos) < 1500.0f)
        {
            V3 last = pos;
            for (size_t i = st.pathIndex; i < st.path.size() && i < st.pathIndex + 12; i++)
            {
                Beam(last, st.path[i] + V3{ 0, 0, 8 }, a.idle ? 255 : 0, a.idle ? 60 : 200, 255, 11);
                last = st.path[i] + V3{ 0, 0, 8 };
            }
        }
    }
}

static void AiDump()
{
    int n = 0;
    for (auto& kv : g_aiBots)
        (void)kv;
    for (auto& s : g_bots)
    {
        if (!s.edict || !(F<int>(Vars(s.edict), EV_FLAGS) & FL_FAKECLIENT))
            continue;
        V3 pos = Origin(s.edict);
        V3 wp = s.pathIndex < s.path.size() ? s.path[s.pathIndex] : s.pathGoal;
        char line[512];
        snprintf(line, sizeof(line), "bot %d '%s' %s at (%.0f %.0f %.0f) area %d | goal (%.0f %.0f %.0f) | point %d/%d (%.0f %.0f %.0f) | stuck %d | %s%s",
                 s.slot, AiName(s.edict).c_str(), Alive(s.edict) ? "alive" : "dead", pos.x, pos.y, pos.z, AreaAt(pos), s.pathGoal.x,
                 s.pathGoal.y, s.pathGoal.z, (int)s.pathIndex, (int)s.path.size(), wp.x, wp.y, wp.z, s.navStuck,
                 s.driven ? "botassist" : "game AI", s.climbing ? ", climbing" : "");
        Con("%s\n", line);
        AiLog("dump       %s", line);
        n++;
    }
    if (!n)
        Con("ai_debug_dump: no bots\n");
}

// ---- the console
static void CmdAiDebug()
{
    const char* a = g_CmdArgv(1);
    if (!a || !*a)
    {
        Con("ai_debug %d  (0 off, 1 events, 2 + each bot's state every second, 3 + paths drawn near you)\n", g_aiDebug);
        Con("  events go to Bin\\botassist_ai.log: stuck, idle, ladder, jump, fall, no-path, unstuck\n");
        Con("  ai_debug_report: the worst places of this map; ai_debug_dump: every bot now\n");
        return;
    }
    int level = atoi(a);
    level = level < 0 ? 0 : level > 3 ? 3 : level;
    if (level && !g_aiDebug)
    {
        g_aiDebug = level;
        AiLog("==== ai_debug %d on %s ====", level, g_nav.map.c_str());
    }
    else if (!level && g_aiDebug)
    {
        AiReport(false);
        AiLog("==== ai_debug off ====");
        g_aiDebug = 0;
        if (g_aiFile)
            fclose(g_aiFile), g_aiFile = nullptr;
    }
    g_aiDebug = level;
    Con("ai_debug %d%s\n", level, level ? ": writing Bin\\botassist_ai.log" : "");
    Log("console: ai_debug %d", level);
}

static void CmdAiDebugReport()
{
    if (!g_aiDebug)
    {
        Con("ai_debug is off: turn it on first (ai_debug 1)\n");
        return;
    }
    AiReport(true);
}

static void CmdAiDebugDump()
{
    AiDump();
}

// ---------------------------------------------------------------- config files (cfg)
// Commands kept in files instead of typed at each start (the user, 2026-11-29). In the game's Bin folder:
// - autoexec.cfg: run once, when the game's menu is up (client things: binds, fps_max, ai_debug...);
// - mapstart.cfg: run each time a match's map starts (server things: sv_cheats, mp_*, bot settings...).
// One command per line, // comments; written with an explanation the first time if missing. Typed into the game's
// command buffer (Cbuf_AddText, like ApplyDisplay). "exec_cfg <file>" runs any file of Bin by hand.
static const DWORD HW_CBUF_ADDTEXT = 0x23D8710; // (hw.dll's own base 0x1D00000)

static void CfgTemplate(const char* path, const char* name)
{
    if (GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES)
        return;
    FILE* f = fopen(path, "w");
    if (!f)
        return;
    if (!strcmp(name, "autoexec.cfg"))
        fputs("// autoexec.cfg: console commands run once when Counter-Strike Nexon Revived starts (botassist).\n"
              "// One command per line; lines starting with // are comments. Examples (remove the // to use them):\n"
              "// fps_max 200\n"
              "// bind F3 \"ai_debug_report\"\n"
              "// ai_debug 1\n", f);
    else
        fputs("// mapstart.cfg: console commands run each time a match's map starts (botassist).\n"
              "// One command per line; lines starting with // are comments. Examples (remove the // to use them):\n"
              "// sv_cheats 1\n"
              "// ai_debug 1\n", f);
    fclose(f);
    Log("cfg: wrote an empty %s to fill in", name);
}

static bool CfgAddText(void* fn, const char* text)
{
    __try
    {
        ((void (*)(const char*))fn)(text);
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

// the file's commands into the game's command buffer; false when it can't
static bool CfgRun(const char* name, bool quiet = false)
{
    if (!name || !*name || strstr(name, "..") || strchr(name, '/') || strchr(name, '\\') || strchr(name, ':'))
        return false;
    char path[MAX_PATH];
    snprintf(path, sizeof(path), "%s%s", g_dir, name);
    if (!strcmp(name, "autoexec.cfg") || !strcmp(name, "mapstart.cfg"))
        CfgTemplate(path, name);
    FILE* f = fopen(path, "r");
    if (!f)
    {
        if (!quiet)
            Con("exec_cfg: no %s in Bin\n", name);
        return false;
    }
    HMODULE hw = GetModuleHandleA("hw.dll");
    if (!hw)
    {
        fclose(f);
        return false;
    }
    typedef void (*CbufAddTextFn)(const char* text);
    auto addText = (CbufAddTextFn)((DWORD)hw - 0x1D00000 + HW_CBUF_ADDTEXT);
    std::string text;
    char line[512];
    int n = 0;
    while (fgets(line, sizeof(line), f) && text.size() < 16000)
    {
        char* s = line;
        while (*s == ' ' || *s == '\t' || *s == '\xef' || *s == '\xbb' || *s == '\xbf') // (a UTF-8 mark at the start)
            s++;
        size_t l = strlen(s);
        while (l && (s[l - 1] == '\n' || s[l - 1] == '\r' || s[l - 1] == ' ' || s[l - 1] == '\t'))
            s[--l] = 0;
        if (!l || (s[0] == '/' && s[1] == '/'))
            continue;
        if (KbLine(s, false, !quiet)) // (key_binds.inl)
        {
            n++;
            continue;
        }
        text += s;
        text += "\n";
        n++;
    }
    fclose(f);
    if (text.empty())
        return true;
    if (!CfgAddText((void*)addText, text.c_str()))
        return false;
    Log("cfg: %s: %d commands", name, n);
    return true;
}

static void CmdExecCfg()
{
    const char* a = g_CmdArgv(1);
    if (!a || !*a)
    {
        Con("exec_cfg <file>: runs a .cfg of the game's Bin folder (autoexec.cfg runs at start, mapstart.cfg at each map)\n");
        return;
    }
    if (CfgRun(a))
        Con("exec_cfg: %s done\n", a);
}
