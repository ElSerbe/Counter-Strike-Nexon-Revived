// Hidden (mode 10, CSOGameRulesHidden): humans (CT) against the Joker (T). User's description (2026-12-11, wiki):
// - one player is picked as the Joker for a while (the mask then moves on): nearly invisible, fast, high jumps,
//   300 HP + 100 armor, armed only with his staff (two primary hits kill a human, one secondary hit, which is slower);
//   hit-and-run, strike from behind with the secondary attack, don't fight a group that has seen him;
// - another player is the Betrayer: disguised as a human, can't hurt the Joker, kills humans only with a melee weapon
//   (one hit is enough), the others can't tell him apart;
// - humans keep their guns (weapons for free, like Deathmatch).
// The game's rules (mp.dll):
// - the pick 0x1142b050: the Joker's player byte +0x2f58 set, team +0x6c = 1 (the rest 2), weapon_knife (the staff)
//   given at spawn 0x1142a6f0 plus night vision;
// - the Betrayer: player byte +0x2167, set by 0x1087ba50 (#CSO_You_are_hidden2..4); damage 0x1142abc0 refuses his hits
//   on the Joker and every hit that isn't a melee weapon's (#CSO_You_are_hidden5);
// - the think 0x1142b370 picks a Betrayer only with 4+ players.
// The game's bot AI plays the humans (it shoots team 1). botassist plays the two roles it can't:
// - a Joker bot hunts: the nearest human, the lonely ones first (fewer humans around), walks the nav mesh there, jumps
//   now and then, faces him from 300 u, hits with the secondary attack from behind (or the primary from the front)
//   within reach, and after a hit runs away for a few seconds (hit and run); it flees a group of 3+ that sees it;
// - a Betrayer bot stalks with its knife a human who looks away and has nobody else near, and stabs; otherwise the
//   game's AI plays it as a human (its shots do nothing, as for a person).
// Logged: who is the Joker and the Betrayer when that changes, and each bot's decision every 10 s (debug log).
// Test 2 (2026-12-11, user): "the Joker dies extremely fast: +150 HP; the Betrayer bot walks in circles and never stabs
// anyone from behind; bots shouldn't see the Joker: the flashlight reveals him, so every bot with its flashlight on;
// KittehKun's perception (sight cone, hearing, forgetting) for the humans; the Joker bot buys guns each time it dies".
// - the room-weapon buying skips the Joker (botassist.cpp), so he keeps the staff;
// - HiddenWatch: a Joker gets +150 health (and max health) once a life; human bots keep their flashlight on (pev
//   effects EF_DIMLIGHT);
// - the advanced PvP AI (pvp/, pull request #106: sight cone, spot time, hearing, memory) always runs in Hidden, and
//   HdSeenBy hides the Joker from it unless he is in that bot's flashlight beam (within 22 degrees of where it looks,
//   1000 u), struck in the last 1.5 s, or within 140 u; footsteps are still heard (the PvP AI goes to look);
// - the Betrayer keeps one victim (alone or with one other near, up to 2000 u), waits at most 3 s for him to look
//   away, draws the knife only within 500 u and stabs with the primary attack within 64 u.
static const int MODE_HIDDEN = 10;
static const int HD_JOKER = 0x2f58, HD_BETRAYER = 0x2167, HD_ACTIVE_ITEM = 0x101c, HD_KNIFE_SLOT = 3;
static const float HD_REACH = 82.0f, HD_KNIFE_REACH = 64.0f, HD_FACE = 300.0f, HD_HUNT = 3000.0f, HD_CROWD = 420.0f, HD_RUN = 3.5f;
static const int HD_EV_EFFECTS = 0x128, HD_EF_DIMLIGHT = 8, HD_EV_BUTTON = 0x1a4, HD_EV_MAXHEALTH = 0x1dc;
static const float HD_EXTRA_HEALTH = 150.0f, HD_LIGHT_CONE = 22.0f, HD_LIGHT_RANGE = 1000.0f, HD_NEAR = 140.0f;

