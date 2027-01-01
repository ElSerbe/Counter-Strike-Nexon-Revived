// Zombie Shelter (mode 28): where the axe touches a building, the team's gates, the zombie nests and the bosses.
// Included from zombie_shelter.inl (it uses ShBot, ShClosest, ShInBox and the rules' helpers).

// ---------------------------------------------------------------- where the axe touches it
// The box's closest point was aimed at (70% of it, 30% of the middle). The shelter's next level is a frame of beams with
// open sides: that point was air, and a bot that had climbed onto the frame stood inside the box and looked at its middle,
// air too. The shelter's level 2 was never finished, the tier stayed 1 and the Communication Tower never came (2026-11-29,
// the user's picture and log). Now rays go out from the eye, the likely points first and then a fan around, and the first
// one that touches the thing (the trace's hit is it, not started inside something) is where it looks and swings. Kept
// 0.5 s. Nothing in reach: the same points up to 400 away, and the bot walks to the one found.
static const float SH_HIT_KEEP = 0.5f, SH_HIT_FAR = 400.0f;

static bool ShRayTouches(void* bot, V3 eye, V3 dir, float len, void* obj, V3& at)
{
    TraceResult tr;
    Trace(eye, eye + dir * len, bot, 0, tr);
    if (tr.flFraction >= 1.0f || tr.fStartSolid || tr.fAllSolid || tr.pHit != obj)
        return false;
    at = Vec(tr.vecEndPos);
    return true;
}

// what the rays aim at: the buildings it repairs, finishes or takes down, and the map's scrap (cars, ATMs, walls:
// shelter_team_mineral; "hit it for 7 s and got nothing" was its hit count not moving: the axe hit air, 2026-11-29)
static bool ShRayAimed(ShBot& b)
{
    if (!b.object)
        return false;
    if (b.task == SH_REPAIR || b.task == SH_DEMOLISH)
        return true;
    const char* cls = b.task == SH_GATHER ? ClassName(b.object) : nullptr;
    return cls && !strcmp(cls, "shelter_team_mineral");
}

// 0 nothing touched, 1 a point in reach (out), 2 a point farther (out: walk there)
static int ShHitPoint(void* bot, ShBot& b, V3 eye, V3& out)
{
    float now = Now();
    if (b.hitObj == b.object && now < b.hitUntil && now >= b.hitUntil - SH_HIT_KEEP * 2)
    {
        out = b.hitPt;
        return b.hitState;
    }
    b.hitObj = b.object;
    b.hitUntil = now + SH_HIT_KEEP;
    b.hitState = 0;
    if (!b.object)
        return 0;
    V3 c = ShClosest(eye, b.object), mid = Center(b.object);
    std::vector<V3> dirs;
    auto towards = [&](V3 p) {
        V3 d = p - eye;
        float l = Len(d);
        if (l > 1.0f)
            dirs.push_back(d * (1.0f / l));
    };
    towards(V3{ c.x * 0.7f + mid.x * 0.3f, c.y * 0.7f + mid.y * 0.3f, c.z });
    towards(c);
    towards(V3{ mid.x, mid.y, eye.z });
    towards(mid);
    size_t pointDirs = dirs.size();
    // the fan: around the way to its middle (inside its box, the way it looks), nearest first
    float base = Len2D(mid - eye) > 8.0f ? YawOf(mid - eye) : F<float>(Vars(bot), EV_VANGLE + 4);
    static const float yaws[] = { 0, 25, -25, 50, -50, 75, -75, 100, -100, 130, -130, 160, -160, 180 };
    static const float ups[] = { -15, 10, -40, 35 };
    for (float y : yaws)
        for (float u : ups)
        {
            float yr = (base + y) / RAD, ur = u / RAD;
            dirs.push_back(V3{ cosf(yr) * cosf(ur), sinf(yr) * cosf(ur), sinf(ur) });
        }
    for (auto& d : dirs)
        if (ShRayTouches(bot, eye, d, SH_REACH - 2.0f, b.object, out))
        {
            b.hitPt = out;
            b.hitState = 1;
            return 1;
        }
    for (size_t i = 0; i < pointDirs; i++)
        if (ShRayTouches(bot, eye, dirs[i], SH_HIT_FAR, b.object, out))
        {
            b.hitPt = out;
            b.hitState = 2;
            return 2;
        }
    return 0;
}

