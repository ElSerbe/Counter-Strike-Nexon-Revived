// ---------------------------------------------------------------- the bots' random weapons: mostly ones the map has seen
// The game stops at the start of each round with bots (#220, #244). It loads a weapon's models and sounds when somebody first has
// it on a map, right there, up to half a second each; and 31 bots with random weapons bought up to 93 different ones a round. In a log of
// 32,000 purchases, none of the 22,478 of weapons already seen on the map came with a stall; all came with new ones.
// So a random pick is one of those already seen, but for a few new ones: some to begin with, then one every few seconds, a
// handful a round. And one bot's purchase brings one new weapon, not three: its primary, pistol and knife load in the same
// frame, a single stop as long as the three together. Weapons the room chose for a bot aren't touched.
static const double SEEN_START = 30, SEEN_MOST = 9, SEEN_EVERY = 5000; // new ones a map begins with, the most saved up, ms for one more
static const size_t SEEN_ENOUGH = 4; // fewer to choose from than this: a new one, so not everybody has the same
static std::set<int> g_seenWeapons;
static int g_seenLevel = -1;
static double g_seenNew = 0;
static ULONGLONG g_seenAt = 0;
static ULONGLONG g_seenLast = 0; // when the last new one was picked
static const ULONGLONG SEEN_APART = 40; // ms: picks closer than this are the same purchase

static void SeenTick()
{
    ULONGLONG ms = GetTickCount64();
    if (g_seenLevel != g_nav.level)
    {
        g_seenLevel = g_nav.level;
        g_seenWeapons.clear();
        g_seenNew = SEEN_START;
    }
    else if (g_seenNew < SEEN_MOST)
        g_seenNew = (std::min)(SEEN_MOST, g_seenNew + (ms - g_seenAt) / SEEN_EVERY);
    g_seenAt = ms;
}

// somebody buys it
static void SeenWeapon(int item)
{
    SeenTick();
    if (item > 0)
        g_seenWeapons.insert(item);
}

// one of the list (never empty) at random
static int SeenPick(const std::vector<int>& ok)
{
    SeenTick();
    int id = ok[rand() % ok.size()];
    if (id <= 0 || g_seenWeapons.count(id))
        return id;
    if (g_seenNew < 1 || GetTickCount64() - g_seenLast < SEEN_APART)
    {
        std::vector<int> seen;
        for (int x : ok)
            if (x <= 0 || g_seenWeapons.count(x))
                seen.push_back(x);
        if (seen.size() >= (std::min)(SEEN_ENOUGH, ok.size()))
            return seen[rand() % seen.size()];
    }
    g_seenNew = (std::max)(0.0, g_seenNew - 1);
    g_seenLast = GetTickCount64();
    g_seenWeapons.insert(id);
    return id;
}
