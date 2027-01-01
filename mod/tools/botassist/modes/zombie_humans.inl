// botassist: human bots against zombie players (the PvP zombie modes: Original, Mutation, Hero, Zombie 4: Darkness,
// Zombie Escape...). Included by botassist.cpp at this point (one translation unit: it uses the shared helpers
// defined before it). Only runs where zombies are players: not in the co-op/monster modes, Zombie Giant or Manhunt
// (they drive their bots themselves), Zombie Conquest (its ZConMove calls ZombieFleeMove itself, with its own range), and
// only for a bot that isn't a zombie (player +0x2166) with one close.
//
// The stock AI stands its ground and shoots until the zombie bites. With a zombie in sight within ZombieFleeDistance
// (botassist.ini, or any within 200 u even unseen) the bot keeps the stock AI's aim and fire (only its movement is
// replaced) and backs off: toward a nav area away from the zombies, scored by how far it leads from them, picked
// again every 1.5 to 2.5 s or once reached; a jump now and then with one on its heels. No zombie close: the stock
// AI moves it again.
// It must not kill itself running: the retreat spot is never in a hurt zone, the way there is a nav path (shared
// FindPath: no hurt areas, no deadly drops, drops cost extra so stairs win), and before each step the ground ahead is
// probed (DropAhead): no hurt zone below and no drop deeper than the path allows (FLEE_FREE_DROP without a path). A
// way that fails is turned away from; with no safe way the bot stands and fights. Jumps only on safe ground.
//
// Cloaked zombies: the stock AI drops any enemy whose cloaking module (3) is active (FUN_112f34a0, 0x10880320), and doesn't
// even see one with alpha under 1 (CCSBot::IsVisible, 0x11311ff0), so a cloaked zombie bit them untouched. ZombieCloakAim:
// one in sight within CLOAK_SHOOT_RANGE gets aimed at and shot by botassist, after a moment to notice it (not with a visible
// zombie closer: the stock AI has that one). Backing off needs nothing: ZombieFleeMove counts every zombie by line of sight.
static const float FLEE_FREE_DROP = 120.0f;
static const float CLOAK_SHOOT_RANGE = 300.0f, CLOAK_NOTICE = 0.25f, CLOAK_TURN = 14.0f, CLOAK_FIRE_CONE = 10.0f;
static const int EV_RENDERMODE = 0x160, EV_RENDERAMT = 0x164, RENDER_TRANS_ALPHA = 4, MODULE_CLOAKING = 3;
static const DWORD MP_CLOAK_ACTIVE = 0x10880320;
struct ZfBot
{
    V3 goal{};
    bool has = false, onPath = false;
    float goalUntil = 0, nextJump = 0, nextLog = 0, nextDropLog = 0, cloakSince = 0, cloakLast = 0;
    int cloakShots = 0;
    float nextGroupLog = 0;
    void* aware = nullptr;   // ZombieAwareAim's zombie
    float awareSince = 0, awareLast = -100, awareErr = 0;
    int awareTurns = 0;
    void* near1 = nullptr;   // ZombieNearAim's zombie
    float nearSince = 0, nearLast = -100, nearErrAt = 0, nearErrYaw = 0, nearErrPitch = 0, nearReload = -100, nearPistol = -100, pistolSince = -100, gunAt = -100;
    bool pistol = false;
    int nearTick = 0;
    float lastStockAttack = -100, stareSince = 0;
    int stareShots = 0;
};
static std::map<void*, ZfBot> g_zf;

// Every human bot looked over all the map's entities up to three times per move (backing off, regrouping, cloaked
// zombies) and traced a line of sight to every zombie each time: most of botassist's time with many bots. Now the
// living players are listed once per server frame (ZfPlayers) and a line of sight is kept ZF_SIGHT_KEEP s per pair.
struct ZfPlayer
{
    void* e;
    unsigned char* q; // its CBasePlayer
    V3 at;
    bool zombie;
};
static std::vector<ZfPlayer> g_zfPlayers;
static float g_zfPlayersAt = -1;
static const float ZF_SIGHT_KEEP = 0.15f;
struct ZfSight
{
    float at;
    bool seen;
};
static std::unordered_map<unsigned long long, ZfSight> g_zfSight;

static const std::vector<ZfPlayer>& ZfPlayers()
{
    float now = Now();
    if (now == g_zfPlayersAt)
        return g_zfPlayers;
    if (now < g_zfPlayersAt || g_zfSight.size() > 4096)
        g_zfSight.clear(); // a new map, or old pairs piling up
    g_zfPlayersAt = now;
    g_zfPlayers.clear();
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        if (!(F<int>(Vars(e), EV_FLAGS) & FL_CLIENT) || !Alive(e) || F<int>(Vars(e), EV_DEADFLAG) != 0)
            return;
        unsigned char* q = (unsigned char*)PrivateOf(e);
        if (q && Readable(q, 0x2170))
            g_zfPlayers.push_back({ e, q, Origin(e), q[0x2166] != 0 });
    });
    return g_zfPlayers;
}