// a building it works on with the axe (repair, finish, take down): where it walks. Standing inside its box (on the frame),
// out of it on the nearest side; a point the rays touched farther away, there; else the box's closest point as before.
static V3 ShHitGoal(void* bot, ShBot& b, V3 me, float& arrive)
{
    unsigned char* v = Vars(b.object);
    V3 lo = Vec((float*)(v + EV_ABSMIN)), hi = Vec((float*)(v + EV_ABSMAX));
    arrive = 28.0f;
    bool inside = me.x > lo.x && me.x < hi.x && me.y > lo.y && me.y < hi.y && me.z > lo.z - 40.0f && me.z < hi.z + 72.0f;
    if (inside && (hi.x - lo.x) > 40.0f && (hi.y - lo.y) > 40.0f)
    {
        float dx0 = me.x - lo.x, dx1 = hi.x - me.x, dy0 = me.y - lo.y, dy1 = hi.y - me.y;
        float m = dx0 < dx1 ? dx0 : dx1;
        m = m < dy0 ? m : dy0;
        m = m < dy1 ? m : dy1;
        V3 out = me;
        if (m == dx0)
            out.x = lo.x - 40.0f;
        else if (m == dx1)
            out.x = hi.x + 40.0f;
        else if (m == dy0)
            out.y = lo.y - 40.0f;
        else
            out.y = hi.y + 40.0f;
        arrive = 16.0f;
        return out;
    }
    V3 at;
    if (ShHitPoint(bot, b, Eye(bot), at) == 2)
        return V3{ at.x, at.y, me.z };
    V3 c = ShClosest(me, b.object);
    return V3{ c.x, c.y, me.z };
}

// ---------------------------------------------------------------- the team's gates
// A gate of the team (shelter_team_door) opens when a player of its team uses it (UseGate 0x108969e0: finished, not being
// moved, the user a player of its team, closed: it opens, GateThink closes it later). The bots never pressed use and stood
// at a gate. A bot that walks within 90 units of a closed gate of its team, with where it goes beyond it, opens it the same
// way (the game's Use, thiscall gate, activator, caller, use type, value).
static const DWORD MP_SHT_USE_GATE = 0x108969e0;

static bool ShUseGate(void* gate, void* user)
{
    __try
    {
        typedef void(__fastcall * UseFn)(void* self, void* edx, void* activator, void* caller, int useType, float value);
        ((UseFn)(MP_SHT_USE_GATE + g_mpDelta))(gate, nullptr, user, user, 1, 1.0f);
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

static bool ShBigMonster(void* e);
// The gates, turrets and big monsters of the map, looked for four times a second for everybody. Each bot went through all the map's things
// (900 on Hellride) three times in every frame: most of the mode's time. Whoever uses them checks each again: one may have died since
enum { SHW_GATE, SHW_TURRET, SHW_BIG, SHW_KINDS };
static const std::vector<void*>& ShWatched(int kind)
{
    static std::vector<void*> lists[SHW_KINDS];
    static float at = -100;
    static int level = -1;
    float now = Now();
    if (level != g_nav.level || now < at || now - at > 0.25f)
    {
        level = g_nav.level;
        at = now;
        for (auto& l : lists)
            l.clear();
        ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
            const char* cls = ClassName(e);
            if (cls && !strcmp(cls, "shelter_team_door"))
                lists[SHW_GATE].push_back(e);
            else if (cls && strstr(cls, "turret"))
                lists[SHW_TURRET].push_back(e);
            else if (ShBigMonster(e))
                lists[SHW_BIG].push_back(e);
        });
    }
    return lists[kind];
}

static void ShOpenGates(void* bot, ShBot& b, V3 me, float now)
{
    static std::map<void*, float> tried; // by gate: not again before then
    if (!b.hasGoal || Len2D(b.goal - me) < 60.0f)
        return;
    int team = TeamOf(bot);
    V3 way = b.goal - me;
    way.z = 0;
    float wl = Len2D(way);
    for (void* e : ShWatched(SHW_GATE))
    {
        const char* cls = ClassName(e);
        if (!cls || strcmp(cls, "shelter_team_door") || Len(ShClosest(me, e) - me) > 120.0f || ShTeamOfEntity(e) != team)
            continue;
        auto t = tried.find(e);
        if (t != tried.end() && now < t->second && now > t->second - 5.0f)
            continue;
        V3 to = Center(e) - me;
        to.z = 0;
        float d = Len2D(ShClosest(me, e) - me);
        if (d > 90.0f || Len2D(to) > wl + 40.0f)
            continue;
        // ahead of it (within 70 degrees of its way)
        if (Len2D(to) > 1.0f && (to.x * way.x + to.y * way.y) / (Len2D(to) * wl) < 0.34f)
            continue;
        unsigned char* gate = (unsigned char*)PrivateOf(e);
        void* user = PrivateOf(bot);
        if (!gate || !user)
            continue;
        tried[e] = now + 3.0f;
        if (!ShUseGate(gate, user))
            continue;
        static int reports = 0;
        if (reports++ < 20)
            Log("Shelter: '%s' opens its team's gate at %.0f %.0f", ShBotName(bot).c_str(), Center(e).x, Center(e).y);
    }
}

