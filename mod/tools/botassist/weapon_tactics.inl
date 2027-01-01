// ---------------------------------------------------------------- bots that fight by their weapon (room option weaponTactics)
// User, 2026-12-12: a bot with a shotgun stood still shooting at somebody very far away; SMGs and shotguns should close in, rifles
// keep their distance, snipers stay back and aim at the corners. Why they did that (mp.dll's AttackState::OnUpdate 0x112f34a0):
//  - the game's bots have one combat range for every weapon (+0x37c0, some 375 u), and a bot of skill 0.66 or more doesn't even
//    use it while it sees its enemy: it side steps, or stands ("Crouch and hold attack!");
//  - "is it a shotgun" (0x11314cd0) only knows the M3 and the XM1014: no KSG-12, UTS-15... Snipers are asked to the weapon
//    itself (vfunc 0x20c), all of them know: that's why they did use their scopes well.
// Here: what the bot carries (WtKindOf), how near that wants to be (WT_STYLE) and how it moves while it fights (WtFootwork). The
// sniper's waits: WtPost, a place with a long view of the way the nearest enemy would come by, its gun on the first corner of
// that way it can see; after a while, another one nearer to them. The aim, the shots, the retreats and the reloads stay the
// game's AI's (or the advanced AI's).
// Used in: Original, Deathmatch, Team Deathmatch and their bot versions (0-7; WtStep here, and the advanced AI's footwork and
// round roles), Gun Deathmatch and Super Soldier (GdmMove), Fight Yard (FyPlay, its own posts). Each of them as it was with
// the option off. Not in the zombie and scenario modes, nor in Sudden Death (arenas of a room).
struct WtStyle
{
    const char* name;
    float nearer, farther;   // backs off under the first, closes in over the second
    float walk[2], shoot[2]; // closing in: seconds on the move and seconds stopped to shoot (0: never stops)
    float strafe[2], stand[2]; // at its distance: side steps and stops
    int duck;                // % of the stops crouched, over 500 u
};
// (2026-12-13, after the first test, "they move very slowly": longer moves and shorter stops for all of them)
static const WtStyle WT_STYLE[WT_KINDS] = {
    { "none", 0, 0, { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 }, 0 },
    { "shotgun", 0, 240, { 9, 9 }, { 0, 0 }, { 0.5f, 1.0f }, { 0, 0 }, 0 },
    { "SMG", 100, 420, { 1.5f, 2.5f }, { 0.2f, 0.4f }, { 0.5f, 1.0f }, { 0.15f, 0.35f }, 0 },
    { "rifle", 220, 750, { 1.0f, 1.8f }, { 0.5f, 0.9f }, { 0.6f, 1.1f }, { 0.4f, 0.9f }, 20 },
    { "sniper", 600, 1e9f, { 0, 0 }, { 0, 0 }, { 0.5f, 0.9f }, { 1.0f, 1.7f }, 35 },
    { "machine gun", 300, 1000, { 1.0f, 1.6f }, { 0.9f, 1.5f }, { 0.5f, 0.9f }, { 0.8f, 1.6f }, 40 },
    { "pistol", 130, 550, { 1.2f, 2.0f }, { 0.3f, 0.6f }, { 0.5f, 1.0f }, { 0.3f, 0.6f }, 10 }
};
static const float WT_LEARNED = 220.0f; // a post where recorded players shot from: this much better
static const int WT_ITEM_ID = 0xe4, WT_VT_SNIPER = 0x20c;

struct WtBot
{
    float lastAt = -100, kindAt = 0;
    int kind = WT_NONE, level = -1;
    bool empty = false; // the clip of the gun in hand
    // the fight
    int fightKind = WT_NONE;
    float fightAt = -100, foughtAt = -100, phaseUntil = 0, startDist = 0, bestDist = 0, scale = 1;
    bool closing = false, backing = false, moving = false, duck = false;
    int side = 1;
    V3 enemyAt = { 0, 0, 0 };
    void* enemy = nullptr;
    float keep = 0; // how long it goes on aiming where it lost it
    float hp = 0, hpAt = -100, hitAt = -100; // to know it's being hit
    // the sniper's place
    bool hasPost = false, arrived = false, postDuck = false, owned = false;
    bool hunter = false; // this life it goes after them instead (WtRespawnMode)
    V3 post = { 0, 0, 0 }, watch = { 0, 0, 0 };
    float holdUntil = 0, postUntil = 0, pickAt = 0, waited = 0, frameAt = 0, sweepAt = 0, sweep = 0, drawAt = 0;
    int posts = 0;
    float viewYaw = 0, viewPitch = 0, viewAt = -100;
    V3 idleAt = { 0, 0, 0 }, goTo = { 0, 0, 0 }; // WtIdle: where it has been standing, since; on its way out of there till
    float idleSince = -1, goUntil = 0, goTry = 0;
    GdmBot walk;
};
static std::map<void*, WtBot> g_wtBots;
struct WtStats
{
    int fights[WT_KINDS] = {}, posts = 0, noPost = 0;
    float start[WT_KINDS] = {}, best[WT_KINDS] = {};
};
static WtStats g_wtStats;

