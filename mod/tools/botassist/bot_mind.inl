// ---------------------------------------------------------------- what a bot does when nobody is in its sights (modes 0-7)
// User, 2026-12-29: "keep working on the bots, from our play data: see how players move in a match and apply it, more human and with
// a logic of thinking". The recordings (58 matches of people, 5.4 h of play once the idle time is out, against bots recorded the same way, 5 looks a second;
// otro/tools/playdata/beh.py) say where a bot gives itself away:
//                                          people          bots
//   speed while they shoot (of their top)  0.10-0.13       0.44     they stop to shoot; crouched 17 % against 2 %
//   the 2 s after losing sight of one      0.44-0.60       0.26     they do something about it: a bot stood looking at the corner
//   reload in the 3 s after a kill         16-22 %         4 %
//   nobody around: how fast                0.71-0.75       0.20     stops of 0.4 s against 1 s
//   where they look as they walk           21-25 deg off   12       to where somebody could be; and the view goes in jumps, still between them
// So here a bot decides, and what it decides has a reason (MdDecide): how it is (health, magazine), who's with it, how many of them
// were seen there, what it carries, how bold it is (each life). One who loses sight of an enemy goes after him, waits for him
// with small steps, looks for him from another side, or goes back the way it came to where he can't see it, to reload. After a
// kill it reloads on the move. And in the deathmatches, where the game's AI walks from corner to corner and hides there, it
// chooses where to go (MdRoam): where somebody was seen, to a mate who's fighting, to the places people fight from.
// What a team sees all of it knows for some seconds (g_mdSeen), as people do by the radar and the radio.
// A fight in sight stays weapon_tactics.inl's (WtFootwork, which asks MdOn() for the stops), the round's plan team_play.inl's.
// "mind:" lines in botassist.log. Mind=0 in botassist.ini turns it off; so does the room's "Fight by weapon".
enum { MD_NONE, MD_WATCH, MD_PUSH, MD_BACK, MD_SHIFT, MD_RELOAD, MD_ROAM, MD_ACTS };
static const char* const MD_NAMES[MD_ACTS] = { "nothing", "waits for him", "goes after him", "falls back", "looks for another angle", "reloads on the move", "goes round the map" };

struct MdBot
{
    int act = MD_NONE, slot = 0;
    float lastAt = -100, bornAt = 0, until = 0, since = 0, bold = 0.5f, hp = 0;
    // the last one it fought
    void* foe = nullptr;
    V3 foeAt{}, foeWay{};
    float foughtAt = -100, foeHp = 100, hurtAt = -100;
    bool fought = false;
    // where it goes
    V3 goal{};
    bool arrived = false, duck = false, quiet = false, owned = false;
    // somebody it hasn't taken in yet
    void* shows = nullptr;
    V3 showsPos{};
    float showsAt = 0, checkAt = 0, lineAt = 0;
    bool noticed = false; // it turned to somebody who showed up; the game's AI hasn't started the fight yet
    float pauseUntil = 0, pauseAt = 0, reloadAt = 0, stepAt = 0, stepUntil = 0;
    int stepSide = 1;
    V3 movedFrom{};
    float movedAt = 0, awayUntil = 0, roamAt = 0;
    std::vector<V3> crumbs, been; // where it came by; its last goals
};
struct MdSeen
{
    V3 at{};
    float when = -100;
};
static std::map<void*, MdBot> g_mdBots;
static std::map<void*, MdSeen> g_mdSeen[3]; // by team: where its people last saw each enemy
static int g_mdLevel = -1, g_mdCount[MD_ACTS] = {}, g_mdReports = 0;
static float g_mdReportAt = 0;

// everybody for himself: what one sees the others aren't told
static bool MdAlone() { int m = GameMode(); return m == 1 || m == 4; }

static bool MdOn()
{
    static int on = -1;
    if (on < 0)
        on = GetPrivateProfileIntA("BotAssist", "Mind", 1, (std::string(g_dir) + "botassist.ini").c_str());
    int mode = GameMode();
    return on && WtOn() && mode >= 0 && mode <= 7; // (and the modes made with plugins, played over 0-2: their goals first, other_goals.inl)
}

static MdBot& MdOf(void* bot, float now)
{
    if (g_mdLevel != g_nav.level)
    {
        g_mdLevel = g_nav.level;
        g_mdBots.clear();
        g_mdSeen[1].clear();
        g_mdSeen[2].clear();
        g_mdReports = 0;
    }
    MdBot& d = g_mdBots[bot];
    if (now - d.lastAt > 1.5f || now < d.lastAt) // a new life
    {
        d = MdBot();
        d.bornAt = now;
        d.bold = Rnd();
        d.hp = F<float>(Vars(bot), EV_HEALTH);
    }
    d.lastAt = now;
    return d;
}

