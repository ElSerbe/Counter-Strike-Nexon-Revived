// knife_fight: the modes with two sides or everybody for themselves (0-7), with the knife as the only weapon: a Knife match
// (the room's weapon type or arms restriction), or a bot with no gun or no round left. The game's AI keeps the distance it
// keeps with a gun and never gets to the enemy (a player's report, 2026-12-19, Original modes and Deathmatch). Here it
// runs at an enemy it sees, follows it round the corner for a few seconds and stabs (GgKnifeRun, modes/ground_guns.inl).
// With nobody about, the game's AI goes on with the round (the bomb, the hostages); in the deathmatches of a Knife match,
// where there's nothing else to do, the bot goes to the nearest enemy.
static const float KF_SEE = 2200.0f, KF_NEAR = 450.0f, KF_MEMORY = 4.0f, KF_KNIFE_AREA = 900.0f;
static const int KF_IN_USE = 32;
struct KfBot
{
    void* target = nullptr;
    V3 lastPos{};
    float seenAt = -100, scanAt = 0, huntAt = 0;
    bool seen = false;
    void* hunt = nullptr;
};
static std::map<void*, KfBot> g_kfBots;
static int g_kfLevel = -1;

static bool KfEnemy(void* bot, void* e, bool ffa)
{
    if (e == bot || !Alive(e) || OmSpares(bot, e)) // (other_goals.inl: a race, a prisoner...)
        return false;
    int t = TeamOf(e);
    return (t == 1 || t == 2) && (ffa || t != TeamOf(bot));
}

static bool KnifeFight(void* bot, BotState& st, float* aim, float& fwd, float& side, unsigned short& buttons)
{
    int mode = GameMode();
    if (mode < 0 || mode > 7 || CoopMode() || (buttons & KF_IN_USE))
        return false;
    bool room = KnifeRoom();
    if (!room && GgGun(bot))
        return false;
    room |= OmHunts(); // (other_aim.inl: a mode where running out of rounds is part of it)
    float now = Now();
    if (g_kfLevel != g_nav.level)
    {
        g_kfLevel = g_nav.level;
        g_kfBots.clear();
    }
    GgBot* gb = nullptr;
    if (!GgBegin(bot, st, gb, now))
        return false;
    if (!room && now - gb->bornAt < 5.0f)
        return false; // (it hasn't bought yet)
    KfBot& k = g_kfBots[bot];
    bool ffa = mode == 1 || mode == 4, newLife = now - gb->bornAt < 0.1f;
    if (newLife || k.seenAt > now || k.scanAt > now + 2.0f || k.huntAt > now + 10.0f)
        k = KfBot();
    V3 me = Origin(bot), eye = Eye(bot);
    if (k.target && !KfEnemy(bot, k.target, ffa))
        k.target = nullptr, k.seen = false, k.seenAt = -100;
    if (now >= k.scanAt)
    {
        k.scanAt = now + 0.12f + Rnd() * 0.06f;
        std::vector<std::pair<float, void*>> about;
        PvpForPlayers(me, KF_SEE, [&](void* e) {
            if (!KfEnemy(bot, e, ffa))
                return;
            V3 to = Origin(e) - me;
            float d = Len(to);
            // in front of it, or close enough to hear; the one it has, all round
            if (e == k.target || d < KF_NEAR || fabsf(AngleDiff(YawOf(to), aim[1])) < 60.0f)
                about.push_back({ d - (e == k.target ? 150.0f : 0.0f), e });
        });
        std::sort(about.begin(), about.end());
        k.seen = false;
        for (size_t i = 0; i < about.size() && i < 5; i++) // (five sight lines at most)
            if (CanSee(bot, eye, about[i].second))
            {
                k.target = about[i].second;
                k.seen = true;
                break;
            }
    }
    if (k.seen)
    {
        k.seenAt = now;
        k.lastPos = Origin(k.target);
    }
    // a bot out of rounds in an ordinary match doesn't cross half the map at a rifle: only who is near
    float d = k.target ? Len(k.lastPos - me) : 1e9f;
    bool chase = k.target && now - k.seenAt < KF_MEMORY && (room || d < KF_KNIFE_AREA);
    if (chase && !k.seen && d < 60.0f)
        chase = false, k.target = nullptr, k.seenAt = -100; // where it was last, and it isn't there
    V3 goal = k.lastPos;
    void* enemy = chase ? k.target : nullptr;
    if (!chase)
    {
        if (!room || (mode != 1 && mode != 2 && mode != 4 && mode != 5))
            return false;
        if (now >= k.huntAt || !k.hunt || !KfEnemy(bot, k.hunt, ffa))
        {
            k.huntAt = now + 3.0f + Rnd() * 2.0f;
            k.hunt = nullptr;
            float best = 1e9f;
            PvpForPlayers(me, 1e6f, [&](void* e) {
                float l = Len(Origin(e) - me) * (0.8f + 0.4f * Rnd()); // (not everybody at the same one)
                if (KfEnemy(bot, e, ffa) && l < best)
                    best = l, k.hunt = e;
            });
        }
        if (!k.hunt)
            return false;
        goal = Origin(k.hunt);
    }
    float yaw = aim[1], pitch = aim[0], f = fwd, s = side;
    unsigned short bt = buttons;
    if (!GgKnifeRun(bot, st, *gb, me, now, goal, enemy, chase && k.seen, yaw, pitch, f, s, bt))
        return false;
    static int level = -1;
    if (level != g_nav.level)
    {
        level = g_nav.level;
        Log("knife fight: mode %d, %s", mode, room ? "a Knife match" : "a bot with no rounds left");
    }
    aim[0] = pitch < -89.0f ? -89.0f : pitch > 89.0f ? 89.0f : pitch;
    aim[1] = AngleDiff(yaw, 0.0f);
    fwd = f;
    side = s;
    buttons = bt;
    return true;
}
