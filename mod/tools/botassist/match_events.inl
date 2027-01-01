// ---------------------------------------------------------------- match events the server can't see (orders, missions)
// Two things the server never heard from the game (user's report, 2026-11-28):
//  - Soccer's result. Its rules (CSOGameRulesSoccer, win check 0x1143cda0) end the match on mp_winlimit goals or the
//    time limit by setting the CSO match object's "over" (+0x27d), without a round end, so the game never sends the win
//    counter: every soccer match ended 0-0 for the server and "Win 1 matches in Soccer" never moved. The goals are the
//    CSO match object's words +0x280 (CT) and +0x282 (T) (0x1143def0 / 0x1143df30 add a goal, capped at 127; the win
//    check compares mp_winlimit with +0x282 for "#Terrorists_Win", +0x280 for "#CTs_Win"). This sends them when they
//    change, POST /api/teamscore {"ct":N,"t":N}; the server takes them for who won when no win counter came.
//  - A planted bomb. The game's event for a bomb (the server's OnGameEvent) comes when it goes off (the planter) or is
//    defused (the defuser), so "plant or defuse N bombs" counted a plant only when the bomb went off. This sends a plant
//    when a person's C4 appears ("grenade" with models/w_c4.mdl, pev->owner the planter) and a defuse when a round ends
//    with the CTs' win (TerminateRound status 1, round_end.inl) while a planted C4 is still there: the person nearest to
//    it (the defuser stands within use range) if no bot is nearer. POST /api/bomb {"event":"plant"|"defuse","name":..};
//    the server counts each bomb once with the game's own event (CGameMatch::OnBombReport).
// Only the hosting game runs the rules, so only the host's botassist sends these.
static const int ME_EV_MODEL = 0xc8, ME_EV_OWNER = 0x1bc;
static const int CSO_SCORE_CT = 0x280, CSO_SCORE_T = 0x282;

struct MePost
{
    const wchar_t* path;
    std::string body;
};

static DWORD WINAPI MePostThread(LPVOID arg)
{
    MePost* p = (MePost*)arg;
    if (!HttpPost(p->path, p->body.c_str()))
        Log("match events: the server didn't answer (%ls %s)", p->path, p->body.c_str());
    delete p;
    return 0;
}

static void MePostAsync(const wchar_t* path, const std::string& body)
{
    MePost* p = new MePost{ path, body };
    HANDLE h = CreateThread(NULL, 0, MePostThread, p, 0, NULL);
    if (h)
        CloseHandle(h);
    else
        delete p;
}

static std::string MeJsonString(const char* s)
{
    std::string out = "\"";
    for (const char* c = s; c && *c; c++)
    {
        if (*c == '"' || *c == '\\')
            out += '\\';
        if ((unsigned char)*c >= 0x20)
            out += *c;
    }
    return out + "\"";
}

static const char* MePersonName(void* e)
{
    if (!e)
        return nullptr;
    int flags = F<int>(Vars(e), EV_FLAGS);
    if (!(flags & FL_CLIENT) || (flags & FL_FAKECLIENT))
        return nullptr;
    const char* name = String(F<int>(Vars(e), EV_NETNAME));
    return name && *name ? name : nullptr;
}

// ---- Soccer's score
static void SoccerScoreFrame()
{
    static int level = -1, lastCt = -1, lastT = -1;
    static float next = 0, resend = 0;
    if (GameMode() != 16)
        return;
    float now = Now();
    int lv = CheckClock();
    if (lv != level)
        level = lv, lastCt = lastT = -1, next = resend = 0;
    if (now < next && next - now <= 0.5f)
        return;
    next = now + 0.25f;
    unsigned char* cso = *(unsigned char**)(MP_CSO_RULES + g_mpDelta);
    if (!cso || !Readable(cso, 0x290))
        return;
    int ct = *(unsigned short*)(cso + CSO_SCORE_CT), t = *(unsigned short*)(cso + CSO_SCORE_T);
    // on a change, and again every 30 s (a match the server opened after the first report)
    bool changed = ct != lastCt || t != lastT;
    if (!changed && now < resend && resend - now <= 30.0f)
        return;
    resend = now + 30.0f;
    if (changed)
        Log("soccer: score CT %d, T %d", ct, t);
    lastCt = ct, lastT = t;
    MePostAsync(L"/api/teamscore", "{\"ct\":" + std::to_string(ct) + ",\"t\":" + std::to_string(t) + "}");
}

