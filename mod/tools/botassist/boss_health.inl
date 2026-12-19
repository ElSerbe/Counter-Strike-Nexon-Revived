// ---------------------------------------------------------------- boss health (the room option bossHealth)
// Players find some Zombie Scenario bosses endless (the Bio Scorpion, the bosses of some maps). The room's Extra Settings
// has their health in percent: every monster that starts with BH_LEAST or more is a boss here (ordinary ones stay under
// 10,000), and its health and maximum health are scaled once, as soon as it shows up. The share of health left stays the
// same, so what the boss does at half or a quarter of it still happens when it should.
static const float BH_LEAST = 20000.0f;

static bool BhMode()
{
    int m = GameMode();
    return m == 15 || m == 48 || m == 50 || m == 53 || m == 59; // (the server's BossHealthMode)
}

struct BhBoss
{
    void* priv = nullptr; // whose edict it was (edicts are used again)
    float base = 0;       // its own maximum health
    float set = 0;        // the one it was given
};

static void BossHealthFrame()
{
    static float next = 0;
    static int level = -1;
    static std::map<void*, BhBoss> bosses;
    if (!g_roomOpts.bossHealth || g_roomOpts.bossHealth == 100 || !BhMode() || !g_FindEntityInSphere)
        return;
    float now = Now();
    if (level != g_nav.level || now < next - 5.0f)
        level = g_nav.level, next = 0, bosses.clear();
    if (now < next)
        return;
    next = now + 0.2f;
    float k = g_roomOpts.bossHealth / 100.0f;
    ForEntitiesNear(V3{ 0, 0, 0 }, 65536.0f, [&](void* e) {
        unsigned char* v = Vars(e);
        int flags = F<int>(v, EV_FLAGS);
        if (!(flags & FL_MONSTER) || (flags & FL_CLIENT))
            return;
        float& hp = *(float*)(v + EV_HEALTH);
        float& top = *(float*)(v + WB_EV_MAX_HEALTH);
        BhBoss& b = bosses[e];
        void* priv = PrivateOf(e);
        if (b.priv != priv)
            b = BhBoss(), b.priv = priv;
        if (hp <= 0)
            return;
        if (b.set > 0)
        {
            if (fabsf(top - b.set) < 1.0f)
                return; // done already
            // the game gave it its own health back (another stage), or it's a new boss in the same place, untouched
            if (fabsf(top - b.base) > b.base * 0.01f && hp < top * 0.999f)
                return;
        }
        else if (top < BH_LEAST && hp < BH_LEAST)
            return;
        const char* cls = ClassName(e);
        if (!cls || !strcmp(cls, "zs_follower"))
            return; // (the survivor the players protect)
        float own = (std::max)(top, hp);
        if (own < BH_LEAST)
            return;
        b.base = own;
        hp *= k;
        top = b.set = own * k;
        static int reports = 0;
        if (reports++ < 40)
            Log("boss health: '%s' %.0f -> %.0f (the room's %d%%)", cls, own, top, g_roomOpts.bossHealth);
    });
}

static void SafeBossHealthFrame()
{
    __try
    {
        BossHealthFrame();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        static int faults = 0;
        if (faults++ < 5)
            Log("boss health: exception 0x%08lX", GetExceptionCode());
    }
}
