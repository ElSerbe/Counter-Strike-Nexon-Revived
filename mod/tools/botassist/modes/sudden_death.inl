// ---------------------------------------------------------------- Sudden Death (mode 34, CSOGameRulesSuddenDeath, fun_suddendeath)
// Free for all in eight arenas far apart on one map (two sets of four, 4096 units one above the other), up to eight players in
// each. The dead wait in a queue (0x10851ae0) until an arena is free and at least two wait (0x10852e10): a bot alive is in one.
// Everyone has a knife; the arena's weaponbox_spawner, in its middle, gives a Desert Eagle (item 4) at once and an M4A1
// (item 15) 30 s later, each to whoever touches it first. At 60 s the arena blows up and kills who is left (0x10851f90): nobody
// wins it. The last one alive gets more kills and goes back to the queue (0x10852440). The game's bots know it's a free for all
// (FUN_11301fe0: modes 1, 4 and 34) but not the guns, and the map's own .nav belongs to another map: nav/fun_suddendeath.navtxt
// is ours, with the jumps over the pits of two arenas in nav/fun_suddendeath.links (gen_nav.py --gaps).
// Who hurts whom is mp_friendlyfire, from the room (CSNZ_Server: on in this mode).
static const int MODE_SD = 34;
static const float SD_ARENA = 2300.0f, SD_ARENA_HIGH = 1400.0f; // how far from a player the rest of its arena can be
static const float SD_SECOND_GUN = 30.0f, SD_BLAST = 60.0f;

static bool SdSameArena(V3 a, V3 b) { return Len2D(a - b) < SD_ARENA && fabsf(a.z - b.z) < SD_ARENA_HIGH; }

// the nearest player of its arena, one in sight before the rest; fewer bots at each
static void SdPickTarget(void* bot, GdmBot& z, V3 me, V3 eye)
{
    std::map<void*, int> hunted;
    for (auto& kv : g_gdmBots)
        if (kv.first != bot && kv.second.target)
            hunted[kv.second.target]++;
    float best = 1e9f;
    void* pick = nullptr;
    ForEntitiesNear(me, SD_ARENA + SD_ARENA_HIGH, [&](void* e) {
        if (e == bot || !(F<int>(Vars(e), EV_FLAGS) & FL_CLIENT) || !Alive(e) || !SdSameArena(Origin(e), me))
            return;
        int t = TeamOf(e);
        if (t != 1 && t != 2)
            return;
        auto h = hunted.find(e);
        float score = Len(Origin(e) - me) + (h == hunted.end() ? 0.0f : 160.0f * h->second) - (e == z.target ? 120.0f : 0.0f);
        if (score < best + 700.0f && !CanSee(bot, eye, e))
            score += 700.0f;
        if (score < best)
        {
            best = score;
            pick = e;
        }
    });
    z.target = pick;
}

struct SdPlan
{
    V3 goal{};
    bool seen = false, forced = false; // forced: a gun, the middle or a health kit, not the enemy
    float d = 1e9f;
    const char* doing = "";
};

// where it goes: a gun, the middle when the M4A1 is about to come, a health kit, else its enemy
static bool SdThink(void* bot, GgBot& b, GdmBot& z, int gun, V3 me, V3 eye, float now, SdPlan& plan)
{
    if (now >= z.retargetAt || !z.target || z.retargetAt - now > 5.0f)
    {
        z.retargetAt = now + 0.4f;
        SdPickTarget(bot, z, me, eye);
    }
    if (z.target && (!(F<int>(Vars(z.target), EV_FLAGS) & FL_CLIENT) || !Alive(z.target)))
        z.target = nullptr;
    if (z.target)
    {
        plan.goal = Origin(z.target);
        plan.d = Len(plan.goal - me);
        plan.seen = CanSee(bot, eye, z.target);
        plan.doing = gun ? "hunts with its gun" : "hunts with the knife";
    }
    float age = now - b.bornAt;
    // a gun on the floor: any for the knife, a rifle for a pistol. Two bots at most run for the same one, the rest fight
    GgPickBox(bot, b, me, now, SD_ARENA + SD_ARENA_HIGH, 2, [&](void* e, int id) {
        if (!SdSameArena(Origin(e), me))
            return false;
        return gun == 0 || (gun == 2 && id > 0 && !GgPistol(id));
    });
    GgBoxRefused(b, me, now);
    bool busy = plan.seen && plan.d < (gun ? 500.0f : 130.0f);
    if (b.box && !busy)
    {
        plan.goal = Origin(b.box) + V3{ 0, 0, 36 };
        plan.forced = true;
        plan.doing = "goes for a gun";
        if (Len2D(plan.goal - me) < 90.0f && gun != 1 && !GgPistol(b.boxId) && !SlotClass(bot, 1).empty())
            FreeSlot(bot, 1); // an empty one: the box only goes to a free slot
        return true;
    }
    float hp = F<float>(Vars(bot), EV_HEALTH);
    bool wait = gun != 1 && age > SD_SECOND_GUN - 8.0f && age < SD_SECOND_GUN + 3.0f && !busy;
    if ((wait || hp < 50.0f) && now >= b.placesAt)
    {
        b.placesAt = now + 1.0f; // (a walk over every entity)
        b.middle = b.kit = nullptr;
        float kitAt = 900.0f;
        ForEntitiesNear(me, SD_ARENA + SD_ARENA_HIGH, [&](void* e) {
            const char* cls = ClassName(e);
            if (!strcmp(cls, "weaponbox_spawner") && SdSameArena(Origin(e), me))
                b.middle = e;
            else if (!strcmp(cls, "item_healthkit") && !(F<int>(Vars(e), 0x128 /* effects */) & 128) && Len(Origin(e) - me) < kitAt)
            {
                b.kit = e;
                kitAt = Len(Origin(e) - me);
            }
        });
    }
    if (hp < 50.0f && b.kit && !busy)
    {
        plan.goal = Origin(b.kit) + V3{ 0, 0, 36 };
        plan.forced = true;
        plan.doing = "goes to the health kit";
    }
    else if (wait && b.middle && Len2D(Origin(b.middle) - me) > 160.0f)
    {
        plan.goal = Origin(b.middle) + V3{ 0, 0, 36 };
        plan.forced = true;
        plan.doing = "waits for the M4A1 in the middle";
    }
    return plan.forced || z.target;
}

