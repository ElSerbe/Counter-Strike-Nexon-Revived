// ---------------------------------------------------------------- the bots' emotions (issue #175: "make the bots use emotes at times")
// A person's emotion key opens the emotion menu (menu state 15) and "menuselect N" plays emotion N of their character:
// ClientCommand 0x113ebc60 -> 0x113f1860 (cdecl player, N, check), the same function the game calls itself. It asks
// 0x114b2920 (thiscall player, N) whether the player may (alive, holding a weapon, not zoomed, not hidden, not a zombie
// in the zombie modes: "#CSO_Dont_Zombie_Emotion"...), takes the character's emotion table ((DAT_121d3ec4 +0x1f8)
// vfunc 0xb0 with the class item, CBasePlayer +0xcd4; table[0] = how many), plays it (0x113f1900: the sequence, the
// weapon put away, CBasePlayer +0x2f74 = 1). It lasts until a key is pressed: PreThink 0x114c5f20 ends it (0x114d60f0,
// thiscall player, 1) on any button but the four movement keys, and on those after a moment.
// botassist's bots do one now and then, as a person would, when nothing is going on around them:
//   - a round won: some of the winners celebrate a moment after the round ends;
//   - quiet: no enemy (player of the other team or monster) in sight for a while, standing around.
// While it lasts the bot presses nothing and stands still (applied last, over every mode's driving); then it ends it
// with the game's function and goes on. Off: botassist.ini [BotAssist] Emotions=0. Not in the modes that play
// emotions their own way (Zombie Tag) or where the bots aren't players of a character (All Star, Beast, Partner).
static const DWORD MP_EMOTION_PLAY = 0x113f1860, MP_EMOTION_END = 0x114d60f0;
static const int PL_EMOTING = 0x2f74;

struct BotEmote
{
    float until = 0;      // playing one until then
    float startAt = 0;    // a round won: starts then
    float quietSince = -1; // nobody hostile in sight since then
    float nextLook = 0;
    float nextQuiet = 0;  // no quiet emotion before then
    int level = -1;
};
static std::map<void*, BotEmote> g_botEmotes;

static bool BotEmoteModeOk()
{
    int gm = GameMode();
    return gm != 49 && gm != 37 && gm != 40 && gm != 27 && gm != 50;
}

static bool BotEmoteHostileInSight(void* bot)
{
    int team = TeamOf(bot);
    V3 eye = Eye(bot);
    bool seen = false;
    ForEntitiesNear(Origin(bot), 2000.0f, [&](void* e) {
        if (seen || e == bot)
            return;
        unsigned char* v = Vars(e);
        int f = F<int>(v, EV_FLAGS);
        bool hostile = false;
        if (f & FL_CLIENT)
        {
            int t = TeamOf(e);
            hostile = Alive(e) && t != team && (t == 1 || t == 2);
        }
        else if (f & FL_MONSTER)
            hostile = F<float>(v, EV_HEALTH) > 0 && F<float>(v, EV_TAKEDAMAGE) > 0 && !F<int>(v, EV_DEADFLAG);
        if (hostile && CanSee(bot, eye, e))
            seen = true;
    });
    return seen;
}

static bool BotEmotePlay(void* bot, const char* why)
{
    unsigned char* p = (unsigned char*)PrivateOf(bot);
    if (!p)
        return false;
    typedef int(__cdecl * PlayFn)(void* player, int n, int check);
    typedef int*(__thiscall * TableFn)(void* self, int classItem);
    __try
    {
        void* mgr = *(void**)(*(unsigned char**)(0x121d3ec4 + g_mpDelta) + 0x1f8);
        int* table = mgr ? ((TableFn)(*(void***)mgr)[0xb0 / 4])(mgr, *(int*)(p + 0xcd4)) : nullptr;
        int count = table ? table[0] : 0;
        static int reports = 0;
        if (count < 1 || count > 40)
        {
            if (reports++ < 10)
                Log("emotions: '%s' (character %d) has no emotions (%d)", String(F<int>(Vars(bot), EV_NETNAME)), *(int*)(p + 0xcd4), count);
            return false;
        }
        int n = 1 + rand() % count;
        int ok = ((PlayFn)(MP_EMOTION_PLAY + g_mpDelta))(p, n, 1);
        if (reports++ < 40)
            Log("emotions: '%s' %s: emotion %d of %d %s", String(F<int>(Vars(bot), EV_NETNAME)), why, n, count,
                ok && p[PL_EMOTING] ? "plays" : "refused by the game");
        return ok && p[PL_EMOTING];
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        static int faults = 0;
        if (faults++ < 5)
            Log("emotions: exception 0x%08lX", GetExceptionCode());
        return false;
    }
}