struct HdBot
{
    void* target = nullptr;
    float pickAt = 0, runUntil = 0, jumpAt = 0, knifeAt = 0, attackAt = 0, lastAlive = 0, nextReport = 0, ownedAt = -100;
    float waitSince = -1;
    float targetHp = 0;
    V3 runFrom{};
    const char* doing = "";
};
static std::unordered_map<void*, HdBot> g_hdBots;
static int g_hdLevel = -1;
static std::unordered_map<void*, float> g_hdStruckAt; // when each Joker last swung (he shows while he strikes)

static unsigned char* HdPl(void* e)
{
    unsigned char* p = (unsigned char*)PrivateOf(e);
    return p && Readable(p, 0x2f60) ? p : nullptr;
}
static bool HdJoker(void* e)
{
    unsigned char* p = HdPl(e);
    return p && p[HD_JOKER];
}
static bool HdBetrayer(void* e)
{
    unsigned char* p = HdPl(e);
    return p && !p[HD_JOKER] && p[HD_BETRAYER];
}
static bool HdLivePlayer(void* e)
{
    return e && (F<int>(Vars(e), EV_FLAGS) & FL_CLIENT) && Alive(e);
}

static V3 HdForward(void* e)
{
    float y = F<float>(Vars(e), EV_VANGLE + 4) * RAD;
    return V3{ cosf(y), sinf(y), 0 };
}

// he looks at me (within ~60 degrees)
static bool HdFacing(void* who, V3 at)
{
    V3 d = at - Origin(who);
    d.z = 0;
    float l = Len(d);
    if (l < 1.0f)
        return true;
    V3 f = HdForward(who);
    return (f.x * d.x + f.y * d.y) / l > 0.5f;
}

static bool HdKnifeInHand(void* bot)
{
    unsigned char* p = (unsigned char*)PrivateOf(bot);
    if (!p || !Readable(p + PLAYER_ITEMS + 16 * HD_KNIFE_SLOT, 8) || !Readable(p + HD_ACTIVE_ITEM, 4))
        return true;
    void* inHand = *(void**)(p + HD_ACTIVE_ITEM);
    return inHand && inHand == *(void**)(p + PLAYER_ITEMS + 16 * HD_KNIFE_SLOT + 4);
}

// the humans (not the Joker, not me) near a point, and how many of them see it
static int HdHumansNear(void* bot, V3 at, float range, int* seeing)
{
    int n = 0, s = 0;
    ForEntitiesNear(at, range, [&](void* e) {
        if (e == bot || !HdLivePlayer(e) || HdJoker(e))
            return;
        n++;
        if (seeing && HdFacing(e, at) && CanSee(e, Eye(e), bot))
            s++;
    });
    if (seeing)
        *seeing = s;
    return n;
}

// the next victim: the nearest reachable human, lonely ones and ones looking away count as nearer
static void* HdPickVictim(void* bot, V3 me, V3 eye, bool betrayer)
{
    void* best = nullptr;
    float bestScore = 1e9f;
    ForEntitiesNear(me, HD_HUNT, [&](void* e) {
        if (e == bot || !HdLivePlayer(e) || HdJoker(e) || (betrayer && HdBetrayer(e)))
            return;
        V3 o = Origin(e);
        float d = Len(o - me);
        int around = HdHumansNear(e, o, HD_CROWD, nullptr);
        float score = d * (1.0f + 0.6f * around) * (HdFacing(e, me) ? 1.4f : 1.0f);
        if (betrayer && (around > 1 || d > 2000.0f)) // a Betrayer only goes for someone (nearly) alone, not too far
            return;
        if (score < bestScore)
        {
            bestScore = score;
            best = e;
        }
    });
    return best;
}

