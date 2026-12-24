// ---------------------------------------------------------------- what the AI players do to zombies (two room options)
// Many bots shooting at once kill whoever plays as a zombie in a moment where zombies have little health (Zombie 4: Darkness, about
// 3,000: ten bots with good weapons need less than half a second), and take most of the kills from the people on their side
// (players' complaints, 2026-12-24). The Extra Settings page has:
//   - botZombieDamage: the damage of the AI players' weapons to every zombie, in percent (100: all of it);
//   - zombieLast: how many seconds at least a *person* who plays as a zombie, with all their health, lasts against all the AI players
//     together (0: no limit). Each zombie has a store of damage it can take from bots: a quarter of its health at most, filled
//     again at the pace of the rest of it in those seconds; what goes over it does next to nothing. People's own shots aren't
//     limited, nor what the bots do to other bots.
static const float BD_STORE = 0.25f, BD_LEAST = 1.0f; // of the health; what a hit always does (it's still felt)

struct BdStore
{
    void* who = nullptr;
    float left = 0, at = 0;
    double asked = 0, done = 0; // this match, for the log
};
static BdStore g_bdStore[65];
static float g_bdTold = 0;

static bool BdPersonZombies(int mode) // the modes where people play as zombies (roomoptions.cpp ZombieHealthMode)
{
    static const int modes[] = { 8, 9, 14, 20, 24, 29, 32, 35, 36, 43, 44, 45, 46, 47, 54, 56, 58 };
    for (int m : modes)
        if (m == mode)
            return true;
    return false;
}

static float BdLimit(void* self, void* attacker, float damage)
{
    int percent = g_roomOpts.botZombieDamage, last = g_roomOpts.zombieLast;
    if (damage <= 0 || (percent == 100 && !last) || !attacker || !Readable(attacker, EV_CONTAINING_ENTITY + 4))
        return damage;
    unsigned char* victim = (unsigned char*)self;
    unsigned char* vpev = Readable(victim + 8, 4) ? *(unsigned char**)(victim + 8) : nullptr;
    if (!vpev || !Readable(vpev, EV_CONTAINING_ENTITY + 4))
        return damage;
    bool client = (F<int>(vpev, EV_FLAGS) & FL_CLIENT) != 0;
    if (client ? !(Readable(victim + 0x2166, 1) && victim[0x2166]) : !((F<int>(vpev, EV_FLAGS) & FL_MONSTER) && WbZombieMonsterMode()))
        return damage;
    void* aed = *(void**)((unsigned char*)attacker + EV_CONTAINING_ENTITY);
    if (!aed || *(int*)aed || !(F<int>(Vars(aed), EV_FLAGS) & FL_CLIENT) || IsHuman(aed))
        return damage; // not an AI player's
    unsigned char* ap = (unsigned char*)PrivateOf(aed);
    if (!ap || !Readable(ap, 0x2170) || ap[0x2166])
        return damage; // (a zombie's)
    damage *= percent / 100.0f;
    void* ved = *(void**)(vpev + EV_CONTAINING_ENTITY);
    if (!client || !last || !ved || !IsHuman(ved) || !BdPersonZombies(GameMode()))
        return damage;
    int i = CwIndex(ved);
    if (i < 1 || i > 64)
        return damage;
    float now = Now(), most = (std::max)(100.0f, (std::max)(F<float>(vpev, WB_EV_MAX_HEALTH), F<float>(vpev, EV_HEALTH)));
    BdStore& s = g_bdStore[i];
    if (s.who != self || now < s.at || now - s.at > 60)
    {
        s.who = self;
        s.left = most * BD_STORE;
    }
    else
        s.left = (std::min)(most * BD_STORE, s.left + most * (1 - BD_STORE) / last * (now - s.at));
    s.at = now;
    float done = (std::max)((std::min)(damage, BD_LEAST), (std::min)(damage, s.left));
    s.left = (std::max)(0.0f, s.left - done);
    s.asked += damage;
    s.done += done;
    if (now >= g_bdTold || g_bdTold > now + 60)
    {
        g_bdTold = now + 20;
        Log("bots' damage: '%s' as a zombie (%.0f of %.0f health) takes %.0f of the %.0f the AI players have dealt so far (at least %d s with all the health)",
            String(F<int>(vpev, EV_NETNAME)), F<float>(vpev, EV_HEALTH), most, s.done, s.asked, last);
    }
    return done;
}

static float SafeBdLimit(void* self, void* attacker, float damage)
{
    __try
    {
        return BdLimit(self, attacker, damage);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        static int faults = 0;
        if (faults++ < 5)
            Log("bots' damage: exception 0x%08lX (left as it was)", GetExceptionCode());
        return damage;
    }
}
