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

// one of the lines, not one of the last eight used; %s (up to three) is a name or a place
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
    snprintf(text, sizeof(text), best, what.c_str(), what.c_str(), what.c_str());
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

// The way people of those servers wrote (user, 2026-12-29: "they should be much more like chats of the internet: insults, lol, xD, what the
// f...; natural reactions, nothing extreme"): short, in small letters, hardly a full stop, and each writer the same way all match. The game's
// own word filter turns the worst words into stars: what's here passes it ($TEMP/bwb.py checks), with the star people put themselves.
static std::string BcStyle(int who, std::string t)
{
    unsigned h = (unsigned)who * 2654435761u;
    for (char c : BcName(who))
        h = h * 31 + (unsigned char)c;
    std::string low = t;
    if (h % 5 == 0) // no apostrophes
        low.erase(std::remove(low.begin(), low.end(), '\''), low.end());
    int r = rand() % 100;
    bool short_ = low.size() < 26 && low.find("xD") == std::string::npos && low.find("lol") == std::string::npos && low.find('?') == std::string::npos && low.back() != ')';
    static const char* const TAILS[] = { " xD", " lol", " lmao", "...", " :D", "!!" };
    if (short_ && r < 18)
        low += TAILS[(h >> 4) % 6];
    else if (r < 24 && h % 7 == 0)
        for (char& c : low)
            c = (char)toupper((unsigned char)c);
    return low;
}

static const char* BcModel(int i) // what he holds: "awp", "knife"...
{
    void* e = SfEdictOf(i);
    const char* m = e ? String(F<int>(Vars(e), EV_WEAPONMODEL)) : nullptr;
    return m && strlen(m) > 9 ? m + 9 : "";
}

