// ---------------------------------------------------------------- the economy of the zombie modes (the room option economy)
// Discord (AnimanMP, accepted by the user): money that counts in the zombie modes, so that the strongest weapons are
// earned. Off unless the room turns it on ("economy": the starting money).
// The game gives everyone the most money there ($32,000 at every spawn and every purchase): those modes' rules answer
// yes to vfunc 0xb0 ("buying is free") and AddAccount (0x114b0560, thiscall player, amount, silent) then sets the top
// instead of adding. Still, every purchase compares the price with the money and ends in AddAccount(-price). So:
//  - each player has a wallet here: the starting money, then what it earns, up to economyLimit. It lasts the whole match.
//  - AddAccount is hooked: a purchase takes its price from the wallet; what the game gives is ignored.
//  - every frame the player's money is put back to the wallet's (getter 0x114b76d0, setter 0x114cce40: the HUD and the
//    buy menu follow, UpdateClientData sends it when it changes).
//  - the bots pay too: classic_economy.inl picks what their wallet pays (EcoMoney points at it here).
// Earned (x economyRewards %): humans, ZE_DAMAGE_PAY for every ZE_DAMAGE_STEP of damage to zombies and ZE_KILL a zombie
// killed, more or less by the weapon that did it (ZeKillPay: as in Counter-Strike, what's harder to kill with pays more), and ZE_ASSIST
// whoever had taken ZE_ASSIST_PART of its health or more (Discord, 2026-12-31); zombies, ZE_INFECT a human infected or killed; and at the round's end ZE_WIN the winning side, ZE_LOSE the other.
static const DWORD MP_ADD_ACCOUNT = 0x114b0560, MP_ZE_GET_MONEY = 0x114b76d0, MP_ZE_SET_MONEY = 0x114cce40;
static const int ZE_DAMAGE_STEP = 250, ZE_DAMAGE_PAY = 50, ZE_KILL = 500, ZE_ASSIST = 200, ZE_INFECT = 700, ZE_WIN = 2500, ZE_LOSE = 1200;
static const float ZE_ASSIST_PART = 0.2f;
static const int ZE_WEAPON_PRICE = 400; // (economyBuys counts what costs this or more: weapons and armour, not ammunition nor grenades)
static const int ZE_PURCHASE_MAX = 30000; // (a bigger "purchase" is the game emptying the account before a new life)

struct ZeWallet
{
    int money = 0;
    float damage = 0; // to zombies, not paid yet
    bool zombie = false, alive = false;
    void* lastHit = nullptr; // the zombie that hit it last, and when
    float lastHitAt = -100;
    int earned = 0; // since it was last told
    int bought = 0; // this round
    std::vector<std::pair<void*, float>> hurt; // a zombie: who has damaged it in this life, and how much
};
static std::unordered_map<void*, ZeWallet> g_zeWallets; // by edict
typedef void(__fastcall* ZeAddFn)(void* player, void* edx, int amount, int silent);
static ZeAddFn g_zeAdd;

static void* DetourCdecl(unsigned char* fn, int len, void* hook);
static void ChatTell(void* player, const std::string& line);

static bool ZeMode()
{
    static const int modes[] = { 8, 9, 14, 24, 29, 35, 36, 43, 44, 45, 54, 58 }; // (= the server's EconomyMode)
    int mode = GameMode();
    for (int m : modes)
        if (m == mode)
            return true;
    return false;
}

static bool ZeOn() { return g_roomOpts.economy > 0 && g_zeAdd && ZeMode(); }

static ZeWallet& ZeWalletOf(void* e)
{
    auto it = g_zeWallets.find(e);
    if (it != g_zeWallets.end())
        return it->second;
    ZeWallet& w = g_zeWallets[e];
    w.money = g_roomOpts.economy;
    return w;
}

// classic_economy.inl: where a bot's money is
static bool ZeSpent(const ZeWallet& w) { return g_roomOpts.economyBuys > 0 && w.bought >= g_roomOpts.economyBuys; } // no more purchases this round

static int* ZeMoney(void* e)
{
    static int none;
    if (!ZeOn())
        return nullptr;
    ZeWallet& w = ZeWalletOf(e);
    return ZeSpent(w) ? &(none = 0) : &w.money;
}

