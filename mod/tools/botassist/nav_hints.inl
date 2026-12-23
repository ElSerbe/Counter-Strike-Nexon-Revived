// botassist: places the bots hold, put on the map by a player (the navigation mesh editor's Points tool, or poi_add defend / poi_add sniper).
// Included by botassist.cpp before weapon_tactics.inl. Two people asked for it on the same day (Discord, 2026-12-23: "I want the bots to
// climb up and defend the position on the upper platform"); the mesh could only say where a bot can walk, never what a place is for.
//
//   defend: as many bots as the point says (its team only, if it has one) go there, each on a place of its own inside the radius, and hold
//           it: standing (or crouched), watching the point's direction, or the long views around when it has none. They fight from there,
//           without leaving the radius or stepping off an edge, and go back when they were pushed out.
//   sniper: the same for bots that carry a sniper rifle.
//
// Where: Original (bomb defusal and hostage rescue), Team Deathmatch and their versions, both AIs; sniper posts in Deathmatch too. In the
// zombie modes where the humans hold places, the defend points come before the places the bots find by themselves (zombie_holdout.inl).
//   - in the rounds each point is filled once a round; whoever dies there isn't replaced. A player's orders, the bomb's carrier, a planted
//     bomb (the counter-terrorists all go; the terrorists stay only near it), hostages following the bot and the last one of a team come
//     first, and at least one bot in three of each team stays free: somebody has to plant.
//   - with respawns, a bot leaves after HINT_STAY s with nobody to shoot, and another one takes the place.
// Only that many bots set out for the place, one after the other: the line at the foot of cs_assault's ladder (#200) was the whole team
// wanting the same roof.
static const float HINT_STAY = 40.0f, HINT_REST = 45.0f, HINT_BACK = 70.0f;
static const float HINT_BOMB_NEAR = 1000.0f, HINT_LOST = 3.0f;
static const int HINT_FAILS = 4; // times nobody found a way (or got there in time): the point is out for the match

static bool HintMode()
{
    int m = GameMode();
    return (m >= 0 && m <= 7) || m == 42;
}

struct HintPoint
{
    std::vector<V3> places;
    int bots = 0;     // that hold it: what the point says, as far as there's room
    bool low = false; // in a duct: crouched
    int taken = 0;    // bots sent there this round
    int fails = 0;
    float nextAt = 0; // the next bot, not before
};
struct HintBot
{
    int point = -1, place = 0;
    bool arrived = false, sniper = false, asked = false; // asked: it can be sent somewhere
    int team = 0;
    float lastAt = -100, until = 0, quietAt = 0, restUntil = 0, busyAt = 0;
    unsigned long long failed = 0; // points it found no way to
    V3 at{};
    V3 stand{}, movedFrom{};  // the floor it stands on (its place, or as near as it got), and its last progress there
    float movedAt = 0;
    // what it watches
    float turnAt = 0, lookYaw = 0, sweep = 0;
    V3 watch{};
    bool hasWatch = false;
    float foughtAt = -100;
    V3 enemyAt{};
    // its view and its walk
    float viewYaw = 0, viewPitch = 0, viewAt = -100, drawAt = 0;
    GdmBot walk;
};
static std::vector<HintPoint> g_hintPoints; // one for each of g_pois
static std::map<void*, HintBot> g_hintBots;
static int g_hintLevel = -1, g_hintGen = -1;
static bool g_hintAny = false;
static float g_hintRoundAt = -100, g_hintNext = 0;

static void HintsReady()
{
    if (g_hintLevel == g_nav.level && g_hintGen == g_poiGen)
        return;
    g_hintLevel = g_nav.level;
    g_hintGen = g_poiGen;
    g_hintBots.clear();
    g_hintPoints.assign(g_pois.size(), HintPoint());
    g_hintRoundAt = -100;
    g_hintNext = 0;
    g_hintAny = false;
    int n = 0;
    for (size_t i = 0; i < g_pois.size() && i < 64; i++)
        if (g_pois[i].kind == POI_DEFEND || g_pois[i].kind == POI_SNIPER)
        {
            HintPoint& q = g_hintPoints[i];
            q.places = HintPlaces(g_pois[i], g_pois[i].radius, g_pois[i].bots);
            q.bots = min(g_pois[i].bots, (int)q.places.size());
            int area = AreaAt(g_pois[i].pos + V3{ 0, 0, 36 });
            q.low = area >= 0 && (g_nav.areas[area].attr & NAV_CROUCH);
            if (area < 0 || q.bots < g_pois[i].bots)
                Log("points: point %d (%s, %.0f %.0f %.0f): %s", (int)i, POI_NAMES[g_pois[i].kind], g_pois[i].pos.x, g_pois[i].pos.y, g_pois[i].pos.z,
                    area < 0 ? "there's no mesh under it" : ("room for " + std::to_string(q.bots) + " bots only").c_str());
            g_hintAny = true;
            n++;
        }
    if (n && HintMode())
        Log("points to hold on %s: %d", g_nav.map.c_str(), n);
}