// botassist.log, every 10 s in a zombie mode: how bunched up the human bots are, when they are (2 pairs closer than
// 64 u, or 4 within 128 u of one), and where the biggest group is, with the holdout spot it is at. The player saw
// bots bunch up most in the zombie modes; this says in which ones, on which maps and where. (Frame hook.)
static int HoldoutSpotOf(void* bot); // modes/zombie_holdout.inl: -1 none
static void CrowdReport()
{
    static float next = 0;
    static int reports = 0, level = -1;
    float now = Now();
    if (level != g_nav.level)
        level = g_nav.level, reports = 0, next = 0;
    if (now < next && next - now <= 10.0f)
        return;
    next = now + 10.0f;
    int mode = GameMode();
    if (!ZombieMode(mode) || reports >= 300)
        return;
    std::vector<CrowdPt> pts;
    std::vector<void*> who;
    for (const ZfPlayer& pl : ZfPlayers())
        if (!pl.zombie && (F<int>(Vars(pl.e), EV_FLAGS) & FL_FAKECLIENT))
        {
            pts.push_back({ pl.at.x, pl.at.y, pl.at.z });
            who.push_back(pl.e);
        }
    CrowdCount c = CountCrowd(pts, 64.0f, 128.0f);
    if (c.biggestAt < 0 || (c.pairs < 2 && c.biggest < 4))
        return;
    reports++;
    void* e = who[c.biggestAt];
    int spot = HoldoutSpotOf(e);
    char where[32] = "no spot";
    if (spot >= 0)
        snprintf(where, sizeof(where), "holdout spot %d", spot);
    Log("crowd: mode %d, %d human bots, %d pairs within 64 u, biggest group %d within 128 u around '%s' at (%.0f %.0f %.0f) (%s)",
        mode, (int)pts.size(), c.pairs, c.biggest, String(F<int>(Vars(e), EV_NETNAME)), pts[c.biggestAt].x,
        pts[c.biggestAt].y, pts[c.biggestAt].z, where);
}

static bool ZfSees(void* bot, V3 eye, void* target)
{
    float now = Now();
    unsigned long long key = ((unsigned long long)(DWORD)bot << 32) | (DWORD)target;
    auto it = g_zfSight.find(key);
    if (it != g_zfSight.end() && now >= it->second.at && now - it->second.at < ZF_SIGHT_KEEP)
        return it->second.seen;
    bool seen = CanSee(bot, eye, target);
    g_zfSight[key] = { now, seen };
    return seen;
}

static bool ZombieMode(int mode); // botassist.cpp: the modes with zombies
static bool HeroWithChainsaw(void* bot); // modes/zombie_hero.inl

// (only modes with zombies: the regrouping ran in Team Deathmatch too, and every bot gathered round one player)
static bool ZombieFleeMode()
{
    int m = GameMode();
    return cfg.zombieFlee && ZombieMode(m) && !CoopMode() && m != MODE_ZOMBIE_GIANT && m != MODE_ZHE && m != MODE_ZCON &&
           !ZWarMode(m) && m != 46 && m != 47 && m != 11 && m != 13; // (Zombie Touchdown: ZtdMove) not Zombie Union: both teams have zombies and humans, so a zombie may
    // be a teammate (test 2026-12-11: bots backed into corners from their own zombies and shot at them); the stock
    // AI's team check plays it
}

// the living humans of the bot's side (not zombies), other than the bot, within `range`
static std::vector<void*> ZfHumans(void* bot, float range)
{
    std::vector<void*> out;
    V3 me = Origin(bot);
    for (const ZfPlayer& pl : ZfPlayers())
        if (pl.e != bot && !pl.zombie && Len(pl.at - me) <= range)
            out.push_back(pl.e);
    return out;
}

// a nav area 250 to 900 u away in the direction away from the zombies (dir: unit, 2D), farthest from them, and toward
// the other humans (alone, a bot died alone: the user asked them to stay in groups)
static bool ZfRetreatSpot(V3 me, V3 dir, const std::vector<V3>& zombies, V3& out, const std::vector<V3>& friends = {})
{
    if (!g_nav.ok || g_nav.areas.empty())
        return false;
    float best = -1e9f;
    for (int k = 0; k < 60; k++)
    {
        int ai = rand() % (int)g_nav.areas.size();
        const NavArea& a = g_nav.areas[ai];
        if (NavAreaHurts(ai) || InHurtZone(a.center))
            continue;
        V3 to = a.center - me;
        float d = Len2D(to);
        if (d < 250.0f || d > 900.0f || fabsf(to.z) > 120.0f)
            continue;
        float dot = (to.x * dir.x + to.y * dir.y) / d;
        if (dot < 0.25f)
            continue;
        float zd = 1e9f;
        for (auto& z : zombies)
            zd = min(zd, Len2D(a.center - z));
        float score = dot * 400.0f + min(zd, 1200.0f) - 0.3f * d;
        if (!friends.empty())
        {
            float fd = 1e9f;
            for (auto& f : friends)
                fd = min(fd, Len2D(a.center - f));
            score -= 0.5f * min(fd, 1500.0f);
        }
        if (score > best)
        {
            best = score;
            out = a.center;
        }
    }
    return best > -1e9f;
}

