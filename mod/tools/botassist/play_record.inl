// play_record: how the player on this PC plays, to teach the bots (user, 2026-12-11: "the bots look for cover and
// good spots unnaturally; much of the map is never explored by the AI, its routes and hot spots are fixed. A new log
// that tracks the player's movement and actions: when he shoots, where he aims, how he takes cover, crouching, the map,
// where he goes, how he relates to the bots, whom he shoots; to train our AI. An option in the launcher, off by
// default, asking for consent once; after the session an option to upload it to a GitHub issue thread").
// On only with botassist.ini [PlayData] Enabled=1 (the launcher writes it before each Play, from its consented option).
// Only the local player (the listen server's host, edict 1) is recorded: online guests never agreed. Names stay out:
// the player is "me", other people "player<N>", bots keep their bot names. No chat, no account data, no IP.
// Bin/botassist_playdata/play_<date>_<time>_<map>.jsonl, a JSON object per line:
//   {"k":"start",...}  map, mode, version, the time the file started
//   {"k":"s",...}      ten times a second: t, pos, vel, yaw/pitch, hp, armor, team, weapon (model), buttons (bits:
//                      1 attack, 2 jump, 4 duck, 8 forward, 16 back, 32 use, 512 left, 1024 right, 2048 attack2,
//                      4096 run/walk, 8192 reload), duck/ground flags, aim (what the crosshair is on: who, team, bot,
//                      distance), walls (free distance front/right/back/left at chest height, up to 600), allies near
//                      (800), enemies (the 6 nearest live ones within 3000: who, pos, hp, whether the player sees
//                      them, whether they see the player, whether they look at him)
//   {"k":"e",...}      events: spawn, death (by whom), fire / cease (what the crosshair was on), hit (dealt: whom, how
//                      much), hurt (taken: by whom, how much), kill (whom), map end
// The file is closed on a map change, at 60 MB, and when the game ends. The launcher zips them after the session.
static FILE* g_prFile = nullptr;
static std::string g_prMap;
static long g_prBytes = 0;
static bool g_prEnabled = false;
static float g_prCheckAt = -100;

static const int PR_EV_BUTTON = 0x1a4, PR_EV_DMG_INFLICTOR = 0x1b0, PR_EV_OWNER = 0x1bc;

static void PrWrite(const char* fmt, ...)
{
    if (!g_prFile)
        return;
    va_list ap;
    va_start(ap, fmt);
    int n = vfprintf(g_prFile, fmt, ap);
    va_end(ap);
    if (n > 0)
        g_prBytes += n;
}

static void PrClose(const char* why)
{
    if (!g_prFile)
        return;
    PrWrite("{\"k\":\"e\",\"t\":%.2f,\"ev\":\"end\",\"why\":\"%s\"}\n", Now(), why);
    fclose(g_prFile);
    g_prFile = nullptr;
    Log("play record: closed (%s, %ld KB)", why, g_prBytes / 1024);
}

// the local player: a person (not a fake client) in edict slot 1 (the listen server's host)
static bool PrIsMe(void* e)
{
    return e && IsHuman(e) && g_IndexOfEdict && g_IndexOfEdict(e) == 1;
}

// a name safe for JSON, with people other than the player anonymous
static std::string PrWho(void* e)
{
    if (!e)
        return "";
    if (PrIsMe(e))
        return "me";
    int f = F<int>(Vars(e), EV_FLAGS);
    if ((f & FL_CLIENT) && !(f & FL_FAKECLIENT))
        return "player" + std::to_string(g_IndexOfEdict ? g_IndexOfEdict(e) : 0);
    const char* n = (f & FL_CLIENT) ? String(F<int>(Vars(e), EV_NETNAME)) : ClassName(e);
    std::string s;
    for (const char* p = n ? n : ""; *p && s.size() < 32; p++)
        if (isalnum((unsigned char)*p) || *p == '_' || *p == '-' || *p == ' ' || *p == '.')
            s += *p;
    return s;
}

