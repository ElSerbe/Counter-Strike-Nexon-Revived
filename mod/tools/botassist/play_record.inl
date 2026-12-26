// play_record: how the player on this PC plays, to teach the bots (user, 2026-12-11: "the bots look for cover and
// good spots unnaturally; much of the map is never explored by the AI, its routes and hot spots are fixed. A new log
// that tracks the player's movement and actions: when he shoots, where he aims, how he takes cover, crouching, the map,
// where he goes, how he relates to the bots, whom he shoots; to train our AI. An option in the launcher, off by
// default, asking for consent once; after the session an option to upload it to a GitHub issue thread").
// On only with botassist.ini [PlayData] Enabled=1 (the launcher writes it before each Play, from its consented option).
// Only the local player (the listen server's host, edict 1) is recorded: online guests never agreed. Names stay out:
// the player is "me", other people "player<N>", bots keep their bot names. No chat, no account data, no IP.
// Bin/botassist_playdata/play_<date>_<time>_<map>.jsonl, a JSON object per line. Version 2 (2026-12-14; the user: "it must
// get all that's needed to improve how the bots take cover, how they pick and aim at enemies and how they shoot; my main
// goal is that they learn to move over ground people cross far better than they do, and to show them the maps' vantage
// and cover points, for more variety in where they go and how they fight"):
//   {"k":"l"/"w"/"d",...}  version 3 (2026-12-18): the weapons carried, their use and the damage they do: play_weapons.inl
//   {"k":"start",...}  v 3, map, mode, date, the players and bots in the room, build: the day this program was made
//   {"k":"s",...}      ten times a second, the player: t, pos, vel, yaw/pitch, hp, armor, team, weapon (model), buttons
//                      (bits: 1 attack, 2 jump, 4 duck, 8 forward, 16 back, 32 use, 512 left, 1024 right, 2048 attack2,
//                      4096 run/walk, 8192 reload), duck/ground flags, aim (what the crosshair is on, distance)
//        movement:     mt (move type: 5 on a ladder), wl (water level 0-3), on (what he stands on when it isn't the
//                      world: a train, a lift, a door, a box), bv (the speed that thing gives him), max (his top speed)
//        shooting:     clip (rounds in the weapon), punch (recoil: pitch, yaw), fov (under 90: scoped)
//        cover:        walls (free distance front/right/back/left at chest height, up to 600), eyew (8 ways at the
//                      height of standing eyes, from the front clockwise) and loww (8 ways at knee height): low blocked
//                      and eyes free is cover to shoot over; both blocked a wall; a side blocked and the front free a corner
//        allies:       how many within 800, and al: the 4 nearest bots of his team (who, pos, distance)
//        enemies:      the 8 nearest live ones within 3000, players' bots and (scenario modes) monsters: who, bot or
//                      mon, pos, speed, yaw, duck, hp, weapon, distance, isee / seesme / looks, exp (how much of the
//                      player that enemy's eyes reach: 1 head, 2 chest, 4 feet: 1 alone is a head over cover), ae (how
//                      far off it the crosshair is, degrees)
//   {"k":"m",...}      movement tech (the user: "teach the bots the movement tech people do: ladders climbed twice as
//                      fast, jumping on the way up, strafing with the inertia"): in the air, on a ladder and for 0.3 s
//                      after landing, up to 30 times a second: t, p (pos), v (speed), a (yaw, pitch), btn (the keys),
//                      f (1 on the ground, 2 ducking, 4 on a ladder)
//   {"k":"b",...}      once a second, every bot of the room (name, team, pos, yaw, hp, weapon, buttons, duck, ground):
//                      where bots go and stand beside where the person does, on the same map and round
//   {"k":"e",...}      events: spawn, death (by whom, from where, with what, whether the player saw him), fire / cease,
//                      shot (each round fired: the recoil then, the crosshair's target and error, speed, duck, ground),
//                      hit (dealt: whom, where both stood, whether it saw the player), hurt (taken: the same), kill,
//                      jump (where he left the ground, speed, yaw), land (where, how fast he fell), ladder on / off,
//                      weapon (changed to), map end
// Other people in the room stay out of the lists (they never agreed): only "playerN" as the name in an event.
// The file is closed on a map change, at 60 MB, and when the game ends. The launcher zips them after the session.
//
// A thread of its own writes it, and reads the option. The disk can take a second to answer (an external one waking up, an
// antivirus looking on) and the game stood still meanwhile: 7 of the 8 hitches of ours in the log were this (240-1140 ms).
struct PrPiece
{
    std::string path, text;
    bool last;
};
static SRWLOCK g_prLock = SRWLOCK_INIT;
static std::vector<PrPiece> g_prQueue; // what the thread has to write (g_prLock)
static size_t g_prWaiting = 0;         // its size (g_prLock)
static HANDLE g_prWake = nullptr;
static volatile LONG g_prWanted = 0, g_prFailed = 0; // the option; the file couldn't be written
static bool g_prOpen = false;                        // recording now
static std::string g_prPath, g_prText;               // its file, and what hasn't been handed over yet (whole lines)
static std::string g_prMap;
static long g_prBytes = 0;
static bool g_prEnabled = false;
static float g_prCheckAt = -100;