// a bot's fight is over: for the report
static void WtCount(WtBot& b)
{
    if (b.startDist <= 0)
        return;
    g_wtStats.fights[b.fightKind]++;
    g_wtStats.start[b.fightKind] += b.startDist;
    g_wtStats.best[b.fightKind] += b.bestDist;
    b.startDist = 0;
}

static bool MdOn(); // bot_mind.inl
static bool WtOn()
{
    return g_roomOpts.weaponTactics;
}

static int FilterSlotItem(void* player, int slot); // (weapon_grades.inl) the item it carries there

// The weapon's own number (+0xe4) is its class in the match, not the item: the item's list is asked with the item. Until
// 2026-12-22 it was asked with the class, and most shotguns, SMGs and machine guns were taken for something else.
static int WtItemKind(void* player, unsigned char* item)
{
    int weapon = *(int*)(item + WT_ITEM_ID), id = FilterSlotItem(player, 1);
    static std::map<std::pair<int, int>, int> known;
    auto it = known.find({ weapon, id });
    if (it != known.end())
        return it->second;
    typedef int(__fastcall * SniperFn)(void* item, void* edx);
    bool sniper = ((SniperFn)(*(void***)item)[WT_VT_SNIPER / 4])(item, nullptr) != 0;
    auto m = cfg.weaponModel.find(id);
    if (m == cfg.weaponModel.end()) // (a mod's gun: what the game's gun it's made on is)
    {
        auto same = cfg.weaponOfClass.find(weapon);
        if (same != cfg.weaponOfClass.end())
            m = cfg.weaponModel.find(same->second);
    }
    auto c = m != cfg.weaponModel.end() ? cfg.weaponCategory.find(m->second) : cfg.weaponCategory.end();
    int cat = c != cfg.weaponCategory.end() ? c->second : 0;
    sniper = sniper || (cat == 4 && m->second.size() > 9 && SniperRes(m->second.substr(9))); // ("models/p_")
    int kind = sniper ? WT_SNIPER : cat == 6 && EqReachOf(m->second.c_str()) > 0 ? WT_SHOTGUN : // (a saw, a flamethrower: close in)
                cat == 1 ? WT_PISTOL : cat == 2 ? WT_SHOTGUN : cat == 3 ? WT_SMG : cat == 5 ? WT_MG : WT_RIFLE;
    known[{ weapon, id }] = kind;
    if (cfg.debug)
        Log("fight by weapon: weapon %d, item %d (%s): kind %d", weapon, id, m != cfg.weaponModel.end() ? m->second.c_str() : "?", kind);
    return kind;
}