static int WbGroupHeld(void* e); // weapon_balance.inl: type * 10 + 1 for slow guns, 0 when it isn't known
static int ZeKillPay(void* by)
{
    int group = WbGroupHeld(by);
    switch (group / 10)
    {
    case 1: return 750;  // pistols
    case 2:
    case 3: return 600;  // shotguns, submachine guns
    case 4: return group == 41 ? 400 : ZE_KILL; // snipers, rifles
    case 5: return 400;  // machine guns
    case 6: return 300;  // special weapons
    case 11: return 1500; // melee
    }
    return ZE_KILL;
}

static void ZeEarn(void* e, int amount)
{
    ZeWallet& w = ZeWalletOf(e);
    int was = w.money;
    w.money = (std::min)(g_roomOpts.economyLimit, w.money + amount * g_roomOpts.economyRewards / 100);
    w.earned += (std::max)(0, w.money - was);
}

static void* ZeEdictOf(void* player)
{
    unsigned char* pev = player && Readable((unsigned char*)player + 8, 4) ? *(unsigned char**)((unsigned char*)player + 8) : nullptr;
    return pev && Readable(pev + EV_CONTAINING_ENTITY, 4) ? *(void**)(pev + EV_CONTAINING_ENTITY) : nullptr;
}

// (the game sees no money until the next round: every way to buy ends there)
static void ZeBought(void* e, ZeWallet& w)
{
    w.bought++;
    if (ZeSpent(w) && !(F<int>(Vars(e), EV_FLAGS) & FL_FAKECLIENT))
        ChatTell(e, "Economy: that was your last purchase this round. Your $" + std::to_string(w.money) + " are back in the next one.");
}

