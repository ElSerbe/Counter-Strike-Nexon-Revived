// ---------------------------------------------------------------- the AI players write in the chat (room option "botChat")
// 0 never, 1 now and then, 2 often.
//  - To their team: where they are going at the start of a round (the bomb site their own AI has chosen, by the letter the map's
//    navigation mesh gives it), who carries the bomb, and where one was seen when they die. Only when a person is on that team.
//  - To everybody: about who they kill and who killed them, a player who has killed them again and again (four times without an
//    answer: a domination) and their revenge, a run of kills, and the end of a round after several won or lost.
//  - Another AI player answers now and then, and they greet back and say "gg" to a person who writes it.
// The lines go through the game's own "say" and "say_team", so the dead are only read by the dead where the game has it so. Each
// one takes its writer some time; there is never more than a line every 2.5 seconds, and the same one isn't used twice in a row.
// Not in the zombie modes nor those against monsters, where nobody has a duel to talk about. Host only.
static const int BC_TASK = 0x3964 /* CCSBot: what it's about, 1 to plant the bomb */, BC_GOAL = 0x3894 /* where it's walking to */;

struct BcLine
{
    int who = 0;
    bool team = false;
    float at = 0;
    std::string text;
};
struct BcPlayer
{
    std::string name;
    int run = 0;                 // kills without dying
    int over[33] = {};           // kills of each one without an answer
    float said = -100, killedAt = -100;
    bool planned = false;
};
static BcPlayer g_bcPlayers[33];
static std::vector<BcLine> g_bcLines;
static float g_bcLast = -100, g_bcRound = -1;
static int g_bcLevel = -1, g_bcWins[3] = {};
static std::vector<std::string> g_bcUsed;

static bool BcOn()
{
    int m = GameMode();
    return g_roomOpts.botChat > 0 && g_edictToVars >= 0 && !ZombieMode(m) && !CoopMode();
}

static unsigned char* BcPriv(int i) // (SfPlayerAt gives the edict)
{
    void* e = i >= 1 && i <= 32 ? SfPlayerAt(i) : nullptr;
    return e ? (unsigned char*)PrivateOf(e) : nullptr;
}

static bool BcBot(int i)
{
    void* e = i >= 1 && i <= 32 ? SfEdictOf(i) : nullptr;
    return e && SfPlayerAt(i) && (F<int>(Vars(e), EV_FLAGS) & 0x2000 /* FL_FAKECLIENT */);
}

static int BcTeam(int i)
{
    unsigned char* p = BcPriv(i);
    return p && Readable(p + 0x6c, 4) ? *(int*)(p + 0x6c) : 0;
}

static std::string BcName(int i)
{
    void* e = SfEdictOf(i);
    const char* n = e ? String(F<int>(Vars(e), EV_NETNAME)) : "";
    return n ? n : "";
}

static float BcRandom(float lo, float hi) { return lo + (hi - lo) * (rand() % 1000) / 999.0f; }

// one of the lines, not one of the last eight used; %s is a name or a place
static std::string BcPick(std::initializer_list<const char*> lines, const std::string& what = "")
{
    const char* best = nullptr;
    for (int k = 0; k < 6; k++)
    {
        best = *(lines.begin() + rand() % lines.size());
        if (std::find(g_bcUsed.begin(), g_bcUsed.end(), best) == g_bcUsed.end())
            break;
    }
    g_bcUsed.push_back(best);
    if (g_bcUsed.size() > 8)
        g_bcUsed.erase(g_bcUsed.begin());
    char text[112];
    snprintf(text, sizeof(text), best, what.c_str());
    return text;
}

static void BcWrite(int who, bool team, float wait, const std::string& text)
{
    if (!BcBot(who) || g_bcLines.size() > 5)
        return;
    BcLine l;
    l.who = who, l.team = team, l.text = text;
    l.at = Now() + wait + 0.05f * text.size(); // (the writing)
    g_bcLines.push_back(l);
}