static bool ZombieFleeMove(void* bot, BotState& st, float viewYaw, float range, float& fwd, float& side, unsigned short& buttons)
{
    unsigned char* p = (unsigned char*)PrivateOf(bot);
    if (!p || !Readable(p, 0x2170) || p[0x2166])
        return false;
    V3 me = Origin(bot), eye = Eye(bot);
    V3 push{ 0, 0, 0 };
    std::vector<V3> zombies;
    float nearest = 1e9f;
    void* nearestZ = nullptr;
    for (const ZfPlayer& pl : ZfPlayers())
    {
        void* e = pl.e;
        if (e == bot || !pl.zombie)
            continue;
        V3 at = pl.at;
        float d = Len(at - me);
        if (d > range || (d > 200.0f && !ZfSees(bot, eye, e)))
            continue;
        V3 away = me - at;
        away.z = 0;
        float l = Len2D(away);
        if (l < 1.0f)
            continue;
        push = push + away * ((1.2f - d / range) / l); // the closer, the more it counts
        zombies.push_back(at);
        if (d < nearest)
        {
            nearest = d;
            nearestZ = e;
        }
    }
    ZfBot& z = g_zf[bot];
    if (zombies.empty() || Len2D(push) < 0.01f)
    {
        z.has = false;
        return false;
    }
    float now = Now();
    V3 dir = push * (1.0f / Len2D(push));
    V3 toGoal = z.goal - me;
    bool stale = !z.has || now >= z.goalUntil || Len2D(toGoal) < 80.0f ||
                 (toGoal.x * dir.x + toGoal.y * dir.y) < 0; // the zombies came round: it would run into them
    if (stale)
    {
        z.has = true;
        std::vector<V3> friends;
        for (void* h : ZfHumans(bot, 2000.0f))
            friends.push_back(Origin(h));
        z.onPath = ZfRetreatSpot(me, dir, zombies, z.goal, friends);
        if (!z.onPath)
            z.goal = me + dir * 300.0f;
        z.goalUntil = now + 1.5f + Rnd();
    }
    // the way: a nav path to a retreat spot (vetted by FindPath), else straight away from the zombies
    V3 wp;
    // (NextWaypoint walks straight at the goal when FindPath finds no way: a one-point path to another area)
    bool pathed = z.onPath && NextWaypoint(bot, st, me, z.goal, 40.0f, wp) && Len(st.pathGoal - z.goal) < 1.0f &&
                  (st.path.size() > 1 || AreaAt(me) == AreaAt(z.goal));
    if (!pathed)
    {
        wp = me + dir * 100.0f;
        if (z.onPath)
            z.goalUntil = min(z.goalUntil, now + 0.3f); // no path there (a drop, a hurt zone): another spot soon
    }
    float maxDrop = pathed ? HURT_DROP_MAX : FLEE_FREE_DROP;
    float wantYaw = WalkYaw(bot, me, YawOf(wp - me), 40.0f), moveYaw = wantYaw;
    bool safe = !DropAhead(bot, me, moveYaw, 72.0f, maxDrop);
    if (!safe)
    {
        static const float turns[] = { 30, -30, 60, -60, 90, -90, 120, -120, 150, -150 };
        for (float t : turns)
        {
            float y = wantYaw + t;
            V3 head = me + V3{ 0, 0, 20 };
            TraceResult tr;
            if (Trace(head, head + V3{ cosf(y / RAD) * 40.0f, sinf(y / RAD) * 40.0f, 0 }, bot, 1, tr) &&
                !DropAhead(bot, me, y, 72.0f, FLEE_FREE_DROP))
            {
                moveYaw = y;
                safe = true;
                break;
            }
        }
        z.goalUntil = min(z.goalUntil, now + 0.5f);
        if (now >= z.nextDropLog)
        {
            z.nextDropLog = now + 5.0f;
            DLog("zombie flee: bot '%s' stops at a drop / hurt zone (%s)", String(F<int>(Vars(bot), EV_NETNAME)),
                 safe ? "turns away" : "no safe way, stands");
        }
        if (!safe)
        {
            fwd = side = 0;
            buttons &= ~IN_JUMP;
            return true;
        }
    }
    JumpRoom jumpSafe{ bot, me, moveYaw, FLEE_FREE_DROP };
    if (LedgeAhead(bot, me, moveYaw) && jumpSafe())
        buttons |= IN_JUMP;
    if (nearest < 160.0f && now >= z.nextJump && jumpSafe())
    {
        z.nextJump = now + 1.0f + Rnd();
        if (Rnd() < 0.4f)
            buttons |= IN_JUMP;
    }
    // stuck against something: a jump and another spot
    if (Len2D(me - st.lastPos) > 24.0f)
    {
        st.lastPos = me;
        st.lastProgress = now;
    }
    else if (now - st.lastProgress > 1.0f)
    {
        st.lastProgress = now;
        st.nextRepath = 0;
        z.goalUntil = 0;
        if (jumpSafe())
            buttons |= IN_JUMP;
    }
    float rel = (moveYaw - viewYaw) / RAD;
    fwd = cosf(rel) * 250.0f;
    side = -sinf(rel) * 250.0f;
    if (now >= z.nextLog)
    {
        z.nextLog = now + 5.0f;
        DLog("zombie flee: bot '%s' backs off from '%s' (%.0f u, %d zombies close) toward (%.0f %.0f), %.0f u away",
             String(F<int>(Vars(bot), EV_NETNAME)), nearestZ ? String(F<int>(Vars(nearestZ), EV_NETNAME)) : "?", nearest,
             (int)zombies.size(), z.goal.x, z.goal.y, Len2D(z.goal - me));
    }
    return true;
}