static bool HintHas(void* bot)
{
    auto it = g_hintBots.find(bot);
    return it != g_hintBots.end() && it->second.point >= 0 && it->second.point < (int)g_pois.size();
}

// it has somebody to shoot
static void HintFought(void* bot, V3 at, float now)
{
    if (!HintHas(bot))
        return;
    g_hintBots[bot].foughtAt = now;
    g_hintBots[bot].enemyAt = at + V3{ 0, 0, 14 };
}

static void HintLeave(BotState& st, HintBot& h, float rest, const char* why)
{
    if (h.point >= 0 && why)
    {
        static int reports = 0;
        if (reports++ < 80)
            Log("points: bot '%s' leaves point %d: %s", String(F<int>(Vars(st.edict), EV_NETNAME)), h.point, why);
    }
    h.point = -1;
    h.arrived = false;
    h.restUntil = rest;
    st.path.clear();
}

// something of the round comes first
static bool HintBusy(void* bot, const Poi& p, int team)
{
    if (!BombRoundsMode(GameMode()))
        return false;
    if (!g_meBombs.empty())
        return team == 2 || Len(g_meBombs[0].at - p.pos) > HINT_BOMB_NEAR;
    unsigned char* pd = (unsigned char*)PrivateOf(bot);
    if (!SlotClass(bot, 5).empty() || (pd && Readable(pd, 0x5aa0) && pd[WT_ESCORTS]))
        return true;
    int mates = 0;
    ForEntitiesNear(Origin(bot), 1e6f, [&](void* e) {
        if (e != bot && (F<int>(Vars(e), EV_FLAGS) & FL_CLIENT) && Alive(e) && TeamOf(e) == team)
            mates++;
    });
    return !mates;
}

// twice a second: a bot for each point that wants one, the nearest or about
static void HintAssign(float now)
{
    if (now < g_hintNext && g_hintNext - now < 1.0f)
        return;
    g_hintNext = now + 0.5f;
    bool rounds = BombRoundsMode(GameMode()), ffa = GameMode() == 1 || GameMode() == 4;
    int team[3] = {}, sent[3] = {};
    for (auto& kv : g_hintBots)
        if (now - kv.second.lastAt < 1.0f && kv.second.team >= 1 && kv.second.team <= 2)
        {
            team[kv.second.team]++;
            sent[kv.second.team] += kv.second.point >= 0;
        }
    for (size_t i = 0; i < g_hintPoints.size(); i++)
    {
        const Poi& p = g_pois[i];
        HintPoint& q = g_hintPoints[i];
        if (q.places.empty() || q.fails >= HINT_FAILS || (ffa && p.kind != POI_SNIPER) || (now < q.nextAt && q.nextAt - now < 30.0f))
            continue;
        std::vector<int> used;
        for (auto& kv : g_hintBots)
            if (kv.second.point == (int)i && now - kv.second.lastAt < 1.0f)
                used.push_back(kv.second.place);
        if ((int)used.size() >= q.bots || (rounds && q.taken >= q.bots))
            continue;
        void* pick = nullptr;
        float best = 1e30f;
        for (auto& kv : g_hintBots)
        {
            const HintBot& h = kv.second;
            if (!h.asked || h.point >= 0 || now - h.lastAt > 1.0f || now < h.restUntil || (h.failed >> i & 1) || h.team < 1 || h.team > 2 ||
                (p.team && p.team != h.team) || (p.kind == POI_SNIPER && !h.sniper) || (!ffa && sent[h.team] >= max(1, team[h.team] * 2 / 3)))
                continue;
            float score = Len(h.at - p.pos) + Rnd() * 250.0f;
            if (score < best && !HintBusy(kv.first, p, h.team))
                best = score, pick = kv.first;
        }
        if (!pick)
            continue;
        HintBot& h = g_hintBots[pick];
        int place = LeastUsedPlace(used, (int)q.places.size());
        std::vector<V3> path;
        V3 to = q.places[place] + V3{ 0, 0, 36 };
        if (!FindPath(h.at, to, path))
        {
            h.failed |= 1ULL << i;
            if (++q.fails == HINT_FAILS)
                Log("points: nobody finds a way to point %d (%s, %.0f %.0f %.0f): not used in this match", (int)i, POI_NAMES[p.kind], p.pos.x, p.pos.y, p.pos.z);
            continue;
        }
        float len = 0;
        V3 last = h.at;
        for (V3& w : path)
            len += Len(w - last), last = w;
        h.point = (int)i;
        h.place = place;
        h.arrived = h.hasWatch = false;
        h.stand = q.places[place];
        h.movedAt = now;
        h.until = now + len / 90.0f + 20.0f;
        h.turnAt = 0;
        sent[h.team]++;
        q.taken++;
        q.nextAt = now + 1.0f;
        static int reports = 0;
        if (reports++ < 80)
            Log("points: bot '%s' (%s) goes to %s point %d, %.0f u away, place %d of %d", String(F<int>(Vars(pick), EV_NETNAME)),
                h.team == 1 ? "T" : "CT", POI_NAMES[p.kind], (int)i, len, place + 1, (int)q.places.size());
    }
}