static void BotEmoteEnd(void* bot)
{
    unsigned char* p = (unsigned char*)PrivateOf(bot);
    if (!p)
        return;
    __try
    {
        if (p[PL_EMOTING])
        {
            typedef void(__thiscall * EndFn)(void*, char);
            ((EndFn)(MP_EMOTION_END + g_mpDelta))(p, 1);
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

// round_end.inl: a round ended with that status (1 the CTs won, 2 the Terrorists)
static void BotEmoteRoundEnd(int status)
{
    if (!cfg.enabled || !cfg.emotions || !BotEmoteModeOk() || (status != 1 && status != 2))
        return;
    int winners = status == 1 ? 2 : 1;
    float now = Now();
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        int f = F<int>(Vars(e), EV_FLAGS);
        if ((f & FL_CLIENT) && (f & FL_FAKECLIENT) && Alive(e) && TeamOf(e) == winners && Rnd() < 0.45f)
            g_botEmotes[e].startAt = now + 0.4f + Rnd() * 1.8f;
    });
}

// last in HookedRunPlayerMove: plays, holds or ends the bot's emotion; true while it plays (the bot stays still)
static bool BotEmoteStep(void* bot)
{
    if (!cfg.enabled || !cfg.emotions || !BotEmoteModeOk())
        return false;
    BotEmote& b = g_botEmotes[bot];
    float now = Now();
    if (b.level != g_nav.level || now + 5.0f < b.until)
    {
        b = BotEmote();
        b.level = g_nav.level;
        b.nextQuiet = now + 20.0f + Rnd() * 40.0f;
    }
    unsigned char* p = (unsigned char*)PrivateOf(bot);
    bool emoting = p && p[PL_EMOTING];
    if (b.until > 0)
    {
        if (!Alive(bot))
        {
            b.until = 0;
            return false;
        }
        if (now < b.until && emoting)
        {
            // an enemy turning up ends it at once
            if (now >= b.nextLook)
            {
                b.nextLook = now + 0.3f;
                if (BotEmoteHostileInSight(bot))
                    b.until = now;
            }
            if (now < b.until)
                return true;
        }
        b.until = 0;
        BotEmoteEnd(bot);
        return false;
    }
    if (!Alive(bot) || !(F<int>(Vars(bot), EV_FLAGS) & 0x200)) // FL_ONGROUND
        return false;
    if (b.startAt > 0 && now >= b.startAt)
    {
        b.startAt = 0;
        if (BotEmotePlay(bot, "celebrates the round"))
            b.until = now + 2.5f + Rnd() * 2.5f;
        return b.until > 0;
    }
    if (now < b.nextLook)
        return false;
    b.nextLook = now + 1.0f;
    if (BotEmoteHostileInSight(bot))
    {
        b.quietSince = -1;
        return false;
    }
    if (b.quietSince < 0)
        b.quietSince = now;
    float speed = Len2D(Vec((float*)(Vars(bot) + EV_VELOCITY)));
    if (now - b.quietSince < 8.0f || now < b.nextQuiet || speed > 120.0f || Rnd() > 0.04f)
        return false;
    b.nextQuiet = now + 45.0f + Rnd() * 75.0f;
    if (BotEmotePlay(bot, "has a quiet moment"))
        b.until = now + 2.5f + Rnd() * 3.5f;
    return b.until > 0;
}