// No zombie close: a human bot far from the others walks back to them (the stock AI sent them off alone, and they died
// alone). The group is around the human with the most humans within 400 units; within 350 of it, or with a zombie in
// sight within 700 (the stock AI fights it), the stock AI moves the bot again. Not under a player's orders.
static bool ZombieGroupMove(void* bot, BotState& st, float viewYaw, float& fwd, float& side, unsigned short& buttons)
{
    unsigned char* p = (unsigned char*)PrivateOf(bot);
    if (!p || !Readable(p, 0x2170) || p[0x2166] || st.ordered)
        return false;
    std::vector<void*> humans = ZfHumans(bot, 6000.0f);
    if (humans.empty())
        return false;
    V3 me = Origin(bot), eye = Eye(bot);
    void* anchor = nullptr;
    int bestN = -1;
    float bestD = 1e9f;
    for (void* h : humans)
    {
        int n = 0;
        for (void* o : humans)
            n += o != h && Len(Origin(o) - Origin(h)) < 400.0f;
        float d = Len(Origin(h) - me);
        if (n > bestN || (n == bestN && d < bestD))
        {
            bestN = n;
            bestD = d;
            anchor = h;
        }
    }
    if (!anchor || bestD < 350.0f)
        return false;
    bool zombieSeen = false;
    for (const ZfPlayer& pl : ZfPlayers())
        if (!zombieSeen && pl.zombie && Len(pl.at - me) <= 700.0f && ZfSees(bot, eye, pl.e))
            zombieSeen = true;
    if (zombieSeen)
        return false;
    float now = Now();
    V3 goal = Origin(anchor), wp;
    if (!NextWaypoint(bot, st, me, goal, 40.0f, wp))
        wp = goal;
    float moveYaw = WalkYaw(bot, me, YawOf(wp - me), 40.0f);
    if (DropAhead(bot, me, moveYaw, 72.0f, HURT_DROP_MAX))
        return false; // (the stock AI knows its way better than a fall)
    if (LedgeAhead(bot, me, moveYaw) && !DropAhead(bot, me, moveYaw, 120.0f, FLEE_FREE_DROP))
        buttons |= IN_JUMP;
    if (Len2D(me - st.lastPos) > 24.0f)
    {
        st.lastPos = me;
        st.lastProgress = now;
    }
    else if (now - st.lastProgress > 1.5f)
    {
        st.lastProgress = now;
        st.nextRepath = 0;
        buttons |= IN_JUMP;
    }
    float rel = (moveYaw - viewYaw) / RAD;
    fwd = cosf(rel) * 250.0f;
    side = -sinf(rel) * 250.0f;
    ZfBot& z = g_zf[bot];
    if (now >= z.nextGroupLog)
    {
        z.nextGroupLog = now + 10.0f;
        static int reports = 0;
        if (reports++ < 100)
            Log("zombie modes: bot '%s' alone, %.0f u from the group around '%s' (%d humans with it): goes back to it",
                String(F<int>(Vars(bot), EV_NETNAME)), bestD, String(F<int>(Vars(anchor), EV_NETNAME)), bestN + 1);
    }
    return true;
}