// each move of a bot in these modes; true: it holds a point (HintStep or HintPost move it, HintKeep has the last word)
static bool HintThink(void* bot, BotState& st)
{
    if (!HintMode() || !g_nav.ok)
        return false;
    HintsReady();
    if (!g_hintAny)
        return false;
    float now = Now();
    HintBot& h = g_hintBots[bot];
    if (st.newLife || now - h.lastAt > 1.5f || now < h.lastAt)
    {
        // a new life or a new round
        h = HintBot();
        if (now - g_hintRoundAt > 8.0f || now < g_hintRoundAt)
        {
            g_hintRoundAt = now;
            for (HintPoint& q : g_hintPoints)
                q.taken = 0, q.nextAt = 0;
        }
    }
    h.lastAt = now;
    h.team = TeamOf(bot);
    h.at = Origin(bot);
    bool ordered = st.ordered && st.order != ORDER_INDEPENDENT;
    h.asked = !ordered;
    h.sniper = WtKindOf(bot) == WT_SNIPER;
    HintAssign(now);
    if (h.point < 0)
        return false;
    const Poi& p = g_pois[h.point];
    if (ordered)
        HintLeave(st, h, 0, "it has orders");
    else if (now >= h.busyAt || h.busyAt - now > 2.0f)
    {
        h.busyAt = now + 0.5f;
        if (HintBusy(bot, p, h.team))
            HintLeave(st, h, now + 2.0f, "the round comes first");
    }
    if (h.point >= 0 && !h.arrived && now >= h.until)
    {
        h.failed |= 1ULL << h.point;
        HintPoint& q = g_hintPoints[h.point];
        q.fails++;
        q.taken = max(0, q.taken - 1); // (somebody else can try)
        HintLeave(st, h, 0, "it didn't get there in time");
    }
    if (h.point >= 0 && h.arrived && WtRespawnMode() && now - h.quietAt > HINT_STAY && now - h.foughtAt > HINT_STAY)
    {
        g_hintPoints[h.point].nextAt = now + 4.0f;
        HintLeave(st, h, now + HINT_REST, "nobody came by");
    }
    return h.point >= 0;
}

// a place to look at from the eye along a direction: the floor it sees there, at a body's height (from a roof, down to the street)
static V3 HintLookAt(void* bot, V3 eye, float yaw, float& sight)
{
    TraceResult tr;
    V3 far1 = eye + YawDir(yaw) * 1800.0f;
    Trace(eye, far1, bot, 1, tr);
    V3 hit{ tr.vecEndPos[0], tr.vecEndPos[1], tr.vecEndPos[2] };
    sight = Len2D(hit - eye);
    V3 at = eye + YawDir(yaw) * min(sight * 0.8f, 700.0f);
    Trace(at, at - V3{ 0, 0, 900 }, bot, 1, tr);
    V3 floor{ at.x, at.y, max(tr.vecEndPos[2] + 44.0f, eye.z - 600.0f) };
    if (floor.z > eye.z - 40.0f)
        return V3{ at.x, at.y, eye.z };
    return Trace(eye, floor, bot, 1, tr) ? floor : V3{ at.x, at.y, eye.z - 20.0f }; // (the edge of its own roof hides it)
}