// does it feel like it? As often as the room wants, and nobody twice in a short while
static bool BcFeels(int who, float chance)
{
    if (!BcBot(who) || Now() - g_bcPlayers[who].said < (g_roomOpts.botChat > 1 ? 8.0f : 20.0f))
        return false;
    if (BcRandom(0, 1) > chance * (g_roomOpts.botChat > 1 ? 1.0f : 0.4f))
        return false;
    g_bcPlayers[who].said = Now();
    return true;
}

static bool BcWarm(int who) // the ones who like to talk big (personality.inl)
{
    void* e = SfEdictOf(who);
    return e && PersonalityOf(e).aggression > 0.55f;
}

// somebody else to answer, of one team or any
static int BcOther(int notHim, int nor, int team)
{
    int all[32], count = 0;
    for (int i = 1; i <= 32; i++)
        if (i != notHim && i != nor && BcBot(i) && (!team || BcTeam(i) == team))
            all[count++] = i;
    return count ? all[rand() % count] : 0;
}

// the mesh's name of a place: "BombsiteA" is "A", "SideHall" is "side hall"
static std::string BcPlace(V3 at)
{
    int a = AreaAt(at);
    int id = a >= 0 && a < (int)g_nav.areas.size() ? g_nav.areas[a].place : 0;
    if (id < 1 || id > (int)g_navPlaces.size())
        return "";
    const std::string& n = g_navPlaces[id - 1];
    if (n.size() == 9 && !n.compare(0, 8, "Bombsite"))
        return n.substr(8);
    if (n == "TSpawn")
        return "T spawn";
    if (n == "CTSpawn")
        return "CT spawn";
    std::string out;
    for (size_t i = 0; i < n.size(); i++)
    {
        if (i && isupper((unsigned char)n[i]))
            out += ' ';
        out += (char)tolower((unsigned char)n[i]);
    }
    return out;
}

static bool BcSite(const std::string& place) { return place.size() == 1; }

static bool BcPersonOn(int team)
{
    for (int i = 1; i <= 32; i++)
    {
        void* e = SfEdictOf(i);
        if (e && SfPlayerAt(i) && !(F<int>(Vars(e), EV_FLAGS) & 0x2000) && BcTeam(i) == team && *String(F<int>(Vars(e), EV_NETNAME)))
            return true;
    }
    return false;
}