// modes/zombie_holdout.inl: Zombie, Zombie 2 and Zombie Hero's human bots hold a few spots in groups
static bool HoldoutMode();
static float HoldoutFleeRange(void* bot, float normal);
static bool HoldoutMove(void* bot, BotState& st, float viewYaw, float& fwd, float& side, unsigned short& buttons, bool& handled);

static bool ZombieFlee(void* bot, BotState& st, float viewYaw, float& fwd, float& side, unsigned short& buttons)
{
    // (Zombie Escape, mode 20: the way out is forward along the route, ZeMove's; backing off and regrouping held the bots
    // back in corners)
    if (!ZombieFleeMode() || GameMode() == 20)
        return false;
    // (Zombie Hero: the hero with the chainsaw goes at the zombies, the game's AI moves it)
    if (HeroWithChainsaw(bot))
        return false;
    if (HoldoutMode())
    {
        // holding a spot: only a zombie right there makes it back off
        float range = HoldoutFleeRange(bot, cfg.zombieFleeDistance);
        if (ZombieFleeMove(bot, st, viewYaw, range, fwd, side, buttons))
            return true;
        bool handled = false;
        bool moved = HoldoutMove(bot, st, viewYaw, fwd, side, buttons, handled);
        if (handled)
            return moved;
    }
    return ZombieFleeMove(bot, st, viewYaw, cfg.zombieFleeDistance, fwd, side, buttons) || ZombieGroupMove(bot, st, viewYaw, fwd, side, buttons);
}

static bool ZombieCloaked(void* e, unsigned char* q)
{
    unsigned char* v = Vars(e);
    if (F<int>(v, EV_RENDERMODE) == RENDER_TRANS_ALPHA && F<float>(v, EV_RENDERAMT) < 200.0f)
        return true;
    void* mod = ((PlayerModuleFn)(MP_PLAYER_MODULE + g_mpDelta))(q, MODULE_CLOAKING);
    return mod && (((int(__fastcall*)(void*))(MP_CLOAK_ACTIVE + g_mpDelta))(mod) & 0xff) != 0;
}

// true: aim was set and the bot shoots (the caller writes it where the bot looks)
static bool ZombieCloakAimOnly(void* bot, float* aim, unsigned short& buttons)
{
    int m = GameMode();
    if (!ZombieFleeMode() && !(cfg.zombieFlee && (m == MODE_ZCON || ZWarMode(m) || m == 46 || m == 47)))
        return false;
    unsigned char* p = (unsigned char*)PrivateOf(bot);
    if (!p || !Readable(p, 0x2170) || p[0x2166])
        return false;
    V3 me = Origin(bot), eye = Eye(bot);
    // (the cloak first, then the line of sight: nearly always nobody is cloaked, and every zombie near was looked at)
    float nearestCloaked = 1e9f;
    void* cloaked = nullptr;
    for (const ZfPlayer& pl : ZfPlayers())
    {
        float d = Len(pl.at - me);
        if (pl.e != bot && pl.zombie && d <= CLOAK_SHOOT_RANGE && d < nearestCloaked && ZombieCloaked(pl.e, pl.q) && ZfSees(bot, eye, pl.e))
        {
            nearestCloaked = d;
            cloaked = pl.e;
        }
    }
    if (!cloaked)
        return false;
    for (const ZfPlayer& pl : ZfPlayers())
        if (pl.e != bot && pl.zombie && Len(pl.at - me) < nearestCloaked && ZfSees(bot, eye, pl.e))
            return false; // one in plain sight is nearer
    ZfBot& z = g_zf[bot];
    float now = Now();
    if (now - z.cloakLast > 0.5f)
        z.cloakSince = now; // a new one: a moment to notice it
    z.cloakLast = now;
    if (now - z.cloakSince < CLOAK_NOTICE)
        return false;
    V3 to = Center(cloaked) - eye;
    float yaw = YawOf(to), pitch = PitchOf(to);
    float dy = AngleDiff(yaw, aim[1]), dp = pitch - aim[0];
    aim[1] += dy > CLOAK_TURN ? CLOAK_TURN : dy < -CLOAK_TURN ? -CLOAK_TURN : dy;
    aim[0] += dp > CLOAK_TURN ? CLOAK_TURN : dp < -CLOAK_TURN ? -CLOAK_TURN : dp;
    if (fabsf(dy) < CLOAK_FIRE_CONE && fabsf(dp) < CLOAK_FIRE_CONE)
    {
        buttons |= IN_ATTACK;
        static int reports = 0;
        if (z.cloakShots++ == 0 && reports++ < 30)
            Log("zombie flee: bot '%s' shoots at the cloaked zombie '%s', %.0f u away", String(F<int>(Vars(bot), EV_NETNAME)),
                String(F<int>(Vars(cloaked), EV_NETNAME)), nearestCloaked);
    }
    return true;
}

