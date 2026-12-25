// ---------------------------------------------------------------- what the AI players' money pays in the scenario modes
// Zombie Scenario (15), Human Scenario (17) and Zombie Disaster Zone (59) are played with money: $7500 to begin, more for each
// monster. An AI player drew a weapon of its filter (or any of the game's) without looking at the price, so with one of $9000 it
// tried four times and stayed with the gun the mode gives; and each try bought a random pistol first, until not even a weapon of
// $6000 was within reach, nor its melee weapon (a player's report, #326). Now, with the prices the buy menu shows:
//  - a primary weapon among those of its list that the money pays; then its melee weapon, then a pistol with what's left. What the
//    player chose for it goes before what is drawn at random;
//  - when none of its own is within reach it saves: nothing random is bought, and of its own only what costs a third of the money or
//    less. It buys as soon as it has enough and stands where one can buy, or in the next round;
//  - the game's own bot spent $1600 on ammunition and a vest before that: it waits for the weapon now, and they come with what's left;
//  - who comes alive to a new round with one of its own weapons keeps it, instead of paying for another each round.

struct ScPurse
{
    int level = -1, before = 0; // the money before the first try of this life
    float look = 0;             // when to look again whether it can pay what it saves for
    bool saving = false;
};
static std::unordered_map<void*, ScPurse> g_scPurses;

static bool g_scBuying = false; // botassist's own purchase is under way

static ScPurse& ScPurseOf(void* bot)
{
    ScPurse& p = g_scPurses[bot];
    if (p.level != g_nav.level)
    {
        p = ScPurse();
        p.level = g_nav.level;
    }
    return p;
}

static int* ScMoney(void* bot)
{
    int m = GameMode();
    if (m != 15 && m != 17 && m != 59)
        return nullptr;
    EcoLoad();
    unsigned char* pl = (unsigned char*)PrivateOf(bot);
    return pl && Readable(pl + 0xca8, 4) ? (int*)(pl + 0xca8) : nullptr;
}

// it carries that weapon in that slot: "weapon_skull4" and "models/p_skull4.mdl"
static bool ScCarries(void* bot, int slot, int item)
{
    auto it = cfg.weaponModel.find(item);
    std::string cls = SlotClass(bot, slot);
    if (it == cfg.weaponModel.end() || cls.size() < 8)
        return false;
    std::string name = cls.substr(7);
    const std::string& model = it->second;
    size_t at = model.find("p_");
    return at != std::string::npos && !model.compare(at + 2, std::string::npos, name + ".mdl");
}

// the drawn weapon if the money pays it, else another one of the same list that it does. 0: none
template <class Allowed>
static int ScWithin(void* bot, int item, const std::vector<int>& list, int money, Allowed allowed)
{
    if (item <= 0 || EcoPrice(bot, item) <= money)
        return item;
    std::vector<int> can;
    const size_t n = list.size(), from = n ? ((size_t)rand() * 32768 + rand()) % n : 0;
    for (size_t k = 0; k < n && can.size() < 16; k++)
    {
        int x = list[(from + k) % n];
        int price = x > 0 && allowed(x) ? EcoPrice(bot, x) : -1;
        if (price >= 0 && price <= money)
            can.push_back(x);
    }
    return can.empty() ? 0 : SeenPick(can);
}