// the kind of its primary weapon while it has rounds (a sniper with its pistol out is still a sniper), else a pistol, else none
static int WtReadKind(void* bot, bool& empty)
{
    __try
    {
        unsigned char* pl = (unsigned char*)PrivateOf(bot);
        unsigned char* held = pl ? ItemHandle(pl + PLAYER_ACTIVE_ITEM) : nullptr;
        for (int slot = 1; pl && slot <= 2; slot++)
        {
            unsigned char* it = ItemHandle(pl + PLAYER_ITEMS + 16 * slot);
            if (!it)
                continue;
            int type = *(int*)(it + 0x158), clip = *(int*)(it + 0x160);
            int reserve = type > 0 && type < 0x102 ? *(int*)(pl + PLAYER_AMMO + 4 * type) : 0;
            if (clip <= 0 && reserve <= 0)
                continue;
            empty = held == it && clip <= 0;
            return slot == 2 ? WT_PISTOL : WtItemKind(pl, it);
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
    return WT_NONE;
}

// The deathmatches, where everybody comes back and nobody has a place to defend. The play data of the project's thread
// (2026-12-19, 73 h of bots carrying a sniper in Team Deathmatch, 87% of all the bots in those rooms): 34% of their time in
// waits of 5 s or more, the players with the same guns 19%. So there more than a third of the snipers hunt instead of
// taking posts (another draw each life), and the others' waits are shorter. The modes with rounds are as they were.
static const int WT_HUNTERS = 40; // % of the lives
static bool WtRespawnMode() { int m = GameMode(); return m == 1 || m == 2 || m == 4 || m == 5; }

static WtBot& WtOf(void* bot)
{
    float now = Now();
    if (g_wtBots.size() && g_wtBots.begin()->second.level != g_nav.level)
        g_wtBots.clear(); // another match: the players of the last one are gone
    WtBot& b = g_wtBots[bot];
    if (b.level < 0 || now - b.lastAt > 1.5f || now < b.lastAt)
    {
        WtCount(b);
        b = WtBot(); // a new life
        b.level = g_nav.level;
        b.scale = 0.85f + Rnd() * 0.3f; // not all of them at the same distance
        b.side = rand() % 2 ? 1 : -1;
        b.hunter = rand() % 100 < WT_HUNTERS;
    }
    b.lastAt = now;
    return b;
}

static int WtKindOf(void* bot)
{
    WtBot& b = WtOf(bot);
    float now = Now();
    if (now >= b.kindAt || b.kindAt - now > 1.0f)
    {
        b.kindAt = now + 0.2f;
        b.empty = false;
        b.kind = WtReadKind(bot, b.empty);
    }
    return b.kind;
}

static float WtBetween(const float (&r)[2])
{
    return r[0] + Rnd() * (r[1] - r[0]);
}

// could it still see that place crouched?
static bool WtDuckSees(void* bot, V3 me, V3 at)
{
    TraceResult tr;
    return Trace(me + V3{ 0, 0, -6 }, at, bot, 1, tr);
}

static void WtReport(float now)
{
    static float next = 0;
    if (now < next && next - now < 90.0f)
        return;
    bool first = next <= 0;
    next = now + 60.0f;
    std::string s;
    for (int k = 1; k < WT_KINDS; k++)
        if (int n = g_wtStats.fights[k])
        {
            char t[96];
            snprintf(t, sizeof(t), "%s%s %d (seen at %.0f u, nearest %.0f)", s.empty() ? "" : ", ", WT_STYLE[k].name, n,
                     g_wtStats.start[k] / n, g_wtStats.best[k] / n);
            s += t;
        }
    if (!first && (!s.empty() || g_wtStats.posts))
        Log("fight by weapon: the last minute's fights, on average: %s; snipers took %d places (%d times none was found)", s.c_str(),
            g_wtStats.posts, g_wtStats.noPost);
    g_wtStats = WtStats();
}

// The steps of a fight with an enemy in sight: closing in, backing off, or side steps and stops at its weapon's distance.
// false: nothing to say (no gun)
static bool WtFootwork(void* bot, BotState& st, void* enemy, V3 me, V3 at, float now, WtMove& m)
{
    int kind = WtKindOf(bot);
    if (kind == WT_NONE)
        return false;
    WtBot& b = WtOf(bot);
    const WtStyle& w = WT_STYLE[kind];
    float d = Len(at - me), hp = F<float>(Vars(bot), EV_HEALTH);
    if (now - b.foughtAt > 3.0f || now < b.foughtAt || b.enemy != enemy)
    {
        WtCount(b);
        b.fightKind = kind;
        b.fightAt = now;
        b.startDist = b.bestDist = d;
        b.closing = b.backing = false;
        b.phaseUntil = 0;
        b.keep = kind != WT_SNIPER ? 1.2f + Rnd() * 1.5f : WtRespawnMode() ? 1.8f + Rnd() * 2.0f : 3.5f + Rnd() * 3.0f;
    }
    WtReport(now);
    b.foughtAt = now;
    b.enemy = enemy;
    b.enemyAt = at;
    b.bestDist = min(b.bestDist, d);
    float farther = w.farther * b.scale, nearer = w.nearer * b.scale;
    bool brave = kind == WT_SHOTGUN || kind == WT_SMG;
    bool closing = d > farther * (b.closing ? 0.8f : 1.0f) && (brave || hp > 40.0f);
    bool backing = !closing && (d < nearer * (b.backing ? 1.3f : 1.0f) || (b.empty && d < 700.0f));
    if (closing != b.closing || backing != b.backing)
        b.phaseUntil = 0;
    // somebody who's hit stops going at him and sidesteps (people recorded: 2-5 u farther in the next 2 s; the AI players came 11-31 nearer)
    if (now - b.hpAt < 1.0f && now >= b.hpAt && hp < b.hp - 1.0f)
        b.hitAt = now;
    b.hp = hp;
    b.hpAt = now;
    if (MdOn() && closing && !brave && d < 1400.0f && now - b.hitAt < 1.4f && now >= b.hitAt)
        closing = false;
    b.closing = closing;
    b.backing = backing;
    // Play data, 2026-12-29: people stand to shoot (their speed while they do: 0.1 of their top, the bots' 0.44) and step in between;
    // who has just seen somebody from afar stops and shoots
    bool stands = MdOn() && !brave && !b.empty;
    if (now >= b.phaseUntil || b.phaseUntil - now > 10.0f)
    {
        if (stands && b.phaseUntil <= 0 && d > 350.0f && !backing)
            b.moving = rand() % 100 < 85;
        b.moving = !b.moving;
        if (closing && w.shoot[1] <= 0)
            b.moving = true;
        if (!closing && !backing && w.stand[1] <= 0)
            b.moving = true;
        if (b.moving)
            b.side = kind == WT_SNIPER ? -b.side : rand() % 3 ? -b.side : b.side; // (a sniper: out of its corner and back)
        float len = closing ? (b.moving ? (w.shoot[1] <= 0 ? 0.5f + Rnd() * 0.5f : WtBetween(w.walk)) : WtBetween(w.shoot))
                  : backing ? (b.moving ? 0.7f + Rnd() * 0.5f : kind == WT_SNIPER ? 0.5f + Rnd() * 0.4f : 0.25f + Rnd() * 0.3f)
                            : (b.moving ? WtBetween(w.strafe) : WtBetween(w.stand));
        if (stands && !backing)
            len *= b.moving ? 0.65f : 1.35f;
        b.phaseUntil = now + len;
        b.duck = !b.moving && !backing && d > (stands ? 350.0f : 500.0f) && rand() % 100 < w.duck + (stands ? 26 : 0) && WtDuckSees(bot, me, at + V3{ 0, 0, 17 });
    }
    m.still = m.duck = false;
    float to = YawOf(at - me);
    m.yaw = to + 85.0f * b.side;
    m.way = to;
    m.drop = ZCON_FREE_DROP;
    if (b.empty && !closing)
    {
        // an empty gun with somebody in front: never still
        m.yaw = to + (d < 400.0f ? 130.0f : 90.0f) * b.side;
        return true;
    }
    if (!b.moving)
    {
        m.still = true;
        m.duck = b.duck;
        return true;
    }
    if (closing)
    {
        V3 wp;
        if (!NextWaypoint(bot, st, me, at, 60.0f, wp))
            wp = at;
        m.way = m.yaw = YawOf(wp - me);
        if (me.z - 4.0f - wp.z > m.drop)
            m.drop = min(me.z - 4.0f - wp.z, HURT_DROP_MAX);
        if (Len2D(wp - me) > 160.0f && d > 300.0f)
            m.yaw += 28.0f * b.side; // not in a straight line at his gun
        return true;
    }
    if (backing)
    {
        m.yaw = to + 180.0f - 35.0f * b.side;
        if (BodyRoom(bot, me, m.yaw, 90.0f) < 60.0f)
        {
            m.yaw = to + 180.0f + 35.0f * b.side;
            if (BodyRoom(bot, me, m.yaw, 90.0f) < 60.0f)
                m.yaw = to + 90.0f * b.side; // no room behind
        }
    }
    return true;
}

// ---- a sniper's place
static bool OmSpares(void* bot, void* other); // other_goals.inl
static bool WtEnemies(void* bot, void* e, int team)
{
    if (e == bot || !(F<int>(Vars(e), EV_FLAGS) & FL_CLIENT) || !Alive(e) || OmSpares(bot, e))
        return false;
    int mode = GameMode(), t = TeamOf(e);
    return mode == 1 || mode == 4 ? true : (t == 1 || t == 2) && t != team;
}

static bool WtPickPost(void* bot, WtBot& b, V3 me, int team, float now)
{
    void* enemy = nullptr;
    float best = 1e9f;
    ForEntitiesNear(me, 1e6f, [&](void* e) {
        if (WtEnemies(bot, e, team) && Len(Origin(e) - me) < best)
            best = Len(Origin(e) - me), enemy = e;
    });
    std::vector<V3> path;
    if (!enemy || !FindPath(Origin(enemy), me, path) || path.empty())
        return false;
    // the way he would come, every 90 u from his end, at the height of a chest
    std::vector<V3> way;
    V3 from = Origin(enemy);
    float left = 0, total = 0;
    for (V3& q : path)
    {
        V3 to = q + V3{ 0, 0, 36 };
        float len = Len(to - from);
        for (; left < len; left += 90.0f)
            way.push_back(from + (to - from) * (left / len));
        left -= len;
        total += len;
        from = to;
    }
    if (way.size() < 6)
        return false; // he's on it already
    // the first one near where it is, the next ones further along that way: it follows its team
    float step = b.posts ? 250.0f + 150.0f * min(b.posts, 4) : 0.0f;
    size_t back = (size_t)(min(step, total * 0.4f) / 90.0f);
    V3 around = way[way.size() - 1 - min(back, way.size() - 1)];
    float reach = 850.0f;
    std::vector<int> close;
    for (size_t i = 0; i < g_nav.areas.size() && i < g_navBaseAreas; i++)
        if (!(g_nav.areas[i].attr & NAV_CROUCH) && Len(g_nav.areas[i].center - around) < reach)
            close.push_back((int)i);
    if (close.empty())
        return false;
    struct Pick
    {
        float score;
        V3 at, watch;
    };
    std::vector<Pick> picks;
    TraceResult tr;
    size_t jump = max((size_t)1, way.size() / 14);
    // 14 places of the mesh around, and the places recorded players shot from that are in reach (2026-12-14, the play
    // data: WT_LEARNED more for one of those, so with a view of his way it wins)
    std::vector<V3> learned;
    for (int i = 0; i < LearnedSpotCount(); i++)
        if (Len(LearnedSpotAt(i) - around) < reach * 1.5f)
            learned.push_back(LearnedSpotAt(i));
    for (int k = 0; k < 14 + (int)learned.size(); k++)
    {
        bool known = k >= 14;
        V3 c = known ? learned[k - 14] : g_nav.areas[close[rand() % close.size()]].center;
        if (PoiAvoidAt(c) || InHurtZone(c) || Len(c - Origin(enemy)) < 650.0f)
            continue;
        V3 body = c + V3{ 0, 0, 36 }, eye = body + V3{ 0, 0, 17 };
        Pick p;
        p.at = body;
        float sight = 0;
        for (size_t i = 0; i < way.size(); i += jump)
            if (Trace(eye, way[i], bot, 1, tr)) // the first corner he'd show at
            {
                p.watch = way[i];
                sight = Len(way[i] - eye);
                // (the samples are far apart: the corner itself is a bit before)
                for (size_t j = i; j > 0 && j + jump > i; j--)
                    if (Trace(eye, way[j - 1], bot, 1, tr))
                        p.watch = way[j - 1];
                    else
                        break;
                break;
            }
        if (sight < 350.0f)
            continue;
        p.score = min(sight, 1700.0f) * 0.4f - Len(c - me) * 0.25f + Rnd() * 120.0f + (known ? WT_LEARNED : 0.0f);
        if (!Trace(Eye(enemy), eye, bot, 1, tr))
            p.score += 180.0f; // he doesn't see it now
        float yaw = YawOf(p.watch - body), room = 0;
        for (float s : { 90.0f, -90.0f })
        {
            V3 q = body + V3{ cosf((yaw + s) / RAD) * 60.0f, sinf((yaw + s) / RAD) * 60.0f, 0 };
            if (!Trace(body, q, bot, 1, tr))
                room += 1;
        }
        p.score += room == 1 ? 130.0f : room == 2 ? -300.0f : 0.0f; // a wall at one side; at both, a door the others use
        for (auto& kv : g_wtBots)
            if (kv.first != bot && kv.second.hasPost && now - kv.second.lastAt < 0.5f && 
                Len(kv.second.post - body) < (WtRespawnMode() ? 300.0f : 180.0f))
                p.score -= 400.0f;
        picks.push_back(p);
    }
    std::sort(picks.begin(), picks.end(), [](const Pick& x, const Pick& y) { return x.score > y.score; });
    for (size_t i = 0; i < picks.size() && i < 3; i++)
    {
        if (!FindPath(me, picks[i].at, path))
            continue;
        float len = 0;
        V3 last = me;
        for (V3& q : path)
            len += Len(q - last), last = q;
        if (len > (Len(picks[i].at - me) + 400.0f) * 2.0f)
            continue;
        b.post = picks[i].at;
        b.watch = picks[i].watch;
        b.hasPost = true;
        b.arrived = false;
        b.postUntil = now + len / 110.0f + 4.0f;
        b.posts++;
        g_wtStats.posts++;
        return true;
    }
    return false;
}

// Nobody in sight: a sniper's wait. m.yaw: where it walks (or m.still), look: where it aims. false: the game's AI goes on
static bool WtPost(void* bot, BotState& st, V3 me, V3 eye, int team, float now, WtMove& m, V3& look, bool& looking)
{
    if (WtKindOf(bot) != WT_SNIPER || !g_nav.ok)
        return false;
    WtBot& b = WtOf(bot);
    float dt = now > b.frameAt && now - b.frameAt < 0.1f ? now - b.frameAt : 0.016f;
    b.frameAt = now;
    int mode = GameMode();
    if (b.hunter && WtRespawnMode())
        return false;
    if (BombRoundsMode(mode))
    {
        // rounds with something to do: the bomb's carrier, a planted bomb, hostages following it and the last one of its team
        // play on, and nobody waits for the whole round
        unsigned char* p = (unsigned char*)PrivateOf(bot);
        bool busy = !g_meBombs.empty() || b.waited > 40.0f || !SlotClass(bot, 5).empty() || (p && Readable(p, 0x5aa0) && p[WT_ESCORTS]);
        if (!busy)
        {
            int mates = 0;
            ForEntitiesNear(me, 1e6f, [&](void* e) {
                if (e != bot && (F<int>(Vars(e), EV_FLAGS) & FL_CLIENT) && Alive(e) && TeamOf(e) == team)
                    mates++;
            });
            busy = !mates;
        }
        if (busy)
        {
            b.hasPost = false;
            return false;
        }
    }
    bool late = b.hasPost && !b.arrived && now >= b.postUntil;
    if (!b.hasPost || late || (b.arrived && now >= b.holdUntil))
    {
        if (now < b.pickAt && b.pickAt - now < 10.0f)
            return false;
        b.pickAt = now + 1.0f;
        if (!WtPickPost(bot, b, me, team, now))
        {
            b.hasPost = false;
            b.pickAt = now + 4.0f; // the game's AI meanwhile
            g_wtStats.noPost++;
            return false;
        }
    }
    float left = Len2D(b.post - me);
    looking = false;
    m.still = m.duck = false;
    m.drop = ZCON_FREE_DROP;
    if (!b.arrived && (left >= 30.0f || fabsf(b.post.z - me.z) >= 44.0f))
    {
        V3 wp;
        if (!NextWaypoint(bot, st, me, b.post, 24.0f, wp))
            wp = b.post;
        m.way = m.yaw = YawOf(wp - me);
        if (me.z - 4.0f - wp.z > m.drop)
            m.drop = min(me.z - 4.0f - wp.z, HURT_DROP_MAX);
        return true;
    }
    if (!b.arrived)
    {
        b.arrived = true;
        b.holdUntil = now + (WtRespawnMode() ? 2.0f + Rnd() * 3.5f : 4.0f + Rnd() * 5.0f);
        b.postDuck = rand() % 100 < 50 && WtDuckSees(bot, me, b.watch);
    }
    b.waited += dt;
    m.still = true;
    m.duck = b.postDuck;
    if (now >= b.sweepAt || b.sweepAt - now > 5.0f)
    {
        b.sweepAt = now + 1.0f + Rnd() * 1.8f;
        b.sweep = (Rnd() - 0.5f) * 10.0f;
    }
    V3 to = b.watch - eye;
    float y = (YawOf(to) + b.sweep) / RAD, r = Len2D(to);
    look = eye + V3{ cosf(y) * r, sinf(y) * r, to.z };
    looking = true;
    return true;
}

// a move of this file as the bot's command (the view stays the caller's)
static void WtWalk(void* bot, BotState& st, WtBot& b, V3 me, float now, const WtMove& m, float viewYaw, float& fwd, float& side,
                   unsigned short& buttons)
{
    buttons &= ~(IN_JUMP | IN_DUCK);
    if (m.still)
    {
        fwd = side = 0;
        buttons &= ~(8 | 16 | 512 | 1024); // (the game's AI's keys: in the play data a bot waiting looked like one stuck)
        st.lastPos = me;
        st.lastProgress = now;
        if (m.duck)
            buttons |= IN_DUCK;
        return;
    }
    bool no = false;
    float yaw = viewYaw;
    b.walk.lastSeen = now; // (GdmWalk leaves the view alone)
    GdmWalk(bot, st, b.walk, me, now, m.yaw, m.way, m.drop, yaw, no, fwd, side, buttons);
}

// The deathmatches: the game's AI sends its bots to hide in corners for up to 40 s, also where nobody comes by (play data of
// 2026-12-21, de_inferno and de_mirage in Team Deathmatch: "they get stuck camping places that no one goes"). There's
// nothing to guard in those modes: WT_IDLE s in one place without a fight, and it goes where the nearest enemy was.
static const float WT_IDLE = 6.0f, WT_IDLE_AREA = 70.0f, WT_GO_TIME = 15.0f;
static bool WtIdle(void* bot, BotState& st, WtBot& b, V3 me, int team, float now, WtMove& m)
{
    if (now < b.foughtAt + 3.0f && now >= b.foughtAt)
    {
        b.idleSince = -1;
        b.goUntil = 0;
        return false;
    }
    if (now >= b.goUntil || b.goUntil - now > WT_GO_TIME + 1.0f)
    {
        b.goUntil = 0;
        if (b.idleSince < 0 || now < b.idleSince || Len(me - b.idleAt) > WT_IDLE_AREA)
        {
            b.idleAt = me;
            b.idleSince = now;
            return false;
        }
        if (now - b.idleSince < WT_IDLE * b.scale || (now < b.goTry && b.goTry - now < 5.0f))
            return false;
        b.goTry = now + 2.0f;
        void* enemy = nullptr;
        float best = 1e9f;
        ForEntitiesNear(me, 1e6f, [&](void* e) {
            if (WtEnemies(bot, e, team) && Len(Origin(e) - me) < best)
                best = Len(Origin(e) - me), enemy = e;
        });
        std::vector<V3> path;
        if (!enemy || !FindPath(me, Origin(enemy), path) || path.size() < 2)
            return false;
        b.goTo = Origin(enemy);
        b.goUntil = now + WT_GO_TIME;
        static int reports = 0;
        if (reports++ < 40)
            Log("fight by weapon: bot %d stood %.0f s at (%.0f %.0f %.0f) with nobody around: goes to (%.0f %.0f %.0f), %.0f u away",
                st.slot, now - b.idleSince, me.x, me.y, me.z, b.goTo.x, b.goTo.y, b.goTo.z, best);
        b.idleSince = -1;
    }
    V3 wp;
    if (Len(b.goTo - me) < 200.0f || st.navStuck >= 4 || !NextWaypoint(bot, st, me, b.goTo, 60.0f, wp))
    {
        b.goUntil = 0;
        b.goTry = now + 3.0f;
        return false;
    }
    m.still = m.duck = false;
    m.drop = ZCON_FREE_DROP;
    m.way = m.yaw = YawOf(wp - me);
    if (me.z - 4.0f - wp.z > m.drop)
        m.drop = min(me.z - 4.0f - wp.z, HURT_DROP_MAX);
    return true;
}

// modes 0-7 with the game's own AI. true: the view is this file's too
static bool WtStep(void* bot, BotState& st, float* aim, float& fwd, float& side, unsigned short& buttons, unsigned char msec)
{
    int mode = GameMode();
    if (!WtOn() || !AfThinks(bot) || mode < 0 || mode > 7 || !g_nav.ok || (st.ordered && st.order != ORDER_INDEPENDENT) || OmDriven(bot))
        return false;
    unsigned char* p = (unsigned char*)PrivateOf(bot);
    int flags = F<int>(Vars(bot), EV_FLAGS);
    WtBot& b = WtOf(bot);
    float now = Now(), dt = msec ? msec / 1000.0f : 0.016f;
    auto release = [&]() {
        if (b.owned)
            st.path.clear(); // (the game's AI walks its own)
        b.owned = false;
        return false;
    };
    if (!p || !Readable(p, 0x5aa0) || (buttons & 32 /* IN_USE: a bomb, a hostage */) || (flags & FL_FROZEN) ||
        F<float>(Vars(bot), EV_MAXSPEED) <= 1.0f || F<int>(Vars(bot), EV_MOVETYPE) == MOVETYPE_FLY /* on a ladder */)
        return release();
    int kind = WtKindOf(bot), team = TeamOf(bot);
    const char* held = MaHeldClass(bot);
    std::string hand = held ? held : "";
    bool gun = !hand.empty() && (hand == SlotClass(bot, 1) || hand == SlotClass(bot, 2));
    V3 me = Origin(bot), eye = Eye(bot);
    unsigned char* foe = ItemHandle(p + WT_ENEMY);
    unsigned char* foeVars = foe ? *(unsigned char**)(foe + 8) : nullptr;
    void* enemy = foeVars && Readable(foeVars, 0x23c) ? *(void**)(foeVars + 0x238) : nullptr;
    bool fights = p[WT_ATTACKING] && p[WT_ENEMY_SEEN] && enemy && Alive(enemy);
    WtMove m;
    if (fights)
    {
        if (!gun || !WtFootwork(bot, st, enemy, me, Origin(enemy), now, m))
            return release();
        b.owned = true;
        if (MdOn() && !m.still && kind != WT_SHOTGUN && kind != WT_SMG && !b.closing && now - b.fightAt > 1.0f && Len(Origin(enemy) - me) > 300.0f)
            buttons &= ~IN_ATTACK; // its shots, when it stops
        WtWalk(bot, st, b, me, now, m, aim[1], fwd, side, buttons);
        V3 goes = { F<float>(Vars(bot), 0x20), F<float>(Vars(bot), 0x24), 0 };
        if (MdOn() && m.still && Len2D(goes) > 70.0f && (flags & 0x200 /* FL_ONGROUND */))
        { // the other key for a moment, as people do: it stands at once
            float turn = AngleDiff(YawOf(goes) + 180.0f, aim[1]) / RAD, top = F<float>(Vars(bot), EV_MAXSPEED);
            fwd = cosf(turn) * top;
            side = -sinf(turn) * top;
            buttons |= (fwd > 0 ? 8 : 16) | (side > 0 ? 1024 : 512);
        }
        return false;
    }
    V3 look;
    bool looking = false;
    if (kind != WT_SNIPER && kind != WT_MG)
    {
        if (!WtRespawnMode() || !WtIdle(bot, st, b, me, team, now, m))
            return release(); // the game's AI goes after whom it lost, or around the map
    }
    else if (now >= b.foughtAt && now - b.foughtAt < b.keep && b.enemy && Alive(b.enemy))
    {
        look = b.enemyAt + V3{ 0, 0, 14 }; // where it lost him: he'll lean out again
        looking = m.still = true;
        m.duck = b.duck;
    }
    else if (!WtPost(bot, st, me, eye, team, now, m, look, looking))
        return release();
    b.owned = true;
    buttons &= ~IN_ATTACK;
    if (looking && !gun && now >= b.drawAt)
    {
        b.drawAt = now + 1.5f;
        std::string cls = SlotClass(bot, 1);
        if (!cls.empty() && SlotClass(bot, 4) != hand)
            FakeCommand(bot, cls.c_str());
    }
    if (now - b.viewAt > 0.3f || now < b.viewAt)
        b.viewYaw = aim[1], b.viewPitch = aim[0];
    b.viewAt = now;
    b.viewYaw = AngleDiff(Approach(b.viewYaw, looking ? YawOf(look - eye) : m.way, 280.0f * dt), 0.0f);
    b.viewPitch = Approach(b.viewPitch, looking ? PitchOf(look - eye) : 0.0f, 120.0f * dt);
    aim[1] = b.viewYaw;
    aim[0] = b.viewPitch < -80.0f ? -80.0f : b.viewPitch > 80.0f ? 80.0f : b.viewPitch;
    WtWalk(bot, st, b, me, now, m, aim[1], fwd, side, buttons);
    return true;
}