// ---- watching their back (the zombie PvP modes)
// The stock AI only sees what's in front of it, and a bot backing off (ZombieFleeMove walks it away, whichever way it
// looks) or walking to its spot kept looking elsewhere while a zombie came up behind and caught it. The nearest zombie
// in sight (line of sight, all around) within AWARE_RANGE is now looked at after AWARE_NOTICE s, turning AWARE_TURN
// degrees a move, and shot once the aim is within AWARE_FIRE_CONE (a small aim error, new for each zombie), unless the
// stock AI already aims within AWARE_CONE of it. The bot's legs keep their own way: backing off still backs off.
static const float AWARE_RANGE = 650.0f, AWARE_CONE = 25.0f, AWARE_NOTICE = 0.3f, AWARE_TURN = 12.0f, AWARE_FIRE_CONE = 6.0f;

static bool ZombieAwareAim(void* bot, float* aim, unsigned short& buttons)
{
    unsigned char* p = (unsigned char*)PrivateOf(bot);
    if (!p || !Readable(p, 0x2170) || p[0x2166])
        return false;
    V3 me = Origin(bot), eye = Eye(bot);
    void* target = nullptr;
    float nearest = AWARE_RANGE;
    static std::vector<std::pair<float, void*>> close; // nearest first: the first one in sight is it
    close.clear();
    for (const ZfPlayer& pl : ZfPlayers())
        if (pl.e != bot && pl.zombie && Len(pl.at - me) < AWARE_RANGE)
            close.push_back({ Len(pl.at - me), pl.e });
    std::sort(close.begin(), close.end());
    for (auto& c : close)
        if (ZfSees(bot, eye, c.second))
        {
            nearest = c.first;
            target = c.second;
            break;
        }
    ZfBot& z = g_zf[bot];
    float now = Now();
    if (!target)
    {
        z.aware = nullptr;
        return false;
    }
    V3 to = Center(target) - eye;
    float yaw = YawOf(to), pitch = PitchOf(to);
    if (fabsf(AngleDiff(yaw, aim[1])) < AWARE_CONE && fabsf(pitch - aim[0]) < AWARE_CONE)
    {
        z.awareLast = now; // the stock AI has it
        return false;
    }
    if (target != z.aware || now - z.awareLast > 0.5f)
    {
        z.aware = target; // a new one: a moment to notice it
        z.awareSince = now;
        z.awareErr = (Rnd() - 0.5f) * 3.0f;
    }
    z.awareLast = now;
    if (now - z.awareSince < AWARE_NOTICE)
        return false;
    yaw += z.awareErr;
    float dy = AngleDiff(yaw, aim[1]), dp = pitch - aim[0];
    aim[1] += dy > AWARE_TURN ? AWARE_TURN : dy < -AWARE_TURN ? -AWARE_TURN : dy;
    aim[0] += dp > AWARE_TURN ? AWARE_TURN : dp < -AWARE_TURN ? -AWARE_TURN : dp;
    if (fabsf(dy) < AWARE_FIRE_CONE && fabsf(dp) < AWARE_FIRE_CONE)
        buttons |= IN_ATTACK;
    if (z.awareTurns++ == 0)
    {
        static int reports = 0;
        if (reports++ < 40)
            Log("zombie modes: bot '%s' turns to the zombie '%s' %.0f u away (%.0f degrees off its aim)",
                String(F<int>(Vars(bot), EV_NETNAME)), String(F<int>(Vars(target), EV_NETNAME)), nearest, fabsf(dy));
    }
    return true;
}

// Some Transcendence and special weapons in Zombie Z aren't fired by the stock AI even while it aims right at a
// zombie: the bot stares at the zombie without pressing attack. If a human bot has a visible zombie in its crosshairs
// and hasn't fired or reloaded for a moment, pull the trigger for it (pulsed so semi-auto and charge weapons fire too).
static const float STARE_RANGE = 1500.0f, STARE_CONE = 12.0f;