static void HdReportRoles()
{
    static void *joker = nullptr, *betrayer = nullptr;
    static float at = 0;
    float now = Now();
    if (now < at && at - now < 2.0f)
        return;
    at = now + 1.0f;
    void *j = nullptr, *b = nullptr;
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        if (!(F<int>(Vars(e), EV_FLAGS) & FL_CLIENT))
            return;
        if (HdJoker(e))
            j = e;
        else if (HdBetrayer(e))
            b = e;
    });
    if (j != joker || b != betrayer)
    {
        joker = j;
        betrayer = b;
        Log("Hidden: the Joker is %s, the Betrayer %s", j ? String(F<int>(Vars(j), EV_NETNAME)) : "nobody",
            b ? String(F<int>(Vars(b), EV_NETNAME)) : "nobody");
    }
}

static bool DriveHidden(void* bot, BotState& st, float& yaw, float& pitch, float& fwd, float& side, unsigned short& buttons)
{
    if (GameMode() != MODE_HIDDEN || !g_nav.ok || !Alive(bot))
        return false;
    if (g_hdLevel != g_nav.level)
    {
        g_hdLevel = g_nav.level;
        g_hdBots.clear();
    }
    HdReportRoles();
    bool joker = HdJoker(bot), betrayer = !joker && HdBetrayer(bot);
    if (!joker && !betrayer)
        return false; // a human: the game's AI
    unsigned char* v = Vars(bot);
    if (F<float>(v, EV_MAXSPEED) <= 1.0f || (F<int>(v, EV_FLAGS) & FL_FROZEN))
        return false;
    HdBot& h = g_hdBots[bot];
    float now = Now();
    V3 me = Origin(bot), eye = Eye(bot);
    if (now - h.lastAlive > 1.0f)
        h = HdBot(); // a new life (or a new role)
    h.lastAlive = now;

    // the victim: kept while alive, looked at again twice a second
    if (h.target && (!HdLivePlayer(h.target) || HdJoker(h.target)))
    {
        if (h.target && !Alive(h.target) && Len(Origin(h.target) - me) < 250.0f)
        {
            h.runUntil = now + HD_RUN; // a kill: away before the others come
            h.runFrom = me;
        }
        h.target = nullptr;
    }
    if (!h.target || now >= h.pickAt || now < h.pickAt - 5.0f)
    {
        h.pickAt = now + (betrayer ? 4.0f : 1.5f); // a victim is kept a while (picking twice a second was the Betrayer's circles)
        void* t = HdPickVictim(bot, me, eye, betrayer);
        if (t != h.target)
        {
            h.target = t;
            h.targetHp = t ? F<float>(Vars(t), EV_HEALTH) : 0;
            h.waitSince = -1;
        }
    }
    if (betrayer && !h.target)
        return false; // nobody alone: the game's AI plays it as a human

    // a hit landed: run (hit and run), the Joker also when a group has seen him
    if (h.target)
    {
        float hp = F<float>(Vars(h.target), EV_HEALTH);
        if (hp < h.targetHp - 1.0f && joker && Len(Origin(h.target) - me) < 150.0f)
        {
            int seeing = 0;
            HdHumansNear(bot, me, HD_CROWD, &seeing);
            if (seeing >= 2)
            {
                h.runUntil = now + HD_RUN * 0.6f;
                h.runFrom = Origin(h.target);
            }
        }
        h.targetHp = hp;
    }
    if (joker && now >= h.runUntil)
    {
        int seeing = 0;
        if (HdHumansNear(bot, me, HD_CROWD, &seeing) >= 3 && seeing >= 3)
        {
            h.runUntil = now + HD_RUN;
            h.runFrom = me;
        }
    }

    // the staff / the knife in hand
    bool wantKnife = joker || (h.target && Len(Origin(h.target) - me) < 500.0f);
    if (wantKnife && now >= h.knifeAt && !HdKnifeInHand(bot))
    {
        h.knifeAt = now + 1.0f;
        FakeCommand(bot, "weapon_knife");
    }

    GdmBot& z = g_gdmBots[bot]; // GdmWalk's stuck and jump state
    V3 goal{};
    bool attack = false;
    void* face = nullptr;
    if (now < h.runUntil)
    {
        // away from where it struck: a point 600 u further along the line from there through itself
        V3 d = me - h.runFrom;
        d.z = 0;
        float l = Len(d);
        if (l < 1.0f)
            d = HdForward(bot) * -1.0f, l = 1.0f;
        goal = me + d * (600.0f / l);
        h.doing = "runs off after a hit";
    }
    else if (h.target)
    {
        V3 t = Origin(h.target);
        goal = t;
        float d = Len(t - me);
        bool sees = d < HD_FACE * 2 && CanSee(bot, eye, h.target);
        h.doing = "hunts";
        // a Betrayer closes in only while he looks away (else it stands, as a human would)
        float reach = betrayer ? HD_KNIFE_REACH : HD_REACH;
        if (betrayer && d < 600.0f && sees && HdFacing(h.target, me) && d > reach * 1.5f)
        {
            if (h.waitSince < 0)
                h.waitSince = now;
            if (now - h.waitSince < 3.0f) // he keeps looking: it goes anyway after 3 s
            {
                h.doing = "waits for the victim to look away";
                goal = me;
            }
        }
        if (d < HD_FACE && sees)
            face = h.target;
        if (d < reach && sees)
        {
            attack = true;
            h.doing = "strikes";
        }
    }
    else
    {
        h.doing = "nobody to hunt";
        return false;
    }

    V3 wp;
    bool walk = Len(goal - me) > 24.0f;
    float wayYaw = yaw;
    if (walk)
    {
        if (!NextWaypoint(bot, st, me, goal, 32.0f, wp))
            wp = goal;
        wayYaw = YawOf(wp - me);
    }
    float maxDrop = ZCON_FREE_DROP;
    if (walk && me.z - 36.0f - wp.z + 32.0f > maxDrop)
        maxDrop = min(me.z - 36.0f - wp.z + 32.0f, HURT_DROP_MAX);
    bool setView = false;
    float view = yaw;
    if (walk)
        GdmWalk(bot, st, z, me, now, wayYaw, wayYaw, maxDrop, view, setView, fwd, side, buttons);
    else
        fwd = side = 0;
    if (setView)
    {
        yaw = view;
        pitch = 0;
    }
    if (face)
    {
        // facing the victim: the walk keeps going where the path goes (relative to the new view)
        V3 d = Center(face) - eye;
        float faceYaw = YawOf(d);
        if (walk)
        {
            float rel = AngleDiff(wayYaw, faceYaw) / RAD, speed = 250.0f;
            fwd = cosf(rel) * speed;
            side = -sinf(rel) * speed;
            buttons &= ~(IN_FORWARD | IN_BACK | IN_MOVELEFT | IN_MOVERIGHT);
            buttons |= fwd > 20 ? IN_FORWARD : fwd < -20 ? IN_BACK : 0;
            buttons |= side > 20 ? IN_MOVERIGHT : side < -20 ? IN_MOVELEFT : 0;
        }
        yaw = AngleDiff(faceYaw, 0.0f);
        pitch = PitchOf(d);
    }
    if (joker && walk && !face && now >= h.jumpAt && (F<int>(v, EV_FLAGS) & 0x200 /* on ground */))
    {
        h.jumpAt = now + 2.5f + (rand() % 30) * 0.1f; // the Joker's high jumps, now and then on the way
        buttons |= IN_JUMP;
    }
    if (attack && now >= h.attackAt)
    {
        // from behind the slow heavy blow (one kills), from the front quick blows
        bool behind = !HdFacing(h.target, me);
        if (betrayer)
        {
            buttons |= IN_ATTACK; // the knife's quick stab (one hit of a Betrayer kills)
            h.attackAt = now + 0.4f;
        }
        else
        {
            buttons |= behind ? IN_ATTACK2 : IN_ATTACK;
            h.attackAt = now + (behind ? 0.9f : 0.35f);
        }
    }
    h.ownedAt = now;
    if (now >= h.nextReport)
    {
        h.nextReport = now + 10.0f;
        DLog("Hidden: bot '%s' (%s) %s%s%s", String(F<int>(v, EV_NETNAME)), joker ? "Joker" : "Betrayer", h.doing,
             h.target ? " " : "", h.target ? String(F<int>(Vars(h.target), EV_NETNAME)) : "");
    }
    return true;
}

