// Classic economy for the bots (players' reports, 2026-12-15: "in the pistol round all the bots have assault rifles").
// Original (0), Original with bots (3) and the Official modes (6, 7) are played with money: a round starts with what
// the last one left (the first with $800). botassist's buys (UpdateBuying: the room's AI players' weapons, or random
// ones from botassist_weapons.txt) went through the game's internal-buy path (player +0x18b4), which doesn't charge:
// every bot had the weapon it drew in every round. Now, in those modes:
//  - before buying, the bot's money (player +0xca8) decides what it can have: the weapon it drew if the money is
//    enough (keeping $650 for a vest), else another one of the same list that it can pay (the room's weapon filter
//    too), else none (an eco or pistol round: it keeps its pistol). A pistol or melee weapon it can't pay isn't bought.
//  - then armor: vest and helmet ($1000) or the vest ($650) when the money is there.
//  - a moment later, what was bought is charged if the game didn't (money before - the prices).
// The prices are the game's own: g_pGameRules vfunc 0x400 (thiscall rules, player, InGameID: the price the buy menu
// shows and BuyWeapon compares, gun_fixes.inl), by the weapon's InGameID (botassist_weapons.txt's third number).
// botassist.ini [BotAssist] ClassicEconomy=0 turns it off.

static std::unordered_map<int, int> g_ecoInGame; // item id -> InGameID
static int g_ecoOn = -1;
static std::unordered_map<int, int> g_ecoCategory; // item id -> 1 pistol .. 11 melee

static void EcoLoad()
{
    if (g_ecoOn >= 0)
        return;
    char ini[MAX_PATH];
    snprintf(ini, sizeof(ini), "%sbotassist.ini", g_dir);
    g_ecoOn = GetPrivateProfileIntA("BotAssist", "ClassicEconomy", 1, ini) != 0;
    // The installer keeps the player's weapon list, and pre-1.1.87 lists
    // contain only item ID and category. Load current ID data first, then
    // let any updated player-list rows override it.
    for (const char* name : { "botassist_weapon_database.txt", "botassist_weapons.txt" })
    {
        char list[MAX_PATH];
        snprintf(list, sizeof(list), "%s%s", g_dir, name);
        if (FILE* f = fopen(list, "r"))
        {
            char line[256];
            int id, cat, ingame;
            while (fgets(line, sizeof(line), f))
                if (line[0] != ';' && sscanf(line, "%d %d %d", &id, &cat, &ingame) == 3 && ingame > 0)
                {
                    g_ecoInGame[id] = ingame;
                    g_ecoCategory[id] = cat;
                }
            fclose(f);
        }
    }
    Log("classic economy: %s, prices of %d weapons", g_ecoOn ? "on" : "off", (int)g_ecoInGame.size());
}

static bool EcoMode()
{
    int m = GameMode();
    if (!BombRoundsMode(m) && !ZeOn()) // (zombie_economy.inl: the rooms whose zombie mode has an economy)
        return false;
    EcoLoad();
    return g_ecoOn == 1 || ZeOn();
}

static int* EcoMoney(void* bot)
{
    if (int* wallet = ZeMoney(bot))
        return wallet;
    unsigned char* pl = (unsigned char*)PrivateOf(bot);
    return pl && Readable(pl + 0xca8, 4) ? (int*)(pl + 0xca8) : nullptr;
}

// the game's price of a weapon, -1 when it can't tell
static int EcoPrice(void* bot, int item)
{
    auto it = g_ecoInGame.find(item);
    if (it == g_ecoInGame.end())
        return -1;
    __try
    {
        void* rules = *(void**)(MP_GAMERULES + g_mpDelta);
        void* player = PrivateOf(bot);
        if (!rules || !player)
            return -1;
        typedef int(__fastcall * PriceFn)(void* self, void* edx, void* player, int inGameId);
        PriceFn fn = (PriceFn)(*(void***)rules)[0x400 / 4];
        int p = fn(rules, nullptr, player, it->second);
        return p >= 0 && p < 100000 ? p : -1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return -1;
    }
}

static int* EcoModeMoney(void* bot)
{
    return EcoMode() && !CoopMode() ? EcoMoney(bot) : nullptr;
}

static const int ECO_VEST = 650, ECO_VEST_HELMET = 1000;

// one bot's buy, from client_buy_open to client_buy_close (EcoBegin .. EcoEnd)
static struct
{
    void* bot = nullptr;
    float at = -1;
    int before = 0, budget = 0, cost = 0;
} g_eco;
struct EcoCharge
{
    float at;
    int before, cost;
};
static std::map<void*, EcoCharge> g_ecoCharges;

static void EcoBegin(void* bot)
{
    g_eco.bot = nullptr;
    int* money = EcoModeMoney(bot);
    if (!money)
        return;
    g_eco.bot = bot;
    g_eco.at = Now();
    g_eco.before = g_eco.budget = *money;
    g_eco.cost = 0;
}

static bool EcoActive(void* bot)
{
    return g_eco.bot == bot && g_eco.at == Now();
}