// ---- bombs planted and defused
struct MeBomb
{
    void* e;
    V3 at;
};
static std::vector<MeBomb> g_meBombs;

static bool MeIsPlantedC4(void* e)
{
    if (strcmp(ClassName(e), "grenade"))
        return false;
    const char* model = String(F<int>(Vars(e), ME_EV_MODEL));
    return model && strstr(model, "w_c4.mdl");
}

static void BombFrame()
{
    static int level = -1;
    static float next = 0;
    int mode = GameMode();
    if (mode == 16 || CoopMode() || RoundZombieModeBa(mode))
        return;
    float now = Now();
    int lv = CheckClock();
    if (lv != level)
        level = lv, g_meBombs.clear(), next = 0;
    if (now < next && next - now <= 0.5f)
        return;
    next = now + 0.2f;
    std::vector<MeBomb> seen;
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        if (!MeIsPlantedC4(e))
            return;
        V3 at = Vec((float*)(Vars(e) + EV_ORIGIN));
        seen.push_back({ e, at });
        for (auto& b : g_meBombs)
            if (b.e == e)
                return;
        // a new one: planted just now
        void* owner = *(void**)(Vars(e) + ME_EV_OWNER);
        const char* name = MePersonName(owner);
        Log("bomb: planted by %s", name ? name : "a bot");
        if (name)
            MePostAsync(L"/api/bomb", "{\"event\":\"plant\",\"name\":" + MeJsonString(name) + "}");
    });
    g_meBombs = seen;
}

// a round is ending (TerminateRound, before the game's own call): the CTs won with a planted C4 still there = defused
static void BombRoundEnd(int status, bool ending)
{
    if (ending || status != 1 || g_meBombs.empty())
        return;
    for (auto& b : g_meBombs)
    {
        if (!MeIsPlantedC4(b.e))
            continue;
        void* best = nullptr;
        float bestD = 160.0f;
        ForEntitiesNear(b.at, 160.0f, [&](void* e) {
            int flags = F<int>(Vars(e), EV_FLAGS);
            if (!(flags & FL_CLIENT) || !Alive(e) || TeamOf(e) != 2)
                return;
            float d = Len(Vec((float*)(Vars(e) + EV_ORIGIN)) - b.at);
            if (d < bestD)
                bestD = d, best = e;
        });
        const char* name = MePersonName(best);
        Log("bomb: defused by %s", name ? name : best ? "a bot" : "nobody near it (not counted)");
        if (name)
            MePostAsync(L"/api/bomb", "{\"event\":\"defuse\",\"name\":" + MeJsonString(name) + "}");
        break;
    }
    g_meBombs.clear();
}

// ---- who won the match in the plain modes (issues #191, #204)
// The server decided who won from the game's win counter, which isn't what the game shows: an Original match the
// player won 9-8 as a CT arrived as CT 2, T 8 (#204), Team Deathmatch sent 2-0 or 1-1 whoever won, Deathmatch 0-0 so
// nobody ever won (#191). This sends what the game itself shows, POST /api/teamscore, on a change and every 30 s:
//  - Original, Bot, Official, Tie Break (0, 3, 6, 7): the rounds each side won (game rules +0x278 CT, +0x27a T);
//  - Team Deathmatch, Bot TDM (2, 5): the teams' kills (CSO rules +0x280 CT, +0x282 T: the kill code 0x114b98f0 adds
//    one for the killer's team);
//  - Deathmatch, Bot DM (1, 4): the person (not bot) with the most kills when nobody has more, {"leader":"<name>"},
//    else "" (a bot or a tie leads). Kills: pev->frags (+0x17c, what the scoreboard shows).
static const int ME_EV_FRAGS = 0x17c;

static void* g_ffaWinner = nullptr; // modes/gun_deathmatch_ffa.inl: who the match was for