// ---------------------------------------------------------------- zombie nests, minibosses and the boss
// A nest: two zombie turrets (zombie_shelter_turret) and a miniboss that shoot anyone who comes near; up close it is
// deadly. The bots walked right in (and fought the miniboss with the axe), and on a boss day they all died hitting the
// boss with the axe instead of going to heal (2026-11-29, the user). Now:
// - paths cost far more through the areas within 750 of a nest turret (any other way first);
// - a bot within 650 of one backs off out of its reach; with a gun it shoots the turret from there (ShNestTarget);
// - a big monster (a miniboss or the boss: 3000+ health) is never fought with the axe, and a bot within 420 of one backs
//   off (it shoots it from there with a gun);
// - near the boss, a bot below 65% health goes to heal (ShDecide's hurt check).
static const float SH_NEST_REACH = 650.0f, SH_NEST_AVOID = 750.0f, SH_BIG_HP = 3000.0f, SH_BIG_KEEP = 420.0f;

// The map has none of its own: the game spawns them (zombie_shelter_turret, CZombieShelterTurret, 0xc90 bytes; also
// shelter_turret, scenario_turret). The first try asked for health, a solid body and another team (m_iTeam +0x6c) and
// found none on zsh_hellride_pve ("0 zombie turrets", 2026-11-29): now any turret that isn't the teams' own buildings,
// not dead and not hidden; each kind is logged once per map with its values (ShNestReport) to check what they carry.
static void ShNestReport(void* e)
{
    static std::set<std::string> seen;
    static int level = -1;
    if (level != g_nav.level)
        level = g_nav.level, seen.clear();
    const char* cls = ClassName(e);
    if (!cls || !seen.insert(cls).second || seen.size() > 12)
        return;
    unsigned char* v = Vars(e);
    Log("Shelter: a %s at %.0f %.0f %.0f: health %.0f, takedamage %.0f, deadflag %d, solid %d, effects 0x%x, team %d, model %s", cls,
        Center(e).x, Center(e).y, Center(e).z, F<float>(v, EV_HEALTH), F<float>(v, EV_TAKEDAMAGE), F<int>(v, EV_DEADFLAG),
        F<int>(v, EV_SOLID), F<int>(v, EV_EFFECTS), ShTeamOfEntity(e), String(F<int>(v, 0xc8)) ? String(F<int>(v, 0xc8)) : "");
}

static bool ShNestTurret(void* e, int team)
{
    const char* cls = ClassName(e);
    // (the nests' towers are shelter_team_gasturret, zb_gastower.mdl, 1000 health, team 0: the debug log of the third
    // test; the teams' own turrets share the prefix, so the others of it are left out)
    if (!cls || !strstr(cls, "turret") || strstr(cls, "missile") || strstr(cls, "ammo") || strstr(cls, "_point") ||
        strstr(cls, "manager") || strstr(cls, "btn") || strstr(cls, "spawn") ||
        (!strncmp(cls, "shelter_team_", 13) && strcmp(cls, "shelter_team_gasturret")) || !strncmp(cls, "weapon_", 7) ||
        !strncmp(cls, "sfturret", 8))
        return false;
    ShNestReport(e);
    unsigned char* v = Vars(e);
    if (F<int>(v, EV_DEADFLAG) != 0 || (F<int>(v, EV_EFFECTS) & 0x80 /* EF_NODRAW */))
        return false;
    return F<float>(v, EV_HEALTH) > 0.0f || F<float>(v, EV_TAKEDAMAGE) > 0.0f;
}

static void* ShNestNear(V3 at, float range, int team)
{
    void* best = nullptr;
    float bestD = range;
    for (void* e : ShWatched(SHW_TURRET))
    {
        float d = Len(Center(e) - at);
        if (d < bestD && ShNestTurret(e, team))
        {
            bestD = d;
            best = e;
        }
    }
    return best;
}