// this bot is played by DriveHidden right now (the PvP AI leaves it alone)
static bool HdOwns(void* bot)
{
    if (GameMode() != MODE_HIDDEN)
        return false;
    auto it = g_hdBots.find(bot);
    float now = Now();
    return it != g_hdBots.end() && now - it->second.ownedAt < 0.3f && now >= it->second.ownedAt;
}

// can this bot see the Joker e (in its line of sight at dist)? Only in its flashlight beam, while he strikes or just
// after, or right next to it
static bool HdSeenBy(void* bot, void* e, V3 eye, float dist)
{
    if (!HdJoker(e))
        return true;
    if (dist < HD_NEAR)
        return true;
    float now = Now();
    auto st = g_hdStruckAt.find(e);
    if (st != g_hdStruckAt.end() && now - st->second < 1.5f && now >= st->second && dist < 1500.0f)
        return true;
    if ((F<int>(Vars(bot), HD_EV_EFFECTS) & HD_EF_DIMLIGHT) && dist < HD_LIGHT_RANGE)
    {
        V3 d = Center(e) - eye;
        float offYaw = fabsf(AngleDiff(YawOf(d), F<float>(Vars(bot), EV_VANGLE + 4)));
        float offPitch = fabsf(AngleDiff(PitchOf(d), F<float>(Vars(bot), EV_VANGLE))); // (v_angle's pitch as the bots' aim)
        if (offYaw < HD_LIGHT_CONE && offPitch < HD_LIGHT_CONE * 1.5f)
            return true;
    }
    return false;
}