static void SdReport(void* bot, GgBot& b, const SdPlan& plan, float now)
{
    if (now < b.reportAt)
        return;
    b.reportAt = now + 8.0f;
    static int reports = 0;
    if (reports++ < 120)
    {
        V3 me = Origin(bot);
        Log("Sudden Death: bot '%s' %s, %.0f u away, %.0f s into its arena (at %.0f %.0f %.0f)", String(F<int>(Vars(bot), EV_NETNAME)),
            plan.doing, Len(plan.goal - me), now - b.bornAt, me.x, me.y, me.z);
    }
}

// with the knife. false: it has a gun (SdMove)
static bool DriveSuddenDeath(void* bot, BotState& st, float& yaw, float& pitch, float& fwd, float& side, unsigned short& buttons)
{
    float now = Now();
    GgBot* bp = nullptr;
    if (!GgBegin(bot, st, bp, now))
        return false;
    GgBot& b = *bp;
    int gun = GgGun(bot);
    if (gun != b.gunSlot)
    {
        static int reports = 0;
        if (gun && reports++ < 60)
            Log("Sudden Death: bot '%s' has %s %.0f s into its arena", String(F<int>(Vars(bot), EV_NETNAME)), SlotClass(bot, gun).c_str(),
                now - b.bornAt);
        b.gunSlot = gun;
    }
    if (gun)
    {
        GgDraw(bot, b, SlotClass(bot, gun).c_str(), now);
        return false;
    }
    V3 me = Origin(bot), eye = Eye(bot);
    GdmBot& z = g_gdmBots[bot];
    SdPlan plan;
    if (!SdThink(bot, b, z, 0, me, eye, now, plan))
        return false;
    SdReport(bot, b, plan, now);
    return GgKnifeRun(bot, st, b, me, now, plan.goal, z.target, plan.seen, yaw, pitch, fwd, side, buttons);
}

// with a gun: the game's AI aims and shoots, this walks
static bool SdMove(void* bot, BotState& st, float& viewYaw, bool& setView, float& fwd, float& side, unsigned short& buttons)
{
    setView = false;
    auto it = g_ggBots.find(bot);
    float now = Now();
    if (GgDriven(bot) || it == g_ggBots.end() || !it->second.gunSlot || it->second.lastAlive != now ||
        F<float>(Vars(bot), EV_MAXSPEED) <= 1.0f || (F<int>(Vars(bot), EV_FLAGS) & FL_FROZEN))
        return false;
    GgBot& b = it->second;
    GdmBot& z = g_gdmBots[bot];
    V3 me = Origin(bot), eye = Eye(bot);
    float dt = GgFrame(b, now);
    SdPlan plan;
    if (!SdThink(bot, b, z, b.gunSlot, me, eye, now, plan))
        return false;
    SdReport(bot, b, plan, now);
    float moveYaw = viewYaw;
    if (!plan.forced && plan.seen && plan.d < 450.0f)
    {
        // in sight and near: sideways, away from a knife; closer only when time runs out (the blast leaves nobody)
        if (now >= z.strafeAt || z.strafeAt - now > 5.0f)
        {
            z.strafeAt = now + GDM_STRAFE * (0.6f + Rnd() * 0.8f);
            z.strafe = rand() % 2 ? 1 : -1;
        }
        bool late = now - b.bornAt > SD_BLAST - 15.0f;
        float to = YawOf(plan.goal - me), off = plan.d < 220.0f ? 130.0f : late ? 35.0f : 85.0f;
        z.lastSeen = now;
        float v = viewYaw;
        bool turned = false;
        GdmWalk(bot, st, z, me, now, to + z.strafe * off, to, ZCON_FREE_DROP, v, turned, fwd, side, buttons);
        b.viewSet = false;
        return true;
    }
    GgWalk(bot, st, z, me, now, plan.goal, 0, viewYaw, fwd, side, buttons, moveYaw);
    if (plan.seen)
    {
        b.viewSet = false;
        return true; // the game's AI looks at whom it shoots
    }
    if (!b.viewSet)
        b.viewYaw = viewYaw, b.viewSet = true;
    b.viewYaw = Approach(b.viewYaw, moveYaw, 420.0f * dt);
    GgTurnMoves(viewYaw, b.viewYaw, fwd, side);
    viewYaw = AngleDiff(b.viewYaw, 0.0f);
    setView = true;
    return true;
}
