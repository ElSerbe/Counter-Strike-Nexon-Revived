// ---------------------------------------------------------------- the mods' weapons, measured while they're used
// To set a mod's weapon against the original it copies (or against what its author meant), what it really does has to be seen: each
// 15 seconds in which one is fired, a line in botassist.log says its shots, the time between them, with and without the scope, what
// they did to people and to zombies, in the head apart, what its own shots (beams, blasts) took, and its owner's health and
// ammunition. Only of the people on the PC hosting the match. (User, 2026-12-23: "para poder arreglarlo o hacerlo uno a uno".)
static const float WT_EVERY = 15;
struct WtHits
{
    int n = 0;
    float least = 0, most = 0;
    void Add(float d)
    {
        least = n ? (std::min)(least, d) : d;
        most = n ? (std::max)(most, d) : d;
        n++;
    }
    std::string Text() const
    {
        char b[64];
        if (most - least < 0.5f)
            sprintf_s(b, "%.0f (%d)", most, n);
        else
            sprintf_s(b, "%.0f-%.0f (%d)", least, most, n);
        return b;
    }
};
struct WtPlayer
{
    int def = -1;
    float start = 0, health = 0;
    float last[4] = {};             // of the left button, the same with the scope, the right one and the special
    std::vector<float> between[4];
    int shots[4] = {}, kills = 0;
    WtHits hits[2][2], own[2];      // [zombies][in the head]
};
static WtPlayer g_wt[65];

static void WtShot(int i, int d, int button, bool zoom)
{
    if (i < 1 || i > 64)
        return;
    WtPlayer& t = g_wt[i];
    float now = Now();
    if (t.def != d || now < t.start)
    {
        t = WtPlayer();
        t.def = d;
        t.start = now;
        if (void* e = CgPerson(i))
            t.health = F<float>(Vars(e), EV_HEALTH);
    }
    int k = button == 1 ? 2 : button == 2 ? 3 : zoom ? 1 : 0;
    t.shots[k]++;
    if (t.last[k] > 0 && now - t.last[k] < 5 && t.between[k].size() < 200)
        t.between[k].push_back(now - t.last[k]);
    t.last[k] = now;
}

static void WtHit(int i, int d, void* victim, float damage)
{
    if (i < 1 || i > 64 || g_wt[i].def != d || damage <= 0)
        return;
    int group = 0;
    void* e = CgPerson(i);
    bool head = e && CgAimed(e, &group) == victim && group == 1;
    g_wt[i].hits[CgIsZombie(victim)][head].Add(damage);
}

// a beam's or a blast's, by what the victim lost
static void WtOwn(void* owner, void* victim, float lost)
{
    int i = owner ? CwIndex(owner) : 0;
    if (i >= 1 && i < 65 && g_wt[i].def >= 0 && lost > 0 && (F<int>(Vars(victim), EV_FLAGS) & (FL_CLIENT | FL_MONSTER)))
        g_wt[i].own[CgIsZombie(victim)].Add(lost);
}

static void WtFrame(void* e, int i, unsigned char* w)
{
    WtPlayer& t = g_wt[i];
    float now = Now();
    if (t.def < 0 || (now >= t.start && now < t.start + WT_EVERY && g_cgPlayers[i].def == t.def))
        return;
    if (t.def < (int)g_cgDefs.size() && now >= t.start)
    {
        const CgDef& g = g_cgDefs[t.def];
        std::string s;
        static const char* const names[] = { "", " through the scope", " of the right button", " of the special" };
        for (int k = 0; k < 4; k++)
            if (t.shots[k])
            {
                char b[96];
                std::sort(t.between[k].begin(), t.between[k].end());
                sprintf_s(b, "%s%d shots%s", s.empty() ? "" : ", ", t.shots[k], names[k]);
                s += b;
                if (t.between[k].size() > 1)
                {
                    sprintf_s(b, " (one each %.3f s)", t.between[k][t.between[k].size() / 2]);
                    s += b;
                }
            }
        static const char* const whom[2][2] = { { "people", "people's heads" }, { "zombies", "zombies' heads" } };
        for (int z = 0; z < 2; z++)
            for (int h = 0; h < 2; h++)
                if (t.hits[z][h].n)
                    s += std::string("; ") + whom[z][h] + " " + t.hits[z][h].Text();
        for (int z = 0; z < 2; z++)
            if (t.own[z].n)
                s += std::string("; health its own shots took from ") + whom[z][0] + " " + t.own[z].Text();
        char b[160];
        CgTag* tag = w && g_cgPlayers[i].def == t.def ? CgTagOf(CgEdict(w)) : nullptr;
        sprintf_s(b, "; kills %d; its owner's health %.0f -> %.0f; magazine %d, reserve %d, second ammunition %d, balance %s", t.kills, t.health, F<float>(Vars(e), EV_HEALTH),
                  g_cgPlayers[i].clip, g_cgPlayers[i].reserve, tag ? tag->rounds : -1, g_wbOn ? "on" : "off");
        Log("weapon test: the %s (%s), %.0f s in mode %d: %s%s", g.base.name.c_str(), g.base.id.c_str(), now - t.start, GameMode(), s.c_str(), b);
    }
    t = WtPlayer();
}