// every frame in Hidden: the Joker's extra health once a life, his swings (he shows), the human bots' flashlights
static void HiddenWatch()
{
    if (GameMode() != MODE_HIDDEN)
        return;
    static std::vector<void*> players;
    static std::unordered_map<void*, bool> boosted;
    static float listedAt = -1, lightAt = -1;
    float now = Now();
    if (now < listedAt || now - listedAt > 0.5f)
    {
        listedAt = now;
        players.clear();
        ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
            if (F<int>(Vars(e), EV_FLAGS) & FL_CLIENT)
                players.push_back(e);
        });
    }
    bool lights = now < lightAt || now - lightAt > 1.0f;
    if (lights)
        lightAt = now;
    for (void* e : players)
    {
        unsigned char* v = Vars(e);
        if (!(F<int>(v, EV_FLAGS) & FL_CLIENT) || !Alive(e))
        {
            boosted[e] = false;
            continue;
        }
        if (HdJoker(e))
        {
            if (F<int>(v, HD_EV_BUTTON) & (IN_ATTACK | IN_ATTACK2))
                g_hdStruckAt[e] = now;
            if (!boosted[e])
            {
                boosted[e] = true;
                *(float*)(v + EV_HEALTH) += HD_EXTRA_HEALTH;
                *(float*)(v + HD_EV_MAXHEALTH) += HD_EXTRA_HEALTH;
                Log("Hidden: the Joker '%s' gets %.0f more health (now %.0f)", String(F<int>(v, EV_NETNAME)), HD_EXTRA_HEALTH,
                    F<float>(v, EV_HEALTH));
            }
            continue;
        }
        boosted[e] = false;
        if (lights && (F<int>(v, EV_FLAGS) & FL_FAKECLIENT) && !(F<int>(v, HD_EV_EFFECTS) & HD_EF_DIMLIGHT))
            *(int*)(v + HD_EV_EFFECTS) |= HD_EF_DIMLIGHT; // the flashlight on (the Joker shows in its beam)
    }
}