// Nobody in sight: where it walks (m.yaw) or stands (m.still), and what it looks at. The bot must have a point (HintHas)
static bool HintPost(void* bot, BotState& st, V3 me, V3 eye, float now, WtMove& m, V3& look, bool& looking)
{
    if (!HintHas(bot))
        return false;
    HintBot& h = g_hintBots[bot];
    const Poi& p = g_pois[h.point];
    V3 place = h.stand + V3{ 0, 0, 36 };
    float left = Len2D(place - me), high = fabsf(place.z - me.z);
    bool onLadder = F<int>(Vars(bot), EV_MOVETYPE) == MOVETYPE_FLY;
    looking = false;
    m.still = m.duck = false;
    m.drop = ZCON_FREE_DROP;
    if (h.arrived && (left > HINT_BACK || high > 72.0f))
    {
        h.arrived = false; // a fight, or somebody, moved it
        h.until = now + left / 90.0f + 20.0f;
    }
    if (h.arrived || onLadder || Len2D(me - h.movedFrom) > 32.0f || now < h.movedAt)
        h.movedFrom = me, h.movedAt = now;
    else if (now - h.movedAt > 2.5f && Len2D(me - p.pos) < p.radius && high < HINT_FLOOR)
    {
        // somebody holds the way to its place (a duct, a narrow ledge): it stays where it got
        h.stand = V3{ me.x, me.y, place.z - 36.0f };
        place = h.stand + V3{ 0, 0, 36 };
        left = 0;
    }
    if (!h.arrived && (left >= 28.0f || high >= 44.0f || onLadder))
    {
        V3 wp;
        if (!NextWaypoint(bot, st, me, place, 24.0f, wp))
            wp = place;
        m.way = m.yaw = YawOf(wp - me);
        if (me.z - 4.0f - wp.z > m.drop)
            m.drop = min(me.z - 4.0f - wp.z, HURT_DROP_MAX);
        return true;
    }
    if (!h.arrived)
    {
        h.arrived = true;
        h.quietAt = now;
        st.path.clear();
    }
    m.still = true;
    m.duck = p.crouch || g_hintPoints[h.point].low;
    if (now >= h.foughtAt && now - h.foughtAt < HINT_LOST)
    {
        look = h.enemyAt; // where it lost him
        return looking = true;
    }
    if (now >= h.turnAt || h.turnAt - now > 8.0f)
    {
        h.turnAt = now + 1.6f + Rnd() * 2.4f;
        float sight = 0;
        if (p.look < 360.5f)
            h.lookYaw = p.look + (Rnd() - 0.5f) * (rand() % 4 ? 24.0f : 90.0f); // mostly its direction, now and then to a side
        else
        {
            // no direction: the longest views around, not twice the same one
            float best = -1, was = h.lookYaw, turn = Rnd() * 30.0f;
            for (int k = 0; k < 12; k++)
            {
                float yaw = turn + k * 30.0f, see;
                HintLookAt(bot, eye, yaw, see);
                float score = min(see, 1200.0f) * (0.5f + Rnd() * 0.5f) * (h.hasWatch && fabsf(AngleDiff(yaw, was)) < 50.0f ? 0.3f : 1.0f);
                if (score > best)
                    best = score, h.lookYaw = yaw;
            }
        }
        h.watch = HintLookAt(bot, eye, h.lookYaw, sight);
        h.hasWatch = true;
    }
    look = h.watch;
    return looking = true;
}

// HintPost's move as the bot's command (the view stays the caller's)
static void HintWalk(void* bot, BotState& st, V3 me, float now, const WtMove& m, float viewYaw, float& fwd, float& side, unsigned short& buttons)
{
    buttons &= ~(IN_JUMP | IN_DUCK);
    if (m.still)
    {
        fwd = side = 0;
        buttons &= ~(8 | 16 | 512 | 1024); // (the game's AI's keys)
        st.lastPos = me;
        st.lastProgress = now;
        if (m.duck)
            buttons |= IN_DUCK;
        return;
    }
    HintBot& h = g_hintBots[bot];
    bool no = false;
    float yaw = viewYaw;
    h.walk.lastSeen = now; // (GdmWalk leaves the view alone)
    GdmWalk(bot, st, h.walk, me, now, m.yaw, m.way, m.drop, yaw, no, fwd, side, buttons);
}

// it carries a gun and has its knife out: the game's AI runs around like that, and botassist's own leaves those moves to it
static bool HintKnifeOut(void* bot)
{
    const char* held = MaHeldClass(bot);
    return held && !SlotClass(bot, 3).empty() && SlotClass(bot, 3) == held;
}