static int MeScoreKind(int mode)
{
    if (BombRoundsMode(mode))
        return 1; // rounds
    if (mode == 2 || mode == 5)
        return 2; // team kills
    if (mode == 1 || mode == 4)
        return 3; // the leader
    if (mode == MODE_GDM && NoTeams())
        return 3; // Gun Deathmatch without teams: the same, and the one who won it at the end
    return 0;
}

// each person's side now, {"<name>":1|2}: Team Deathmatch swaps the sides halfway, so the room's team isn't the one a
// person ends the match on (#238)
static std::string MePeopleTeams()
{
    std::string out;
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        const char* name = MePersonName(e);
        int team = name ? TeamOf(e) : 0;
        if (team == 1 || team == 2)
            out += (out.empty() ? "" : ",") + MeJsonString(name) + ":" + std::to_string(team);
    });
    return "{" + out + "}";
}

static void MatchScoreFrame()
{
    static int level = -1, lastA = -1, lastB = -1;
    static std::string lastLeader = "\x01", lastTeams;
    static float next = 0, resend = 0;
    int kind = MeScoreKind(GameMode());
    if (!kind)
        return;
    float now = Now();
    int lv = CheckClock();
    if (lv != level)
        level = lv, lastA = lastB = -1, lastLeader = "\x01", next = resend = 0, g_ffaWinner = nullptr;
    if (now < next && next - now <= 1.0f)
        return;
    next = now + 0.5f;
    int a = 0, b = 0;
    std::string leader;
    if (kind == 1)
    {
        unsigned char* rules = *(unsigned char**)(MP_GAMERULES_PTR + g_mpDelta);
        if (!rules || !Readable(rules, RULES_T_WINS + 2))
            return;
        a = *(short*)(rules + RULES_CT_WINS), b = *(short*)(rules + RULES_T_WINS);
    }
    else if (kind == 2)
    {
        unsigned char* cso = *(unsigned char**)(MP_CSO_RULES + g_mpDelta);
        if (!cso || !Readable(cso, 0x290))
            return;
        a = *(short*)(cso + CSO_SCORE_CT), b = *(short*)(cso + CSO_SCORE_T);
    }
    else
    {
        float best = -1e9f;
        int bestCount = 0;
        void* bestEnt = nullptr;
        ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
            if (!(F<int>(Vars(e), EV_FLAGS) & FL_CLIENT))
                return;
            float f = F<float>(Vars(e), ME_EV_FRAGS);
            if (f > best)
                best = f, bestCount = 1, bestEnt = e;
            else if (f == best)
                bestCount++;
        });
        const char* name = bestCount == 1 ? MePersonName(bestEnt) : nullptr;
        leader = name ? name : "";
        if (g_ffaWinner)
            leader = (name = MePersonName(g_ffaWinner)) != nullptr ? name : "";
    }
    if (a < 0 || b < 0)
        return;
    std::string teams = kind == 3 ? std::string() : MePeopleTeams();
    bool changed = kind == 3 ? leader != lastLeader : (a != lastA || b != lastB || teams != lastTeams);
    if (!changed && now < resend && resend - now <= 30.0f)
        return;
    resend = now + 30.0f;
    lastA = a, lastB = b, lastLeader = leader, lastTeams = teams;
    if (kind == 3)
    {
        if (changed)
            Log("match score: the leader is %s", leader.empty() ? "a bot or a tie" : leader.c_str());
        MePostAsync(L"/api/teamscore", "{\"leader\":" + MeJsonString(leader.c_str()) + "}");
        return;
    }
    if (changed)
        Log("match score (%s): CT %d, T %d", kind == 1 ? "rounds" : "team kills", a, b);
    MePostAsync(L"/api/teamscore", "{\"ct\":" + std::to_string(a) + ",\"t\":" + std::to_string(b) + ",\"teams\":" + teams + "}");
}