static void ZombieStareFire(void* bot, const float* aim, unsigned short& buttons)
{
    float now = Now();
    ZfBot& z = g_zf[bot];
    if (buttons & (IN_ATTACK | IN_RELOAD))
    {
        z.lastStockAttack = now;
        z.stareSince = 0;
        return;
    }
    unsigned char* p = (unsigned char*)PrivateOf(bot);
    if (!p || !Readable(p, 0x2170) || p[0x2166])
        return;
    V3 me = Origin(bot), eye = Eye(bot);
    void* target = nullptr;
    float nearest = STARE_RANGE;
    for (const ZfPlayer& pl : ZfPlayers())
    {
        if (pl.e == bot || !pl.zombie)
            continue;
        float d = Len(pl.at - me);
        if (d >= nearest)
            continue;
        V3 to = Center(pl.e) - eye;
        if (fabsf(AngleDiff(YawOf(to), aim[1])) >= STARE_CONE || fabsf(PitchOf(to) - aim[0]) >= STARE_CONE)
            continue;
        if (ZfSees(bot, eye, pl.e))
        {
            nearest = d;
            target = pl.e;
        }
    }
    if (!target)
    {
        z.stareSince = 0;
        return;
    }
    if (z.stareSince <= 0 || now < z.stareSince)
    {
        z.stareSince = now;
        return;
    }
    if (now < z.lastStockAttack)
        z.lastStockAttack = -100;
    if (now - z.lastStockAttack < 0.5f || now - z.stareSince < 0.35f)
        return;
    unsigned char* w = ItemHandle(p + PLAYER_ACTIVE_ITEM);
    if (w && Readable(w + 0x160, 4) && *(int*)(w + 0x160) == 0)
        buttons |= IN_RELOAD;
    else if (fmodf(now, 0.23f) < 0.15f)
        buttons |= IN_ATTACK;
    if (z.stareShots++ == 0)
    {
        static int reports = 0;
        if (reports++ < 40)
            Log("zombie modes: bot '%s' stared at '%s' without firing (%s), pulling trigger",
                String(F<int>(Vars(bot), EV_NETNAME)), String(F<int>(Vars(target), EV_NETNAME)),
                String(F<int>(Vars(bot), EV_WEAPONMODEL)));
    }
}

// The play data of people against zombies (2026-12-28..30, 10 matches; otro/tools/playdata/zbeh.py): with one within 300 u they look
// at it 78 % of the time and shoot 55 %; the bots 67 % and 33 %, and even looking straight at it 4 times out of 10 without
// shooting: the game's AI was busy with another one, or took its time. A zombie within NEAR_RANGE in sight is the bot's
// now: it turns to it, shoots (tapping what isn't automatic), and with the magazine empty and the zombie on top of it it draws the
// pistol instead of reloading; the main gun again once there's room. Its reaction and its aim are its skill's.
static const float NEAR_RANGE = 380.0f, NEAR_LEAVE = 460.0f, NEAR_FRONT = 60.0f, NEAR_PISTOL = 260.0f;
// (the game's AI went back to the big gun's reload within the second, and the pistol came out again 4 s later: neither was ready, for
// half a minute at a time. Once out it stays, NEAR_KEEP seconds at most, and the big gun waits for room)
static const float NEAR_KEEP = 9.0f, NEAR_ROOM = 2.5f;