// from the host's own notice of a death (own_effects.inl)
static void BcKilled(int killer, int victim, bool head)
{
    if (victim < 1 || victim > 32 || !BcOn())
        return;
    BcPlayer& dead = g_bcPlayers[victim];
    int run = dead.run;
    dead.run = 0;
    if (killer < 1 || killer > 32 || killer == victim)
        return;
    BcPlayer& him = g_bcPlayers[killer];
    him.run++;
    him.killedAt = Now();
    int before = dead.over[killer], now = ++him.over[victim];
    dead.over[killer] = 0;
    std::string kn = BcName(killer), vn = BcName(victim);
    int kt = BcTeam(killer), vt = BcTeam(victim);

    if (before >= 4) // revenge
    {
        if (BcFeels(killer, 1.6f))
            BcWrite(killer, false, 0.8f, BcPick({ "finally, %s!", "that one was for all the others, %s", "got you at last, %s", "my turn, %s" }, vn));
        else if (BcFeels(victim, 0.6f))
            BcWrite(victim, false, 1.2f, BcPick({ "ok %s, you earned that one", "it had to happen some day, %s", "enjoy it %s, it won't happen again" }, kn));
        return;
    }
    if (now == 4 || (now > 4 && now % 4 == 0)) // a domination
    {
        if (BcFeels(killer, 1.6f))
            BcWrite(killer, false, 0.8f, BcWarm(killer) ? BcPick({ "%s, you're mine today", "again, %s?", "I'm in your head, %s", "%s, try the other side of the map" }, vn)
                                                       : BcPick({ "sorry %s, bad luck today", "we keep meeting, %s", "nothing personal, %s" }, vn));
        if (BcFeels(victim, 1.2f))
            BcWrite(victim, false, 3.0f, BcPick({ "%s again... somebody stop them", "ok %s, I get it", "I can't win against %s", "%s, leave me alone for a round" }, kn));
        int mate = BcOther(victim, 0, vt);
        if (mate && BcFeels(mate, 0.4f))
            BcWrite(mate, false, 5.5f, BcPick({ "leave %s to me", "%s is next on my list", "I'll take care of %s" }, kn));
        return;
    }
    if (him.run == 5 || him.run == 8 || him.run == 12) // a run
    {
        if (BcFeels(killer, 1.2f))
            BcWrite(killer, false, 0.8f, him.run == 5 ? BcPick({ "five in a row!", "that's five", "I'm on a roll" }) : BcPick({ "can anybody stop me?", "I can't miss today", "still standing!" }));
        int other = BcOther(killer, victim, vt);
        if (other && BcFeels(other, 0.7f))
            BcWrite(other, false, 3.0f, BcPick({ "how is %s still alive", "somebody get %s", "%s is on fire", "watch out for %s" }, kn));
        return;
    }
    if (run >= 5 && BcFeels(killer, 1.2f)) // ended somebody's run
    {
        BcWrite(killer, false, 0.8f, BcPick({ "the run is over, %s", "that's enough, %s", "%s is down!" }, vn));
        return;
    }
    if (BcFeels(killer, head ? 0.3f : 0.16f))
    {
        BcWrite(killer, false, 0.8f, head ? BcPick({ "right between the eyes, %s", "nice helmet, %s", "didn't see me, %s?" }, vn)
                                          : BcWarm(killer) ? BcPick({ "too slow, %s", "bye %s", "next!", "sit down, %s" }, vn) : BcPick({ "got you, %s", "close one, %s", "good fight, %s" }, vn));
        if (BcFeels(victim, 0.8f)) // and the answer
            BcWrite(victim, false, 3.5f, BcPick({ "lucky", "I was reloading", "wait for the next one, %s", "ok, that was good", "won't happen again, %s", "nice one" }, kn));
        return;
    }
    if (BcFeels(victim, 0.16f))
    {
        BcWrite(victim, false, 1.4f, BcPick({ "nice shot, %s", "where did you come from, %s", "not again", "I almost had you, %s", "good one, %s" }, kn));
        if (BcFeels(killer, 0.7f))
            BcWrite(killer, false, 4.0f, BcPick({ "thanks", "you were close", "I heard you coming", "haha", "you'll get the next one" }));
        return;
    }
    // to the team: where they were killed (it says so at once)
    void* e = SfEdictOf(victim);
    std::string place = e && BcPersonOn(vt) ? BcPlace(Origin(e)) : "";
    if (!place.empty() && kt != vt && BcFeels(victim, 0.35f))
        BcWrite(victim, true, 0.4f, BcSite(place) ? BcPick({ "they're at %s", "one at %s", "I'm down at %s" }, place) : BcPick({ "one at the %s", "they're coming by the %s", "watch the %s" }, place));
}

static void BcRoundEnd(int status)
{
    int winner = status == 1 ? 2 : status == 2 ? 1 : 0;
    if (!BcOn() || !winner)
        return;
    int loser = 3 - winner, row = ++g_bcWins[winner], lost = g_bcWins[loser];
    g_bcWins[loser] = 0;
    int a = BcOther(0, 0, winner), b = BcOther(0, 0, loser);
    if (lost >= 3 && a && BcFeels(a, 1.2f))
        BcWrite(a, false, 1.0f, BcPick({ "we're back!", "the comeback starts now", "finally a round for us" }));
    else if (row >= 3)
    {
        if (a && BcFeels(a, 0.9f))
            BcWrite(a, false, 1.0f, BcPick({ "that's how it's done", "another one for us", "too easy", "keep it up, team" }));
        if (b && BcFeels(b, 0.9f))
            BcWrite(b, false, 3.5f, BcPick({ "we need another plan", "come on, stay together", "ok, next one is ours", "somebody change something" }));
    }
}