static const char* MdName(void* e) { return String(F<int>(Vars(e), EV_NETNAME)); }

// how full the magazine in its hand is (1: full, or not a gun); reserve: it has more
static float MdMagazine(void* bot, bool& reserve, bool& reloading)
{
    reserve = reloading = false;
    __try
    {
        unsigned char* pl = (unsigned char*)PrivateOf(bot);
        unsigned char* w = pl ? ItemHandle(pl + PLAYER_ACTIVE_ITEM) : nullptr;
        if (!w || (w != ItemHandle(pl + PLAYER_ITEMS + 16) && w != ItemHandle(pl + PLAYER_ITEMS + 32)))
            return 1.0f;
        void** vt = *(void***)w;
        int type = *(int*)(w + 0x158), clip = *(int*)(w + 0x160);
        if (clip < 0 || !WbInMp(vt) || !WbInMp(vt[CG_VT_MAXCLIP]))
            return 1.0f;
        int size = ((CgMaxClipFn)vt[CG_VT_MAXCLIP])(w, nullptr);
        reserve = type > 0 && type < 0x102 && *(int*)(pl + PLAYER_AMMO + 4 * type) > 0;
        reloading = *(int*)(w + CG_WPN_IN_RELOAD) != 0;
        return size > 1 ? min(1.0f, (float)clip / size) : 1.0f;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
    return 1.0f;
}

// hidden from `from`'s eyes, standing at `at` (chest high)
static bool MdHidden(void* bot, V3 from, V3 at)
{
    TraceResult tr;
    return !Trace(from, at + V3{ 0, 0, 17 }, bot, 1, tr) && !Trace(from, at + V3{ 0, 0, -10 }, bot, 1, tr);
}

static float MdWay(V3 from, V3 to) // how far by foot, -1: no way
{
    std::vector<V3> path;
    return FindPath(from, to, path) && !path.empty() ? TpWayLen(from, path) : -1.0f;
}

// some places of the mesh around, in no order
static std::vector<int> MdNear(V3 me, float reach, size_t most)
{
    std::vector<int> all;
    for (size_t i = 0; i < g_nav.areas.size() && i < g_navBaseAreas; i++)
    {
        const NavArea& a = g_nav.areas[i];
        if (!(a.attr & NAV_CROUCH) && fabsf(a.center.x - me.x) < reach && fabsf(a.center.y - me.y) < reach && fabsf(a.center.z + 36.0f - me.z) < 160.0f && !InHurtZone(a.center))
            all.push_back((int)i);
    }
    for (size_t i = 0; i < all.size() && i < most; i++)
        std::swap(all[i], all[i + rand() % (all.size() - i)]);
    if (all.size() > most)
        all.resize(most);
    return all;
}

static const NavArea& MdAnyArea() { return g_nav.areas[rand() % max((size_t)1, min(g_nav.areas.size(), g_navBaseAreas))]; }

// back to where he can't see it: the way it came by first (a person knows that one), else a corner near
static bool MdFindCover(void* bot, MdBot& d, V3 me)
{
    V3 his = d.foeAt + V3{ 0, 0, 17 };
    float away = Len2D(d.foeAt - me);
    for (size_t i = d.crumbs.size(); i-- > 0;)
    {
        V3 c = d.crumbs[i];
        float far_ = Len(c - me);
        if (far_ < 70.0f || Len2D(c - d.foeAt) < min(away - 40.0f, 500.0f) || !MdHidden(bot, his, c))
            continue;
        float way = MdWay(me, c);
        if (way < 0 || way > 750.0f)
            break;
        d.goal = c;
        return true;
    }
    V3 best{};
    float score = 1e9f;
    for (int k : MdNear(me, 520.0f, 24))
    {
        const NavArea& a = g_nav.areas[k];
        V3 c = a.center + V3{ 0, 0, 36 };
        float far_ = Len(c - me);
        if (far_ < 60.0f || far_ > 520.0f || Len2D(c - d.foeAt) < min(away - 40.0f, 400.0f) ||
            far_ > score || !MdHidden(bot, his, c))
            continue;
        score = far_;
        best = c;
    }
    if (score > 1e8f)
        return false;
    float way = MdWay(me, best);
    if (way < 0 || way > 800.0f)
        return false;
    d.goal = best;
    return true;
}

// another place that sees where he was, from a side he doesn't expect
static bool MdFindAngle(void* bot, MdBot& d, V3 me)
{
    float from = YawOf(me - d.foeAt), score = -1e9f;
    V3 best{};
    TraceResult tr;
    int looked = 0;
    for (int k : MdNear(me, 600.0f, 40))
    {
        const NavArea& a = g_nav.areas[k];
        V3 c = a.center + V3{ 0, 0, 36 };
        float far_ = Len(c - me), his = Len2D(c - d.foeAt), turn = fabsf(AngleDiff(YawOf(c - d.foeAt), from));
        if (far_ < 110.0f || far_ > 650.0f || his < 200.0f || turn < 18.0f || looked >= 16)
            continue;
        looked++;
        if (!Trace(c + V3{ 0, 0, 17 }, d.foeAt + V3{ 0, 0, 10 }, bot, 1, tr))
            continue;
        float s = turn * 2.0f - far_ * 0.5f + Rnd() * 80.0f;
        if (s > score)
            score = s, best = c;
    }
    if (score < -1e8f)
        return false;
    float way = MdWay(me, best);
    if (way < 0 || way > 900.0f)
        return false;
    d.goal = best;
    return true;
}

static void MdStart(void* bot, BotState& st, MdBot& d, int act, float now, float len, const char* why)
{
    d.act = act;
    d.since = now;
    d.until = now + len;
    d.arrived = false;
    d.quiet = false;
    d.noticed = false;
    d.pauseUntil = d.stepAt = d.stepUntil = 0;
    d.pauseAt = now + 1.0f + Rnd() * 3.0f;
    d.movedFrom = Origin(bot);
    d.movedAt = now;
    st.path.clear();
    g_mdCount[act]++;
    if (g_mdReports++ < 120)
        Log("mind: '%s' %s: %s", MdName(bot), MD_NAMES[act], why);
}

static void MdEnd(BotState& st, MdBot& d)
{
    if (d.owned)
        st.path.clear(); // (whoever goes on walks its own)
    d.owned = false;
    d.act = MD_NONE;
}

// Nobody in front any more. What now? Each thing it could do gets points for what speaks for it
static void MdDecide(void* bot, BotState& st, MdBot& d, int team, V3 me, float now, bool holds)
{
    bool killed = d.foe && !Alive(d.foe), reserve, reloading;
    int kind = WtKindOf(bot);
    float hp = F<float>(Vars(bot), EV_HEALTH), mag = MdMagazine(bot, reserve, reloading), away = Len(d.foeAt - me);
    if (killed)
        g_mdSeen[team].erase(d.foe);
    int mates = 0, foes = 0;
    ForEntitiesNear(me, 750.0f, [&](void* e) {
        if (e != bot && (F<int>(Vars(e), EV_FLAGS) & FL_CLIENT) && Alive(e) && !WtEnemies(bot, e, team))
            mates++;
    });
    void* other = nullptr;
    for (auto& s : g_mdSeen[team])
        if (s.first != d.foe && now - s.second.when < 4.0f && now >= s.second.when && Len(s.second.at - d.foeAt) < 900.0f && Alive(s.first))
            foes++, other = s.first;
    char why[160];
    snprintf(why, sizeof(why), "%s, %.0f u; health %.0f, magazine %.0f%%, %d with it, %d more of them", killed ? "he's dead" : "lost him", away, hp, mag * 100.0f, mates, foes);
    if (killed && !other)
    {
        if (mag < 0.75f && reserve)
            MdStart(bot, st, d, MD_RELOAD, now, 1.2f + Rnd() * 0.9f, why);
        else // the gun stays a moment where he fell: somebody may come after him (people look there 0.7 of the next 2 s, bots 0.4)
            MdStart(bot, st, d, MD_WATCH, now, 0.5f + Rnd() * 0.9f, why);
        return;
    }
    if (killed)
        d.foe = other, d.foeAt = g_mdSeen[team][other].at, d.foeWay = V3{ 0, 0, 0 }, d.foeHp = 100;
    float odds = (float)(mates - foes);
    odds = max(-2.0f, min(odds, 2.0f));
    bool dry = mag < 0.3f && reserve, weak = hp < 35.0f, near_ = kind == WT_SHOTGUN || kind == WT_SMG, far_ = kind == WT_SNIPER || kind == WT_MG;
    float back = (weak ? 50.0f : hp < 60.0f ? 15.0f : 0.0f) + (dry ? 50.0f : 0.0f) - 18.0f * odds - 30.0f * d.bold;
    float push = (d.foeHp < 45.0f ? 35.0f : 0.0f) + (near_ ? 25.0f : far_ ? -35.0f : 8.0f) + 16.0f * odds + 40.0f * d.bold - (weak ? 35.0f : 0.0f) - (dry ? 45.0f : 0.0f) -
                 (holds ? 45.0f : 0.0f) - (away > 1100.0f ? 25.0f : 0.0f);
    float watch = (far_ ? 45.0f : 22.0f) + (holds ? 25.0f : 0.0f) - (dry ? 25.0f : 0.0f) - (away < 250.0f ? 12.0f : 0.0f);
    float shift = 27.0f + (away > 450.0f ? 10.0f : 0.0f) - (holds ? 10.0f : 0.0f) - (dry ? 20.0f : 0.0f);
    back += Rnd() * 28.0f, push += Rnd() * 28.0f, watch += Rnd() * 28.0f, shift += Rnd() * 28.0f;
    if (back >= push && back >= watch && back >= shift && MdFindCover(bot, d, me) && OmMayGo(bot, d.goal, false))
        return MdStart(bot, st, d, MD_BACK, now, 7.0f, why);
    if (shift >= push && shift >= watch && MdFindAngle(bot, d, me) && OmMayGo(bot, d.goal, false))
        return MdStart(bot, st, d, MD_SHIFT, now, 7.0f, why);
    if (push >= watch && !dry)
    {
        d.goal = d.foeAt;
        V3 on = d.foeAt + d.foeWay * 0.8f; // he was going somewhere: there
        TraceResult tr;
        if (Len2D(d.foeWay) > 80.0f && Trace(d.foeAt, on, bot, 1, tr))
            d.goal = on;
        float way = MdWay(me, d.goal);
        if (way > 0 && way < away * 2.5f + 300.0f && OmMayGo(bot, d.goal, false))
            return MdStart(bot, st, d, MD_PUSH, now, way / 150.0f + 2.0f, why);
    }
    MdStart(bot, st, d, MD_WATCH, now, (far_ ? 2.2f : 1.0f) + Rnd() * (holds ? 2.6f : 1.8f), why);
    d.duck = rand() % 100 < 15;
}

// ---- the deathmatches: where to go
static bool MdRoam(void* bot, BotState& st, MdBot& d, int team, V3 me, float now)
{
    if (now < d.roamAt && d.roamAt - now < 5.0f)
        return false;
    d.roamAt = now + 0.8f + Rnd() * 0.6f;
    struct Pick
    {
        float score;
        V3 at;
        const char* why;
    };
    std::vector<Pick> picks;
    auto add = [&](V3 at, float score, const char* why) {
        float far_ = Len(at - me);
        if (far_ < 260.0f || InHurtZone(at) || !OmMayGo(bot, at, true))
            return;
        for (size_t i = 0; i < d.been.size(); i++)
            if (Len(d.been[i] - at) < 600.0f)
                score -= 120.0f + 90.0f * i; // (the last ones at the end)
        for (auto& o : g_mdBots)
            if (o.first != bot && o.second.act == MD_ROAM && now - o.second.lastAt < 0.5f && Len(o.second.goal - at) < 350.0f)
                score -= 130.0f;
        picks.push_back(Pick{ score + Rnd() * 260.0f, at, why });
    };
    for (auto& s : g_mdSeen[team])
        if (now - s.second.when < 12.0f && now >= s.second.when && Alive(s.first))
            add(s.second.at, 620.0f - 35.0f * (now - s.second.when) - 0.3f * Len(s.second.at - me), "somebody was seen there");
    for (auto& o : g_mdBots)
        if (!MdAlone() && o.first != bot && o.second.fought && now - o.second.lastAt < 0.5f && TeamOf(o.first) == team && Len(Origin(o.first) - me) < 1700.0f)
            add(o.second.foeAt, 600.0f - 0.25f * Len(o.second.foeAt - me), "a mate fights there");
    if (int known = LearnedSpotCount())
        for (int k = 0; k < 6; k++)
            add(LearnedSpotAt(rand() % known) + V3{ 0, 0, 36 }, 330.0f - 0.06f * Len(LearnedSpotAt(0) - me), "people fight from there");
    for (int k = 0; k < 8; k++)
    {
        const NavArea& a = MdAnyArea();
        if (!(a.attr & NAV_CROUCH) && Len(a.center - me) > 700.0f)
            add(a.center + V3{ 0, 0, 36 }, 230.0f, "it hasn't been there for a while");
    }
    std::sort(picks.begin(), picks.end(), [](const Pick& x, const Pick& y) { return x.score > y.score; });
    for (size_t i = 0; i < picks.size() && i < 2; i++)
    {
        float way = MdWay(me, picks[i].at);
        if (way < 0)
            continue;
        d.goal = picks[i].at;
        d.been.push_back(d.goal);
        if (d.been.size() > 4)
            d.been.erase(d.been.begin());
        MdStart(bot, st, d, MD_ROAM, now, way / 110.0f + 6.0f, picks[i].why);
        return true;
    }
    return false;
}

// Somebody shows up, in the half of the world in front of it, or shoots near by where it could see him: a moment later it turns to him
// (the game's AI does the rest). Without it the bots who look to the sides as they walk were slower to shoot than those who didn't:
// 1.5-1.9 s after a line of sight against 0.8-1.7; people 1.0-1.1
static void MdNotice(void* bot, BotState& st, MdBot& d, int team, V3 me, V3 eye, float view, float now)
{
    if (d.shows && Alive(d.shows) && now >= d.showsAt)
    {
        void* who = d.shows;
        d.shows = nullptr;
        // (gone again by then: a glimpse. People turn to where he was all the same, 0.7 of the next 2 s; the AI players did 0.1)
        bool there = CanSee(bot, eye, who);
        if (now - d.showsAt < 0.5f && (there || rand() % 100 < 85))
        {
            d.foe = who;
            d.foeAt = there ? Origin(who) : d.showsPos;
            d.foeWay = V3{ 0, 0, 0 };
            d.foeHp = 100;
            int reports = g_mdReports;
            g_mdReports = 100000; // (not for the log)
            MdStart(bot, st, d, MD_WATCH, now, there ? 0.9f : 0.9f + Rnd() * 1.1f, "");
            g_mdReports = reports;
            g_mdCount[MD_WATCH]--;
            d.duck = false;
            d.noticed = true;
            d.stepAt = now + 0.9f;
            d.checkAt = now + 0.9f;
        }
        return;
    }
    if (now < d.checkAt && d.checkAt - now < 2.0f)
        return;
    d.checkAt = now + 0.09f + Rnd() * 0.05f;
    if (d.shows)
        return;
    float best = 2600.0f;
    bool heard = false;
    ForEntitiesNear(me, best, [&](void* e) {
        float away = Len(Origin(e) - me);
        if (away >= best || !WtEnemies(bot, e, team) || OmFaint(bot, e))
            return;
        bool front = fabsf(AngleDiff(YawOf(Origin(e) - me), view)) < 62.0f, loud = away < 1100.0f && (F<int>(Vars(e), 0x1a4 /* button */) & IN_ATTACK);
        if ((front || loud) && CanSee(bot, eye, e))
            best = away, d.shows = e, d.showsPos = Origin(e), heard = !front;
    });
    d.showsAt = now + (heard ? 0.35f + Rnd() * 0.4f : 0.16f + Rnd() * 0.24f + best * 0.0001f);
}

// hit by somebody it doesn't see
static void MdHurt(void* bot, BotState& st, MdBot& d, int team, V3 me, V3 eye, float hp, float now, bool holds)
{
    if (hp < d.hp - 1.0f && now - d.hurtAt > 1.5f)
    {
        void* who = nullptr;
        float best = 2600.0f;
        ForEntitiesNear(me, best, [&](void* e) {
            float away = Len(Origin(e) - me);
            if (away < best && WtEnemies(bot, e, team) && Alive(e) && CanSee(bot, eye, e))
                best = away, who = e;
        });
        d.hurtAt = now;
        if (who)
        {
            d.foe = who;
            d.foeAt = Origin(who);
            d.foeWay = V3{ 0, 0, 0 };
            d.foeHp = 100;
            MdDecide(bot, st, d, team, me, now, holds);
        }
    }
    d.hp = hp;
}

// ---- for the modes made with plugins, where other_goals.inl walks the bot to where the match is

// it has something of its own to do before going on: a fight that has just ended, or what it decided then
static bool MdBusy(void* bot, float now)
{
    if (!MdOn() || !AfThinks(bot) || g_mdLevel != g_nav.level || WtKindOf(bot) == WT_NONE)
        return false;
    auto it = g_mdBots.find(bot);
    if (it == g_mdBots.end())
        return false;
    const MdBot& d = it->second;
    if (now < d.lastAt || now - d.lastAt > 0.5f || (now < d.awayUntil && d.awayUntil - now < 20.0f))
        return false;
    return (d.fought && now - d.foughtAt < 1.5f) || (d.act != MD_NONE && d.act != MD_ROAM && now < d.until);
}

// on its way: it takes in who shows up and who hits it, and reloads. true: it has something to do now
static bool MdWatchful(void* bot, BotState& st, int team, float view, float now, bool holds, unsigned short& buttons)
{
    if (!MdOn() || !AfThinks(bot) || (team != 1 && team != 2) || WtKindOf(bot) == WT_NONE)
        return false;
    MdBot& d = MdOf(bot, now);
    V3 me = Origin(bot), eye = Eye(bot);
    if (d.act != MD_NONE)
        MdEnd(st, d);
    MdHurt(bot, st, d, team, me, eye, F<float>(Vars(bot), EV_HEALTH), now, holds);
    if (d.act == MD_NONE)
        MdNotice(bot, st, d, team, me, eye, view, now);
    bool reserve, reloading;
    if (d.act == MD_NONE && MdMagazine(bot, reserve, reloading) < 0.6f && reserve && !reloading && now - d.foughtAt > 0.8f && (now >= d.reloadAt || d.reloadAt - now > 5.0f))
    {
        buttons |= CG_IN_RELOAD;
        d.reloadAt = now + 2.6f;
    }
    return d.act != MD_NONE;
}

// where it looks as it walks: to where the way opens, now and then to the sides
static bool MdGoalView(void* bot, BotState& st, float dt, float now, float& yaw, float& pitch)
{
    if (!MdOn() || !AfThinks(bot) || st.path.empty() || st.pathIndex >= st.path.size())
        return false;
    TpBot& tb = g_tpBots[bot];
    float aim[2] = { pitch, yaw }, y = yaw, p = 0;
    TpWalkView(bot, st, tb, Origin(bot), Eye(bot), st.path[st.pathIndex], now, false, y, p);
    TpLook(tb, aim, y, p, dt, now, false);
    yaw = aim[1];
    pitch = aim[0];
    return true;
}

// Before TpStep and WtStep. true: the move and the view are this file's
static bool MdStep(void* bot, BotState& st, float* aim, float& fwd, float& side, unsigned short& buttons, unsigned char msec)
{
    if (!MdOn() || !AfThinks(bot) || !g_nav.ok || OmDriven(bot))
        return false;
    float now = Now(), dt = msec ? msec / 1000.0f : 0.016f;
    unsigned char* p = (unsigned char*)PrivateOf(bot);
    int team = TeamOf(bot);
    MdBot& d = MdOf(bot, now);
    auto release = [&]() {
        MdEnd(st, d);
        return false;
    };
    if (now >= g_mdReportAt || g_mdReportAt - now > 100.0f)
    {
        std::string s;
        for (int i = 1; i < MD_ACTS; i++)
            s += (s.empty() ? "" : ", ") + std::string(MD_NAMES[i]) + " " + std::to_string(g_mdCount[i]), g_mdCount[i] = 0;
        if (g_mdReportAt > 0)
            Log("mind: the last minute's decisions: %s", s.c_str());
        g_mdReportAt = now + 60.0f;
    }
    if (!p || !Readable(p, 0x5aa0) || (team != 1 && team != 2) || (buttons & 32 /* IN_USE */) || (F<int>(Vars(bot), EV_FLAGS) & FL_FROZEN) || F<float>(Vars(bot), EV_MAXSPEED) <= 1.0f ||
        F<int>(Vars(bot), EV_MOVETYPE) == MOVETYPE_FLY || F<int>(Vars(bot), 0x1f0 /* waterlevel */) > 1 || (st.ordered && st.order != ORDER_INDEPENDENT) || p[WT_ESCORTS])
        return release();
    V3 me = Origin(bot), eye = Eye(bot);
    float hp = F<float>(Vars(bot), EV_HEALTH);
    if (d.crumbs.empty() || Len(d.crumbs.back() - me) > 70.0f)
    {
        if (F<int>(Vars(bot), EV_FLAGS) & 0x200 /* FL_ONGROUND */)
            d.crumbs.push_back(me);
        if (d.crumbs.size() > 12)
            d.crumbs.erase(d.crumbs.begin());
    }
    unsigned char* foe = ItemHandle(p + WT_ENEMY);
    unsigned char* foeVars = foe ? *(unsigned char**)(foe + 8) : nullptr;
    void* enemy = foeVars && Readable(foeVars, 0x23c) ? *(void**)(foeVars + 0x238) : nullptr;
    // (the game's AI goes on "seeing" one who went behind a wall for a second or two, and the bot stood there shooting at it)
    bool sees = p[WT_ATTACKING] && p[WT_ENEMY_SEEN] && enemy && Alive(enemy);
    if (sees && (enemy != d.foe || !d.fought || now < d.lineAt || CanSee(bot, eye, enemy)))
        d.lineAt = now;
    if (sees && now - d.lineAt < 0.4f)
    {
        d.fought = true;
        d.foe = enemy;
        d.foeAt = Origin(enemy);
        d.foeWay = V3{ F<float>(Vars(enemy), 0x20), F<float>(Vars(enemy), 0x24), 0 };
        d.foeHp = F<float>(Vars(enemy), EV_HEALTH) * 100.0f / max(1.0f, F<float>(Vars(enemy), 0x1dc /* max_health */));
        d.foughtAt = now;
        d.hp = hp;
        if (!MdAlone())
        {
            MdSeen& s = g_mdSeen[team][enemy];
            s.at = d.foeAt;
            s.when = now;
        }
        return release();
    }
    // the round's own business comes first: the bomb, its carrier, the VIP
    bool rounds = TpMode() && g_tp.kind != TP_NONE && g_tp.rounds;
    TpBot& tb = g_tpBots[bot]; // (its eye is the one of both files)
    if (rounds && (g_tp.planted || g_tp.endedAt > 0 || bot == g_tp.vip || bot == g_tp.carrier || bot == g_tp.fetcher || bot == g_tp.defuser || (now >= tb.handsAt && now - tb.handsAt < 0.6f)))
    {
        d.fought = false;
        d.hp = hp;
        return release();
    }
    if (now < d.awayUntil && d.awayUntil - now < 20.0f)
        return release();
    bool holds = (rounds && tb.hasStand && tb.spot && !tb.lone) || OmHolds(bot);
    if (d.fought)
    {
        if (d.foe && Alive(d.foe) && !sees && now - d.foughtAt < 0.3f) // (it blinks: behind a post, in a door)
            return release();
        d.fought = false;
        if (now - d.foughtAt < 1.5f)
            MdDecide(bot, st, d, team, me, now, holds), tb.keep = 0;
    }
    MdHurt(bot, st, d, team, me, eye, hp, now, holds);
    MdNotice(bot, st, d, team, me, eye, aim[1], now);
    bool inSight = d.noticed && d.act == MD_WATCH && d.foe && Alive(d.foe) && CanSee(bot, eye, d.foe);
    if (inSight)
    {
        d.foeAt = Origin(d.foe);
        if (now - d.since < 3.0f) // (and a while longer there when he goes)
            d.until = max(d.until, now + 1.2f);
    }
    int kind = WtKindOf(bot);
    if (d.act == MD_NONE && !rounds && WtRespawnMode() && now - d.bornAt > 1.5f + d.bold * 1.5f && kind != WT_NONE && ((kind != WT_SNIPER && kind != WT_MG) || WtOf(bot).hunter))
        MdRoam(bot, st, d, team, me, now);
    if (d.act == MD_NONE || (now >= d.until && d.act != MD_ROAM) || now > d.until + 30.0f)
        return release();
    if (d.act == MD_ROAM && now >= d.until)
        return release();

    WtMove m;
    m.drop = ZCON_FREE_DROP;
    m.still = true;
    float yaw = aim[1], pitch = 0;
    bool quick = false, reserve, reloading;
    float mag = MdMagazine(bot, reserve, reloading);
    TraceResult tr;
    V3 his = d.foeAt + V3{ 0, 0, 14 };
    bool walks = d.act == MD_PUSH || d.act == MD_BACK || d.act == MD_SHIFT || d.act == MD_ROAM;
    if (walks && !d.arrived && Len2D(d.goal - me) < (d.act == MD_ROAM ? 90.0f : d.act == MD_PUSH ? 60.0f : 28.0f) && fabsf(d.goal.z - me.z) < 60.0f)
    {
        d.arrived = true;
        d.since = now;
        d.duck = d.act == MD_BACK && rand() % 100 < 25;
        d.until = now + (d.act == MD_BACK ? 1.6f + Rnd() * 2.4f : d.act == MD_SHIFT ? 1.4f + Rnd() * 2.0f : d.act == MD_PUSH ? 0.5f + Rnd() * 0.6f : 0.25f + Rnd() * 0.8f);
        if (d.act == MD_BACK && mag < 0.9f && reserve)
            d.until += 1.5f;
    }
    // reloading, as people do: with nobody there, and never with half of them around
    float under = d.act == MD_BACK || d.act == MD_RELOAD ? 0.9f : d.act == MD_ROAM ? 0.6f : d.act == MD_WATCH && !inSight && now - d.foughtAt > 1.0f && Len(d.foeAt - me) > 350.0f ? 0.65f : 0.35f;
    if (mag < under && reserve && !reloading && now - d.foughtAt > 0.5f && (now >= d.reloadAt || d.reloadAt - now > 5.0f))
    {
        buttons |= CG_IN_RELOAD;
        d.reloadAt = now + 2.6f;
    }
    if (walks && !d.arrived)
    {
        V3 wp;
        if (!NextWaypoint(bot, st, me, d.goal, 24.0f, wp))
            return release();
        m.still = false;
        m.way = m.yaw = YawOf(wp - me);
        if (me.z - 4.0f - wp.z > m.drop)
            m.drop = min(me.z - 4.0f - wp.z, HURT_DROP_MAX);
        TpWalkView(bot, st, tb, me, eye, wp, now, d.act != MD_ROAM, yaw, pitch);
        float away = Len2D(d.foeAt - me);
        if (d.act != MD_ROAM && Trace(eye, his, bot, 1, tr) && (d.act != MD_BACK || now - d.since < 1.5f))
            yaw = YawOf(his - eye), pitch = PitchOf(his - eye), quick = true; // its gun stays on the corner he went behind
        if (d.act == MD_PUSH && away < 260.0f)
            d.quiet = away < 200.0f; // the last steps, slowly
        if (d.act == MD_ROAM)
        {
            // a stop on the way, to look around; people make one every second or two (0.4-2.1 s), of 0.15-0.9 s
            if (now >= d.pauseAt || d.pauseAt - now > 12.0f)
                d.pauseUntil = now + 0.2f + Rnd() * Rnd() * 1.1f, d.pauseAt = d.pauseUntil + 0.6f + Rnd() * 2.2f, tb.glanceAt = rand() % 5 ? tb.glanceAt : now;
            if (now < d.pauseUntil)
                m.still = true;
        }
        // it doesn't get there
        if (m.still || Len2D(me - d.movedFrom) > 40.0f)
            d.movedFrom = me, d.movedAt = now;
        else if (now - d.movedAt > 2.5f)
        {
            d.awayUntil = now + 5.0f;
            static int reports = 0;
            if (reports++ < 40)
                Log("mind: '%s' doesn't get from (%.0f %.0f %.0f) to (%.0f %.0f %.0f): the game's AI for 5 s", MdName(bot), me.x, me.y, me.z, d.goal.x, d.goal.y, d.goal.z);
            return release();
        }
    }
    else
    {
        // where it waits, or has got to: the gun where he'd show, small steps to the sides (nobody stands like a post)
        V3 look = d.act == MD_RELOAD || d.act == MD_ROAM ? eye + YawDir(tb.yaw) * 300.0f : his;
        yaw = YawOf(look - eye);
        pitch = d.act == MD_RELOAD || d.act == MD_ROAM ? 0.0f : PitchOf(look - eye);
        if (d.act == MD_RELOAD && now - d.since < 0.9f && Trace(eye, his, bot, 1, tr)) // (not turning round at once)
            yaw = YawOf(his - eye), pitch = PitchOf(his - eye);
        else if (d.act == MD_PUSH || d.act == MD_ROAM || d.act == MD_RELOAD) // around
        {
            if (now >= tb.sweepAt || tb.sweepAt - now > 3.0f)
                tb.sweepAt = now + 0.6f + Rnd() * 0.8f, tb.sweep = tb.yaw + (rand() % 2 ? 1 : -1) * (30.0f + Rnd() * 60.0f);
            yaw = tb.sweep;
            pitch = 0;
        }
        if (now >= d.stepAt || d.stepAt - now > 5.0f)
        {
            d.stepAt = now + 0.45f + Rnd() * 0.9f;
            d.stepUntil = now + 0.2f + Rnd() * 0.35f;
            d.stepSide = -d.stepSide;
        }
        m.duck = d.duck;
        if (d.act == MD_RELOAD || (now < d.stepUntil && !d.duck))
        {
            float to = YawOf(d.foeAt - me) + 90.0f * d.stepSide;
            if (BodyRoom(bot, me, to, 60.0f) > 45.0f)
            {
                m.still = false;
                m.way = m.yaw = to;
                m.drop = 18.0f;
            }
        }
    }
    // out of its hands: what it holds is a gun
    const char* held = MaHeldClass(bot);
    auto hasSlot = [&](int slot) { return held && SlotClass(bot, slot) == held; };
    if (held && now >= tb.drawAt)
    {
        std::string hand = held, gun = SlotClass(bot, 1).empty() ? SlotClass(bot, 2) : SlotClass(bot, 1);
        if (!gun.empty() && hand != SlotClass(bot, 1) && hand != SlotClass(bot, 2) && hand != SlotClass(bot, 4))
            tb.drawAt = now + 1.2f, FakeCommand(bot, gun.c_str());
    }
    d.owned = true;
    tb.team = team; // team_play.inl's list of who's there goes on
    tb.at = me;
    tb.lastAt = now;
    tb.hp = hp;
    tb.movedFrom = me;
    tb.movedAt = now;
    if (!m.still)
        tb.wish = m.way, tb.wishAt = now;
    float way;
    if (TpGiveWay(bot, tb, me, now, !m.still, m.way, way))
    {
        m.still = m.duck = false;
        m.way = m.yaw = way;
        m.drop = 18.0f;
    }
    buttons &= ~(IN_ATTACK | 2048 /* IN_ATTACK2 */);
    TpLook(tb, aim, yaw, pitch, dt, now, quick || inSight);
    // (the game's AI takes a second more to start to shoot at one it is looking at)
    bool spare = false, loading = false;
    if (inSight && held && now - d.since > 0.12f && kind != WT_SNIPER && MdMagazine(bot, spare, loading) > 0 && !loading && (hasSlot(1) || hasSlot(2)))
    {
        V3 to = Origin(d.foe) - eye;
        if (fabsf(AngleDiff(YawOf(to), aim[1])) < 3.0f && fabsf(PitchOf(to) - aim[0]) < 4.0f && (kind != WT_PISTOL || fmodf(now, 0.24f) < 0.12f))
            buttons |= IN_ATTACK;
    }
    WtWalk(bot, st, WtOf(bot), me, now, m, aim[1], fwd, side, buttons);
    float speed = sqrtf(fwd * fwd + side * side), top = F<float>(Vars(bot), EV_MAXSPEED) * 0.52f;
    if (d.quiet && speed > top && top > 40.0f)
        fwd *= top / speed, side *= top / speed;
    return true;
}
