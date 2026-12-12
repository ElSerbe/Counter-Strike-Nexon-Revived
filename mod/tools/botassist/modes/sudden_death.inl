// ---------------------------------------------------------------- Sudden Death (mode 34, CSOGameRulesSuddenDeath, fun_suddendeath)
// Free for all in eight arenas far apart on one map (two sets of four, 4096 units one above the other), up to eight players in
// each. The dead wait in a queue (0x10851ae0) until an arena is free and at least two wait (0x10852e10): a bot alive is in one.
// Everyone has a knife; the arena's weaponbox_spawner, in its middle, gives a Desert Eagle (item 4) at once and an M4A1
// (item 15) 20 s later (the map says 30 s), each to whoever touches it first. At 60 s the arena blows up and kills who is left (0x10851f90): nobody
// wins it. The last one alive gets more kills and goes back to the queue (0x10852440). The game's bots know it's a free for all
// (FUN_11301fe0: modes 1, 4 and 34) but not the guns, and the map's own .nav belongs to another map: nav/fun_suddendeath.navtxt
// is ours, with the jumps over the pits of two arenas in nav/fun_suddendeath.links (gen_nav.py --gaps).
// Who hurts whom is mp_friendlyfire, from the room (CSNZ_Server: on in this mode).
static const int MODE_SD = 34;
static const float SD_ARENA = 2300.0f, SD_ARENA_HIGH = 1400.0f; // how far from a player the rest of its arena can be
static const float SD_SECOND_GUN = 20.0f, SD_BLAST = 60.0f;

static bool SdSameArena(V3 a, V3 b) { return Len2D(a - b) < SD_ARENA && fabsf(a.z - b.z) < SD_ARENA_HIGH; }

// ---- the mode's clock, the C4, one clip a gun, the health kits (cso.fandom.com/wiki/Sudden_Death, user 2026-12-12)
// An arena (rules +0x27c, 0x30 bytes each): +0 in play, +0x18 its weaponbox_spawner, +0x2c messages left of its clock. The clock
// (0x10852eb0) is ten waits in seconds: M4A1 "in 20 s", "in 10 s", "now"; C4 "in 20 s", 5, 4, 3, 2, 1, the blast. The map and the
// code had the M4A1 at 30 s; it's 20 s: the first two waits get shorter, the C4's longer (the blast stays at 60 s), and
// the spawner's second delay (rows of { n, item, seconds } at +0xb4..+0xb8) too.
// The game only writes about its C4: here one lies in the middle for its last 20 s, beeps, and blows up.
static const DWORD MP_SD_RULES_VT = 0x117a4e54;
static const int SD_RULES_ARENAS = 0x27c, SD_ARENA_SIZE = 0x30, SD_ARENAS = 8, SD_BOX = 0x18, SD_CLOCK = 0x2c, SD_ROWS = 0xb4;
static const int SD_CLOCK_FULL = 10, SD_CLOCK_C4 = 6; // messages left when the arena starts, and once "C4 in 20 s" is out
static const struct { DWORD va; float was, is; } SD_WAITS[] = { { 0x10852ee3, 10, 0.5f }, { 0x10852f16, 10, 9.5f }, { 0x10852f7c, 10, 20 } };
static const char SD_C4_MODEL[] = "models/w_c4.mdl";

struct SdArena
{
    void *c4 = nullptr, *c4Priv = nullptr;
    int left = 0;
    float leftAt = 0, beepAt = 0, removeAt = 0;
    bool live = false;
};
static SdArena g_sdArenas[SD_ARENAS];
static std::vector<V3> g_sdKits; // where the map has them
static std::string g_sdC4Map;    // the map the model was precached for
static int g_sdLevel = -1;

// from the precache hook (grenade_fixes.inl): the C4's sounds are always there, its model isn't
static void SdPrecache(PrecacheFn model)
{
    g_sdC4Map.clear();
    if (GameMode() != MODE_SD)
        return;
    model(SD_C4_MODEL);
    g_sdC4Map = String(*(int*)((DWORD)*g_pGlobals + GV_MAPNAME));
}

static void SdSetClock()
{
    static DWORD done = 0;
    if (done == g_mpDelta + 1)
        return;
    done = g_mpDelta + 1;
    for (auto& w : SD_WAITS)
        if (!Readable((void*)(w.va + g_mpDelta), 4) || (*(float*)(w.va + g_mpDelta) != w.was && *(float*)(w.va + g_mpDelta) != w.is))
        {
            Log("Sudden Death: the clock's code isn't the expected one: its messages keep their times");
            return;
        }
    for (auto& w : SD_WAITS)
    {
        float* at = (float*)(w.va + g_mpDelta);
        DWORD old;
        if (!VirtualProtect(at, 4, PAGE_EXECUTE_READWRITE, &old))
            return;
        *at = w.is;
        VirtualProtect(at, 4, old, &old);
        FlushInstructionCache(GetCurrentProcess(), at, 4);
    }
    Log("Sudden Death: the clock set: M4A1 at 20 s, C4 planted at 40 s, blast at 60 s");
}