// BuyAs: a weapon the bot can't pay isn't bought (a vest's money is kept for weapons that cost something)
static bool EcoAllowBuy(void* bot, int item)
{
    if (!EcoActive(bot))
        return true;
    int price = EcoPrice(bot, item);
    if (price <= 0)
        return true; // (free, or the game can't tell: as before)
    if (price > g_eco.budget - ECO_VEST)
    {
        static int reports = 0;
        if (reports++ < 40)
            Log("classic economy: bot '%s' can't pay item %d ($%d of $%d)", String(F<int>(Vars(bot), EV_NETNAME)), item,
                price, g_eco.budget);
        return false;
    }
    g_eco.budget -= price;
    g_eco.cost += price;
    return true;
}

// the armor with what's left, and the charge in a moment (the game's internal buy may not have charged it)
static void EcoEnd(void* bot)
{
    if (!EcoActive(bot))
        return;
    float armor = F<float>(Vars(bot), EV_ARMORVALUE);
    if (armor < 50.0f)
    {
        if (g_eco.budget >= ECO_VEST_HELMET)
        {
            FakeCommand(bot, "item_28");
            g_eco.budget -= ECO_VEST_HELMET;
            g_eco.cost += ECO_VEST_HELMET;
        }
        else if (g_eco.budget >= ECO_VEST)
        {
            FakeCommand(bot, "item_27");
            g_eco.budget -= ECO_VEST;
            g_eco.cost += ECO_VEST;
        }
    }
    if (g_eco.cost > 0)
        g_ecoCharges[bot] = { Now() + 0.6f, g_eco.before, g_eco.cost };
    static int reports = 0;
    if (reports++ < 40)
        Log("classic economy: bot '%s' had $%d, buys $%d", String(F<int>(Vars(bot), EV_NETNAME)), g_eco.before, g_eco.cost);
    g_eco.bot = nullptr;
}

// UpdateBuying, each frame: charge what the game didn't
static void EcoSettle(void* bot)
{
    auto it = g_ecoCharges.find(bot);
    if (it == g_ecoCharges.end() || Now() < it->second.at)
        return;
    EcoCharge c = it->second;
    g_ecoCharges.erase(it);
    int* money = EcoMoney(bot);
    if (!money)
        return;
    int want = (std::max)(0, c.before - c.cost);
    static int reports = 0;
    if (*money > want)
    {
        if (reports++ < 40)
            Log("classic economy: bot '%s' charged $%d (money $%d -> $%d)", String(F<int>(Vars(bot), EV_NETNAME)),
                *money - want, *money, want);
        *money = want;
    }
}

// the room's loadout of a new life (UpdateBuying, before its weapons are dropped and bought): what the money pays.
// primary/secondary/melee as UpdateBuying keeps them (> 0 an item, 0 nothing, < 0 None); allow: the room's filter
static void EcoPlanLoadout(void* bot, int& primary, int& secondary, int& melee, const std::vector<int>& allow)
{
    int* money = EcoModeMoney(bot);
    if (!money)
        return;
    int m = *money, was[3] = { primary, secondary, melee };
    if (primary > 0)
    {
        int p = EcoPrice(bot, primary);
        if (p > m - ECO_VEST)
        {
            // another weapon of the same list the money pays (the dearest of a few drawn at random), or none
            const std::vector<int>& pool = !allow.empty() ? allow : cfg.primaries;
            int best = 0, bestPrice = -1;
            for (int tries = 0; tries < 40 && !pool.empty(); tries++)
            {
                int c = pool[rand() % pool.size()];
                if (c <= 0)
                    continue;
                int cp = EcoPrice(bot, c);
                if (cp >= 1000 && cp <= m - ECO_VEST && cp > bestPrice)
                    best = c, bestPrice = cp;
            }
            primary = best;
            p = bestPrice;
        }
        if (primary > 0 && p > 0)
            m -= p;
    }
    if (secondary > 0)
    {
        int p = EcoPrice(bot, secondary);
        if (p > 0 && p > m - ECO_VEST)
            secondary = 0; // keeps the pistol it has
        else if (p > 0)
            m -= p;
    }
    if (melee > 0)
    {
        int p = EcoPrice(bot, melee);
        if (p > 0 && p > m - ECO_VEST)
            melee = 0;
    }
    if (was[0] != primary || was[1] != secondary || was[2] != melee)
    {
        static int reports = 0;
        if (reports++ < 40)
            Log("classic economy: bot '%s' with $%d buys %d %d %d instead of %d %d %d", String(F<int>(Vars(bot), EV_NETNAME)),
                *money, primary, secondary, melee, was[0], was[1], was[2]);
    }
}

// a random primary (UpdateBuying without the room's AI players): one the money pays, else none
static int EcoPlanPrimary(void* bot, int primary)
{
    int none = 0, sec = 0;
    static const std::vector<int> any;
    EcoPlanLoadout(bot, primary, sec, none, any);
    return primary;
}