static bool ShBigMonster(void* e)
{
    if (!e || !IsLivingMonster(e))
        return false;
    // the minibosses and bosses wear the zbs_boss models (zbs_bossS_jun00, zbs_bossL_big00 in the logs); the night's zombies
    // grow stronger with the days, so health alone could make the bots run from all of them
    unsigned char* v = Vars(e);
    float hp = F<float>(v, EV_MAX_HEALTH) > F<float>(v, EV_HEALTH) ? F<float>(v, EV_MAX_HEALTH) : F<float>(v, EV_HEALTH);
    const char* model = String(F<int>(v, 0xc8));
    return (hp >= SH_BIG_HP && model && strstr(model, "boss")) || hp >= 15000.0f;
}

static void* ShBigNear(V3 at, float range)
{
    void* best = nullptr;
    float bestD = range;
    for (void* e : ShWatched(SHW_BIG))
    {
        float d = Len(Center(e) - at);
        if (d < bestD && ShBigMonster(e))
        {
            bestD = d;
            best = e;
        }
    }
    return best;
}

// the paths' extra cost per navigation area (botassist.cpp's g_navRouteCost), every 2 s
static std::vector<float> g_shNestCost;
static float g_shNestCostAt = -100;
static int g_shNestCostLevel = -1, g_shNestCount = -1;

static const std::vector<float>* ShNestRouteCost(int team)
{
    float now = Now();
    if (g_shNestCostLevel == g_nav.level && now >= g_shNestCostAt && now < g_shNestCostAt + 2.0f)
        return g_shNestCost.empty() ? nullptr : &g_shNestCost;
    g_shNestCostAt = now;
    g_shNestCostLevel = g_nav.level;
    std::vector<V3> nests, bigs;
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        if (ShNestTurret(e, team))
            nests.push_back(Center(e));
        else if (ShBigMonster(e))
            bigs.push_back(Center(e)); // (a miniboss or the boss: the bots backed off from one again and again on their way home, issue #76)
    });
    if ((int)nests.size() != g_shNestCount)
    {
        static int reports = 0;
        if (reports++ < 20)
        {
            Log("Shelter: %d zombie turrets on the map: the paths go around them (%.0f u)", (int)nests.size(), SH_NEST_AVOID);
            for (size_t i = 0; i < nests.size() && i < 16; i++)
                Log("Shelter:   zombie turret at %.0f %.0f %.0f", nests[i].x, nests[i].y, nests[i].z);
        }
        g_shNestCount = (int)nests.size();
    }
    g_shNestCost.clear();
    if (nests.empty() && bigs.empty())
        return nullptr;
    g_shNestCost.assign(g_nav.areas.size(), 0.0f);
    for (size_t i = 0; i < g_nav.areas.size(); i++)
    {
        for (auto& n : nests)
            if (Len(g_nav.areas[i].center - n) < SH_NEST_AVOID)
            {
                g_shNestCost[i] = 4000.0f;
                break;
            }
        for (auto& m : bigs)
            if (g_shNestCost[i] == 0.0f && Len(g_nav.areas[i].center - m) < SH_BIG_KEEP + 200.0f)
            {
                g_shNestCost[i] = 4000.0f;
                break;
            }
    }
    return &g_shNestCost;
}

// a point `dist` away from `from`, on the navigation mesh, the straight way first then turning
static bool ShAwayPoint(V3 me, V3 from, float dist, V3& out)
{
    V3 away = me - from;
    away.z = 0;
    float l = Len2D(away);
    float base = l > 1.0f ? YawOf(away) : Rnd() * 360.0f;
    static const float turns[] = { 0, 35, -35, 70, -70, 110, -110 };
    for (float t : turns)
    {
        V3 p = me + YawDir(base + t) * dist;
        p.z = me.z;
        if (AreaAt(p) >= 0 || AreaAt(p + V3{ 0, 0, 40 }) >= 0)
        {
            out = p;
            return true;
        }
    }
    return false;
}