// the three weapons of a purchase, as UpdateBuying drew them (0: nothing, below 0: None). first: the first try of this life.
// Returns false when the primary weapon it has stays (nothing to check afterwards)
template <class Allowed>
static bool ScFit(void* bot, MatchBot* rb, bool first, int& primary, int& secondary, int& melee, Allowed gunOk, Allowed meleeOk)
{
    int* purse = ScMoney(bot);
    if (!purse)
        return true;
    static const std::vector<int> none;
    ScPurse& s = ScPurseOf(bot);
    const bool ownP = rb && (rb->primary > 0 || !rb->allowPrimary.empty()), ownS = rb && (rb->secondary > 0 || !rb->allowSecondary.empty()),
               ownM = rb && (rb->melee > 0 || !rb->allowMelee.empty());
    const int had = *purse, drawn[3] = { primary, secondary, melee };
    int left = had;
    if (first)
        s.before = had;
    else if (had != s.before)
        secondary = secondary > 0 ? 0 : secondary, melee = 0; // (they came with the first try)
    s.saving = false;
    bool keeps = false;
    auto pay = [&](int item) { left -= item > 0 ? (std::max)(0, EcoPrice(bot, item)) : 0; };
    if (primary > 0 && ownP && first)
    {
        keeps = rb->primary > 0 && ScCarries(bot, 1, rb->primary);
        for (int x : rb->allowPrimary)
            keeps = keeps || (rb->primary <= 0 && x > 0 && ScCarries(bot, 1, x));
        if (keeps)
            primary = 0;
    }
    if (primary > 0)
    {
        primary = ScWithin(bot, primary, !ownP ? cfg.primaries : rb->primary > 0 ? none : rb->allowPrimary, left, gunOk);
        s.saving = !primary && ownP;
        pay(primary);
    }
    if (melee > 0)
    {
        if (ownM && ScCarries(bot, 3, melee))
            melee = 0;
        melee = ScWithin(bot, melee, !ownM ? (s.saving ? none : cfg.melees) : rb->melee > 0 ? none : rb->allowMelee, s.saving ? left / 3 : left, meleeOk);
        pay(melee);
    }
    if (secondary > 0)
    {
        if (ScCarries(bot, 2, secondary) || (s.saving && !ownS))
            secondary = 0;
        secondary = ScWithin(bot, secondary, !ownS ? cfg.pistols : rb->secondary > 0 ? none : rb->allowSecondary, s.saving ? left / 3 : left, gunOk);
        pay(secondary);
    }
    static int reports = 0;
    if (reports++ < 60)
        Log("scenario buys: '%s' has $%d%s: %d ($%d), %d, %d instead of %d ($%d), %d, %d%s", String(F<int>(Vars(bot), EV_NETNAME)), had,
            first ? "" : " (again)", primary, primary > 0 ? EcoPrice(bot, primary) : 0, secondary, melee, drawn[0],
            drawn[0] > 0 ? EcoPrice(bot, drawn[0]) : 0, drawn[1], drawn[2], keeps ? ", keeps its weapon" : s.saving ? ", saves" : "");
    s.look = Now() + 5.0f;
    return primary > 0;
}

static bool ScSaving(void* bot)
{
    return ScMoney(bot) && ScPurseOf(bot).saving;
}

// saving, with the money already, where one can buy: now
static bool ScCanPayNow(void* bot, MatchBot* rb)
{
    int* purse = ScMoney(bot);
    ScPurse& s = ScPurseOf(bot);
    if (!purse || !s.saving || !rb || Now() < s.look)
        return false;
    s.look = Now() + 5.0f;
    bool pays = rb->primary > 0 && EcoPrice(bot, rb->primary) <= *purse;
    for (int x : rb->allowPrimary)
        if (!pays && rb->primary <= 0 && x > 0)
        {
            int price = EcoPrice(bot, x);
            pays = price >= 0 && price <= *purse;
        }
    return pays && InBuyZone(bot);
}

// what the game's own bot buys by itself besides weapons, dropped while its weapon isn't bought yet ($600 of ammunition for the gun it
// was about to throw away, $1000 for the vest), or while it saves (then the ammunition is for the gun it plays with)
static bool ScWaits(void* bot, BotState& st, MatchBot* rb, const char* cmd)
{
    static const char* const gear[] = { "vest", "vesthelm", "hegren", "flash", "sgren", "nvgs", "defuser", "primammo", "secammo" };
    if (!ScMoney(bot) || !rb || g_scBuying)
        return false;
    const bool pending = st.buyAt > 0, saving = ScPurseOf(bot).saving;
    if (!pending && !saving)
        return false;
    for (int i = 0; i < (pending ? 9 : 7); i++)
        if (!_stricmp(cmd, gear[i]))
            return true;
    return false;
}

// "At the start of every round the bots take their melee weapon out and hit with it for a while" (#326): Counter-Strike's good bots
// run with the knife while the round is young, 15 to 20 s in which nobody can have reached them (CCSBot +0x37dc, IsSafe 0x112fc8a0,
// used at 0x112f8cf0). The monsters are there from the first second, so where there are monsters there's no such time.
static void ScNoSafeTime(void* bot)
{
    int m = GameMode();
    if (m != 15 && m != 17 && m != 33 && m != 59)
        return;
    unsigned char* pl = (unsigned char*)PrivateOf(bot);
    if (!pl || !Readable(pl + 0x37dc, 4))
        return;
    float& safe = *(float*)(pl + 0x37dc);
    if (safe > 0 && safe < 60.0f)
    {
        static int reports = 0;
        if (reports++ < 3)
            Log("scenario: '%s' had %.0f s of running with the knife at the start of a round: none here", String(F<int>(Vars(bot), EV_NETNAME)), safe);
        safe = 0;
    }
}
