// Prop Hunt (mode 49, CSOGameRulesVoxelPropHunt): hiders turned into Studio props against seekers. The game has no bot
// AI for it; botassist plays both sides. Only runs in its mode. Untested in game (written 2026-12-19).
// The game's rules (mp.dll, vtable 0x1195d148):
// - a round (rules +0x25c, its end at +0x260): 1 wait, 2 the hiders choose a prop (15 s), 3 they hide (20 s), 4 the seekers
//   go (75 s), 5 a second transformation is announced (20 s), 6 everybody has it (60 s), 7 "burning time" (40 s), 8 the end;
// - each player has modules (0x1087f310, thiscall player, number): 4 the hider's, 5 the seeker's;
// - hider's module: +0x10 state (0 no prop yet, 1 a prop that walks, 2 fixed in place, 3 free camera), +0x14 choosing,
//   +0x18 the prop. 0x10804f00 (thiscall module, 0/1) takes one of the two props offered: that is what the client's
//   "vp_selp <n>" does, but the rules read its number from the engine's command line, which a bot's command doesn't
//   have, so botassist calls it. "vp_ret" offers two others (3 times), "VoxelPropHiderAttack1" turns the prop,
//   "VoxelPropHiderAttack2" fixes it or lets it go again (0.5 s between them). Who doesn't choose gets one of the two;
// - a prop's box is 32 x 32 x 36 with its origin at its feet (a player's is at the waist). Fixed, the player isn't solid:
//   the prop is part of the Studio world ("voxelspawn"), and the game finds the player from what a shot hits there;
// - seekers: 100 health, an M3 with endless shells. A shot that hits no hider costs them health (5), except in the
//   burning time.
// How the bots play:
// - hiders choose after a few seconds (now and then they ask for others), walk to a place of their own (corners, walls,
//   next to the map's props, apart from each other), turn at random and fix themselves. A walking hider that a seeker
//   has in view from afar freezes where it is; one that is hit runs out of sight and hides somewhere else; one left
//   alone for long may move;
// - seekers go round the places nobody has looked at lately and look about. What moves gives itself away (the further,
//   the later); a still prop only by a small chance a second while it is near and in view, better towards the end:
//   a bot knows where the hiders are no more than a person who looks the same way. Seeing a hider hit tells it too.
//   Now and then they shoot a real prop by mistake (only on the game's own maps, where props are told from walls);
//   low on health they shoot only from close by.
static const int MODE_PH = 49;
static const DWORD MP_PH_RULES_VT = 0x1195d148, MP_PH_MODULE = 0x1087f310, MP_PH_CHOOSE = 0x10804f00;
static const int PH_PHASE = 0x25c, PH_STATE = 0x10, PH_CHOOSING = 0x14, PH_PROP = 0x18, PH_SEEKER_FREE = 0x10;
static const int PH_FL_ONGROUND = 0x200;
static const float PH_VIEW = 2200.0f, PH_CONE = 55.0f, PH_STILL_VIEW = 900.0f, PH_SHOOT = 700.0f, PH_CLOSE = 260.0f;

struct PhLook // what a seeker makes of one hider
{
    float notice = 0, seenAt = -100, quietUntil = 0;
    bool sure = false;
    V3 pos{};
};
struct PhBot
{
    int role = 0, prop = -1; // role: 4 hider, 5 seeker (the module's number)
    // hider
    float chooseAt = 0, keyAt = 0, hurtAt = -100, freezeSince = -1, clearSince = -1, moveOnAt = 0, hp = 0;
    int rerolls = 0, turns = 0, lockTries = 0;
    bool frozen = false, choosing = false;
    void* watcher = nullptr;
    float watchAt = 0;
    // seeker
    std::unordered_map<void*, PhLook> looks;
    void* target = nullptr;
    float lookAt = 0, shootAt = 0, triggerUntil = 0, gunAt = 0, mistakeAt = 0, targetHp = 0, reloadAt = 0;
    int missed = 0;
    V3 mistake{};
    float mistakeUntil = 0;
    // both
    bool hasGoal = false;
    V3 goal{};
    float goalAt = 0, waitUntil = 0, phase = 0, report = 0;
    const char* doing = "";
};
static std::unordered_map<void*, PhBot> g_phBots;
static std::vector<std::pair<V3, float>> g_phVisited; // places seekers have looked at, and when
static int g_phPhase = 0, g_phLevel = -1;

