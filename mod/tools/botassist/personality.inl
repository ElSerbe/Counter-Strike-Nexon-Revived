// The bots' personalities. Each of botassist's bots gets six traits, 0..1, made from its name: the same bot (the room's
// "Viktor") plays the same way every match, and two bots of the same room don't. A bot renamed (the room's AI players
// are named after they join) gets the traits of its new name. Logged once a bot with ai_debug on (botassist_ai.log),
// and the console's ai_personalities prints them.
// - aggression: pushes on, falls back late, roams far, raids sooner alone;
// - caution: the other way (falls back early, stays near its shelter, backs off from what comes close sooner);
// - patience: waits longer for its team before a raid, stays on one spot longer when it holds;
// - teamwork: raids with a teammate rather than alone;
// - aim: its aim error, the overshoot of a snap to a new target and the spread between shots;
// - reaction: the time from seeing something to the first shot.
// The mode reads them (only Zombie Shelter so far: zombie_shelter.inl, and the aim in Drive). They bend the bot's choices,
// never the checks that keep it alive: the zombie nests' reach and the routes past them (issue #76) stay in charge.

struct Personality
{
    float aggression = 0.5f, caution = 0.5f, patience = 0.5f, teamwork = 0.5f, aim = 0.5f, reaction = 0.5f;
    std::string name;     // the name it was made from
    bool logged = false;  // written to botassist_ai.log
    float seen = -100;    // last asked for (ai_personalities lists the bots of now)
};
static std::map<void*, Personality> g_personality; // by bot edict

// a trait from the name's hash: the mean of two draws (most bots middling, a few at the ends)
static float PsDraw(unsigned& h)
{
    auto next = [&]() {
        h ^= h << 13;
        h ^= h >> 17;
        h ^= h << 5;
        return (h & 0xffff) / 65535.0f;
    };
    return (next() + next()) * 0.5f;
}

static float PsClamp(float v)
{
    return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
}

// a word for the log: what stands out about it
static std::string PsKind(const Personality& p)
{
    std::string s;
    auto add = [&](const char* w) {
        if (!s.empty())
            s += ", ";
        s += w;
    };
    if (p.aggression > 0.62f && p.caution < 0.45f)
        add("hothead");
    else if (p.caution > 0.62f && p.aggression < 0.45f)
        add("careful");
    if (p.teamwork > 0.62f)
        add("team player");
    else if (p.teamwork < 0.38f)
        add("lone wolf");
    if (p.patience > 0.65f)
        add("patient");
    else if (p.patience < 0.35f)
        add("restless");
    if (p.aim > 0.65f)
        add("sharp aim");
    else if (p.aim < 0.35f)
        add("shaky aim");
    if (p.reaction > 0.65f)
        add("quick");
    else if (p.reaction < 0.35f)
        add("slow to react");
    return s.empty() ? "even" : s;
}

static void PsLog(void* bot, Personality& p)
{
    if (p.logged || !g_aiDebug)
        return;
    p.logged = true;
    AiLog("personality '%s': aggression %.2f, caution %.2f, patience %.2f, teamwork %.2f, aim %.2f, reaction %.2f (%s)",
          p.name.c_str(), p.aggression, p.caution, p.patience, p.teamwork, p.aim, p.reaction, PsKind(p).c_str());
}

static const Personality& PersonalityOf(void* bot)
{
    static const Personality none;
    if (!bot)
        return none;
    const char* n = String(F<int>(Vars(bot), EV_NETNAME));
    std::string name = n ? n : "";
    Personality& p = g_personality[bot];
    if (p.name != name)
    {
        p = Personality();
        p.name = name;
        unsigned h = 2166136261u; // FNV-1a of the name (case-blind), never 0 for the xorshift
        for (char c : name)
            h = (h ^ (unsigned char)tolower((unsigned char)c)) * 16777619u;
        if (!h)
            h = 1;
        for (int i = 0; i < 3; i++)
            PsDraw(h);
        p.aggression = PsDraw(h);
        // caution leans away from aggression (a hothead is seldom careful), not all the way
        p.caution = PsClamp(0.55f * PsDraw(h) + 0.45f * (1.0f - p.aggression));
        p.patience = PsDraw(h);
        p.teamwork = PsDraw(h);
        p.aim = PsDraw(h);
        p.reaction = PsDraw(h);
    }
    p.seen = Now();
    PsLog(bot, p);
    return p;
}

// -1..1: how far it leans to pushing on (+) or holding back (-)
static float PsBold(const Personality& p)
{
    float v = (p.aggression - p.caution) * 2.0f;
    return v < -1.0f ? -1.0f : v > 1.0f ? 1.0f : v;
}

// its aim: the room's skill bent by its aim and reaction (0.6x..1.4x the error, 0.55x..1.45x the reaction time)
static void PsAim(void* bot, Skill& s)
{
    const Personality& p = PersonalityOf(bot);
    float err = 1.4f - 0.8f * p.aim;
    s.error *= err;
    s.flick *= err;
    s.spread *= err;
    s.settle *= 1.3f - 0.6f * p.aim;
    s.reaction *= 1.45f - 0.9f * p.reaction;
    s.recoil = PsClamp(s.recoil * (0.8f + 0.4f * p.aim));
    // patient: shorter bursts at long range (the recoil settles), restless: longer
    s.burst *= 1.3f - 0.6f * p.patience;
}

static void CmdAiPersonalities()
{
    int n = 0;
    for (auto& kv : g_personality)
    {
        const Personality& p = kv.second;
        float now = Now();
        if (p.name.empty() || now - p.seen > 10.0f || now < p.seen)
            continue;
        Con("%-16s aggression %.2f  caution %.2f  patience %.2f  teamwork %.2f  aim %.2f  reaction %.2f  (%s)\n", p.name.c_str(),
            p.aggression, p.caution, p.patience, p.teamwork, p.aim, p.reaction, PsKind(p).c_str());
        n++;
    }
    if (!n)
        Con("ai_personalities: no bot has thought yet in this match\n");
}