// ShelterGoal: out of a nest's reach and away from a big monster (true: goal set)
static bool ShKeepAway(void* bot, ShBot& b, V3 pos, V3& goal, float& arrive)
{
    float now = Now();
    int team = TeamOf(bot);
    V3 from{};
    float want = 0;
    bool byNest = false;
    if (void* nest = ShNestNear(pos, SH_NEST_REACH, team))
    {
        byNest = true;
        from = Center(nest);
        want = SH_NEST_REACH + 60.0f - Len(from - pos); // (just out of reach: its gun still hits it from there)
    }
    else if (void* big = ShBigNear(pos, SH_BIG_KEEP))
    {
        from = Center(big);
        want = SH_BIG_KEEP + 200.0f - Len(from - pos);
    }
    else if (now < b.backOffUntil && Len2D(b.backOffFrom - pos) > 60.0f)
    {
        // (out of reach now: on to the point it chose, not back in at once)
        goal = b.backOffFrom;
        arrive = 60.0f;
        return true;
    }
    else
        return false;
    V3 p;
    if (!ShAwayPoint(pos, from, want > 150.0f ? want : 150.0f, p))
        return false;
    if (now >= b.backOffUntil)
    {
        // a new back-off: the third in 40 s on the way to the same thing and that thing is given up for 3 minutes (Freya
        // walked to a black market past a nest and backed off every 2-3 s for minutes, issue #76's "stuck around the
        // nests with buy zone"). Not home, healing or defending: those it can't give up (the paths go around instead).
        if (b.backOffFor != b.object || b.backOffTask != (int)b.task || now - b.backOffFirst > 40.0f)
        {
            b.backOffFor = b.object;
            b.backOffTask = (int)b.task;
            b.backOffFirst = now;
            b.backOffCount = 0;
            b.backOffNests = 0;
        }
        if (byNest)
            b.backOffNests++;
        if (++b.backOffCount >= 3 && b.object && b.task != SH_HOME && b.task != SH_HEAL && b.task != SH_DEFEND && b.task != SH_REST)
        {
            b.useless[b.object] = now + 180.0f;
            // a raid held up by a big zombie (it walks on, a nest doesn't): 30 s, still in its group, which regroups
            // meanwhile (Greta left the raid for a big zombie in the middle of the map, 2026-11-29)
            if (b.task == SH_RAID && b.backOffNests < 3)
            {
                b.useless[b.object] = now + 30.0f;
                b.raidBigUntil = now + 30.0f;
                Log("Shelter: '%s' is held up on its raid by a big zombie: tries again in 30 s", ShBotName(bot).c_str());
            }
            if (b.task == SH_BUY)
            {
                if (unsigned char* rules = ShRules())
                    b.boughtDay = ShDay(rules);
                // a nest turret each time: its way there from where it lives crosses a nest, and it gave up on the same
                // one each day and walked back in the next (Kenji, issue #76): this bot leaves that buy zone for the rest
                // of the map. Only this bot: whether the way crosses a nest depends on where it comes from (marked for all,
                // the second buy zone went too and nobody could buy, 2026-11-29); a big zombie walks away (3 min only).
                if (b.backOffNests >= 3)
                {
                    b.useless[b.object] = now + 36000.0f;
                    Log("Shelter: '%s' leaves the buy zone at %.0f %.0f for the rest of the map (a zombie nest on its way there)",
                        ShBotName(bot).c_str(), Center(b.object).x, Center(b.object).y);
                }
            }
            b.next = 0; // (decides again now)
            b.backOffCount = 0;
            b.backOffNests = 0;
            static int givenUp = 0;
            if (givenUp++ < 40)
                Log("Shelter: '%s' backed off 3 times in 40 s on its way to a %s (task %d): leaves it for 3 min", ShBotName(bot).c_str(),
                    ClassName(b.object), (int)b.task);
        }
        static int reports = 0;
        if (reports++ < 40)
            Log("Shelter: '%s' backs off from a %s %.0f u away", ShBotName(bot).c_str(), ShNestNear(pos, SH_NEST_REACH, team) ?
                "zombie turret" : "big zombie", Len(from - pos));
    }
    b.backOffUntil = now + 1.5f;
    b.backOffFrom = p;
    b.fight = nullptr;
    goal = p;
    arrive = 50.0f;
    return true;
}

// ShelterTarget: with a gun, a nest turret it sees within 1000 is shot (from out of its reach: ShKeepAway); the axe never
// goes for a big monster
static void* ShNestTarget(void* bot, ShBot& b, V3 eye, void* best)
{
    float now = Now();
    if (best && ShBigMonster(best) && now < b.noGunUntil)
        best = nullptr;
    bool gun = now >= b.noGunUntil && ShGunBeatsAxeRaw(bot);
    // (a zombie on top of it comes first; the nest's elite doesn't: they fought it between its two turrets and died)
    if (!gun || (best && IsLivingMonster(best) && !ShBigMonster(best) && Len(Center(best) - eye) < 400.0f))
        return best;
    // the turret is shot only with a real line to it (the trace touches it: they shot at one through a wall) and from
    // where a gun hits it (850)
    void* nest = ShNestNear(eye, 850.0f, TeamOf(bot));
    if (nest)
    {
        TraceResult tr;
        Trace(eye, Center(nest), bot, 0, tr);
        if (tr.pHit == nest || (tr.flFraction >= 1.0f && !tr.fStartSolid))
            return nest;
    }
    // a turret it can't hit from here: not the elite next to it either (it backs off instead: ShKeepAway)
    if (best && ShBigMonster(best) && ShNestNear(Center(best), 900.0f, TeamOf(bot)))
        return nullptr;
    return best;
}