static void __fastcall HookedZeAdd(void* player, void* edx, int amount, int silent)
{
    __try
    {
        if (amount < 0 && amount > -ZE_PURCHASE_MAX && ZeOn())
            if (void* e = ZeEdictOf(player))
            {
                ZeWallet& w = ZeWalletOf(e);
                w.money = (std::max)(0, w.money + amount);
                if (-amount >= ZE_WEAPON_PRICE)
                    ZeBought(e, w);
                static int reports = 0;
                if (reports++ < 60)
                    Log("zombie economy: '%s' pays $%d, $%d left", String(F<int>(Vars(e), EV_NETNAME)), -amount, w.money);
            }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
    g_zeAdd(player, edx, amount, silent); // (the frame puts the wallet's money back)
}

// weapon_balance.inl's TakeDamage hook, after the game took the health
static void ZeOnDamage(void* victimPev, void* attackerPev, float before)
{
    if (!attackerPev || !Readable(attackerPev, EV_CONTAINING_ENTITY + 4) || before <= 0)
        return;
    void* victim = *(void**)((unsigned char*)victimPev + EV_CONTAINING_ENTITY);
    void* by = *(void**)((unsigned char*)attackerPev + EV_CONTAINING_ENTITY);
    if (!victim || !by || victim == by || !(F<int>(Vars(victim), EV_FLAGS) & FL_CLIENT) || !(F<int>(Vars(by), EV_FLAGS) & FL_CLIENT))
        return;
    bool zombie = HoZombie(victim), byZombie = HoZombie(by);
    if (byZombie && !zombie)
    {
        ZeWallet& w = ZeWalletOf(victim);
        w.lastHit = by, w.lastHitAt = Now(); // paid when it turns or dies (ZeFrame)
        return;
    }
    if (byZombie || !zombie)
        return;
    float after = (std::max)(0.0f, F<float>(Vars(victim), EV_HEALTH));
    ZeWallet& w = ZeWalletOf(by);
    const float did = (std::max)(0.0f, before - after);
    w.damage += did;
    auto& hurt = ZeWalletOf(victim).hurt;
    auto mine = std::find_if(hurt.begin(), hurt.end(), [&](const std::pair<void*, float>& h) { return h.first == by; });
    if (mine == hurt.end())
        hurt.push_back({ by, did });
    else
        mine->second += did;
    int steps = (int)(w.damage / ZE_DAMAGE_STEP);
    if (steps > 0)
    {
        w.damage -= steps * (float)ZE_DAMAGE_STEP;
        ZeEarn(by, steps * ZE_DAMAGE_PAY);
    }
    if (after > 0)
        return;
    ZeEarn(by, ZeKillPay(by));
    float all = 0;
    for (auto& h : hurt)
        all += h.second;
    for (auto& h : hurt)
        if (h.first != by && h.second >= all * ZE_ASSIST_PART && g_zeWallets.count(h.first))
            ZeEarn(h.first, ZE_ASSIST);
    hurt.clear();
}

static void SafeZeOnDamage(void* victimPev, void* attackerPev, float before)
{
    __try
    {
        ZeOnDamage(victimPev, attackerPev, before);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

// round_end.inl: the side that won, 1 the zombies, 2 the humans, 0 nobody
static void ZeRoundEnd(int winner)
{
    if (!ZeOn())
        return;
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        if (!(F<int>(Vars(e), EV_FLAGS) & FL_CLIENT) || !PrivateOf(e))
            return;
        int side = HoZombie(e) ? 1 : 2;
        ZeEarn(e, winner && side == winner ? ZE_WIN : ZE_LOSE);
        ZeWallet& w = ZeWalletOf(e);
        if (!(F<int>(Vars(e), EV_FLAGS) & FL_FAKECLIENT))
            ChatTell(e, "Economy: you earned $" + std::to_string(w.earned) + " this round. You have $" + std::to_string(w.money) +
                (w.money >= g_roomOpts.economyLimit ? " (the limit)." : "."));
        w.earned = 0, w.bought = 0;
    });
}

static void ZeFrame()
{
    if (g_roomOpts.economy <= 0 || !ZeMode() || !g_FindEntityInSphere)
    {
        g_zeWallets.clear();
        return;
    }
    static DWORD done = 0;
    if (done != g_mpDelta + 1)
    {
        done = g_mpDelta + 1;
        g_zeAdd = nullptr;
        static const unsigned char code[] = { 0x55, 0x8b, 0xec, 0x53, 0x56 }; // push ebp; mov ebp, esp; push ebx; push esi
        unsigned char* fn = (unsigned char*)(MP_ADD_ACCOUNT + g_mpDelta);
        if (Readable(fn, sizeof(code)) && !memcmp(fn, code, sizeof(code)))
            g_zeAdd = (ZeAddFn)DetourCdecl(fn, sizeof(code), (void*)HookedZeAdd);
        Log("zombie economy: %s, $%d at the start, $%d at most, rewards %d%%", g_zeAdd ? "on" : "NOT hooked (unexpected code)",
            g_roomOpts.economy, g_roomOpts.economyLimit, g_roomOpts.economyRewards);
    }
    if (!g_zeAdd)
        return;
    static int level = -1;
    if (level != g_nav.level)
        level = g_nav.level, g_zeWallets.clear();
    typedef int(__thiscall * GetFn)(void*);
    typedef void(__thiscall * SetFn)(void*, int);
    GetFn get = (GetFn)(MP_ZE_GET_MONEY + g_mpDelta);
    SetFn set = (SetFn)(MP_ZE_SET_MONEY + g_mpDelta);
    float now = Now();
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        if (!(F<int>(Vars(e), EV_FLAGS) & FL_CLIENT))
            return;
        void* p = PrivateOf(e);
        if (!p || !Readable(p, 0x2170))
            return;
        bool fresh = !g_zeWallets.count(e);
        ZeWallet& w = ZeWalletOf(e);
        if (fresh && !(F<int>(Vars(e), EV_FLAGS) & FL_FAKECLIENT))
            ChatTell(e, "Economy: weapons cost money in this room. You start with $" + std::to_string(w.money) +
                ": damage, kills, infections and rounds pay." +
                (g_roomOpts.economyBuys ? " You can buy " + std::to_string(g_roomOpts.economyBuys) + " a round." : ""));
        bool zombie = HoZombie(e), alive = Alive(e);
        if (w.alive && !w.zombie && (zombie || !alive) && w.lastHit && now - w.lastHitAt < 1.5f && now >= w.lastHitAt &&
            g_zeWallets.count(w.lastHit))
        {
            void* by = w.lastHit;
            w.lastHit = nullptr;
            ZeEarn(by, ZE_INFECT); // (already in the map: no rehash under `w`)
        }
        if (!w.hurt.empty() && (!alive || !zombie || !w.alive))
            w.hurt.clear();
        w.zombie = zombie, w.alive = alive;
        int shown = ZeSpent(w) ? 0 : w.money;
        if (get(p) != shown)
            set(p, shown);
    });
}

static void SafeZeFrame()
{
    __try
    {
        ZeFrame();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        static int faults = 0;
        if (faults++ < 5)
            Log("zombie economy: exception 0x%08lX (ignored)", GetExceptionCode());
    }
}