static const int PR_EV_BUTTON = 0x1a4, PR_EV_DMG_INFLICTOR = 0x1b0, PR_EV_OWNER = 0x1bc;

static void PrWrite(const char* fmt, ...)
{
    if (!g_prOpen)
        return;
    va_list ap, again;
    va_start(ap, fmt);
    va_copy(again, ap);
    int n = _vscprintf(fmt, ap);
    va_end(ap);
    if (n > 0)
    {
        size_t at = g_prText.size();
        g_prText.resize(at + n + 1); // (and the 0 vsnprintf ends with)
        vsnprintf(&g_prText[at], n + 1, fmt, again);
        g_prText.resize(at + n);
        g_prBytes += n;
    }
    va_end(again);
}

static DWORD WINAPI PrThread(void*)
{
    std::string ini = std::string(g_dir) + "botassist.ini", path;
    FILE* f = nullptr;
    for (;;)
    {
        g_prWanted = GetPrivateProfileIntA("PlayData", "Enabled", 0, ini.c_str()) != 0;
        WaitForSingleObject(g_prWake, 5000);
        std::vector<PrPiece> todo;
        AcquireSRWLockExclusive(&g_prLock);
        todo.swap(g_prQueue);
        g_prWaiting = 0;
        ReleaseSRWLockExclusive(&g_prLock);
        for (auto& p : todo)
        {
            if (p.path != path)
            {
                if (f)
                    fclose(f);
                path = p.path;
                CreateDirectoryA((std::string(g_dir) + "botassist_playdata").c_str(), nullptr);
                f = fopen(path.c_str(), "a");
                if (!f)
                {
                    Log("play record: can't write %s", path.c_str());
                    g_prFailed = 1;
                }
            }
            if (f)
                fwrite(p.text.data(), 1, p.text.size(), f);
            if (f && p.last)
            {
                fclose(f);
                f = nullptr;
            }
        }
        if (f)
            fflush(f);
    }
}

// what has been noted goes to the thread
static void PrHandOver(bool last)
{
    AcquireSRWLockExclusive(&g_prLock);
    if (g_prWaiting < 4 * 1024 * 1024 || last) // (a disk that doesn't answer at all: the game's memory comes first)
    {
        g_prWaiting += g_prText.size();
        g_prQueue.push_back({ g_prPath, std::string(), last });
        g_prQueue.back().text.swap(g_prText);
    }
    ReleaseSRWLockExclusive(&g_prLock);
    g_prText.clear();
    SetEvent(g_prWake);
}

static void PwFlush(); // play_weapons.inl: the weapons' use and damage
static void PwReset();
static void PwFrame(float now, const std::vector<void*>& players);