// ---------------------------------------------------------------- Wrecking Team: C4 on the walls only it brings down
// Wrecking Team (skill 25) lets its player use the C4 against objects: the ordinary weapon_c4 (slot 5); planted in this mode (CC4's plant,
// 0x10ff8500 -> 0x10ff8e40) it becomes a shelter C4 (CGrenade::ShelterTeamC4Think 0x1148a6c0). Its blast (0x1148aa90, 25 s later, 600 units)
// sets off the things that take no damage at all: the map's "c4_object_brk" (wrecks and walls across the streets, Hellride's control rooms).
// To the wooden barricades (zbsbreak) it does nothing: the game measures how far they are from their origin, which for them is the middle of
// the map (planted right at one on Hellride, it lost no health). Those go down with axes and guns.
// A bot with the skill, sent to such a wall by a player, walks up to it, asks for its C4, holds attack until it's planted (the slot is
// empty), and everybody stays away from it until it has gone off.
static bool ShC4Wall(void* e)
{
    const char* cls = e ? ClassName(e) : nullptr;
    if (!cls || strcmp(cls, "func_breakable") || !F<int>(Vars(e), EV_SOLID) || !F<int>(Vars(e), 0x1fc /* targetname */))
        return false;
    return !strcmp(String(F<int>(Vars(e), 0x1fc)), "c4_object_brk");
}

struct ShLiveC4
{
    V3 at;
    float until;
};
static std::vector<ShLiveC4> g_shC4s;
static const float SH_C4_BLAST = 640.0f;

// the nearest place, walking, that none of them reaches (straight away from it there's often a wall: a bot stood against one until its own
// C4 killed it, and walls don't stop this blast)
static bool ShSafeFromC4(V3 pos, V3& out)
{
    const std::vector<float> walk = OmFar({ pos }); // (other_goals.inl)
    int best = -1;
    for (size_t i = 0; i < walk.size(); i++)
    {
        if (walk[i] > 1e29f || (best >= 0 && walk[i] >= walk[best]))
            continue;
        const V3 p = g_nav.areas[i].center;
        if (std::all_of(g_shC4s.begin(), g_shC4s.end(), [&](const ShLiveC4& c) { return Len2D(c.at - p) > SH_C4_BLAST + 40.0f; }))
            best = (int)i;
    }
    if (best < 0)
        return false;
    out = g_nav.areas[best].center;
    return true;
}

// out of the reach of a C4 about to go off
static bool ShC4Away(ShBot& b, V3 pos, V3& goal, float& arrive, float now)
{
    for (size_t i = 0; i < g_shC4s.size();)
        if (now > g_shC4s[i].until || g_shC4s[i].until - now > 90.0f)
            g_shC4s.erase(g_shC4s.begin() + i);
        else
            i++;
    for (const ShLiveC4& c : g_shC4s)
    {
        if (Len2D(c.at - pos) > SH_C4_BLAST)
            continue;
        if (now >= b.c4AwayUntil || b.c4AwayUntil - now > 9.0f)
        {
            if (!ShSafeFromC4(pos, b.c4AwayTo))
                b.c4AwayTo = pos;
            b.c4AwayUntil = now + 8.0f;
        }
        if (Len2D(b.c4AwayTo - pos) < 1.0f)
            return false; // (nowhere to go)
        goal = b.c4AwayTo;
        arrive = 50.0f;
        return true;
    }
    return false;
}

static bool ShHasC4(void* bot)
{
    const char* c = SlotClassRaw(bot, 5);
    return c && !strcmp(c, "weapon_c4");
}

static bool ShC4InHand(void* bot)
{
    unsigned char* p = (unsigned char*)PrivateOf(bot);
    if (!p || !Readable(p + PLAYER_ITEMS + 16 * 5, 8) || !Readable(p + SHP_ACTIVE_ITEM, 4))
        return false;
    void* inHand = *(void**)(p + SHP_ACTIVE_ITEM);
    return inHand && inHand == *(void**)(p + PLAYER_ITEMS + 16 * 5 + 4) && ShHasC4(bot);
}