// where they're going: some seconds after a round starts, for the teams with a person on them, three a team at most
static void BcPlans(float now)
{
    static float next = 0;
    float start = g_bcRound;
    if (start < 0 || now - start < 2.0f || now - start > 14.0f || (now < next && now > next - 5))
        return;
    next = now + 0.5f;
    static int said[3];
    static float saidFor = -1;
    static int rounds = 0;
    static int lastRound = -1;
    if (saidFor != start)
        saidFor = start, said[1] = said[2] = 0, rounds++;
    if (lastRound != rounds && now - start > 7)
    {
        lastRound = rounds;
        if (rounds <= 6) // where they were going, for a look at why nobody said it
        {
            std::string all;
            for (int i = 1; i <= 32; i++)
                if (BcBot(i) && Readable(BcPriv(i) + BC_GOAL, 12))
                    all += (all.empty() ? "" : ", ") + std::to_string(BcTeam(i)) + ":" + BcPlace(Vec((float*)(BcPriv(i) + BC_GOAL)));
            Log("bots' chat: round %d, people on the sides %d %d, said %d %d; going to %s", rounds, BcPersonOn(1), BcPersonOn(2), said[1], said[2], all.c_str());
        }
    }
    for (int i = 1; i <= 32; i++)
    {
        BcPlayer& p = g_bcPlayers[i];
        int team = BcTeam(i);
        void* e = BcBot(i) ? SfEdictOf(i) : nullptr;
        if (!e || p.planned || (team != 1 && team != 2) || said[team] >= (g_roomOpts.botChat > 1 ? 3 : 2) || !Alive(e) || !BcPersonOn(team))
            continue;
        unsigned char* bot = BcPriv(i);
        if (!Readable(bot + BC_GOAL, 12) || !Readable(bot + BC_TASK, 4))
            continue;
        V3 goal = Vec((float*)(bot + BC_GOAL));
        if (Len2D(goal - Origin(e)) < 400) // (nowhere yet, or already there)
            continue;
        std::string place = BcPlace(goal);
        bool carries = team == 1 && *(int*)(bot + BC_TASK) == 1;
        if (!BcSite(place) || (!carries && (rand() % 4)))
            continue;
        p.planned = true;
        said[team]++;
        p.said = now;
        BcWrite(i, true, 0.3f + said[team] * 1.5f, carries ? BcPick({ "I have the bomb, going %s", "bomb is going to %s, cover me", "taking the bomb to %s" }, place)
                                                 : team == 1 ? BcPick({ "going %s", "let's go %s", "I'll go %s first", "I'm with you at %s" }, place)
                                                             : BcPick({ "I'll take %s", "watching %s", "I've got %s", "going to %s, take the other one" }, place));
    }
}

// a person's words: they answer a greeting and the end of a match
static void BcHeard(void* player, const std::string& t)
{
    static float last = -100;
    float now = Now();
    if (!BcOn() || (now - last < 6 && now >= last))
        return;
    static const char* const HI[] = { "hi", "hello", "hey", "hola", "hi all", "hello everyone", "hi guys", "yo", "sup" };
    static const char* const GG[] = { "gg", "ggwp", "gg wp", "good game", "wp" };
    static const char* const GOOD[] = { "nice", "nice one", "ns", "nice shot", "good job", "gj", "well done" };
    auto among = [&](const char* const* list, int n) {
        for (int k = 0; k < n; k++)
            if (t == list[k])
                return true;
        return false;
    };
    int me = g_IndexOfEdict(player), a = BcOther(me, 0, 0), b = BcOther(me, a, 0);
    if (!a)
        return;
    std::string name = BcName(me);
    if (among(HI, _countof(HI)))
    {
        BcWrite(a, false, 1.2f, BcPick({ "hi %s", "hey %s", "hello %s, ready?" }, name));
        if (b && rand() % 2)
            BcWrite(b, false, 3.8f, BcPick({ "hi", "hello", "good luck, %s" }, name));
    }
    else if (among(GG, _countof(GG)))
    {
        BcWrite(a, false, 1.0f, BcPick({ "gg", "good game", "gg %s" }, name));
        if (b)
            BcWrite(b, false, 3.0f, BcPick({ "gg", "well played", "gg everybody" }));
    }
    else if (among(GOOD, _countof(GOOD)) && (a = BcOther(me, 0, BcTeam(me))) != 0)
        BcWrite(a, false, 1.2f, BcPick({ "thanks %s", "you too, %s", "team work" }, name));
    else
        return;
    last = now;
}