static bool ZombieNearAim(void* bot, BotState& st, float* aim, unsigned short& buttons)
{
    unsigned char* p = (unsigned char*)PrivateOf(bot);
    if (!p || !Readable(p, 0x2170) || p[0x2166])
        return false;
    ZfBot& z = g_zf[bot];
    float now = Now();
    unsigned char *w = ItemHandle(p + PLAYER_ACTIVE_ITEM), *w1 = ItemHandle(p + PLAYER_ITEMS + 16), *w2 = ItemHandle(p + PLAYER_ITEMS + 32);
    if (!w)
        return false;
    V3 me = Origin(bot), eye = Eye(bot);
    if (w != w1 && w != w2)
    {
        // a grenade in its hand and one of them on top of it: the gun, unless its arm is already going (seen in the hidden game: three of sixteen
        // stood with the grenade out at 100 to 190 u)
        unsigned char* knife = ItemHandle(p + PLAYER_ITEMS + 48);
        if (w == knife || (!w1 && !w2) || !Readable(w + 0x60, 4) || *(float*)(w + 0x5c) > 0 || *(float*)(w + 0x60) > 0 ||
            (now - z.gunAt < 1.0f && now >= z.gunAt))
            return false;
        for (const ZfPlayer& pl : ZfPlayers())
            if (pl.e != bot && pl.zombie && Len(pl.at - me) < NEAR_PISTOL && ZfSees(bot, eye, pl.e))
            {
                z.gunAt = z.nearLast = now;
                FakeCommand(bot, w1 ? "slot1" : "slot2");
                break;
            }
        return false;
    }
    if (!Readable(w + 0x160, 4))
        return false;
    void* target = nullptr;
    float nearest = NEAR_LEAVE;
    for (const ZfPlayer& pl : ZfPlayers())
    {
        float d = Len(pl.at - me);
        if (pl.e == bot || !pl.zombie || d > (pl.e == z.near1 ? NEAR_LEAVE : NEAR_RANGE))
            continue;
        if (pl.e == z.near1)
            d -= 80.0f; // (not from one to the other and back)
        if (d >= nearest || ZombieCloaked(pl.e, (unsigned char*)PrivateOf(pl.e)) || !ZfSees(bot, eye, pl.e))
            continue;
        if (!g_roomOpts.watchBack && fabsf(AngleDiff(YawOf(Center(pl.e) - eye), aim[1])) > NEAR_FRONT)
            continue;
        nearest = d;
        target = pl.e;
    }
    if (now < z.nearLast || now < z.nearPistol)
        z.nearLast = z.nearPistol = -100; // a new map
    if (!target)
    {
        if (z.pistol && now - z.nearLast > NEAR_ROOM)
        {
            z.pistol = false;
            FakeCommand(bot, "slot1");
        }
        z.near1 = nullptr;
        return false;
    }
    nearest = Len(Origin(target) - me);
    MatchBot* rb = RoomBotOf(bot, st);
    Skill skill = CurrentSkill(rb ? rb->skill : -1);
    V3 to = Center(target) - eye;
    float yaw = YawOf(to), pitch = PitchOf(to);
    if (target != z.near1)
    {
        bool fresh = now - z.nearLast > 0.6f;
        z.near1 = target;
        // (one it had in front of it already, or the next of a group: hardly any time)
        z.nearSince = now - (!fresh || fabsf(AngleDiff(yaw, aim[1])) < 25.0f ? skill.reaction * 0.7f : 0.0f);
    }
    z.nearLast = now;
    if (now - z.nearSince < skill.reaction)
        return false;
    if (now >= z.nearErrAt || z.nearErrAt > now + 1.0f)
    {
        z.nearErrAt = now + 0.3f + Rnd() * 0.3f;
        z.nearErrYaw = (Rnd() * 2.0f - 1.0f) * skill.error;
        z.nearErrPitch = (Rnd() * 2.0f - 1.0f) * skill.error * 0.6f;
    }
    float dy = AngleDiff(yaw + z.nearErrYaw, aim[1]), dp = pitch + z.nearErrPitch - aim[0];
    auto turn = [](float d) { // fast when far off, settling at the end
        float most = (std::min)(AWARE_TURN, 1.5f + fabsf(d) * 0.35f);
        return d > most ? most : d < -most ? -most : d;
    };
    aim[1] = AngleDiff(aim[1] + turn(dy), 0.0f);
    aim[0] += turn(dp);
    int clip = *(int*)(w + 0x160);
    if (clip == 0)
    {
        int type = w2 && Readable(w2 + 0x160, 4) ? *(int*)(w2 + 0x158) : 0;
        bool second = w == w1 && w2 && w2 != w1 && (*(int*)(w2 + 0x160) > 0 || (type > 0 && type < 0x102 && *(int*)(p + PLAYER_AMMO + 4 * type) > 0));
        buttons &= ~IN_ATTACK;
        const bool mainReady = w == w2 && w1 && w1 != w2 && Readable(w1 + 0x160, 4) && *(int*)(w1 + 0x160) > 0;
        const bool keeps = z.pistol && now - z.pistolSince < NEAR_KEEP && now >= z.pistolSince;
        if (mainReady && now - z.nearPistol > 0.8f)
        {
            z.nearPistol = now;
            z.pistol = false;
            FakeCommand(bot, "slot1"); // the big gun has rounds, this one hasn't
        }
        else if (second && nearest < NEAR_PISTOL && now - z.nearPistol > (keeps ? 0.5f : 4.0f))
        {
            z.nearPistol = now;
            if (!keeps)
                z.pistolSince = now;
            z.pistol = true;
            FakeCommand(bot, "slot2");
        }
        else if (!second || now - z.nearPistol > 0.8f)
            buttons |= IN_RELOAD;
        return true;
    }
    // (a magazine of shells or a long reload with the zombie there: shooting goes first)
    float cone = nearest < 130.0f ? 20.0f : 9.0f;
    if (fabsf(dy) < cone && fabsf(dp) < cone + 4.0f)
    {
        buttons &= ~IN_RELOAD;
        if (HoldsTrigger(bot, st, now) || ++z.nearTick % 3 != 0)
            buttons |= IN_ATTACK;
        else
            buttons &= ~IN_ATTACK;
    }
    return true;
}

// true: aim was set and the bot shoots (the caller writes it where the bot looks)
static bool ZombieCloakAim(void* bot, BotState& st, float* aim, unsigned short& buttons)
{
    if (ZombieCloakAimOnly(bot, aim, buttons))
        return true;
    int m = GameMode();
    if (!ZombieFleeMode() && !(cfg.zombieFlee && (m == MODE_ZCON || ZWarMode(m) || m == 46 || m == 47)))
        return false;
    if (ZombieNearAim(bot, st, aim, buttons))
        return true;
    ZombieStareFire(bot, aim, buttons);
    if (!g_roomOpts.watchBack)
        return false; // the room's option: human bots don't turn to zombies they see
    return ZombieAwareAim(bot, aim, buttons);
}