// it has the skill and a C4, or the game would give it one now. Learning Wrecking Team doesn't give any: the key of the special
// skill does ("zsht_skill_tier4", 0x10841570), one at a time, and the next a while after it (rules + 0x2718, 12 bytes a player: when
// it's ready). The bots never pressed it, so none ever had a C4 (seen on Hellride, 2027-01-01)
static bool ShC4Ready(void* bot)
{
    if (ShSkillLevel(bot, 25) <= 0)
        return false;
    if (ShHasC4(bot))
        return true;
    unsigned char* rules = ShRules();
    unsigned char* at = rules && g_IndexOfEdict ? rules + 0x9c6 * 4 + g_IndexOfEdict(bot) * 12 : nullptr;
    return at && Readable(at, 4) && *(float*)at < Now();
}

// it goes to bring this wall down with its C4 (the goal comes right up to it)
static bool ShWantsC4(void* bot, ShBot& b)
{
    return b.task == SH_BREAK && ShC4Wall(b.object) && ShC4Ready(bot);
}

// the weapon handling's turn (ShelterBotThink): true while it plants (no other weapon is drawn)
static bool ShC4Think(void* bot, ShBot& b, V3 me, float now)
{
    if (b.c4Planting && !ShHasC4(bot))
    {
        // planted (the C4 left its slot): away from it
        b.c4Planting = false;
        unsigned char* mp = *(unsigned char**)(0x121d343c + g_mpDelta);
        const int timer = mp && Readable(mp + 0x2ec, 4) ? *(int*)(mp + 0x2ec) : 25;
        g_shC4s.push_back({ me, now + (std::min)((std::max)(timer, 5), 60) + 1.0f });
        b.sentBreak = nullptr; // done
        static int reports = 0;
        if (reports++ < 20)
            Log("Shelter: '%s' planted its C4 (Wrecking Team), goes off in %d s: away from it", ShBotName(bot).c_str(), timer);
        ShSay(bot, b, SAY_BREAK, 30.0f, "C4 planted! %d seconds, get away from it!", timer);
        return false;
    }
    const bool wants = ShWantsC4(bot, b);
    const float left = wants ? Len2D(ShClosest(me, b.object) - me) : 1e9f;
    if (wants && left < 250.0f && !ShHasC4(bot))
    {
        // (once near: the game puts the C4 in its hand with it)
        if (now >= b.c4Ask || b.c4Ask - now > 3.0f)
        {
            b.c4Ask = now + 3.0f;
            FakeCommand(bot, "zsht_skill_tier4");
            Log("Shelter: '%s' asks for its C4 (Wrecking Team): %s", ShBotName(bot).c_str(), ShHasC4(bot) ? "has it" : "not given");
        }
        if (!ShHasC4(bot))
            return false;
    }
    if (!wants || left > 80.0f)
    {
        b.c4Planting = false;
        return false;
    }
    if (!b.c4Planting)
        b.c4Since = now;
    b.c4Planting = true;
    if (now - b.c4Since > 15.0f)
    {
        // the game didn't take it here (not on the ground, or not a place for it): the axe and guns again for a while
        b.c4Planting = false;
        b.useless[b.object] = now + 60.0f;
        Log("Shelter: '%s' couldn't plant its C4 at a %s in 15 s", ShBotName(bot).c_str(), ClassName(b.object));
        return false;
    }
    if (!ShC4InHand(bot) && now >= b.switchAt)
    {
        FakeCommand(bot, "weapon_c4");
        b.switchAt = now + 1.0f;
    }
    return true;
}

// the last word on a bot that plants its C4 (botassist.cpp, after everything else): still, on its feet, and the trigger down. Whatever
// gets a stuck bot moving again made it jump every second, and each jump starts the three seconds all over
static void ShPlantStill(void* bot, float& fwd, float& side, unsigned short& buttons)
{
    auto it = g_shBots.find(bot);
    if (it == g_shBots.end() || !it->second.c4Planting || !ShRules() || !ShC4InHand(bot))
        return;
    fwd = side = 0;
    buttons = (unsigned short)((buttons & ~(IN_JUMP | IN_DUCK)) | IN_ATTACK);
}

// ShelterSwing's first look: holding the C4 next to its wall, attack stays down until it's planted
static int ShC4Button(void* bot, ShBot& b)
{
    return b.c4Planting && ShC4InHand(bot) ? IN_ATTACK : 0;
}

