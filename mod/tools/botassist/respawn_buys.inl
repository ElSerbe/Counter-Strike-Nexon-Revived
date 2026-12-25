// Hidden (10), Battle Rush (25) and Zombie Union (11, 13; issue #329): a person's guns at each respawn (issue #218).
//
// The game's buy menu sends the person's saved loadout as "cl_prebuy item_<id> ... primammo secammo nvgs vesthelm"
// while the person is still dead, a moment before "respawn"/"rpn" (Hidden, 2026-12-14 report: four cl_prebuy while
// "alive 0", then the respawn). The game turns down a dead player's buys, so the person came back with the pistol
// alone, every life but the first after the warm-up. botassist keeps the last cl_prebuy list; a person alive for
// 2 s with no primary weapon and no purchase of their own in this life buys that list (in a buy zone for the purchase:
// the same way modes/zombie_union.inl buys a person's guns again in Zombie Union).
static const float RESPAWN_BUY_AFTER = 2.0f;

struct RespawnBuyer
{
    void* player = nullptr;
    bool alive = false, bought = false, done = false;
    int tries = 0;
    float spawnAt = 0;
    std::vector<std::string> prebuy; // the last cl_prebuy's words
};
static std::vector<RespawnBuyer> g_respawnBuyers;

static const float RESPAWN_BUY_AFTER_UNION = 0.7f; // (the zombies are all over the map)

static bool RespawnBuysMode(int m) { return m == MODE_HIDDEN || m == MODE_BR || UnionMode(m); }

static RespawnBuyer& RespawnBuyerOf(void* player)
{
    for (auto& r : g_respawnBuyers)
        if (r.player == player)
            return r;
    g_respawnBuyers.push_back(RespawnBuyer());
    g_respawnBuyers.back().player = player;
    return g_respawnBuyers.back();
}

static void RespawnBuysCommand(void* player, const std::string& c)
{
    if (!RespawnBuysMode(GameMode()) || !player || !IsHuman(player))
        return;
    RespawnBuyer& r = RespawnBuyerOf(player);
    if (c == "cl_prebuy")
    {
        std::vector<std::string> words;
        std::string all; // (the window of sets sends the whole list in quotes, as one word: only its first weapon was bought)
        for (int i = 1; i < 24; i++)
        {
            const char* a = g_CmdArgv(i);
            if (!a || !*a)
                break;
            all += std::string(a) + " ";
        }
        for (auto& ch : all)
            ch = (char)tolower(ch);
        for (size_t at = 0, end; (end = all.find(' ', at)) != std::string::npos && words.size() < 24; at = end + 1)
        {
            std::string w = all.substr(at, end - at);
            // only buy words (item_<id>, the ammo and armor ones): nothing else from the client is run again
            if (w.compare(0, 5, "item_") == 0 || w == "primammo" || w == "secammo" || w == "nvgs" || w == "vest" ||
                w == "vesthelm" || w == "defuser")
                words.push_back(w);
        }
        if (!words.empty())
            r.prebuy = words;
    }
    else if (c.compare(0, 5, "item_") == 0 && Alive(player) && !r.done)
        r.bought = true; // the person bought something in this life: left alone
}

static void RespawnBuysWatch()
{
    if (!RespawnBuysMode(GameMode()))
    {
        g_respawnBuyers.clear();
        return;
    }
    static float checkAt = 0;
    float now = Now();
    if (now < checkAt && checkAt - now < 1.0f)
        return;
    checkAt = now + 0.25f;
    for (auto& r : g_respawnBuyers)
    {
        void* e = r.player;
        bool alive = IsHuman(e) && Alive(e);
        if (alive && !r.alive)
        {
            r.spawnAt = now;
            r.bought = r.done = false;
            r.tries = 0;
        }
        r.alive = alive;
        if (!alive || r.bought || r.done || now - r.spawnAt < (UnionMode(GameMode()) ? RESPAWN_BUY_AFTER_UNION : RESPAWN_BUY_AFTER))
            continue;
        r.done = true;
        unsigned char* q = (unsigned char*)PrivateOf(e);
        if (!q || !Readable(q, 0x2170) || q[0x2166] || UnionHasPrimary(e))
            continue;
        if (GameMode() == MODE_HIDDEN && HdJoker(e))
            continue; // the Joker fights with its knife
        if (r.prebuy.empty())
            continue;
        std::string list;
        *(unsigned*)(q + 0xe84) |= 1; // in a buy zone for this purchase
        for (auto& w : r.prebuy)
        {
            FakeCommand(e, w.c_str());
            list += " " + w;
        }
        if (UnionMode(GameMode()) && !UnionHasPrimary(e) && ++r.tries < 4)
            r.done = r.bought = false, r.spawnAt = now; // (seen once in Zombie Union: bought, and not in its hands)
        static int told = 0;
        if (told++ < 100)
            Log("respawn buys (mode %d): the person spawned with no gun, the loadout came while dead: bought%s, primary now %d",
                GameMode(), list.c_str(), UnionHasPrimary(e) ? 1 : 0);
    }
}