static float PhRand(float a, float b) { return a + (b - a) * (rand() % 1000) * 0.001f; }

static int PhReadPhase()
{
    __try
    {
        unsigned char* rules = *(unsigned char**)(MP_GAMERULES + g_mpDelta);
        if (!rules || *(DWORD*)rules != MP_PH_RULES_VT + g_mpDelta)
            return 0;
        return *(int*)(rules + PH_PHASE);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

static unsigned char* PhModule(void* e, int n)
{
    __try
    {
        void* player = PrivateOf(e);
        if (!player)
            return nullptr;
        typedef unsigned char*(__fastcall * ModuleFn)(void* player, void* edx, int n);
        return ((ModuleFn)(MP_PH_MODULE + g_mpDelta))(player, nullptr, n);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return nullptr;
    }
}

static void PhChoose(unsigned char* module, int n)
{
    __try
    {
        typedef void(__fastcall * ChooseFn)(void* module, void* edx, int n);
        ((ChooseFn)(MP_PH_CHOOSE + g_mpDelta))(module, nullptr, n);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        Log("Prop Hunt: choosing a prop failed (exception)");
    }
}

static const char* PhName(void* e) { return String(F<int>(Vars(e), EV_NETNAME)); }

// Where a hider's prop is. In the free camera (state 3) the player is the camera and flies about, while the prop stays where it was
// fixed: seekers that went by the player shot at the camera (#332). The last place before it is kept, every frame.
static std::unordered_map<void*, V3> g_phStands;
static V3 PhStand(void* hider)
{
    unsigned char* m = PhModule(hider, 4);
    auto it = g_phStands.find(hider);
    return m && *(int*)(m + PH_STATE) == 3 && it != g_phStands.end() ? it->second : Origin(hider);
}
static V3 PhPropCenter(void* hider) { return PhStand(hider) + V3{ 0, 0, 18 }; }

template <class Fn> static void PhForPlayers(Fn fn)
{
    auto entOf = (EntityOfIndexFn)((void**)(MP_ENGFUNCS + g_mpDelta))[ENG_PENTITYOFENTINDEX];
    int maxClients = *(int*)((DWORD)*g_pGlobals + GV_MAXCLIENTS);
    for (int i = 1; i <= maxClients && i <= 64; i++)
    {
        void* e = entOf(i);
        if (e && PrivateOf(e) && (F<int>(Vars(e), EV_FLAGS) & FL_CLIENT))
            fn(e);
    }
}

// nothing between the eye and the prop. A fixed one is the world itself: the line ends on it, next to the player's place
static bool PhLine(void* seeker, void* hider)
{
    V3 eye = Eye(seeker), at = PhPropCenter(hider);
    TraceResult tr;
    if (Trace(eye, at, seeker, 0, tr) || tr.pHit == hider)
        return true;
    return Len(Vec(tr.vecEndPos) - at) < 60.0f;
}

static bool PhInView(void* who, V3 at, float cone)
{
    V3 d = at - Eye(who);
    return fabsf(AngleDiff(YawOf(d), F<float>(Vars(who), EV_VANGLE + 4))) < cone;
}

// the nearest seeker on the move with a clear line to this hider; looking: that also has it in front of it
static void* PhSeekerNear(void* hider, float range, bool looking)
{
    void* best = nullptr;
    V3 me = Origin(hider);
    PhForPlayers([&](void* e) {
        if (e == hider || !Alive(e))
            return;
        float d = Len(Origin(e) - me);
        if (d >= range || !PhModule(e, 5) || (looking && !PhInView(e, me, 60.0f)) || !PhLine(e, hider))
            return;
        range = d;
        best = e;
    });
    return best;
}

// ---------------------------------------------------------------- the round, every frame
static void PhFrame()
{
    if (GameMode() != MODE_PH)
        return;
    if (g_phLevel != g_nav.level)
    {
        g_phLevel = g_nav.level;
        g_phBots.clear();
        g_phVisited.clear();
        g_phStands.clear();
        g_phPhase = 0;
    }
    PhForPlayers([](void* e) {
        unsigned char* m = PhModule(e, 4);
        if (m && *(int*)(m + PH_STATE) != 3)
            g_phStands[e] = Origin(e);
    });
    int phase = PhReadPhase();
    float now = Now();
    if (phase != g_phPhase)
    {
        if (phase == 2)
        {
            g_phBots.clear(); // a new round: new sides
            g_phVisited.clear();
        }
        int hiders = 0, seekers = 0;
        PhForPlayers([&](void* e) {
            if (Alive(e))
                hiders += PhModule(e, 4) != nullptr, seekers += PhModule(e, 5) != nullptr;
        });
        Log("Prop Hunt: phase %d -> %d, %d hiders, %d seekers alive", g_phPhase, phase, hiders, seekers);
        g_phPhase = phase;
    }
    // the hiders' choice: they may not be in the world yet, so not in DriveProp
    PhForPlayers([&](void* e) {
        if (!(F<int>(Vars(e), EV_FLAGS) & FL_FAKECLIENT))
            return;
        unsigned char* m = PhModule(e, 4);
        if (!m)
            return;
        PhBot& b = g_phBots[e];
        if (!m[PH_CHOOSING])
        {
            b.choosing = false;
            return;
        }
        if (!b.choosing)
        {
            b.choosing = true;
            b.chooseAt = now + PhRand(1.5f, 7.0f);
        }
        if (now < b.chooseAt && b.chooseAt - now < 20.0f)
            return;
        if (b.rerolls < 2 && rand() % 5 == 0)
        {
            b.rerolls++;
            b.chooseAt = now + PhRand(1.0f, 2.5f);
            FakeCommand(e, "vp_ret"); // two others
            return;
        }
        b.chooseAt = now + 2.0f;
        PhChoose(m, rand() & 1);
        Log("Prop Hunt: hider bot '%s' takes prop %d (state %d)", PhName(e), *(int*)(m + PH_PROP), *(int*)(m + PH_STATE));
    });
}

// ---------------------------------------------------------------- places
// a point of the mesh (its floor), or without one a free point in a random direction
static bool PhRandomPlace(void* bot, V3 me, float minR, float maxR, V3& out)
{
    if (g_nav.ok && !g_nav.areas.empty())
    {
        for (int i = 0; i < 40; i++)
        {
            V3 c;
            if (!g_navSpots.empty() && rand() % 3 == 0)
                c = g_navSpots[rand() % g_navSpots.size()].pos;
            else
            {
                const NavArea& a = g_nav.areas[rand() % g_nav.areas.size()];
                if (a.attr & NAV_JUMP)
                    continue;
                c = a.center;
            }
            float d = Len(c - me);
            if (d >= minR && d <= maxR)
            {
                out = c;
                return true;
            }
        }
        return false;
    }
    float yaw = PhRand(-180.0f, 180.0f) / RAD, r = min(maxR, 700.0f);
    V3 to = me + V3{ cosf(yaw), sinf(yaw), 0 } * r;
    TraceResult tr;
    Trace(me, to, bot, 1, tr);
    out = me + (Vec(tr.vecEndPos) - me) * 0.85f;
    out.z = me.z - 36.0f;
    return Len2D(out - me) > 60.0f;
}

// how good a place is to pass for a prop: walls and props round it, without being shut in
static float PhCover(void* bot, V3 floor)
{
    int near8 = 0;
    bool prop = false;
    V3 c = floor + V3{ 0, 0, 20 };
    TraceResult tr;
    for (int i = 0; i < 8; i++)
    {
        float y = i * 45.0f / RAD;
        if (Trace(c, c + V3{ cosf(y), sinf(y), 0 } * 90.0f, bot, 1, tr))
            continue;
        near8++;
        if (tr.pHit && !strcmp(ClassName(tr.pHit), "voxelspawn"))
            prop = true;
    }
    return (near8 <= 5 ? near8 * 110.0f : 300.0f) + (prop && !g_studioBase.empty() ? 200.0f : 0.0f);
}

static bool PhPickHide(void* bot, PhBot& b, V3 me, void* seeker)
{
    struct Place
    {
        float score;
        V3 at;
    };
    std::vector<Place> places;
    float reach = g_phPhase <= 3 ? 2400.0f : 1300.0f;
    for (int i = 0; i < 26; i++)
    {
        V3 at;
        if (!PhRandomPlace(bot, me, 250.0f, reach, at))
            continue;
        float apart = 700.0f;
        for (auto& kv : g_phBots)
            if (kv.first != bot && kv.second.role == 4 && kv.second.hasGoal)
                apart = min(apart, Len(kv.second.goal - at));
        float score = PhCover(bot, at) + apart * 0.6f + PhRand(0.0f, 300.0f);
        if (seeker)
        {
            V3 away = me - Origin(seeker), d = at - me;
            float dot = (away.x * d.x + away.y * d.y) / (max(Len2D(away), 1.0f) * max(Len2D(d), 1.0f));
            TraceResult tr;
            score += dot * 500.0f;
            if (!Trace(Eye(seeker), at + V3{ 0, 0, 20 }, seeker, 1, tr))
                score += 500.0f; // out of its sight
        }
        places.push_back({ score, at });
    }
    std::sort(places.begin(), places.end(), [](const Place& a, const Place& c) { return a.score > c.score; });
    for (size_t i = 0; i < places.size() && i < 5; i++)
    {
        std::vector<V3> path;
        if (g_nav.ok && !FindPath(me, places[i].at, path))
            continue;
        b.goal = places[i].at;
        b.hasGoal = true;
        b.goalAt = Now();
        return true;
    }
    return false;
}

// where a seeker looks next: what nobody has looked at lately, not the other end of the map first
static bool PhPickSearch(void* bot, PhBot& b, V3 me)
{
    float now = Now(), best = -1e9f;
    for (int i = 0; i < 24; i++)
    {
        V3 at;
        if (!PhRandomPlace(bot, me, 200.0f, 4000.0f, at))
            continue;
        float fresh = 900.0f;
        for (auto& p : g_phVisited)
            if (now - p.second < 60.0f && now >= p.second)
                fresh = min(fresh, Len(p.first - at));
        for (auto& kv : g_phBots)
            if (kv.first != bot && kv.second.role == 5 && kv.second.hasGoal)
                fresh = min(fresh, Len(kv.second.goal - at));
        float score = fresh - 0.25f * Len(at - me) + PhRand(0.0f, 250.0f);
        if (score > best)
        {
            best = score;
            b.goal = at;
            b.hasGoal = true;
        }
    }
    b.goalAt = now;
    return best > -1e8f;
}

// ---------------------------------------------------------------- moving
// One step to goal; view: the direction it looks (the walk is turned to it). False: it is there, or no way
static bool PhWalk(void* bot, BotState& st, V3 me, V3 goal, float arrive, const float* view, float& yaw, float& fwd, float& side,
                   unsigned short& buttons)
{
    fwd = side = 0;
    V3 wp;
    if (Len2D(goal - me) < arrive && fabsf(goal.z - (me.z - 36.0f)) < 80.0f)
        return false;
    if (!NextWaypoint(bot, st, me, goal, arrive, wp))
        return false;
    GdmBot& z = g_gdmBots[bot]; // GdmWalk's stuck and jump state
    float now = Now(), wayYaw = YawOf(wp - me);
    float maxDrop = ZCON_FREE_DROP;
    if (me.z - 4.0f - wp.z > maxDrop)
        maxDrop = min(me.z - 4.0f - wp.z, HURT_DROP_MAX);
    bool setView = false;
    float walkView = yaw;
    GdmWalk(bot, st, z, me, now, wayYaw, wayYaw, maxDrop, walkView, setView, fwd, side, buttons);
    if (!setView)
        walkView = yaw;
    // the same way over the ground, seen from where it looks
    float want = view ? *view : fwd || side ? walkView + atan2f(-side, fwd) * RAD : walkView;
    if (fwd || side)
    {
        float rel = AngleDiff(walkView + atan2f(-side, fwd) * RAD, want) / RAD, speed = 400.0f;
        fwd = cosf(rel) * speed;
        side = -sinf(rel) * speed;
        buttons &= ~(IN_FORWARD | IN_BACK | IN_MOVELEFT | IN_MOVERIGHT);
        buttons |= fwd > 20 ? IN_FORWARD : fwd < -20 ? IN_BACK : 0;
        buttons |= side > 20 ? IN_MOVERIGHT : side < -20 ? IN_MOVELEFT : 0;
    }
    yaw = AngleDiff(want, 0.0f);
    return true;
}

// ---------------------------------------------------------------- hiders
static void PhKey(void* bot, PhBot& b, const char* cmd)
{
    b.keyAt = Now() + 0.7f;
    FakeCommand(bot, cmd);
}

static void PhHider(void* bot, BotState& st, PhBot& b, unsigned char* m, float& yaw, float& pitch, float& fwd, float& side,
                    unsigned short& buttons)
{
    float now = Now(), hp = F<float>(Vars(bot), EV_HEALTH);
    int state = *(int*)(m + PH_STATE), prop = *(int*)(m + PH_PROP);
    V3 me = Origin(bot) + V3{ 0, 0, 36 }; // (a prop's origin is at its feet: where a player's would be, for the walk)
    fwd = side = 0;
    pitch = 0;
    if (prop != b.prop)
    {
        b.prop = prop; // the second transformation: other health
        b.hp = hp;
    }
    if (state == 0 || state == 3)
        return; // not a prop yet
    bool hurt = hp < b.hp - 0.5f;
    b.hp = hp;
    bool fixed = state == 2;
    if (hurt)
    {
        if (now - b.hurtAt > 3.0f)
            DLog("Prop Hunt: hider bot '%s' is hit (%.0f left): it runs", PhName(bot), hp);
        if (now - b.hurtAt > 2.0f || !b.hasGoal)
            PhPickHide(bot, b, me, PhSeekerNear(bot, 3000.0f, false));
        b.hurtAt = now;
        b.frozen = false;
        b.lockTries = 0;
    }
    bool fleeing = now - b.hurtAt < 6.0f && now >= b.hurtAt;
    if (!b.hasGoal && !PhPickHide(bot, b, me, nullptr))
    {
        b.goal = me - V3{ 0, 0, 36 };
        b.hasGoal = true;
        b.goalAt = now;
    }
    bool there = Len2D(b.goal - me) < 40.0f || now - b.goalAt > 40.0f;
    if (now >= b.watchAt || b.watchAt - now > 1.0f)
    {
        b.watchAt = now + 0.15f;
        b.watcher = there || fleeing ? nullptr : PhSeekerNear(bot, 1800.0f, true);
    }
    void* watched = fleeing ? nullptr : b.watcher;

    if (!there && !fleeing)
    {
        // walking in front of a seeker gives it away: stop where it is until nobody looks
        if (watched && !b.frozen)
        {
            b.frozen = true;
            b.freezeSince = now;
            b.clearSince = -1;
        }
        if (b.frozen)
        {
            if (watched)
                b.clearSince = -1;
            else if (b.clearSince < 0)
                b.clearSince = now;
            if (b.clearSince >= 0 && now - b.clearSince > 3.0f)
                b.frozen = false;
            b.goalAt += now - b.freezeSince;
            b.freezeSince = now;
        }
    }
    else
        b.frozen = false;

    bool wantFixed = there || b.frozen;
    b.doing = b.frozen ? "freezes: a seeker looks" : there ? "hides" : fleeing ? "runs" : "goes to its place";
    if (there && fixed && !fleeing)
    {
        // left alone for long: somewhere else, when no seeker is about (not in the last minute)
        if (b.moveOnAt <= 0 || b.moveOnAt > now + 200.0f)
            b.moveOnAt = now + PhRand(45.0f, 130.0f);
        if (now >= b.moveOnAt && g_phPhase >= 4)
        {
            b.moveOnAt = now + PhRand(30.0f, 80.0f);
            if (g_phPhase < 7 && rand() % 2 && !PhSeekerNear(bot, 2200.0f, false))
            {
                DLog("Prop Hunt: hider bot '%s' looks for another place", PhName(bot));
                b.hasGoal = false;
                b.lockTries = 0;
                return;
            }
        }
    }
    if (fixed)
    {
        st.path.clear();
        buttons = 0;
        if (!wantFixed && now >= b.keyAt)
            PhKey(bot, b, "VoxelPropHiderAttack2"); // lets go
        return;
    }
    if (wantFixed)
    {
        st.path.clear();
        buttons = 0;
        bool still = Len2D(Vec((float*)(Vars(bot) + EV_VELOCITY))) < 12.0f && (F<int>(Vars(bot), EV_FLAGS) & PH_FL_ONGROUND);
        if (!still || now < b.keyAt || b.lockTries > 8)
            return;
        if (there && b.turns < 2 && rand() % 2)
        {
            b.turns++;
            PhKey(bot, b, "VoxelPropHiderAttack1"); // the prop turned
            return;
        }
        if (b.lockTries++ == 8)
            Log("Prop Hunt: hider bot '%s' can't fix itself (state %d): it stands still", PhName(bot), state);
        PhKey(bot, b, "VoxelPropHiderAttack2");
        return;
    }
    b.turns = 0;
    b.lockTries = 0;
    if (!PhWalk(bot, st, me, b.goal, 36.0f, nullptr, yaw, fwd, side, buttons) && Len2D(b.goal - me) >= 40.0f)
        b.hasGoal = false; // no way there
    else if (g_gdmBots[bot].stuck >= 4)
    {
        g_gdmBots[bot].stuck = 0;
        b.hasGoal = false;
    }
}

// ---------------------------------------------------------------- seekers
// four times a second: what it makes of the hiders it has in view
static void PhWatch(void* bot, PhBot& b, float dt)
{
    float now = Now();
    V3 eye = Eye(bot);
    float better = g_phPhase >= 7 ? 2.6f : g_phPhase >= 6 ? 1.6f : 1.0f;
    PhForPlayers([&](void* e) {
        unsigned char* m = e == bot || !Alive(e) ? nullptr : PhModule(e, 4);
        if (!m || *(int*)(m + PH_STATE) == 0)
        {
            b.looks.erase(e);
            return;
        }
        PhLook& l = b.looks[e];
        V3 at = PhPropCenter(e);
        float d = Len(at - eye);
        bool sees = d < PH_VIEW && PhInView(bot, at, PH_CONE) && PhLine(bot, e);
        if (!sees)
        {
            l.notice = max(l.notice - dt * 0.4f, 0.0f);
            if (l.sure && now - l.seenAt > 9.0f)
                l.sure = false; // lost it
            return;
        }
        if (l.sure)
        {
            l.seenAt = now;
            l.pos = at;
            return;
        }
        if (now < l.quietUntil && l.quietUntil - now < 60.0f)
            return; // it shot at that one and thought better of it
        const char* why = nullptr;
        if (Len(Vec((float*)(Vars(e) + EV_VELOCITY))) > 20.0f && *(int*)(m + PH_STATE) == 1)
        {
            l.notice += dt / (0.35f + 1.4f * d / PH_VIEW);
            if (l.notice >= 1.0f)
                why = "it moves";
        }
        else if (d < PH_STILL_VIEW && PhRand(0.0f, 1.0f) < 0.06f * better * dt * (1.15f - d / PH_STILL_VIEW))
            why = "it looks out of place";
        if (!why)
            return;
        l.sure = true;
        l.seenAt = now;
        l.pos = at;
        b.missed = 0;
        b.shootAt = now + PhRand(0.3f, 0.8f);
        DLog("Prop Hunt: seeker bot '%s' suspects '%s' at %.0f u: %s", PhName(bot), PhName(e), d, why);
    });
}

// a hider was hit: the seekers that saw it know
static void PhTellHit(void* hider)
{
    for (auto& kv : g_phBots)
    {
        if (kv.second.role != 5 || !Alive(kv.first) || Len(Origin(kv.first) - PhStand(hider)) > 1500.0f ||
            !PhInView(kv.first, PhStand(hider), PH_CONE) || !PhLine(kv.first, hider))
            continue;
        PhLook& l = kv.second.looks[hider];
        l.sure = true;
        l.quietUntil = 0;
        l.seenAt = Now();
        l.pos = PhPropCenter(hider);
    }
}

static void PhSeeker(void* bot, BotState& st, PhBot& b, unsigned char* m, float& yaw, float& pitch, float& fwd, float& side,
                     unsigned short& buttons)
{
    float now = Now(), hp = F<float>(Vars(bot), EV_HEALTH);
    fwd = side = 0;
    buttons = 0;
    if (!m[PH_SEEKER_FREE])
        return; // the hiders still hide
    V3 me = Origin(bot), eye = Eye(bot);
    bool burning = g_phPhase >= 7;
    if (now >= b.lookAt || b.lookAt - now > 1.0f)
    {
        b.lookAt = now + 0.25f;
        PhWatch(bot, b, 0.25f);
    }
    if (now >= b.gunAt || b.gunAt - now > 5.0f)
    {
        b.gunAt = now + 3.0f;
        const char* gun = String(F<int>(Vars(bot), EV_WEAPONMODEL));
        if (!gun || !strstr(gun, "m3"))
            FakeCommand(bot, "weapon_m3");
    }

    // the nearest hider it is sure of
    void* target = nullptr;
    float best = 1e9f;
    for (auto& kv : b.looks)
        if (kv.second.sure && Len(kv.second.pos - eye) < best)
        {
            best = Len(kv.second.pos - eye);
            target = kv.first;
        }
    if (target != b.target)
    {
        b.target = target;
        b.targetHp = target ? F<float>(Vars(target), EV_HEALTH) : 0;
        b.missed = 0;
        st.path.clear();
    }
    if (target)
    {
        PhLook& l = b.looks[target];
        float thp = F<float>(Vars(target), EV_HEALTH);
        if (thp < b.targetHp - 0.5f)
        {
            b.missed = 0;
            PhTellHit(target);
        }
        b.targetHp = thp;
        bool seen = now - l.seenAt < 0.4f;
        V3 at = seen ? PhPropCenter(target) : l.pos;
        V3 d = at - eye;
        float dist = Len(d), aimYaw = YawOf(d) + 1.6f * sinf(now * 2.7f + b.phase);
        float aimPitch = PitchOf(d) + 1.0f * sinf(now * 3.3f + b.phase);
        b.doing = seen ? "shoots at" : "goes after";
        if (!seen || dist > 170.0f)
            PhWalk(bot, st, me, at - V3{ 0, 0, 18 }, 70.0f, &aimYaw, yaw, fwd, side, buttons);
        yaw = AngleDiff(aimYaw, 0.0f);
        pitch = aimPitch;
        if (!seen && dist < 130.0f)
        {
            l.sure = false; // nothing there any more
            return;
        }
        // a wasted shot costs it health: the weaker, the closer it wants to be
        float range = burning ? PH_SHOOT * 1.3f : hp <= 25.0f ? PH_CLOSE : PH_SHOOT;
        if (seen && dist < range && now >= b.shootAt)
        {
            b.shootAt = now + PhRand(0.95f, 1.35f);
            b.triggerUntil = now + 0.12f;
            if (++b.missed > 4 && !burning)
            {
                l.sure = false; // four shots and nothing: it was a prop after all
                l.notice = 0;
                l.quietUntil = now + 15.0f;
                return;
            }
        }
        if (now < b.triggerUntil)
            buttons |= IN_ATTACK;
        b.hasGoal = false;
        return;
    }

    // a real prop taken for a hider: one shot (its health pays for it)
    if (b.mistakeAt <= 0 || b.mistakeAt > now + 120.0f)
        b.mistakeAt = now + PhRand(15.0f, 50.0f);
    if (!g_studioBase.empty() && now >= b.mistakeAt && (hp > 55.0f || burning))
    {
        b.mistakeAt = now + 0.5f;
        float y = (F<float>(Vars(bot), EV_VANGLE + 4) + PhRand(-40.0f, 40.0f)) / RAD, p = PhRand(2.0f, 20.0f) / RAD;
        V3 f{ cosf(p) * cosf(y), cosf(p) * sinf(y), -sinf(p) };
        TraceResult tr;
        if (!Trace(eye, eye + f * 500.0f, bot, 0, tr) && tr.pHit && !strcmp(ClassName(tr.pHit), "voxelspawn"))
        {
            b.mistakeAt = now + PhRand(25.0f, 60.0f);
            b.mistake = Vec(tr.vecEndPos);
            b.mistakeUntil = now + 1.4f;
        }
    }
    if (now < b.mistakeUntil && b.mistakeUntil - now < 3.0f)
    {
        V3 d = b.mistake - eye;
        yaw = AngleDiff(YawOf(d), 0.0f);
        pitch = PitchOf(d);
        b.doing = "shoots at a prop";
        float left = b.mistakeUntil - now;
        if (left < 0.7f && left > 0.55f)
            buttons |= IN_ATTACK;
        return;
    }

    // the round of the places
    if (b.hasGoal && now < b.waitUntil && b.waitUntil - now < 10.0f)
    {
        b.doing = "looks about";
        yaw = AngleDiff(yaw + 70.0f * sinf((b.waitUntil - now) * 1.6f) * 0.04f, 0.0f);
        pitch = 8.0f;
        if (b.waitUntil - now < 0.1f)
            b.hasGoal = false;
        return;
    }
    if (!b.hasGoal || now - b.goalAt > 30.0f || now < b.goalAt || g_gdmBots[bot].stuck >= 4)
    {
        g_gdmBots[bot].stuck = 0;
        b.waitUntil = 0;
        if (!PhPickSearch(bot, b, me))
        {
            b.hasGoal = false;
            return;
        }
    }
    b.doing = "searches";
    V3 wp;
    float wander = yaw;
    if (NextWaypoint(bot, st, me, b.goal, 90.0f, wp))
        wander = YawOf(wp - me) + 38.0f * sinf(now * 1.1f + b.phase);
    // (turning no faster than a person)
    float turn = AngleDiff(wander, yaw);
    wander = yaw + (turn > 8.0f ? 8.0f : turn < -8.0f ? -8.0f : turn);
    if (!PhWalk(bot, st, me, b.goal, 90.0f, &wander, yaw, fwd, side, buttons))
    {
        g_phVisited.push_back({ me, now });
        if (g_phVisited.size() > 60)
            g_phVisited.erase(g_phVisited.begin());
        b.waitUntil = now + PhRand(1.0f, 2.4f);
    }
    pitch = 5.0f + 4.0f * sinf(now * 0.9f + b.phase); // props stand on the floor
    if (b.reloadAt <= 0 || b.reloadAt > now + 60.0f)
        b.reloadAt = now + PhRand(6.0f, 12.0f);
    if (now >= b.reloadAt)
    {
        b.reloadAt = now + PhRand(10.0f, 18.0f);
        buttons |= IN_RELOAD;
    }
}

// the whole drive of a bot in Prop Hunt; false: between rounds, the game's AI
static bool DriveProp(void* bot, BotState& st, float& yaw, float& pitch, float& fwd, float& side, unsigned short& buttons)
{
    if (GameMode() != MODE_PH || g_phPhase < 2)
        return false;
    unsigned char* hider = PhModule(bot, 4);
    unsigned char* seeker = hider ? nullptr : PhModule(bot, 5);
    if (!hider && !seeker)
        return false;
    PhBot& b = g_phBots[bot];
    int role = hider ? 4 : 5;
    if (b.role != role)
    {
        bool choosing = b.choosing;
        float chooseAt = b.chooseAt;
        int rerolls = b.rerolls;
        b = PhBot();
        b.role = role;
        b.choosing = choosing;
        b.chooseAt = chooseAt;
        b.rerolls = rerolls;
        b.phase = (rand() % 628) * 0.01f;
        b.hp = F<float>(Vars(bot), EV_HEALTH);
        st.path.clear();
    }
    // (where it looked last: the game's AI gives its own angles each frame)
    yaw = F<float>(Vars(bot), EV_VANGLE + 4);
    // A person's prop hit by a person: seen by the seeker bots too
    static std::unordered_map<void*, std::pair<int, float>> health;
    static float healthAt = -1;
    float now = Now();
    if (now != healthAt)
    {
        healthAt = now;
        PhForPlayers([&](void* e) {
            unsigned char* m = Alive(e) ? PhModule(e, 4) : nullptr;
            if (!m)
            {
                health.erase(e);
                return;
            }
            std::pair<int, float> cur{ *(int*)(m + PH_PROP), F<float>(Vars(e), EV_HEALTH) };
            auto it = health.find(e);
            if (it != health.end() && it->second.first == cur.first && cur.second < it->second.second - 0.5f)
                PhTellHit(e);
            health[e] = cur;
        });
    }
    if (hider)
        PhHider(bot, st, b, hider, yaw, pitch, fwd, side, buttons);
    else
        PhSeeker(bot, st, b, seeker, yaw, pitch, fwd, side, buttons);
    if (now >= b.report || b.report - now > 20.0f)
    {
        b.report = now + 10.0f;
        V3 o = Origin(bot);
        DLog("Prop Hunt: %s bot '%s' %s%s%s, at %.0f %.0f %.0f, health %.0f%s", hider ? "hider" : "seeker", PhName(bot), b.doing,
             b.target ? " " : "", b.target ? PhName(b.target) : "", o.x, o.y, o.z, F<float>(Vars(bot), EV_HEALTH),
             hider ? *(int*)(hider + PH_STATE) == 2 ? ", fixed" : ", loose" : "");
    }
    return true;
}