// The whole move while it has nobody to shoot, over the game's AI. false: it fights (or can't move), as it was
static bool HintStep(void* bot, BotState& st, float* aim, float& fwd, float& side, unsigned short& buttons, unsigned char msec)
{
    unsigned char* p = (unsigned char*)PrivateOf(bot);
    if (!HintHas(bot) || !p || !Readable(p, 0x5aa0) || (buttons & 32 /* IN_USE */) || (F<int>(Vars(bot), EV_FLAGS) & FL_FROZEN) ||
        F<float>(Vars(bot), EV_MAXSPEED) <= 1.0f)
        return false;
    HintBot& h = g_hintBots[bot];
    float now = Now(), dt = msec ? msec / 1000.0f : 0.016f;
    unsigned char* foe = ItemHandle(p + WT_ENEMY);
    unsigned char* foeVars = foe ? *(unsigned char**)(foe + 8) : nullptr;
    void* enemy = foeVars && Readable(foeVars, 0x23c) ? *(void**)(foeVars + 0x238) : nullptr;
    if (p[WT_ATTACKING] && p[WT_ENEMY_SEEN] && enemy && Alive(enemy))
    {
        HintFought(bot, Origin(enemy), now);
        return false;
    }
    V3 me = Origin(bot), eye = Eye(bot), look;
    bool looking = false;
    WtMove m;
    if (!HintPost(bot, st, me, eye, now, m, look, looking))
        return false;
    buttons &= ~IN_ATTACK;
    if (now >= h.drawAt && HintKnifeOut(bot) && Len(h.stand - me) < 700.0f)
    {
        h.drawAt = now + 1.5f;
        std::string gun = SlotClass(bot, 1).empty() ? SlotClass(bot, 2) : SlotClass(bot, 1);
        if (!gun.empty())
            FakeCommand(bot, gun.c_str());
    }
    if (now - h.viewAt > 0.3f || now < h.viewAt)
        h.viewYaw = aim[1], h.viewPitch = aim[0];
    h.viewAt = now;
    h.viewYaw = AngleDiff(Approach(h.viewYaw, looking ? YawOf(look - eye) : m.way, 240.0f * dt), 0.0f);
    h.viewPitch = Approach(h.viewPitch, looking ? PitchOf(look - eye) : 0.0f, 120.0f * dt);
    aim[1] = h.viewYaw;
    aim[0] = max(-80.0f, min(h.viewPitch, 80.0f));
    HintWalk(bot, st, me, now, m, aim[1], fwd, side, buttons);
    return true;
}

// The last word on the legs of a bot that is at its point, whoever moved it (the game's AI in a fight, the footwork of weapon_tactics.inl,
// botassist's own AI after a noise): not out of its radius, not over an edge
static void HintKeep(void* bot, const float* aim, float& fwd, float& side, unsigned short& buttons)
{
    if (!HintHas(bot) || !g_hintBots[bot].arrived || F<int>(Vars(bot), EV_MOVETYPE) == MOVETYPE_FLY)
        return;
    float speed = sqrtf(fwd * fwd + side * side);
    if (speed < 1.0f)
        return;
    const Poi& p = g_pois[g_hintBots[bot].point];
    V3 me = Origin(bot), dir = YawDir(aim[1] + atan2f(-side, fwd) * RAD), out = me - p.pos;
    float away = Len2D(out), radius = max(p.radius, 48.0f), turn = 45.0f;
    out.z = 0;
    if (away > 1.0f)
    {
        out = out * (1.0f / away);
        float outward = dir.x * out.x + dir.y * out.y;
        if (outward > 0 && Len2D(me + dir * 40.0f - p.pos) > radius)
        {
            dir = dir - out * (outward + (away > radius ? 0.5f : 0.0f)); // along the edge of its circle, and back into it
            turn = 5.0f;
            buttons &= ~IN_JUMP;
        }
    }
    float left = Len2D(dir), safe = 0;
    float yaw = left > 0.3f ? YawOf(dir) : 0;
    if (left <= 0.3f || !ZConSafeYaw(bot, me, yaw, 40.0f, safe) || fabsf(AngleDiff(safe, yaw)) > turn)
    {
        fwd = side = 0;
        buttons &= ~IN_JUMP;
        return;
    }
    float rel = (safe - aim[1]) / RAD;
    fwd = cosf(rel) * speed;
    side = -sinf(rel) * speed;
}