// from the host's own notice of a death (own_effects.inl)
static void BcKilled(int killer, int victim, bool head)
{
    TpDied(victim); // team_play.inl
    if (victim < 1 || victim > 32 || !BcOn())
        return;
    BcPlayer& dead = g_bcPlayers[victim];
    int run = dead.run;
    dead.run = 0;
    if (killer < 1 || killer > 32)
        return;
    if (killer == victim)
    {
        int other = BcOther(victim, 0, 0);
        if (BcFeels(victim, 0.7f))
            BcWrite(victim, false, 0.8f, BcStyle(victim, BcPick({ "oops", "that was on purpose", "wrong key", "what the f*ck was that", "ffs", "nobody saw that" })));
        else if (other && BcFeels(other, 0.8f))
            BcWrite(other, false, 1.2f, BcStyle(other, BcPick({ "LOL %s", "%s killed himself lmao", "rofl", "gj %s xD", "nice one %s", "darwin award for %s" }, BcName(victim))));
        return;
    }
    BcPlayer& him = g_bcPlayers[killer];
    him.run++;
    him.killedAt = Now();
    int before = dead.over[killer], now = ++him.over[victim];
    dead.over[killer] = 0;
    std::string kn = BcName(killer), vn = BcName(victim), gun = BcModel(killer);
    int kt = BcTeam(killer), vt = BcTeam(victim);
    auto say = [&](int who, float wait, const std::string& t) { BcWrite(who, false, wait, BcStyle(who, t)); };

    if (kt == vt) // one of his own
    {
        if (BcFeels(victim, 2.5f))
            say(victim, 0.6f, BcPick({ "%s wth man", "dude im on YOUR team", "%s are you blind??", "tk noob", "what the f*ck %s", "votekick %s pls", "omg %s" }, kn));
        if (BcFeels(killer, 1.5f))
            say(killer, 3.0f, BcPick({ "sry", "sry %s", "my bad", "you walked into it", "oops xD", "lag sry" }, vn));
        return;
    }
    if (before >= 4) // revenge
    {
        if (BcFeels(killer, 1.6f))
            say(killer, 0.8f, BcPick({ "FINALLY", "YES get rekt %s", "sit down %s", "not so good now huh %s", "that felt good", "cry about it %s" }, vn));
        else if (BcFeels(victim, 0.6f))
            say(victim, 1.2f, BcPick({ "ok you got ONE, gz", "wow 1 kill, want a medal %s?", "still up like 4 to 1 lol", "lucky shot %s" }, kn));
        return;
    }
    if (now == 4 || (now > 4 && now % 4 == 0)) // a domination
    {
        if (BcFeels(killer, 1.6f))
            say(killer, 0.8f, BcWarm(killer) ? BcPick({ "%s uninstall pls", "owned %s", "free kill", "thx for the frags %s", "%s = my dog", "%s again lmaooo", "im in your head %s", "ez" }, vn)
                                             : BcPick({ "sry %s xD", "%s its nothing personal", "you again? lol", "%s stop peeking me" }, vn));
        if (BcFeels(victim, 1.2f))
            say(victim, 3.0f, BcPick({ "%s get a life", "omg %s again", "ok %s hits every shot", "can someone kill %s FFS", "im done with this %s guy", "%s touch grass", "what the f*ck is this %s dude" }, kn));
        int mate = BcOther(victim, 0, vt);
        if (mate && BcFeels(mate, 0.5f))
            say(mate, 5.5f, BcPick({ "%s stop feeding", "omg %s how do you die to him every round", "lol %s", "%s mad?", "someone hug %s" }, vn));
        return;
    }
    if (him.run == 5 || him.run == 8 || him.run == 12) // a run
    {
        if (BcFeels(killer, 1.2f))
            say(killer, 0.8f, him.run == 5 ? BcPick({ "5 in a row, ez", "someone stop me xD", "shots are landing", "too good", "1 v all, come" }) : BcPick({ "GODLIKE", "is this team even real", "im not even trying lol", "bots play better than you guys", "next pls" }));
        int other = BcOther(killer, victim, vt);
        if (other && BcFeels(other, 0.9f))
            say(other, 3.0f, BcPick({ "%s hax", "%s is so lucky its not even funny", "admin?? %s", "reported %s", "%s tryhard", "nobody can kill %s? seriously?", "%s has no life" }, kn));
        return;
    }
    if (run >= 5 && BcFeels(killer, 1.4f)) // ended somebody's run
    {
        say(killer, 0.8f, BcPick({ "shut down %s", "and %s is DOWN", "ur welcome team", "not today %s", "gg %s" }, vn));
        if (BcFeels(victim, 0.9f))
            say(victim, 3.4f, BcPick({ "took you long enough", "was afk", "i had 10 hp", "whatever, still top frag", "nooooo my streak" }));
        return;
    }
    if (gun.find("knife") == 0 && BcFeels(killer, 2.5f)) // with the knife
    {
        say(killer, 0.7f, BcPick({ "KNIFED", "%s got knifed LOL", "humiliation xD", "check your back %s", "stab stab" }, vn));
        if (BcFeels(victim, 1.5f))
            say(victim, 3.2f, BcPick({ "omg", "are you kidding me", "nooo", "i was typing!!", "ok im going to bed" }));
        return;
    }
    bool awp = gun.find("awp") == 0 || gun.find("g3sg1") == 0 || gun.find("sg550") == 0;
    if (awp && BcFeels(victim, 0.55f))
    {
        say(victim, 1.0f, BcPick({ "awp noob", "omg awp again", "%s only plays with awp", "buy a real gun %s", "camping with awp, so pro", "ban awp pls" }, kn));
        if (BcFeels(killer, 0.8f))
            say(killer, 3.8f, BcPick({ "cry more", "buy one too then", "dont peek then?", "?", "u mad", "xD" }));
        return;
    }
    void* ke = SfEdictOf(killer);
    float hp = ke ? F<float>(Vars(ke), EV_HEALTH) : 100;
    if (hp > 0 && hp <= 15 && BcFeels(killer, 0.9f)) // by a hair
    {
        char t[48];
        snprintf(t, sizeof(t), "%d hp lol", (int)hp);
        say(killer, 0.7f, rand() % 2 ? std::string(t) : BcPick({ "omg that was close", "HOW am i alive", "my heart", "phew" }));
        if (BcFeels(victim, 0.9f))
            say(victim, 3.0f, BcPick({ "hit him like 5 times", "of course he had 5 hp left", "bs", "this game man", "one more bullet!!!" }));
        return;
    }
    if (BcFeels(killer, head ? 0.32f : 0.17f))
    {
        say(killer, 0.8f, head ? BcPick({ "HS", "boom headshot", "nice helmet xD", "aim > you", "1 tap", "%s lost his head lol", "sit" }, vn)
                               : BcWarm(killer) ? BcPick({ "ez", "noob", "next", "sit down", "bb %s", "too slow", "get rekt", "trash", "lol %s", "?" }, vn)
                                                : BcPick({ "gotcha", "hi %s", "nt", "nt %s", "that was close", "sry %s" }, vn));
        if (BcFeels(victim, 0.9f)) // and the answer
            say(victim, 3.5f, BcPick({ "lucky", "so lucky", "lag", "f*cking lag", "my mouse...", "i was reloading ffs", "1v1 me", "say that again next round", "didnt even see you", "camper", "ok pro", "ur so good omg", "bla bla" }));
        return;
    }
    if (BcFeels(victim, 0.2f))
    {
        say(victim, 1.4f, BcPick({ "what the f*ck", "wth", "omg", "ffs", "how??", "bullsh*t", "no way", "behind me AGAIN", "ns", "ns %s", "camper", "%s nice wallhax", "are you kidding", "lag lag lag", "i shot first!!", "dammit", "are you serious", "hax" }, kn));
        if (BcFeels(killer, 0.7f))
            say(killer, 4.0f, BcPick({ "xD", "lol", "?", "thx", "skill", "cry", "learn to play", "u mad bro?", "jajaja", "ty", "sure, lag" }));
        return;
    }
    // to the team: where they were killed (it says so at once)
    void* e = SfEdictOf(victim);
    std::string place = e && BcPersonOn(vt) ? BcPlace(Origin(e)) : "";
    if (!place.empty() && BcFeels(victim, 0.45f))
        BcWrite(victim, true, 0.4f, BcSite(place) ? BcPick({ "%s!!", "one %s", "they are %s", "died %s, go", "%s %s %s" }, place) : BcPick({ "1 %s", "%s!!", "careful %s", "hes %s, low hp" }, place));
}