static void SdSound(void* edict, const char* wav, float vol)
{
    ((EmitSoundFn)(MP_EMIT_SOUND + g_mpDelta))(edict, 3 /* CHAN_ITEM */, wav, vol, 0.6f, 0, 100);
}
static bool SdC4There(const SdArena& a)
{
    return a.c4 && *(int*)a.c4 == 0 /* edict_t free */ && PrivateOf(a.c4) == a.c4Priv;
}
static void SdPlant(SdArena& a, V3 middle, float now)
{
    if (g_sdC4Map.empty() || g_sdC4Map != String(*(int*)((DWORD)*g_pGlobals + GV_MAPNAME)))
        return;
    TraceResult tr;
    V3 from = middle + V3{ 28, 0, 24 };
    Trace(from, from - V3{ 0, 0, 200 }, nullptr, 1, tr);
    V3 at = tr.flFraction < 1.0f && !tr.fStartSolid ? Vec(tr.vecEndPos) : middle;
    float o[3] = { at.x, at.y, at.z }, zero[3] = { 0, 0, 0 };
    void* obj = ((SfCreate5Fn)(MP_ENTITY_CREATE5 + g_mpDelta))("info_target", o, zero, nullptr, 0);
    unsigned char* pev = obj && Readable((unsigned char*)obj, 12) ? *(unsigned char**)((unsigned char*)obj + 8) : nullptr;
    a.c4 = pev ? *(void**)(pev + EV_CONTAINING_ENTITY) : nullptr;
    a.c4Priv = a.c4 ? PrivateOf(a.c4) : nullptr;
    if (!a.c4Priv)
    {
        a.c4 = nullptr;
        return;
    }
    (*(SfSetModelFn*)(MP_SET_MODEL + g_mpDelta))(a.c4, SD_C4_MODEL);
    F<int>(pev, LSG_EV_MOVETYPE) = 0;
    F<int>(pev, EV_SOLID_OFS) = 0;
    ((SfUtilSetOriginFn)(MP_UTIL_SET_ORIGIN + g_mpDelta))(pev, o);
    a.beepAt = now + 1.0f;
    a.removeAt = 0;
    SdSound(a.c4, "weapons/c4_plant.wav", 1.0f);
}
// the arena's clock this frame
static void SdArenaFrame(int i, unsigned char* raw, float now)
{
    SdArena& a = g_sdArenas[i];
    unsigned char* box = *(unsigned char**)(raw + SD_BOX);
    unsigned char* boxPev = box && Readable(box, SD_ROWS + 8) ? *(unsigned char**)(box + 8) : nullptr;
    void* boxEdict = boxPev && Readable(boxPev, 0x240) ? *(void**)(boxPev + EV_CONTAINING_ENTITY) : nullptr;
    const char* cls = boxEdict ? ClassName(boxEdict) : nullptr;
    if (!cls || strcmp(cls, "weaponbox_spawner"))
        return;
    unsigned char *row = *(unsigned char**)(box + SD_ROWS), *end = *(unsigned char**)(box + SD_ROWS + 4);
    for (int n = 0; row && row < end && n < 8 && Readable(row, 12); row += 12, n++)
        if (*(float*)(row + 8) == 30.0f)
            *(float*)(row + 8) = SD_SECOND_GUN;
    V3 middle = Origin(boxEdict);
    bool live = raw[0] != 0;
    int left = live ? *(int*)(raw + SD_CLOCK) : 0;
    static int reports = 0;
    if (live && left == SD_CLOCK_FULL && (!a.live || a.left != SD_CLOCK_FULL))
    {
        // the arena starts: its kits back on the floor
        int kits = 0, made = 0;
        for (V3& k : g_sdKits)
        {
            if (!SdSameArena(k, middle))
                continue;
            kits++;
            bool there = false;
            ForEntitiesNear(k, 64.0f, [&](void* e) {
                const char* c = ClassName(e);
                if (c && !strcmp(c, "item_healthkit"))
                    there = true;
            });
            if (there)
                continue;
            float o[3] = { k.x, k.y, k.z }, zero[3] = { 0, 0, 0 };
            made += ((SfCreate5Fn)(MP_ENTITY_CREATE5 + g_mpDelta))("item_healthkit", o, zero, nullptr, 0) != nullptr;
        }
        if (reports++ < 80)
            Log("Sudden Death: arena %d starts (%d health kits, %d put back)", i + 1, kits, made);
    }
    bool blast = a.live && a.left == 1 && now - a.leftAt > 0.85f && left != 1;
    if (left != a.left || live != a.live)
    {
        a.left = left;
        a.leftAt = now;
        if (live && left == SD_CLOCK_C4 && !SdC4There(a))
        {
            SdPlant(a, middle, now);
            if (reports++ < 80)
                Log("Sudden Death: arena %d, C4 %s in the middle", i + 1, a.c4 ? "planted" : "NOT planted (no model)");
        }
    }
    a.live = live;
    if (!SdC4There(a))
    {
        a.c4 = nullptr;
        return;
    }
    if (a.removeAt)
    {
        if (now >= a.removeAt)
        {
            F<int>(Vars(a.c4), EV_FLAGS) |= SF_FL_KILLME;
            a.c4 = nullptr;
        }
        return;
    }
    if (!live || left == 0 || left > SD_CLOCK_C4)
    {
        // over: the blast, or somebody won before it
        if (blast)
        {
            V3 at = Origin(a.c4);
            for (int k = 0; k < 4; k++)
            {
                float o[3] = { at.x + (k == 1 ? 130.0f : k == 2 ? -130.0f : 0.0f), at.y + (k == 3 ? 130.0f : 0.0f), at.z + 60.0f + 50.0f * k };
                GunExplosion(o, k ? 35 : 60);
            }
            SdSound(a.c4, "weapons/c4_explode1.wav", 1.0f);
            if (reports++ < 80)
                Log("Sudden Death: arena %d, the C4 blows up", i + 1);
        }
        F<int>(Vars(a.c4), 0x128 /* effects */) |= 128; // unseen; removed once its sound is over
        a.removeAt = now + 3.0f;
        return;
    }
    if (now >= a.beepAt)
    {
        float rest = left == SD_CLOCK_C4 ? 20.0f - (now - a.leftAt) : (float)left;
        a.beepAt = now + (rest > 10 ? 1.5f : rest > 5 ? 0.8f : 0.35f);
        SdSound(a.c4, rest > 10 ? "weapons/c4_beep1.wav" : rest > 5 ? "weapons/c4_beep3.wav" : "weapons/c4_beep5.wav", 0.8f);
    }
}
// "only one clip loaded": the box gives a full reserve with the gun, which goes once the clip has rounds
static void SdOneClip(void* e)
{
    unsigned char* pl = (unsigned char*)PrivateOf(e);
    for (int slot = 1; slot <= 2; slot++)
    {
        int clip = 0, reserve = 0, type = 0;
        const char* cls = MaGun(e, slot, &clip, &reserve, &type);
        if (!cls || clip <= 0 || reserve <= 0)
            continue;
        *(int*)(pl + PLAYER_AMMO + 4 * type) = 0;
        static int reports = 0;
        if (reports++ < 40)
            Log("Sudden Death: '%s' has %s with %d rounds and no more (%d taken away)", String(F<int>(Vars(e), EV_NETNAME)), cls, clip, reserve);
    }
}
static void SdFrame()
{
    if (GameMode() != MODE_SD)
        return;
    SdSetClock();
    float now = Now();
    unsigned char* rules = *(unsigned char**)(MP_GAMERULES + g_mpDelta);
    if (!rules || !Readable(rules, SD_RULES_ARENAS + 4) || *(DWORD*)rules != MP_SD_RULES_VT + g_mpDelta)
        return;
    if (g_sdLevel != g_nav.level)
    {
        g_sdLevel = g_nav.level;
        for (auto& a : g_sdArenas)
            a = SdArena();
        g_sdKits.clear();
        ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
            const char* c = ClassName(e);
            if (c && !strcmp(c, "item_healthkit"))
                g_sdKits.push_back(Origin(e));
        });
        Log("Sudden Death: %d health kits on the map", (int)g_sdKits.size());
    }
    unsigned char* arenas = *(unsigned char**)(rules + SD_RULES_ARENAS);
    if (arenas && Readable(arenas, SD_ARENAS * SD_ARENA_SIZE))
        for (int i = 0; i < SD_ARENAS; i++)
            SdArenaFrame(i, arenas + i * SD_ARENA_SIZE, now);
    static float nextAt = 0;
    if (now < nextAt && nextAt - now < 1.0f)
        return;
    nextAt = now + 0.1f;
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        if ((F<int>(Vars(e), EV_FLAGS) & FL_CLIENT) && Alive(e))
            SdOneClip(e);
    });
}
static void SafeSdFrame()
{
    __try
    {
        SdFrame();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        static int reports = 0;
        if (reports++ < 5)
            Log("Sudden Death: exception 0x%08lX in its frame", GetExceptionCode());
    }
}

// ---- the bots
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
    const char* held = MaHeldClass(bot);
    if (held && now >= b.drawAt && (SlotClass(bot, 1) == held || SlotClass(bot, 2) == held))
    {
        b.drawAt = now + 0.8f; // its gun is dry: the knife
        std::string knife = SlotClass(bot, 3);
        FakeCommand(bot, knife.empty() ? "weapon_knife" : knife.c_str());
    }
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