static void PrClose(const char* why)
{
    if (!g_prOpen)
        return;
    PwFlush();
    PrWrite("{\"k\":\"e\",\"t\":%.2f,\"ev\":\"end\",\"why\":\"%s\"}\n", Now(), why);
    PrHandOver(true);
    g_prOpen = false;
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
    SYSTEMTIME t;
    GetLocalTime(&t);
    char path[MAX_PATH];
    snprintf(path, sizeof(path), "%s\\play_%04d%02d%02d_%02d%02d%02d_%s.jsonl", dir, t.wYear, t.wMonth, t.wDay, t.wHour,
             t.wMinute, t.wSecond, g_prMap.c_str());
    g_prPath = path;
    g_prText.clear();
    g_prOpen = true;
    g_prBytes = 0;
    PrWrite("{\"k\":\"start\",\"v\":3,\"map\":\"%s\",\"mode\":%d,\"date\":\"%04d-%02d-%02d %02d:%02d:%02d\",\"t\":%.2f,\"build\":\"" __DATE__ "\"}\n",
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

// entvars the recorder reads that nothing else does (GoldSrc's order, with this build's shifts: beside owner 0x1bc,
// armorvalue 0x1e8, maxspeed 0x240, velocity 0x20)
static const int PR_EV_BASEVELOCITY = 0x2c, PR_EV_GROUNDENTITY = 0x1c0, PR_EV_WATERLEVEL = 0x1ec, PR_EV_FOV = 0x244;
static const int PR_EV_MOVETYPE = 0x118, PR_WEAPON_CLIP = 0x160;

static bool PrPerson(void* e)
{
    int f = F<int>(Vars(e), EV_FLAGS);
    return (f & FL_CLIENT) && !(f & FL_FAKECLIENT);
}

// what the player stands on, when it isn't the world: its class ("" on the world or in the air)
static void PrGroundName(void* me, char* out, int size)
{
    out[0] = 0;
    __try
    {
        void* g = *(void**)(Vars(me) + PR_EV_GROUNDENTITY);
        if (g && !IsBadReadPtr(g, 16) && Vars(g) && !IsBadReadPtr(Vars(g), 0x200))
        {
            const char* c = ClassName(g);
            int n = 0;
            if (c && !IsBadReadPtr(c, 1) && strcmp(c, "worldspawn"))
                for (; *c && n < size - 1; c++)
                    if (isalnum((unsigned char)*c) || *c == '_')
                        out[n++] = *c;
            out[n] = 0;
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { out[0] = 0; }
}
static std::string PrGround(void* me)
{
    char b[33];
    PrGroundName(me, b, sizeof(b));
    return b;
}

static int PrClip(void* e)
{
    unsigned char* p = (unsigned char*)PrivateOf(e);
    unsigned char* w = p ? ItemHandle(p + PLAYER_ACTIVE_ITEM) : nullptr;
    return w && Readable(w + PR_WEAPON_CLIP, 4) ? *(int*)(w + PR_WEAPON_CLIP) : -1;
}

// ",x,y,z" of a place for an event, nothing for a person other than the player
static std::string PrAt(void* e, const char* x, const char* y, const char* z)
{
    if (!e || PrPerson(e) && !PrIsMe(e))
        return "";
    V3 o = Origin(e);
    char b[96];
    snprintf(b, sizeof(b), ",\"%s\":%.0f,\"%s\":%.0f,\"%s\":%.0f", x, o.x, y, o.y, z, o.z);
    return b;
}

static void PlayRecFrame()
{
    float now = Now();
    if (now < g_prCheckAt || now - g_prCheckAt > 5.0f)
    {
        g_prCheckAt = now;
        if (!g_prWake)
        {
            g_prWake = CreateEventA(nullptr, FALSE, FALSE, nullptr);
            if (HANDLE t = g_prWake ? CreateThread(nullptr, 0, PrThread, nullptr, 0, nullptr) : nullptr)
                CloseHandle(t);
        }
        bool on = g_prWanted != 0;
        if (on != g_prEnabled)
            Log("play record: %s (botassist.ini [PlayData])", on ? "on" : "off");
        g_prEnabled = on;
        if (!on)
            PrClose("turned off");
    }
    if (InterlockedExchange(&g_prFailed, 0))
    {
        g_prOpen = g_prEnabled = false; // (tried again in 5 s)
        g_prText.clear();
    }
    if (!g_prEnabled || g_nav.map.empty())
        return;
    if (g_prOpen && (g_nav.map != g_prMap || g_prBytes > 60 * 1024 * 1024))
        PrClose(g_nav.map != g_prMap ? "map change" : "60 MB");

    static float nextRow = 0, nextList = 0, nextBots = 0;
    static std::vector<void*> players, monsters, watched;
    static std::unordered_map<void*, float> health;
    static std::unordered_map<void*, bool> alive;
    static bool firing = false, wasGround = true, wasLadder = false, wasAlive = false;
    static int lastClip = -1;
    static std::string lastWeapon;
    static float airMinVz = 0;
    if (now < nextList || now - nextList > 2.0f)
    {
        nextList = now + 0.5f;
        players.clear();
        monsters.clear();
        ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
            int f = F<int>(Vars(e), EV_FLAGS);
            if ((f & FL_CLIENT) && TeamOf(e) >= 1 && TeamOf(e) <= 2)
                players.push_back(e);
            else if (monsters.size() < 400 && IsLivingMonster(e) && !IsIgnored(ClassName(e)))
                monsters.push_back(e);
        });
        // whose health is watched for hits: every player, and the monsters (the scenario modes' enemies)
        watched = players;
        watched.insert(watched.end(), monsters.begin(), monsters.end());
        for (auto it = health.begin(); it != health.end();)
            if (std::find(watched.begin(), watched.end(), it->first) == watched.end())
            {
                alive.erase(it->first);
                it = health.erase(it);
            }
            else
                ++it;
    }
    void* me = nullptr;
    for (void* p : players)
        if (PrIsMe(p))
            me = p;
    if (!me)
        return;
    if (!g_prOpen)
    {
        g_prMap = g_nav.map;
        PrOpen();
        PwReset();
        health.clear();
        alive.clear();
        firing = false;
        wasAlive = false;
        lastClip = -1;
        lastWeapon.clear();
        int people = 0, bots = 0;
        for (void* p : players)
            (PrPerson(p) ? people : bots)++;
        PrWrite("{\"k\":\"e\",\"t\":%.2f,\"ev\":\"room\",\"people\":%d,\"bots\":%d,\"monsters\":%d,\"navareas\":%d,\"mesh\":\"%s\"}\n", now, people, bots,
                (int)monsters.size(), (int)g_nav.areas.size(), FileThere(NavFileOf(CurrentMap())) ? "own" : "shipped");
    }

    PwFrame(now, players);

    unsigned char* v = Vars(me);
    bool meAlive = Alive(me);
    V3 o = Origin(me), eye = Eye(me), vel = Vec((float*)(v + EV_VELOCITY));
    int myTeam = TeamOf(me);
    // an enemy of the player: the other team's players, and monsters that aren't of his team
    auto monsterFoe = [&](void* e) { return !(myTeam && F<int>(Vars(e), EV_TEAM) == myTeam); };

    // events every frame: deaths, spawns, damage dealt and taken (health drops and dmg_inflictor)
    for (void* p : watched)
    {
        bool isPlayer = (F<int>(Vars(p), EV_FLAGS) & FL_CLIENT) != 0;
        bool a = isPlayer ? Alive(p) : IsLivingMonster(p);
        float hp = F<float>(Vars(p), EV_HEALTH);
        auto wa = alive.find(p);
        if (wa != alive.end())
        {
            float before = health[p];
            void* by = (hp < before || (wa->second && !a)) ? PrInflictor(p, watched) : nullptr; // (a player or a monster)
            if (hp < before && before > 0)
            {
                float dmg = before - max(hp, 0.0f);
                if (p == me)
                    PrWrite("{\"k\":\"e\",\"t\":%.2f,\"ev\":\"hurt\",\"by\":\"%s\",\"dmg\":%.0f,\"hp\":%.0f,\"wpn\":\"%s\",\"dist\":%.0f,\"isee\":%d"
                            "%s%s}\n", now, PrWho(by).c_str(), dmg, hp, by ? PrWeapon(by).c_str() : "", by ? Len(Origin(by) - o) : 0.0f,
                            by && CanSee(me, eye, by) ? 1 : 0, PrAt(by, "x", "y", "z").c_str(), PrAt(me, "mx", "my", "mz").c_str());
                else if (by == me)
                    PrWrite("{\"k\":\"e\",\"t\":%.2f,\"ev\":\"hit\",\"who\":\"%s\",\"mon\":%d,\"team\":%d,\"dmg\":%.0f,\"hp\":%.0f,\"dist\":%.0f,"
                            "\"wpn\":\"%s\",\"seesme\":%d%s%s}\n", now, PrWho(p).c_str(), isPlayer ? 0 : 1, isPlayer ? TeamOf(p) : 0, dmg, hp,
                            Len(Origin(p) - o), PrWeapon(me).c_str(), isPlayer && CanSee(p, Eye(p), me) ? 1 : 0,
                            PrAt(p, "x", "y", "z").c_str(), PrAt(me, "mx", "my", "mz").c_str());
            }
            if (wa->second && !a)
            {
                if (p == me)
                    PrWrite("{\"k\":\"e\",\"t\":%.2f,\"ev\":\"death\",\"by\":\"%s\",\"wpn\":\"%s\",\"dist\":%.0f,\"isee\":%d%s%s}\n", now,
                            PrWho(by).c_str(), by ? PrWeapon(by).c_str() : "", by ? Len(Origin(by) - o) : 0.0f,
                            by && by != me && CanSee(me, eye, by) ? 1 : 0, PrAt(by, "x", "y", "z").c_str(), PrAt(me, "mx", "my", "mz").c_str());
                else if (by == me)
                    PrWrite("{\"k\":\"e\",\"t\":%.2f,\"ev\":\"kill\",\"who\":\"%s\",\"mon\":%d,\"team\":%d,\"weapon\":\"%s\",\"dist\":%.0f%s%s}\n",
                            now, PrWho(p).c_str(), isPlayer ? 0 : 1, isPlayer ? TeamOf(p) : 0, PrWeapon(me).c_str(), Len(Origin(p) - o),
                            PrAt(p, "x", "y", "z").c_str(), PrAt(me, "mx", "my", "mz").c_str());
            }
            else if (!wa->second && a && p == me)
                PrWrite("{\"k\":\"e\",\"t\":%.2f,\"ev\":\"spawn\",\"x\":%.0f,\"y\":%.0f,\"z\":%.0f,\"team\":%d}\n", now, o.x, o.y, o.z, myTeam);
        }
        alive[p] = a;
        health[p] = hp;
    }

    int buttons = F<int>(v, PR_EV_BUTTON), flags = F<int>(v, EV_FLAGS);
    float yaw = F<float>(v, EV_VANGLE + 4), pitch = F<float>(v, EV_VANGLE);
    V3 fwd = Forward(pitch, yaw);
    V3 punch = Vec((float*)(v + EV_PUNCHANGLE));
    bool ground = (flags & 0x200) != 0, duck = (flags & 0x4000) != 0;
    bool ladder = F<int>(v, PR_EV_MOVETYPE) == 5;
    // what the crosshair is on
    // (only looked at when a line needs it: a ray across the map in every frame cost more the higher the frame rate)
    void* aimed = nullptr;
    float aimDist = 0;
    bool aimLooked = false;
    auto lookAim = [&]() {
        if (aimLooked || !meAlive)
            return;
        aimLooked = true;
        TraceResult tr;
        Trace(eye, eye + fwd * 8192.0f, me, 0, tr);
        aimDist = tr.flFraction * 8192.0f;
        for (void* p : watched)
            if (p == tr.pHit && p != me)
                aimed = p;
    };
    // the live enemy nearest the crosshair (within 3000, in sight), and how far off it is
    auto aimError = [&](void*& best) {
        float bestErr = 999.0f;
        best = nullptr;
        for (void* p : watched)
        {
            bool isPlayer = (F<int>(Vars(p), EV_FLAGS) & FL_CLIENT) != 0;
            if (p == me || (isPlayer ? (!Alive(p) || TeamOf(p) == myTeam) : (!IsLivingMonster(p) || !monsterFoe(p))))
                continue;
            V3 to = Center(p) - eye;
            if (Len(to) > 3000.0f)
                continue;
            float err = sqrtf(powf(AngleDiff(YawOf(to), yaw), 2) + powf(PitchOf(to) - pitch, 2));
            if (err < bestErr && CanSee(me, eye, p))
            {
                bestErr = err;
                best = p;
            }
        }
        return bestErr;
    };
    if (meAlive)
    {
        // the weapon in hand, each round fired
        std::string wpn = PrWeapon(me);
        int clip = PrClip(me);
        if (wpn != lastWeapon)
        {
            if (wasAlive)
                PrWrite("{\"k\":\"e\",\"t\":%.2f,\"ev\":\"weapon\",\"wpn\":\"%s\",\"clip\":%d}\n", now, wpn.c_str(), clip);
            lastWeapon = wpn;
        }
        else if (clip >= 0 && lastClip > clip && lastClip - clip <= 8)
        {
            void* target = nullptr;
            float err = aimError(target);
            lookAim();
            PrWrite("{\"k\":\"e\",\"t\":%.2f,\"ev\":\"shot\",\"wpn\":\"%s\",\"n\":%d,\"clip\":%d,\"yaw\":%.1f,\"pitch\":%.1f,\"punch\":[%.1f,%.1f],"
                    "\"speed\":%.0f,\"duck\":%d,\"ground\":%d,\"aim\":\"%s\",\"aimdist\":%.0f,\"near\":\"%s\",\"err\":%.1f,\"neard\":%.0f}\n",
                    now, wpn.c_str(), lastClip - clip, clip, yaw, pitch, punch.x, punch.y, Len2D(vel), duck, ground,
                    PrWho(aimed).c_str(), aimDist, PrWho(target).c_str(), target ? err : -1.0f, target ? Len(Center(target) - eye) : 0.0f);
        }
        lastClip = clip;
        // leaving the ground and coming back to it, ladders: the exact places, between two rows
        if (wasAlive && wasGround && !ground && !ladder)
        {
            PrWrite("{\"k\":\"e\",\"t\":%.2f,\"ev\":\"jump\",\"x\":%.0f,\"y\":%.0f,\"z\":%.0f,\"vx\":%.0f,\"vy\":%.0f,\"vz\":%.0f,\"yaw\":%.1f,"
                    "\"btn\":%d,\"duck\":%d}\n", now, o.x, o.y, o.z, vel.x, vel.y, vel.z, yaw, buttons & 0xffff, duck);
            airMinVz = vel.z;
        }
        if (!ground)
            airMinVz = (std::min)(airMinVz, vel.z);
        if (wasAlive && !wasGround && ground)
            PrWrite("{\"k\":\"e\",\"t\":%.2f,\"ev\":\"land\",\"x\":%.0f,\"y\":%.0f,\"z\":%.0f,\"fall\":%.0f,\"on\":\"%s\"}\n", now, o.x, o.y, o.z,
                    -airMinVz, PrGround(me).c_str());
        if (wasAlive && ladder != wasLadder)
            PrWrite("{\"k\":\"e\",\"t\":%.2f,\"ev\":\"ladder\",\"on\":%d,\"x\":%.0f,\"y\":%.0f,\"z\":%.0f}\n", now, ladder, o.x, o.y, o.z);
    }
    // movement tech: in the air, on a ladder and just after landing, a short row up to 30 times a second (the keys and
    // the turns of a strafe jump, a bunny hop or a fast climb fit between two state rows)
    static float nextTech = 0, landedAt = -100;
    if (meAlive && wasAlive && !wasGround && ground)
        landedAt = now;
    if (meAlive && (!ground || ladder || now - landedAt < 0.3f) && (now >= nextTech || now < nextTech - 1.0f))
    {
        nextTech = now + 0.033f;
        PrWrite("{\"k\":\"m\",\"t\":%.3f,\"p\":[%.1f,%.1f,%.1f],\"v\":[%.0f,%.0f,%.0f],\"a\":[%.1f,%.1f],\"btn\":%d,\"f\":%d}\n", now, o.x,
                o.y, o.z, vel.x, vel.y, vel.z, yaw, pitch, buttons & 0xffff, (ground ? 1 : 0) | (duck ? 2 : 0) | (ladder ? 4 : 0));
    }
    wasGround = ground;
    wasLadder = ladder;
    wasAlive = meAlive;
    bool fire = meAlive && (buttons & (IN_ATTACK | IN_ATTACK2)) != 0;
    if (fire != firing)
    {
        firing = fire;
        lookAim();
        PrWrite("{\"k\":\"e\",\"t\":%.2f,\"ev\":\"%s\",\"weapon\":\"%s\",\"aim\":\"%s\",\"aimteam\":%d,\"aimdist\":%.0f}\n", now,
                fire ? "fire" : "cease", PrWeapon(me).c_str(), PrWho(aimed).c_str(),
                aimed && (F<int>(Vars(aimed), EV_FLAGS) & FL_CLIENT) ? TeamOf(aimed) : 0, aimDist);
    }

    // every bot of the room, once a second
    if (now >= nextBots || now < nextBots - 5.0f)
    {
        nextBots = now + 1.0f;
        std::string list;
        for (void* p : players)
        {
            if (PrPerson(p) || !Alive(p))
                continue;
            unsigned char* pv = Vars(p);
            V3 po = Origin(p);
            int pf = F<int>(pv, EV_FLAGS);
            // last: the order it follows (-1 none) and, while botassist walks it, the point it goes to and where its path ends.
            // Without them nobody could tell who moved the bots piled up on cs_assault (#200), nor where to
            BotState* bs = FindBotState(p);
            char go[96] = "";
            if (bs && !bs->path.empty() && bs->pathIndex < bs->path.size() && now >= bs->navLastCall && now - bs->navLastCall < 0.5f)
            {
                V3 wp = bs->path[bs->pathIndex], end = bs->path.back();
                snprintf(go, sizeof(go), ",%.0f,%.0f,%.0f,%.0f,%.0f,%.0f", wp.x, wp.y, wp.z, end.x, end.y, end.z);
            }
            char b[320];
            snprintf(b, sizeof(b), "%s[\"%s\",%d,%.0f,%.0f,%.0f,%.0f,%.0f,\"%s\",%d,%d,%d,%d%s]", list.empty() ? "" : ",", PrWho(p).c_str(),
                     TeamOf(p), po.x, po.y, po.z, F<float>(pv, EV_VANGLE + 4), F<float>(pv, EV_HEALTH), PrWeapon(p).c_str(),
                     F<int>(pv, PR_EV_BUTTON) & 0xffff, (pf & 0x4000) ? 1 : 0, (pf & 0x200) ? 1 : 0,
                     bs && bs->ordered ? (int)bs->order : -1, go);
            list += b;
        }
        if (!list.empty())
            PrWrite("{\"k\":\"b\",\"t\":%.2f,\"bots\":[%s]}\n", now, list.c_str());
    }

    if (now < nextRow && now > nextRow - 1.0f)
        return;
    nextRow = now + 0.1f;
    if (!meAlive)
        return;
    lookAim();
    // free space around him: at chest height front, right, back, left (as before), then 8 ways (from the front, clockwise)
    // at the height of standing eyes and at knee height
    float walls[4], eyeW[8], lowW[8];
    float feet = o.z - (duck ? 18.0f : 36.0f);
    V3 chest = o + V3{ 0, 0, duck ? 4.0f : 16.0f };
    for (int i = 0; i < 4; i++)
    {
        TraceResult tr;
        Trace(chest, chest + Forward(0, yaw - 90.0f * i) * 600.0f, me, 1, tr);
        walls[i] = tr.flFraction * 600.0f;
    }
    for (int i = 0; i < 8; i++)
    {
        V3 d = Forward(0, yaw - 45.0f * i);
        V3 a{ o.x, o.y, feet + 64.0f }, b{ o.x, o.y, feet + 20.0f };
        TraceResult tr;
        Trace(a, a + d * 400.0f, me, 1, tr);
        eyeW[i] = tr.flFraction * 400.0f;
        Trace(b, b + d * 400.0f, me, 1, tr);
        lowW[i] = tr.flFraction * 400.0f;
    }
    // the nearest enemies, allies near
    struct Near { void* e; float d; };
    std::vector<Near> foes, friends;
    int allies = 0;
    for (void* p : players)
    {
        if (p == me || !Alive(p))
            continue;
        float d = Len(Origin(p) - o);
        if (TeamOf(p) == myTeam)
        {
            if (d < 800.0f)
                allies++;
            if (!PrPerson(p) && d < 1500.0f)
                friends.push_back({ p, d });
        }
        else if (d < 3000.0f && !PrPerson(p))
            foes.push_back({ p, d });
    }
    for (void* m : monsters)
    {
        if (!IsLivingMonster(m) || !monsterFoe(m))
            continue;
        float d = Len(Origin(m) - o);
        if (d < 3000.0f)
            foes.push_back({ m, d });
    }
    auto nearer = [](const Near& a, const Near& b) { return a.d < b.d; };
    std::sort(foes.begin(), foes.end(), nearer);
    std::sort(friends.begin(), friends.end(), nearer);
    if (foes.size() > 8)
        foes.resize(8);
    if (friends.size() > 4)
        friends.resize(4);
    std::string en, al;
    for (auto& f : foes)
    {
        unsigned char* fv = Vars(f.e);
        bool isPlayer = (F<int>(fv, EV_FLAGS) & FL_CLIENT) != 0;
        V3 fo = Origin(f.e), feye = isPlayer ? Eye(f.e) : Center(f.e), fvel = Vec((float*)(fv + EV_VELOCITY));
        bool iSee = CanSee(me, eye, f.e);
        float fy = F<float>(fv, isPlayer ? EV_VANGLE + 4 : EV_ANGLES + 4);
        bool looks = fabsf(AngleDiff(fy, YawOf(o - fo))) < 30.0f;
        // how much of the player its eyes reach: head, chest, feet
        TraceResult tr;
        int exp = 0;
        V3 parts[3] = { eye, V3{ o.x, o.y, feet + (duck ? 24.0f : 40.0f) }, V3{ o.x, o.y, feet + 6.0f } };
        for (int i = 0; i < 3; i++)
            if (Trace(feye, parts[i], f.e, 1, tr))
                exp |= 1 << i;
        V3 to = Center(f.e) - eye;
        float err = sqrtf(powf(AngleDiff(YawOf(to), yaw), 2) + powf(PitchOf(to) - pitch, 2));
        char b[320];
        snprintf(b, sizeof(b), "%s{\"who\":\"%s\",\"bot\":%d,\"mon\":%d,\"x\":%.0f,\"y\":%.0f,\"z\":%.0f,\"vx\":%.0f,\"vy\":%.0f,\"yaw\":%.0f,"
                 "\"duck\":%d,\"hp\":%.0f,\"wpn\":\"%s\",\"d\":%.0f,\"isee\":%d,\"seesme\":%d,\"looks\":%d,\"exp\":%d,\"ae\":%.1f}",
                 en.empty() ? "" : ",", PrWho(f.e).c_str(), isPlayer ? 1 : 0, isPlayer ? 0 : 1, fo.x, fo.y, fo.z, fvel.x, fvel.y, fy,
                 (F<int>(fv, EV_FLAGS) & 0x4000) ? 1 : 0, F<float>(fv, EV_HEALTH), isPlayer ? PrWeapon(f.e).c_str() : "", f.d, iSee,
                 exp ? 1 : 0, looks, exp, err);
        en += b;
    }
    for (auto& f : friends)
    {
        V3 fo = Origin(f.e);
        char b[120];
        snprintf(b, sizeof(b), "%s{\"who\":\"%s\",\"x\":%.0f,\"y\":%.0f,\"z\":%.0f,\"d\":%.0f}", al.empty() ? "" : ",", PrWho(f.e).c_str(),
                 fo.x, fo.y, fo.z, f.d);
        al += b;
    }
    V3 base = Vec((float*)(v + PR_EV_BASEVELOCITY));
    PrWrite("{\"k\":\"s\",\"t\":%.2f,\"x\":%.0f,\"y\":%.0f,\"z\":%.0f,\"vx\":%.0f,\"vy\":%.0f,\"vz\":%.0f,\"yaw\":%.1f,\"pitch\":%.1f,"
            "\"hp\":%.0f,\"ar\":%.0f,\"team\":%d,\"wpn\":\"%s\",\"btn\":%d,\"duck\":%d,\"ground\":%d,\"aim\":\"%s\",\"aimteam\":%d,"
            "\"aimdist\":%.0f,\"mt\":%d,\"wl\":%d,\"on\":\"%s\",\"bv\":[%.0f,%.0f,%.0f],\"max\":%.0f,\"clip\":%d,\"punch\":[%.1f,%.1f],"
            "\"fov\":%.0f,\"walls\":[%.0f,%.0f,%.0f,%.0f],\"eyew\":[%.0f,%.0f,%.0f,%.0f,%.0f,%.0f,%.0f,%.0f],"
            "\"loww\":[%.0f,%.0f,%.0f,%.0f,%.0f,%.0f,%.0f,%.0f],\"allies\":%d,\"al\":[%s],\"enemies\":[%s]}\n",
            now, o.x, o.y, o.z, vel.x, vel.y, vel.z, yaw, pitch, F<float>(v, EV_HEALTH), F<float>(v, EV_ARMORVALUE), myTeam,
            PrWeapon(me).c_str(), buttons & 0xffff, duck ? 1 : 0, ground ? 1 : 0, PrWho(aimed).c_str(),
            aimed && (F<int>(Vars(aimed), EV_FLAGS) & FL_CLIENT) ? TeamOf(aimed) : 0, aimDist, F<int>(v, PR_EV_MOVETYPE),
            F<int>(v, PR_EV_WATERLEVEL), ground ? PrGround(me).c_str() : "", base.x, base.y, base.z, F<float>(v, EV_MAXSPEED),
            PrClip(me), punch.x, punch.y, F<float>(v, PR_EV_FOV), walls[0], walls[1], walls[2], walls[3], eyeW[0], eyeW[1],
            eyeW[2], eyeW[3], eyeW[4], eyeW[5], eyeW[6], eyeW[7], lowW[0], lowW[1], lowW[2], lowW[3], lowW[4], lowW[5], lowW[6],
            lowW[7], allies, al.c_str(), en.c_str());
    static float flushAt = 0;
    if (now >= flushAt || now < flushAt - 10.0f)
    {
        PrHandOver(false);
        flushAt = now + 2.0f;
    }
}