// ---------------------------------------------------------------- contribution: only for the team's own buildings
// The buildings' TakeDamage (0x10894e40, shared by the turrets, walls, gates, traps... of both teams) asks the rules
// (0x10838150) whether the attacking player has contributed enough: contribution (rules +0x1966 + index*2, the tab's
// score) at least (day - 1) x 150 (setting 0x11e5921c); not enough and the hit does nothing ("lack of contribution").
// The check stops a player who did nothing from taking the team's base apart, but it is asked for the other team's
// buildings too: in Team Match a player with a low score couldn't break an enemy turret, and neither could the bots
// (issue #76). The call (0x1089546d, this = the rules, the attacker on the stack, the building in ebx) goes through
// ShContribStub: a building of another team is hit without the check, the team's own still asks the game.
static const DWORD MP_SHT_CONTRIB_SITE = 0x1089546d, MP_SHT_CONTRIB_CHECK = 0x10838150;
static DWORD g_shContribCheck;

static int __cdecl ShContribExempt(unsigned char* building, unsigned char* player)
{
    __try
    {
        if (!building || !player || !Readable(building + PLAYER_TEAM, 4) || !Readable(player + PLAYER_TEAM, 4))
            return 0;
        int bt = *(int*)(building + PLAYER_TEAM), pt = *(int*)(player + PLAYER_TEAM);
        return bt != pt && pt > 0 ? 1 : 0;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

static __declspec(naked) void ShContribStub()
{
    __asm {
        mov eax, [esp + 4]  // the attacker
        push ecx            // the rules (the game's check is a thiscall)
        push eax
        push ebx            // the building
        call ShContribExempt
        add esp, 8
        pop ecx
        test eax, eax
        jz ask
        mov al, 1
        ret 4
    ask:
        jmp dword ptr [g_shContribCheck] // its own return goes back to TakeDamage
    }
}

static void InstallShContribution(DWORD delta)
{
    unsigned char* site = (unsigned char*)(MP_SHT_CONTRIB_SITE + delta);
    if (!Readable(site, 5) || site[0] != 0xe8)
        return;
    DWORD target = (DWORD)(site + 5 + *(int*)(site + 1));
    if (target == (DWORD)ShContribStub)
        return;
    if (target != MP_SHT_CONTRIB_CHECK + delta)
    {
        Log("Zombie Shelter: the buildings' damage has unexpected code: the contribution check stays on enemy buildings");
        return;
    }
    g_shContribCheck = target;
    DWORD old;
    VirtualProtect(site, 5, PAGE_EXECUTE_READWRITE, &old);
    *(int*)(site + 1) = (int)((unsigned char*)ShContribStub - (site + 5));
    VirtualProtect(site, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), site, 5);
    Log("Zombie Shelter: the other team's buildings take hits without the contribution check (the team's own still ask it)");
}

// ---------------------------------------------------------------- sh_day: a test command
// "sh_day <n>" (sv_cheats 1) puts the match on the morning of day n: the phase counter (rules +0x214, day n = phases
// 2n-1 and 2n) becomes 2n-1. Only the counter: what the game does at each dawn (skill points, the night's end) doesn't
// happen for the skipped days. For testing what depends on the day: the contribution check ((day - 1) x 150), the
// raids (day 3)... Without an argument it prints the day.
static void CmdShDay()
{
    unsigned char* rules = ShRules();
    if (!rules)
    {
        Con("sh_day: not in a Zombie Shelter match\n");
        return;
    }
    const char* a = g_CmdArgv(1);
    if (!a || !*a)
    {
        Con("sh_day: day %d (phase %d, %s). sh_day <n> (sv_cheats 1) goes to the morning of day n\n", ShDay(rules),
            *(int*)(rules + SH_PHASE), ShNight(rules) ? "night" : "day");
        return;
    }
    if (!g_CVarGetFloat || g_CVarGetFloat("sv_cheats") == 0.0f)
    {
        Con("sh_day: needs sv_cheats 1\n");
        return;
    }
    int day = atoi(a);
    if (day < 1 || day > 99)
    {
        Con("sh_day: a day from 1 to 99\n");
        return;
    }
    int before = ShDay(rules);
    *(int*)(rules + SH_PHASE) = 2 * day - 1;
    Con("sh_day: day %d -> %d (contribution needed to hit a building now: %d)\n", before, ShDay(rules), (day - 1) * 150);
    Log("Zombie Shelter: sh_day %d (was day %d; test command)", day, before);
}