static void BcCommand(void* bot)
{
    __try
    {
        g_ClientCommandTrampoline(bot);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        static int faults = 0;
        if (faults++ < 3)
            Log("bots' chat: exception 0x%08lX in a line", GetExceptionCode());
    }
}

static void BcSay(const BcLine& l)
{
    void* bot = SfEdictOf(l.who);
    g_shArgc = 2;
    g_shArgv[0] = l.team ? "say_team" : "say";
    g_shArgv[1] = l.text.c_str();
    snprintf(g_shArgs, sizeof(g_shArgs), "\"%s\"", l.text.c_str());
    void** table = (void**)(MP_ENGFUNCS + g_mpDelta);
    void* saved[3] = { table[ENG_CMD_ARGS], table[ENG_CMD_ARGV], table[ENG_CMD_ARGC] };
    table[ENG_CMD_ARGS] = (void*)ShCmdArgs;
    table[ENG_CMD_ARGV] = (void*)ShCmdArgv;
    table[ENG_CMD_ARGC] = (void*)ShCmdArgc;
    BcCommand(bot);
    table[ENG_CMD_ARGS] = saved[0];
    table[ENG_CMD_ARGV] = saved[1];
    table[ENG_CMD_ARGC] = saved[2];
    static int reports = 0;
    if (reports++ < 150)
        Log("bots' chat: %s%s: %s", BcName(l.who).c_str(), l.team ? " (team)" : "", l.text.c_str());
}

static void BcFrame()
{
    static float next = 0;
    float now = Now();
    if (now < next && now > next - 2)
        return;
    next = now + 0.2f;
    if (g_bcLevel != g_nav.level || !BcOn())
    {
        g_bcLevel = g_nav.level;
        g_bcLines.clear();
        g_bcLast = -100, g_bcRound = -1;
        g_bcWins[1] = g_bcWins[2] = 0;
        for (auto& p : g_bcPlayers)
            p = BcPlayer();
        return;
    }
    // somebody new in a seat starts from nothing; and a round starts when everybody is alive again
    int alive = 0, here = 0;
    static int aliveBefore = 0, hereBefore = 0;
    for (int i = 1; i <= 32; i++)
    {
        void* e = SfPlayerAt(i) ? SfEdictOf(i) : nullptr;
        std::string name = e ? BcName(i) : "";
        if (name != g_bcPlayers[i].name)
        {
            g_bcPlayers[i] = BcPlayer();
            g_bcPlayers[i].name = name;
            for (auto& p : g_bcPlayers)
                p.over[i] = 0;
        }
        int team = e && !name.empty() ? BcTeam(i) : 0;
        if (team == 1 || team == 2)
            here++, alive += Alive(e);
    }
    if (here > 1 && alive == here && (aliveBefore < hereBefore || g_bcRound < 0))
    {
        g_bcRound = now;
        static int told = 0;
        if (told++ < 6)
            Log("bots' chat: a round starts, %d players, %d bomb sites%s", here, (int)PvpSitesNow().sites.size(), g_omPlaying ? ", a mode of the plugins" : "");
        for (auto& p : g_bcPlayers)
            p.planned = false;
    }
    aliveBefore = alive, hereBefore = here;
    if (!PvpSitesNow().sites.empty() && !g_omPlaying)
        BcPlans(now);
    if (now - g_bcLast < 2.5f && now >= g_bcLast)
        return;
    for (size_t k = 0; k < g_bcLines.size(); k++)
    {
        BcLine l = g_bcLines[k];
        if (l.at > now)
            continue;
        g_bcLines.erase(g_bcLines.begin() + k);
        if (now - l.at > 7 || !BcBot(l.who)) // (too late to be about that)
            return;
        g_bcLast = now;
        BcSay(l);
        return;
    }
}

static void SafeBcFrame()
{
    static int faults = 0;
    if (faults > 3)
        return;
    __try
    {
        BcFrame();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        faults++;
        Log("bots' chat: exception 0x%08lX", GetExceptionCode());
    }
}