// the model's short name: models/v_ak47.mdl -> ak47
static std::string PrWeapon(void* e)
{
    const char* m = String(F<int>(Vars(e), EV_WEAPONMODEL));
    if (!m || !*m)
        return "";
    const char* b = strrchr(m, '/');
    b = b ? b + 1 : m;
    if (!strncmp(b, "v_", 2))
        b += 2;
    std::string s;
    for (; *b && *b != '.' && s.size() < 40; b++)
        if (isalnum((unsigned char)*b) || *b == '_' || *b == '-')
            s += *b;
    return s;
}

static void PrOpen()
{
    char dir[MAX_PATH];
    snprintf(dir, sizeof(dir), "%sbotassist_playdata", g_dir);
    CreateDirectoryA(dir, nullptr);
    SYSTEMTIME t;
    GetLocalTime(&t);
    char path[MAX_PATH];
    snprintf(path, sizeof(path), "%s\\play_%04d%02d%02d_%02d%02d%02d_%s.jsonl", dir, t.wYear, t.wMonth, t.wDay, t.wHour,
             t.wMinute, t.wSecond, g_prMap.c_str());
    g_prFile = fopen(path, "w");
    g_prBytes = 0;
    if (!g_prFile)
    {
        Log("play record: can't write %s", path);
        return;
    }
    PrWrite("{\"k\":\"start\",\"v\":1,\"map\":\"%s\",\"mode\":%d,\"date\":\"%04d-%02d-%02d %02d:%02d:%02d\",\"t\":%.2f}\n",
            g_prMap.c_str(), GameMode(), t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, Now());
    Log("play record: recording the player's play to botassist_playdata (map %s)", g_prMap.c_str());
}

