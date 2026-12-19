// botassist: Zombie Evolution (mode 54, "Zombi_5"; rules CSOGameRulesZombi5). Included by botassist.cpp after
// gun_deathmatch.inl (one translation unit: it walks with GdmWalk). Only runs in its own mode.
//
// The game's own AI (CSOZBBotManager, trees zbbot_human_zb5_<n> / zbbot_zombie_zb5_<n> of
// resource/zombi/zombie_bot_bt.xml) already spends the S Virus (ZBBot_BT_Zombi5_LevelUp, 0x1155c470: the V key's
// "zb5_ablt"), uses the zombies' skills and the abilities a human gained (ZBBot_BT_Zombi5_UsingHuamnSkill,
// 0x1155c560: skill slots 2 and 3 only). What it doesn't do, and this file adds:
// - zombies fetch the S Virus boxes the round drops every 20 s (CVirusObject, models/zb5_virusbox.mdl, hidden with
//   EF_NODRAW when taken). Only a zombie under level 10 can take one (0x1079dee0), and it evolves from level 9;
// - humans use Deadly Shot (slot 1, once a round). Sprint (slot 0) and a new zombie's random class come from
//   ZB2BotThink, and a dead zombie's way back from ZB2Watch (modes/zombie2_mutation.inl): same commands, same think.
// Player module 11 (CZombi5PlayerModule): +0x18 the virus level, +0x1c the points towards the next (100 a level).
static const int MODE_ZB5 = 54, ZB5_MODULE = 11, ZB5_MAX_LEVEL = 10;
static const float ZB5_BOX_RANGE = 1400.0f, ZB5_BOX_NEAR = 350.0f, ZB5_FIGHT_SEEN = 600.0f, ZB5_BOX_SPEED = 200.0f;

struct Zb5Bot
{
    void* box = nullptr;
    float pickAt = 0, until = 0, lastAlive = 0, lookAt = 0, shotAt = 0;
    int level = -1;
    bool zombie = false, enemy = false;
    std::map<void*, float> skip;
};
static std::map<void*, Zb5Bot> g_zb5Bots;
static int g_zb5Level = -1; // the map these are from

static int Zb5VirusLevel(unsigned char* p)
{
    if (!g_mpDelta)
        return -1;
    unsigned char* mod = (unsigned char*)((PlayerModuleFn)(MP_PLAYER_MODULE + g_mpDelta))(p, ZB5_MODULE);
    return mod && Readable(mod, 0x100) ? *(int*)(mod + 0x18) : -1;
}

static bool Zb5Box(void* e)
{
    if (!e)
        return false;
    unsigned char* v = Vars(e);
    if ((F<int>(v, EV_FLAGS) & FL_CLIENT) || (F<int>(v, EV_EFFECTS) & EF_NODRAW))
        return false;
    const char* m = String(F<int>(v, 0xc8)); // pev->model
    return m && strstr(m, "zb5_virusbox") != nullptr;
}

// the closest living enemy in sight, and how many there are within range
static float Zb5Enemies(void* bot, V3 me, V3 eye, bool zombie, float range, int& count)
{
    float best = 1e9f;
    count = 0;
    ForEntitiesNear(me, range, [&](void* e) {
        if (e == bot || !(F<int>(Vars(e), EV_FLAGS) & FL_CLIENT) || !Alive(e))
            return;
        unsigned char* q = (unsigned char*)PrivateOf(e);
        if (!q || !Readable(q, 0x2200) || (q[0x2166] != 0) == zombie || !CanSee(bot, eye, e))
            return;
        count++;
        best = min(best, Len(Origin(e) - me));
    });
    return best;
}