// ---- who is first of the match, in every mode: the server knows the people's kills but not the bots', so with one person in
// the room "finish first" (medals, orders) never counted (#267). {"first":"<name>"}: the person with more kills than anyone
// else, "" when a bot has as many. pev->frags, what the scoreboard shows.
static void FirstPlaceFrame()
{
    static int level = -1;
    static std::string last = "\x01";
    static float next = 0, resend = 0;
    float now = Now();
    int lv = CheckClock();
    if (lv != level)
        level = lv, last = "\x01", next = resend = 0;
    if (now < next && next - now <= 1.0f)
        return;
    next = now + 1.0f;
    float best = 0;
    int count = 0, people = 0;
    void* first = nullptr;
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        if (!(F<int>(Vars(e), EV_FLAGS) & FL_CLIENT) || (TeamOf(e) != 1 && TeamOf(e) != 2))
            return;
        people++;
        float f = F<float>(Vars(e), ME_EV_FRAGS);
        if (f > best)
            best = f, count = 1, first = e;
        else if (f == best)
            count++;
    });
    const char* name = people > 1 && count == 1 ? MePersonName(first) : nullptr;
    std::string is = name ? name : "";
    if (is == last && now < resend && resend - now <= 30.0f)
        return;
    resend = now + 30.0f;
    last = is;
    MePostAsync(L"/api/teamscore", "{\"first\":" + MeJsonString(is.c_str()) + "}");
}

// ---- headshots
// The kill events the host's game sends the server have no headshot in them (#277: the server took part of the victim's
// weapon number for one). The game marks a player killed by one, player +0xe54 (the game writes its death
// notice's headshot byte from it), until their next spawn: each death is looked at here, and each person's headshot kills since the
// map started go to the server whole on every change: {"number":K,"headshots":{"<name>":N}} (CGameMatch::OnHeadshots;
// each post is its own thread: the number tells one that came late). Killed by whom:
// pev->dmg_inflictor, the shooter, or the owner of what they threw or fired.
static const int ME_PL_HEADSHOT = 0xe54, ME_EV_DMG_INFLICTOR = 0x1b0;

static void* MeKillerOf(void* victim)
{
    __try
    {
        void* by = F<void*>(Vars(victim), ME_EV_DMG_INFLICTOR);
        for (int i = 0; i < 2 && by && Readable(by, 8) && Vars(by); i++)
        {
            if (F<int>(Vars(by), EV_FLAGS) & FL_CLIENT)
                return by;
            by = F<void*>(Vars(by), ME_EV_OWNER);
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
    return nullptr;
}

static void HeadshotFrame()
{
    static int level = -1, told = 0, number = 0;
    static bool dead[33];
    static std::map<std::string, int> counts;
    static float resend = 0;
    float now = Now();
    int lv = CheckClock();
    if (lv != level)
    {
        level = lv, resend = 0, counts.clear();
        for (bool& d : dead)
            d = true; // (counted only after they're seen alive)
    }
    bool changed = false;
    for (int i = 1; i <= 32; i++)
    {
        void* e = SfPlayerAt(i);
        unsigned char* p = e ? (unsigned char*)PrivateOf(e) : nullptr;
        if (!p || !(F<int>(Vars(e), EV_FLAGS) & FL_CLIENT))
        {
            dead[i] = true;
            continue;
        }
        bool was = dead[i];
        dead[i] = F<int>(Vars(e), EV_DEADFLAG) != 0 || F<float>(Vars(e), EV_HEALTH) <= 0;
        if (was || !dead[i] || !Readable(p + ME_PL_HEADSHOT, 1) || !p[ME_PL_HEADSHOT])
            continue;
        void* killer = MeKillerOf(e);
        const char* name = killer && killer != e ? MePersonName(killer) : nullptr;
        if (!name)
            continue;
        int n = ++counts[name];
        changed = true;
        if (told++ < 10)
            Log("headshot: '%s' has %d in this map", name, n);
    }
    if (counts.empty() || (!changed && now < resend && resend - now <= 30.0f))
        return;
    resend = now + 30.0f;
    std::string all;
    for (const auto& c : counts)
        all += (all.empty() ? "" : ",") + MeJsonString(c.first.c_str()) + ":" + std::to_string(c.second);
    MePostAsync(L"/api/teamscore", "{\"number\":" + std::to_string(++number) + ",\"headshots\":{" + all + "}}");
}

static void MatchEventsFrame()
{
    HeadshotFrame();
    FirstPlaceFrame();
    SoccerScoreFrame();
    MatchScoreFrame();
    BombFrame();
}