// who did the damage the entity last took: its dmg_inflictor, a player, or a thrown thing's owner
static void* PrInflictor(void* e, const std::vector<void*>& players)
{
    void* inf = nullptr;
    __try { inf = *(void**)(Vars(e) + PR_EV_DMG_INFLICTOR); }
    __except (EXCEPTION_EXECUTE_HANDLER) { return nullptr; }
    if (!inf)
        return nullptr;
    for (void* p : players)
        if (p == inf)
            return p;
    void* owner = nullptr;
    __try
    {
        if (!IsBadReadPtr(inf, 16) && Vars(inf))
            owner = *(void**)(Vars(inf) + PR_EV_OWNER);
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { return nullptr; }
    for (void* p : players)
        if (p == owner)
            return p;
    return nullptr;
}

static void PlayRecFrame()
{
    float now = Now();
    if (now < g_prCheckAt || now - g_prCheckAt > 5.0f)
    {
        g_prCheckAt = now;
        char ini[MAX_PATH];
        snprintf(ini, sizeof(ini), "%sbotassist.ini", g_dir);
        bool on = GetPrivateProfileIntA("PlayData", "Enabled", 0, ini) != 0;
        if (on != g_prEnabled)
            Log("play record: %s (botassist.ini [PlayData])", on ? "on" : "off");
        g_prEnabled = on;
        if (!on)
            PrClose("turned off");
    }
    if (!g_prEnabled || g_nav.map.empty())
        return;
    if (g_prFile && (g_nav.map != g_prMap || g_prBytes > 60 * 1024 * 1024))
        PrClose(g_nav.map != g_prMap ? "map change" : "60 MB");

    static float nextRow = 0, nextList = 0;
    static std::vector<void*> players;
    static std::unordered_map<void*, float> health;
    static std::unordered_map<void*, bool> alive;
    static bool firing = false;
    if (now < nextList || now - nextList > 2.0f)
    {
        nextList = now + 0.5f;
        players.clear();
        ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
            int f = F<int>(Vars(e), EV_FLAGS);
            if ((f & FL_CLIENT) && TeamOf(e) >= 1 && TeamOf(e) <= 2)
                players.push_back(e);
        });
    }
    void* me = nullptr;
    for (void* p : players)
        if (PrIsMe(p))
            me = p;
    if (!me)
        return;
    if (!g_prFile)
    {
        g_prMap = g_nav.map;
        PrOpen();
        health.clear();
        alive.clear();
        firing = false;
        if (!g_prFile)
        {
            g_prEnabled = false; // (tried again in 5 s)
            return;
        }
    }

    // events every frame: deaths, spawns, damage dealt and taken (health drops and dmg_inflictor)
    for (void* p : players)
    {
        bool a = Alive(p);
        float hp = F<float>(Vars(p), EV_HEALTH);
        auto wa = alive.find(p);
        if (wa != alive.end())
        {
            float before = health[p];
            void* by = (hp < before) ? PrInflictor(p, players) : nullptr;
            if (hp < before && before > 0)
            {
                float dmg = before - max(hp, 0.0f);
                if (p == me)
                    PrWrite("{\"k\":\"e\",\"t\":%.2f,\"ev\":\"hurt\",\"by\":\"%s\",\"dmg\":%.0f,\"hp\":%.0f}\n", now, PrWho(by).c_str(), dmg, hp);
                else if (by == me)
                    PrWrite("{\"k\":\"e\",\"t\":%.2f,\"ev\":\"hit\",\"who\":\"%s\",\"team\":%d,\"dmg\":%.0f,\"hp\":%.0f,\"dist\":%.0f}\n", now,
                            PrWho(p).c_str(), TeamOf(p), dmg, hp, Len(Origin(p) - Origin(me)));
            }
            if (wa->second && !a)
            {
                if (p == me)
                    PrWrite("{\"k\":\"e\",\"t\":%.2f,\"ev\":\"death\",\"by\":\"%s\"}\n", now, PrWho(by ? by : PrInflictor(p, players)).c_str());
                else if ((by ? by : PrInflictor(p, players)) == me)
                    PrWrite("{\"k\":\"e\",\"t\":%.2f,\"ev\":\"kill\",\"who\":\"%s\",\"team\":%d,\"weapon\":\"%s\",\"dist\":%.0f}\n", now,
                            PrWho(p).c_str(), TeamOf(p), PrWeapon(me).c_str(), Len(Origin(p) - Origin(me)));
            }
            else if (!wa->second && a && p == me)
                PrWrite("{\"k\":\"e\",\"t\":%.2f,\"ev\":\"spawn\",\"x\":%.0f,\"y\":%.0f,\"z\":%.0f,\"team\":%d}\n", now, Origin(me).x,
                        Origin(me).y, Origin(me).z, TeamOf(me));
        }
        alive[p] = a;
        health[p] = hp;
    }

    unsigned char* v = Vars(me);
    int buttons = F<int>(v, PR_EV_BUTTON);
    bool meAlive = Alive(me);
    V3 eye = Eye(me);
    float yaw = F<float>(v, EV_VANGLE + 4), pitch = F<float>(v, EV_VANGLE);
    V3 fwd = Forward(pitch, yaw);
    // what the crosshair is on
    void* aimed = nullptr;
    float aimDist = 0;
    if (meAlive)
    {
        TraceResult tr;
        Trace(eye, eye + fwd * 8192.0f, me, 0, tr);
        aimDist = tr.flFraction * 8192.0f;
        for (void* p : players)
            if (p == tr.pHit && Alive(p))
                aimed = p;
    }
    bool fire = meAlive && (buttons & (IN_ATTACK | IN_ATTACK2)) != 0;
    if (fire != firing)
    {
        firing = fire;
        PrWrite("{\"k\":\"e\",\"t\":%.2f,\"ev\":\"%s\",\"weapon\":\"%s\",\"aim\":\"%s\",\"aimteam\":%d,\"aimdist\":%.0f}\n", now,
                fire ? "fire" : "cease", PrWeapon(me).c_str(), PrWho(aimed).c_str(), aimed ? TeamOf(aimed) : 0, aimDist);
    }

    if (now < nextRow && now > nextRow - 1.0f)
        return;
    nextRow = now + 0.1f;
    if (!meAlive)
        return;
    V3 o = Origin(me), vel = Vec((float*)(v + EV_VELOCITY));
    int flags = F<int>(v, EV_FLAGS), team = TeamOf(me);
    // free space around him at chest height: front, right, back, left
    float walls[4];
    V3 chest = o + V3{ 0, 0, (flags & 0x4000) ? 4.0f : 16.0f };
    for (int i = 0; i < 4; i++)
    {
        V3 d = Forward(0, yaw - 90.0f * i);
        TraceResult tr;
        Trace(chest, chest + d * 600.0f, me, 1, tr);
        walls[i] = tr.flFraction * 600.0f;
    }
    // the nearest enemies, allies near
    struct Near { void* e; float d; };
    std::vector<Near> foes;
    int allies = 0;
    for (void* p : players)
    {
        if (p == me || !Alive(p))
            continue;
        float d = Len(Origin(p) - o);
        if (TeamOf(p) == team)
        {
            if (d < 800.0f)
                allies++;
        }
        else if (d < 3000.0f)
            foes.push_back({ p, d });
    }
    std::sort(foes.begin(), foes.end(), [](const Near& a, const Near& b) { return a.d < b.d; });
    if (foes.size() > 6)
        foes.resize(6);
    std::string en;
    for (auto& f : foes)
    {
        V3 fo = Origin(f.e), feye = Eye(f.e);
        bool iSee = CanSee(me, eye, f.e);
        bool seesMe = CanSee(f.e, feye, me);
        float fy = F<float>(Vars(f.e), EV_VANGLE + 4);
        bool looks = fabsf(AngleDiff(fy, YawOf(o - fo))) < 30.0f;
        char b[200];
        snprintf(b, sizeof(b), "%s{\"who\":\"%s\",\"bot\":%d,\"x\":%.0f,\"y\":%.0f,\"z\":%.0f,\"hp\":%.0f,\"d\":%.0f,\"isee\":%d,\"seesme\":%d,\"looks\":%d}",
                 en.empty() ? "" : ",", PrWho(f.e).c_str(), (F<int>(Vars(f.e), EV_FLAGS) & FL_FAKECLIENT) ? 1 : 0, fo.x, fo.y, fo.z,
                 F<float>(Vars(f.e), EV_HEALTH), f.d, iSee, seesMe, looks);
        en += b;
    }
    PrWrite("{\"k\":\"s\",\"t\":%.2f,\"x\":%.0f,\"y\":%.0f,\"z\":%.0f,\"vx\":%.0f,\"vy\":%.0f,\"vz\":%.0f,\"yaw\":%.1f,\"pitch\":%.1f,"
            "\"hp\":%.0f,\"ar\":%.0f,\"team\":%d,\"wpn\":\"%s\",\"btn\":%d,\"duck\":%d,\"ground\":%d,\"aim\":\"%s\",\"aimteam\":%d,"
            "\"aimdist\":%.0f,\"walls\":[%.0f,%.0f,%.0f,%.0f],\"allies\":%d,\"enemies\":[%s]}\n",
            now, o.x, o.y, o.z, vel.x, vel.y, vel.z, yaw, pitch, F<float>(v, EV_HEALTH), F<float>(v, EV_ARMORVALUE), team,
            PrWeapon(me).c_str(), buttons & 0xffff, (flags & 0x4000) ? 1 : 0, (flags & 0x200) ? 1 : 0, PrWho(aimed).c_str(),
            aimed ? TeamOf(aimed) : 0, aimDist, walls[0], walls[1], walls[2], walls[3], allies, en.c_str());
    static float flushAt = 0;
    if (now >= flushAt || now < flushAt - 10.0f)
    {
        fflush(g_prFile);
        flushAt = now + 2.0f;
    }
}