// true: this move is ours (a zombie on its way to a virus box); false: the game's AI plays on
static bool DriveEvolution(void* bot, BotState& st, float& yaw, float& pitch, float& fwd, float& side, unsigned short& buttons)
{
    if (!g_nav.ok || !Alive(bot))
        return false;
    if (g_zb5Level != g_nav.level)
    {
        g_zb5Level = g_nav.level;
        g_zb5Bots.clear();
    }
    unsigned char* v = Vars(bot);
    unsigned char* p = (unsigned char*)PrivateOf(bot);
    if (!p || !Readable(p, 0x2200))
        return false;
    Zb5Bot& z = g_zb5Bots[bot];
    float now = Now();
    bool zombie = p[0x2166] != 0;
    if (now - z.lastAlive > 1.0f || now < z.lastAlive || zombie != z.zombie)
        z.box = nullptr; // a new life or side
    z.lastAlive = now;
    z.zombie = zombie;
    V3 me = Origin(bot);
    const char* name = String(F<int>(v, EV_NETNAME));

    if (now >= z.lookAt || now < z.lookAt - 5.0f)
    {
        z.lookAt = now + 0.3f + Rnd() * 0.1f;
        int level = Zb5VirusLevel(p);
        if (level != z.level)
        {
            static int reports = 0;
            if (reports++ < 120)
                Log("Zombie Evolution: bot '%s' (%s, class %d) virus level %d -> %d", name, zombie ? "zombie" : "human",
                    (signed char)p[0x218e], z.level, level);
            z.level = level;
        }
        int count = 0;
        float range = zombie ? ZB5_FIGHT_SEEN : 800.0f;
        float near_ = Zb5Enemies(bot, me, Eye(bot), zombie, range, count);
        z.enemy = count > 0;
        // Deadly Shot: several zombies coming, or one already close; not at the very first sight of them
        if (!zombie && (count >= 2 || near_ < 450.0f) && (now >= z.shotAt || now < z.shotAt - 60.0f))
        {
            z.shotAt = now + 8.0f + Rnd() * 8.0f; // (the game refuses it once used up: once a round)
            if (Rnd() < 0.5f)
            {
                FakeCommand(bot, "useitem", "hm_skill1");
                static int reports = 0;
                if (reports++ < 40)
                    Log("Zombie Evolution: bot '%s' asks for Deadly Shot, %d zombies in sight, nearest %.0f u", name, count, near_);
            }
        }
    }
    if (!zombie || (st.ordered && st.order != ORDER_INDEPENDENT))
        return false;
    if (F<float>(v, EV_MAXSPEED) <= 1.0f || (F<int>(v, EV_FLAGS) & FL_FROZEN))
        return false;
    if (z.enemy || z.level < 0 || z.level >= ZB5_MAX_LEVEL)
    {
        z.box = nullptr; // a human in sight comes first; a full one can't take any
        return false;
    }
    if (z.box && !Zb5Box(z.box))
    {
        static int reports = 0;
        if (Len(Origin(z.box) - me) < 120.0f && reports++ < 40)
            Log("Zombie Evolution: zombie bot '%s' reached a virus box (level %d)", name, z.level);
        z.box = nullptr;
    }
    if (z.box && now >= z.until)
    {
        z.skip[z.box] = now + 40.0f; // not reached in time
        z.box = nullptr;
    }
    if (!z.box && (now >= z.pickAt || now < z.pickAt - 5.0f))
    {
        z.pickAt = now + 0.5f + Rnd() * 0.2f;
        std::set<void*> taken; // one bot a box
        for (auto& kv : g_zb5Bots)
            if (kv.first != bot && kv.second.box && now - kv.second.lastAlive < 1.0f)
                taken.insert(kv.second.box);
        // the first infected must not spend the round shopping: far boxes only now and then
        float best = Rnd() < 0.35f ? ZB5_BOX_RANGE : ZB5_BOX_NEAR;
        ForEntitiesNear(me, best, [&](void* e) {
            if (!Zb5Box(e) || taken.count(e))
                return;
            auto s = z.skip.find(e);
            if (s != z.skip.end() && now < s->second)
                return;
            float d = Len(Origin(e) - me);
            if (d < best)
            {
                best = d;
                z.box = e;
            }
        });
        if (z.box)
            z.until = now + best / ZB5_BOX_SPEED + 4.0f;
    }
    if (!z.box)
        return false;
    GdmBot& g = g_gdmBots[bot]; // GdmWalk's stuck and jump state
    V3 goal = Origin(z.box), wp;
    if (!NextWaypoint(bot, st, me, goal, 24.0f, wp))
        wp = goal;
    float wayYaw = YawOf(wp - me), maxDrop = ZCON_FREE_DROP;
    if (me.z - 36.0f - wp.z + 32.0f > maxDrop)
        maxDrop = min(me.z - 36.0f - wp.z + 32.0f, HURT_DROP_MAX);
    bool setView = false;
    float view = yaw;
    bool walked = GdmWalk(bot, st, g, me, now, wayYaw, wayYaw, maxDrop, view, setView, fwd, side, buttons);
    if (setView)
    {
        yaw = view;
        pitch = 0;
    }
    if (g.stuckNow && g.stuck >= 3)
    {
        z.skip[z.box] = now + 40.0f;
        z.box = nullptr;
    }
    return walked;
}