static void BcRoundEnd(int status)
{
    int winner = status == 1 ? 2 : status == 2 ? 1 : 0;
    if (!BcOn() || !winner)
        return;
    int loser = 3 - winner, row = ++g_bcWins[winner], lost = g_bcWins[loser];
    g_bcWins[loser] = 0;
    int a = BcOther(0, 0, winner), b = BcOther(0, 0, loser), c = BcOther(b, 0, loser);
    auto say = [&](int who, float wait, const std::string& t) { BcWrite(who, false, wait, BcStyle(who, t)); };
    if (lost >= 3 && a && BcFeels(a, 1.2f))
        say(a, 1.0f, BcPick({ "comeback time", "ok NOW we play", "finallyyy", "we were just warming up", "gg go next, ez comeback" }));
    else if (row >= 3)
    {
        if (a && BcFeels(a, 1.1f))
            say(a, 1.0f, BcPick({ "ez", "ez game", "too easy", "are you guys even playing", "gg ez", "someone switch, this is boring", "lol this team" }));
        if (b && BcFeels(b, 1.1f))
            say(b, 3.5f, BcPick({ "omg my team", "noob team", "can we go TOGETHER for once", "stop going alone ffs", "stacked teams", "im carrying and we still lose", "autobalance pls", "this team is garbage" }));
        if (c && BcFeels(c, 0.8f))
            say(c, 6.2f, BcPick({ "says the guy with 2 kills", "shut up and play", "you died first lol", "its your fault", "true", "+1" }));
    }
    else if (a && BcFeels(a, 0.35f))
        say(a, 1.0f, BcPick({ "gj", "nice", "gj team", "n1", "wp", "xD", "pwned" }));
    else if (b && BcFeels(b, 0.35f))
        say(b, 1.4f, BcPick({ "nt", "ns", "so close", "ffs", "we had that", "why is nobody covering", "omg" }));
}

// what a side's AI players tell their own (team_play.inl)
static void TpSay(int who, int what, const std::string& place)
{
    static float last[3][TP_SAYINGS] = {};
    int team = BcTeam(who);
    float now = Now();
    if (!BcOn() || team < 1 || team > 2 || !BcBot(who) || !BcPersonOn(team) || (now - last[team][what] < (what == TP_SAY_ROTATE ? 6.0f : 9.0f) && now >= last[team][what]))
        return;
    if (g_roomOpts.botChat < 2 && rand() % 100 < 35 && what != TP_SAY_PLANTED && what != TP_SAY_DEFUSE)
        return;
    last[team][what] = now;
    std::string p = place.empty() ? "here" : place, t;
    float wait = 0.3f;
    switch (what)
    {
    case TP_SAY_ATTACK: t = BcPick({ "all %s", "rush %s", "go %s, all together", "%s, dont go alone pls", "lets go %s", "%s no stop" }, p), wait = 1.5f; break;
    case TP_SAY_SPLIT: t = BcPick({ "split, bomb goes %s", "most go %s, couple of guys the other one", "%s, and 2 or 3 the other way" }, p), wait = 1.5f; break;
    case TP_SAY_DEFEND: t = BcPick({ "im %s", "ill take %s, someone with me", "%s", "i got %s, dont stack", "2 or 3 at %s pls" }, p), wait = 1.5f; break;
    case TP_SAY_HELP: t = BcPick({ "%s %s %s", "help %s", "they are all %s", "%s!!! need help", "rush %s" }, p); break;
    case TP_SAY_ROTATE: t = BcPick({ "omw", "rotating %s", "going %s", "coming" }, p); break;
    case TP_SAY_PLANTED: t = BcPick({ "planted, stay here", "planted, dont go hunting pls", "hold %s, dont push", "its down, just wait" }, p); break;
    case TP_SAY_DEFUSE: t = BcPick({ "defusing cover me", "im on it, watch my back", "cover me", "i defuse, shoot everything" }); break;
    case TP_SAY_VIP: t = BcPick({ "protect the vip", "go first, vip stays behind", "vip wait for us", "we clear, then vip goes" }), wait = 1.5f; break;
    case TP_SAY_VIP_SEEN: t = place.empty() ? BcPick({ "i see the vip!!", "VIP HERE", "kill the vip" }) : BcPick({ "vip %s!!", "VIP %s", "he is %s, go go" }, place); break;
    case TP_SAY_BOMB_DOWN: t = place.empty() ? BcPick({ "getting the bomb", "bomb down, i take it" }) : BcPick({ "bomb down %s", "i get the bomb, %s" }, place); break;
    default: return;
    }
    BcWrite(who, true, wait, t);
    if ((what == TP_SAY_ATTACK || what == TP_SAY_SPLIT || what == TP_SAY_VIP) && rand() % 100 < 55)
        if (int other = BcOther(who, 0, team))
            BcWrite(other, true, wait + 2.4f, BcPick({ "ok", "k", "ok lets go", "again?", "finally a plan", "kk", "no rush this time pls", "whatever" }));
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
        BcWrite(a, false, 1.2f, BcPick({ "hi %s", "hey", "sup %s", "yo", "hi noob xD", "hey %s" }, name));
        if (b && rand() % 2)
            BcWrite(b, false, 3.8f, BcPick({ "hi", "hey", "gl hf", "sup" }));
    }
    else if (among(GG, _countof(GG)))
    {
        BcWrite(a, false, 1.0f, BcPick({ "gg", "ggwp", "gg %s", "gg ez" }, name));
        if (b)
            BcWrite(b, false, 3.0f, BcPick({ "gg", "wp", "ez", "bg" }));
    }
    else if (among(GOOD, _countof(GOOD)) && (a = BcOther(me, 0, BcTeam(me))) != 0)
        BcWrite(a, false, 1.2f, BcPick({ "thx", "ty", "ty %s", "ez", "np" }, name));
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
    if (!PvpSitesNow().sites.empty() && !g_omPlaying && !TpMode()) // (playing as a team, they say the team's plan: TpSay)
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
