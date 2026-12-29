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
// Test 3 (2026-12-11, user): "no advanced AI for this mode, at least not by default: the bots still see very far and
// shoot from afar, the Joker can't get close; his secondary attack takes about a second to land; the Betrayer bot is
// too obvious, it should be subtle; a bot that saw the Betrayer kill turns on him and kills him whenever it sees him,
// or at least may remember him after killing him; the Joker +50 more health and 25% more speed".
// - the advanced PvP AI only with the room's option again (pvp_state.inl); the game's AI plays the humans and
//   HdHumanCmd filters it: no shot at the Joker unless HdSeenBy (beam, just struck, right next to it) for 0.35 s, then
//   it aims and fires itself; while the game's AI tracks an unseen Joker the bot looks 15-75 degrees off him (its beam
//   sweeps, now and then over him); the Joker carries FL_NOTARGET (in case the game's AI honours it);
// - the Joker: +200 health, max speed x1.25 (written again whenever the game sets a new one), quick primary blows;
//   the slow secondary only from behind a victim standing (nearly) still;
// - the Betrayer plays as a human (the game's AI, gun out) and strikes only on a chance: a human within 450 u looking
//   away and nobody else looking at it within 1200 u; the knife only within 220 u; it gives up when the victim turns
//   (further than 150 u) or someone looks; after the stab its gun again (lastinv) and no running;
// - HiddenWatch sees each death: a human dying within 130 u of the Betrayer holding his knife was his; human bots that
//   saw it (1500 u, looking his way, in sight) know him: they shoot him on sight (HdHumanCmd); when he dies each keeps
//   knowing with a 50% chance; it ends when the role moves on.
// User, 2026-12-11 (after test 3's changes): "the bots should take a while to react on seeing the Joker, little by little,
// so a person playing him has time to kill them; all with their flashlight on, and the light where the character
// aims".
// - HdHumanCmd: an awareness of the Joker that grows while he is seen, slower the further he is (full after 0.9 s
//   right next to it up to 2.8 s at 1000 u) and drains at half that pace when he isn't; it shoots only once full;
// - HiddenWatch: the flashlight flag every frame on every human bot, and ten times a second a light (TE_DLIGHT) where
//   its view meets a wall, up to 1000 u (the game draws another player's flashlight only around him).
// Test 4 (2026-12-11, user): "the bots are now too blind, they take too long to react": awareness 0.45 s close to
//   1.45 s at 1300 u (was 0.9-2.8 s at 1000 u), drains at a third of that pace, beam 30 degrees (was 22) and 1300 u,
//   and the look-off sweep -10..50 degrees (was 15-75), so the beam crosses him more often.
// yL, 2026-12-14 (Discord): "giving the flashlight to bots is kinda powerful, they spot me easily even if I don't do
// anything; players use it against invisible enemies; maybe an option to turn it off"; the user: an option, and bots
// that turn their flashlight on and off, on when something happens, seeing worse with it off.
// - the room option "Bots' flashlights" (flashlights: 0 off, 1 when alert, the default, 2 always on as before);
// - when alert (HdLightWatch): a bot lights when a human dies within 1500 u, the Joker swings within 1200 u, it hears
//   him run within 500 u (on the ground, faster than 150 u/s), it gets hurt, or it half-saw him (awareness over 0.25);
//   it keeps the light 6-16 s after the last of those, and now and then lights a few seconds for a look (every
//   12-35 s); with the light off HdSeenBy sees him only right next to it or while he strikes, as before;
// - one "Hidden: flashlights:" line every 30 s in the debug log (how many human bots have it on).
static const int MODE_HIDDEN = 10;
static const int HD_JOKER = 0x2f58, HD_BETRAYER = 0x2167, HD_ACTIVE_ITEM = 0x101c, HD_KNIFE_SLOT = 3;
static const float HD_REACH = 82.0f, HD_KNIFE_REACH = 64.0f, HD_FACE = 300.0f, HD_HUNT = 3000.0f, HD_CROWD = 420.0f, HD_RUN = 3.5f;
static const int HD_EV_EFFECTS = 0x128, HD_EF_DIMLIGHT = 8, HD_EV_BUTTON = 0x1a4, HD_EV_MAXHEALTH = 0x1dc;
static const float HD_EXTRA_HEALTH = 200.0f, HD_LIGHT_CONE = 30.0f, HD_LIGHT_RANGE = 1300.0f, HD_NEAR = 110.0f, HD_SPEED = 1.25f;
static const float HD_CHANCE = 450.0f, HD_WATCHERS = 1200.0f, HD_KNIFE_OUT = 220.0f, HD_REACT = 0.35f;
static const int HD_FL_NOTARGET = 0x80, HD_FL_ONGROUND = 0x200;
static const float HD_ALERT_DEATH = 1500.0f, HD_ALERT_SWING = 1200.0f, HD_ALERT_STEPS = 500.0f, HD_STEPS_SPEED = 150.0f;

struct HdBot
{
    void* target = nullptr;
    float pickAt = 0, runUntil = 0, jumpAt = 0, knifeAt = 0, attackAt = 0, lastAlive = 0, nextReport = 0, ownedAt = -100;
    float waitSince = -1, commitUntil = 0;
    float targetHp = 0;
    bool armed = false; // a Betrayer switched to its knife (its gun back after)
    V3 runFrom{};
    const char* doing = "";
};
static std::unordered_map<void*, HdBot> g_hdBots;
static int g_hdLevel = -1;
static std::unordered_map<void*, float> g_hdStruckAt; // when each Joker last swung (he shows while he strikes)
static void* g_hdJoker = nullptr;                      // the Joker (HiddenWatch)
struct HdHuman
{
    float seenSince = -1, lastSeen = -100, knowSeen = -1, phase = 0, aware = 0, lastAt = -1;
    int side = 0;
    void* knows = nullptr; // the Betrayer it saw kill
    float lightUntil = -1, nextLook = -1, lastHp = -1; // its flashlight (room option flashlights 1: when alert)
};
static std::unordered_map<void*, HdHuman> g_hdHumans;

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
static bool HdKnifeInHand(void* bot);
static int HdOfOneTeam(void* e, void* attacker, bool touched) // for our own weapons (scifi_weapons.inl)
{
    if (!attacker || !(F<int>(Vars(attacker), EV_FLAGS) & FL_CLIENT))
        return -1;
    if (HdBetrayer(attacker)) // the humans, with what he has in the knife's place (his guns do them nothing, by the rules)
        return !HdJoker(e) && !HdBetrayer(e) && HdKnifeInHand(attacker);
    if (HdBetrayer(e) && !HdJoker(attacker)) // a human's blow hurts him, but nothing looks for him: it would give him away
        return touched ? 1 : 0;
    return -1;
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
        // (the Betrayer is on the Joker's side: neither goes for him, #214)
        if (e == bot || !HdLivePlayer(e) || HdJoker(e) || HdBetrayer(e))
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

// a Betrayer's chance: a human near, looking away, and nobody else looking at the Betrayer
static void* HdBetrayerChance(void* bot, V3 me, V3 eye)
{
    void* best = nullptr;
    float bestD = HD_CHANCE;
    ForEntitiesNear(me, HD_CHANCE, [&](void* e) {
        if (e == bot || !HdLivePlayer(e) || HdJoker(e))
            return;
        float d = Len(Origin(e) - me);
        if (d < bestD && !HdFacing(e, me) && CanSee(bot, eye, e))
        {
            bestD = d;
            best = e;
        }
    });
    if (!best)
        return nullptr;
    bool watched = false;
    ForEntitiesNear(me, HD_WATCHERS, [&](void* e) {
        if (watched || e == bot || e == best || !HdLivePlayer(e) || HdJoker(e))
            return;
        if (HdFacing(e, me) && CanSee(e, Eye(e), bot))
            watched = true;
    });
    return watched ? nullptr : best;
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

    if (betrayer)
    {
        // a human the rest of the time: strikes only on a chance (one near looking away, nobody else looking)
        if (h.target)
        {
            bool gone = !HdLivePlayer(h.target) || HdJoker(h.target);
            float d = gone ? 0 : Len(Origin(h.target) - me);
            int seeing = 0;
            if (!gone && d > 150.0f && HdFacing(h.target, me))
                gone = true; // he turned: it gives up, as if passing by
            else if (!gone && d > 120.0f && (HdHumansNear(bot, me, HD_WATCHERS, &seeing), seeing > 1))
                gone = true; // someone else looks
            if (gone || now >= h.commitUntil)
            {
                if (!gone || !HdLivePlayer(h.target))
                    DLog("Hidden: Betrayer bot '%s' %s", String(F<int>(v, EV_NETNAME)), HdLivePlayer(h.target) ? "gives up" : "done");
                h.target = nullptr;
                h.pickAt = now + 2.0f + (rand() % 40) * 0.1f; // a while as a human again
            }
        }
        if (!h.target && now >= h.pickAt)
        {
            h.pickAt = now + 0.5f;
            h.target = HdBetrayerChance(bot, me, eye);
            if (h.target)
            {
                h.commitUntil = now + 4.0f;
                DLog("Hidden: Betrayer bot '%s' sees a chance on '%s'", String(F<int>(v, EV_NETNAME)),
                     String(F<int>(Vars(h.target), EV_NETNAME)));
            }
        }
        if (!h.target)
        {
            if (h.armed && now >= h.knifeAt)
            {
                h.armed = false;
                h.knifeAt = now + 1.0f;
                FakeCommand(bot, "lastinv"); // its gun again, like everyone
            }
            return false; // the game's AI plays it as a human
        }
    }
    else
    {
        // the victim: kept while alive, looked at again now and then
        if (h.target && (!HdLivePlayer(h.target) || HdJoker(h.target)))
        {
            if (!Alive(h.target) && Len(Origin(h.target) - me) < 250.0f)
            {
                h.runUntil = now + HD_RUN; // a kill: away before the others come
                h.runFrom = me;
            }
            h.target = nullptr;
        }
        if (!h.target || now >= h.pickAt || now < h.pickAt - 5.0f)
        {
            h.pickAt = now + 1.5f;
            void* t = HdPickVictim(bot, me, eye, false);
            if (t != h.target)
            {
                h.target = t;
                h.targetHp = t ? F<float>(Vars(t), EV_HEALTH) : 0;
            }
        }
    }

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
    bool wantKnife = joker || (h.target && Len(Origin(h.target) - me) < HD_KNIFE_OUT);
    if (wantKnife && now >= h.knifeAt && !HdKnifeInHand(bot))
    {
        h.knifeAt = now + 1.0f;
        h.armed = betrayer;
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
        h.doing = betrayer ? "closes in" : "hunts";
        float reach = betrayer ? HD_KNIFE_REACH : HD_REACH;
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
            float rel = AngleDiff(wayYaw, faceYaw) / RAD, speed = 400.0f;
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
        // quick blows (two kill); the slow heavy one (it lands about a second later) only from behind a victim
        // standing (nearly) still
        bool behind = !HdFacing(h.target, me);
        if (betrayer)
        {
            buttons |= IN_ATTACK; // the knife's quick stab (one hit of a Betrayer kills)
            h.attackAt = now + 0.4f;
        }
        else
        {
            bool heavy = behind && Len2D(Vec((float*)(Vars(h.target) + EV_VELOCITY))) < 60.0f;
            buttons |= heavy ? IN_ATTACK2 : IN_ATTACK;
            h.attackAt = now + (heavy ? 1.2f : 0.35f);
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
    if (st != g_hdStruckAt.end() && now - st->second < 1.0f && now >= st->second && dist < 900.0f)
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

// a human died: the Betrayer's (within 130 u, his knife in hand)? The human bots that saw it know him
static void HdDeath(void* victim, const std::vector<void*>& players)
{
    if (HdBetrayer(victim))
    {
        int kept = 0, forgot = 0;
        for (auto& kv : g_hdHumans)
            if (kv.second.knows == victim)
            {
                if (rand() % 2)
                    kept++;
                else
                {
                    kv.second.knows = nullptr;
                    forgot++;
                }
            }
        if (kept || forgot)
            Log("Hidden: the Betrayer '%s' died: %d bots still know him, %d forgot", String(F<int>(Vars(victim), EV_NETNAME)), kept, forgot);
        return;
    }
    V3 at = Origin(victim);
    void* b = nullptr;
    for (void* e : players)
        if (e != victim && HdBetrayer(e) && Alive(e) && Len(Origin(e) - at) < 130.0f && HdKnifeInHand(e))
            b = e;
    if (!b)
        return;
    int n = 0;
    for (void* w : players)
    {
        if (w == b || w == victim || !Alive(w) || HdJoker(w) || !(F<int>(Vars(w), EV_FLAGS) & FL_FAKECLIENT))
            continue;
        V3 eye = Eye(w);
        if (Len(Origin(b) - eye) < 1500.0f && HdFacing(w, Origin(b)) && CanSee(w, eye, b))
        {
            g_hdHumans[w].knows = b;
            n++;
        }
    }
    Log("Hidden: the Betrayer '%s' killed '%s', %d bots saw it", String(F<int>(Vars(b), EV_NETNAME)),
        String(F<int>(Vars(victim), EV_NETNAME)), n);
}

// a human bot after the game's AI: no shot at an unseen Joker (and it doesn't track him), its own aim and fire at a
// Joker it sees, and at a Betrayer it saw kill. True: it set the view
static bool HdHumanCmd(void* bot, float& yaw, float& pitch, unsigned short& buttons)
{
    if (GameMode() != MODE_HIDDEN || !Alive(bot) || HdJoker(bot) || HdOwns(bot))
        return false;
    HdHuman& u = g_hdHumans[bot];
    float now = Now();
    V3 eye = Eye(bot);
    if (!u.side)
    {
        u.side = (rand() & 1) ? 1 : -1;
        u.phase = (rand() % 628) * 0.01f;
    }
    auto aimAt = [&](void* t) {
        V3 c = Center(t);
        c.z += 6.0f * sinf(now * 2.3f + u.phase);
        V3 d = c - eye;
        yaw = AngleDiff(YawOf(d) + 1.5f * sinf(now * 3.1f + u.phase), 0.0f);
        pitch = PitchOf(d);
        buttons &= ~IN_ATTACK2;
        if (((int)(now * 10.0f)) & 1)
            buttons |= IN_ATTACK; // taps (pistols fire again)
        else
            buttons &= ~IN_ATTACK;
    };
    // the Betrayer it saw kill: on sight
    if (u.knows && (!HdBetrayer(u.knows) || !(F<int>(Vars(u.knows), EV_FLAGS) & FL_CLIENT) || u.knows == bot))
        u.knows = nullptr;
    if (u.knows && Alive(u.knows) && Len(Center(u.knows) - eye) < 2500.0f && CanSee(bot, eye, u.knows))
    {
        if (u.knowSeen < 0)
            u.knowSeen = now;
        if (now - u.knowSeen >= HD_REACT)
        {
            aimAt(u.knows);
            return true;
        }
    }
    else
        u.knowSeen = -1;
    void* j = g_hdJoker;
    if (!j || !HdLivePlayer(j) || !HdJoker(j))
    {
        u.seenSince = -1;
        return false;
    }
    V3 c = Center(j);
    float d = Len(c - eye);
    bool los = d < 4000.0f && CanSee(bot, eye, j);
    float dt = u.lastAt < 0 || now < u.lastAt ? 0 : min(now - u.lastAt, 0.25f);
    u.lastAt = now;
    // its awareness of him grows while he is seen, slower the further (0.45 s right next to it, 1.45 s at 1300 u),
    // and drains at a third of that pace while he isn't (test 5: 0.9-2.8 s was too blind)
    float full = 0.45f + 1.0f * min(d / HD_LIGHT_RANGE, 1.0f);
    if (los && HdSeenBy(bot, j, eye, d))
    {
        u.aware = min(u.aware + dt / full, 1.0f);
        u.lastSeen = now;
        if (u.aware >= 1.0f)
        {
            aimAt(j);
            return true;
        }
    }
    else
        u.aware = max(u.aware - dt / (full * 3.0f), 0.0f);
    buttons &= ~(IN_ATTACK | IN_ATTACK2); // nothing seen: nothing to shoot (the game's AI would, from afar)
    if (los)
    {
        float toJ = YawOf(c - eye);
        if (fabsf(AngleDiff(yaw, toJ)) < 35.0f)
        {
            // the game's AI tracks him: it looks off him instead, its beam sweeping (now and then over him)
            yaw = AngleDiff(toJ + u.side * (20.0f + 30.0f * sinf(now * 0.9f + u.phase)), 0.0f);
            pitch = 0;
            return true;
        }
    }
    return false;
}

static float HdRand(float a, float b)
{
    return a + (b - a) * (rand() % 1000) * 0.001f;
}

// something happened at `at` within `range`: the human bots there light their flashlight for a while (when alert)
static void HdAlertNear(const std::vector<void*>& players, V3 at, float range, float minSecs, float maxSecs)
{
    float now = Now();
    for (void* w : players)
    {
        if (!Alive(w) || HdJoker(w) || !(F<int>(Vars(w), EV_FLAGS) & FL_FAKECLIENT) || Len(Origin(w) - at) > range)
            continue;
        HdHuman& u = g_hdHumans[w];
        u.lightUntil = max(u.lightUntil, now + HdRand(minSecs, maxSecs));
    }
}

// is this human bot's flashlight on now? The room's choice: off, always, or when alert (what it saw, heard or felt,
// and a look now and then)
static bool HdLightWatch(void* e, void* joker)
{
    int mode = g_roomOpts.flashlights;
    if (mode != 1)
        return mode == 2;
    HdHuman& u = g_hdHumans[e];
    float now = Now();
    if (u.lightUntil > now + 60.0f || u.nextLook > now + 60.0f) // (a new map: the clock went back)
        u.lightUntil = u.nextLook = -1;
    float hp = F<float>(Vars(e), EV_HEALTH);
    if (u.lastHp > 0 && hp < u.lastHp - 0.5f)
        u.lightUntil = max(u.lightUntil, now + HdRand(10.0f, 16.0f)); // hurt
    u.lastHp = hp;
    if (u.aware > 0.25f)
        u.lightUntil = max(u.lightUntil, now + HdRand(6.0f, 10.0f)); // it half-saw him
    if (joker && HdLivePlayer(joker))
    {
        unsigned char* jv = Vars(joker);
        if ((F<int>(jv, EV_FLAGS) & HD_FL_ONGROUND) && Len2D(Vec((float*)(jv + EV_VELOCITY))) > HD_STEPS_SPEED &&
            Len(Origin(joker) - Origin(e)) < HD_ALERT_STEPS)
            u.lightUntil = max(u.lightUntil, now + HdRand(6.0f, 10.0f)); // it hears him run
    }
    if (u.nextLook < 0)
        u.nextLook = now + HdRand(3.0f, 20.0f);
    if (now >= u.nextLook)
    {
        u.nextLook = now + HdRand(12.0f, 35.0f);
        u.lightUntil = max(u.lightUntil, now + HdRand(3.0f, 7.0f)); // a look around
    }
    return now < u.lightUntil;
}

// every frame in Hidden: the Joker's extra health once a life and speed, his swings (he shows), the human bots'
// flashlights, deaths (the Betrayer's kills seen)
static void HiddenWatch()
{
    if (GameMode() != MODE_HIDDEN)
        return;
    static std::vector<void*> players;
    static std::unordered_map<void*, bool> boosted, wasAlive;
    static std::unordered_map<void*, float> speedSet;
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
    bool spots = now < lightAt || now - lightAt >= 0.1f;
    if (spots)
        lightAt = now;
    void* joker = nullptr;
    int humans = 0, lit = 0;
    for (void* e : players)
    {
        unsigned char* v = Vars(e);
        bool alive = (F<int>(v, EV_FLAGS) & FL_CLIENT) && Alive(e);
        bool was = wasAlive[e];
        wasAlive[e] = alive;
        if (!alive)
        {
            if (was && (F<int>(v, EV_FLAGS) & FL_CLIENT) && !HdJoker(e))
            {
                HdDeath(e, players);
                HdAlertNear(players, Origin(e), HD_ALERT_DEATH, 10.0f, 16.0f); // a scream, a body
            }
            boosted[e] = false;
            continue;
        }
        if (HdJoker(e))
        {
            joker = e;
            F<int>(v, EV_FLAGS) |= HD_FL_NOTARGET; // (the game's AI may honour it: HdHumanCmd plays its sight)
            float ms = F<float>(v, EV_MAXSPEED);
            float& set = speedSet[e];
            if (ms > 1.0f && fabsf(ms - set) > 0.5f) // the game set a new one (a weapon, a spawn): x1.25
            {
                set = ms * HD_SPEED;
                F<float>(v, EV_MAXSPEED) = set;
            }
            // a swing shows him only when it could land, a human within 200 u: a person holding the button while he
            // runs about showed all the time (#214, 2026-12-13)
            if ((F<int>(v, HD_EV_BUTTON) & (IN_ATTACK | IN_ATTACK2)) && HdHumansNear(e, Origin(e), 200.0f, nullptr) > 0)
            {
                auto st = g_hdStruckAt.find(e);
                if (st == g_hdStruckAt.end() || now - st->second > 1.0f || now < st->second)
                    HdAlertNear(players, Origin(e), HD_ALERT_SWING, 8.0f, 14.0f); // the staff's swish, a scream
                g_hdStruckAt[e] = now;
            }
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
        if (speedSet[e] != 0)
        {
            speedSet[e] = 0; // no longer the Joker: his flag off (the game sets the speed again on the next weapon)
            F<int>(v, EV_FLAGS) &= ~HD_FL_NOTARGET;
        }
        if (F<int>(v, EV_FLAGS) & FL_FAKECLIENT)
        {
            humans++;
            if (!HdLightWatch(e, g_hdJoker))
            {
                *(int*)(v + HD_EV_EFFECTS) &= ~HD_EF_DIMLIGHT; // its flashlight off: it sees him only right next to it
                continue;
            }
            lit++;
            *(int*)(v + HD_EV_EFFECTS) |= HD_EF_DIMLIGHT; // the flashlight on (the Joker shows in its beam)
            if (spots && g_MessageBegin)
            {
                // the beam's spot where its view meets a wall (the game lights another player's flashlight only around him)
                float pt = F<float>(v, EV_VANGLE) / RAD, yw = F<float>(v, EV_VANGLE + 4) / RAD;
                V3 f{ cosf(pt) * cosf(yw), cosf(pt) * sinf(yw), -sinf(pt) };
                V3 eye = Eye(e);
                TraceResult tr;
                Trace(eye, eye + f * HD_LIGHT_RANGE, e, 1, tr);
                if (tr.flFraction < 1.0f)
                {
                    V3 at = Vec(tr.vecEndPos) - f * 8.0f;
                    g_MessageBegin(0 /* MSG_BROADCAST */, 23 /* SVC_TEMPENTITY */, nullptr, nullptr);
                    g_WriteByte(27); // TE_DLIGHT
                    g_WriteCoord(at.x);
                    g_WriteCoord(at.y);
                    g_WriteCoord(at.z);
                    g_WriteByte(9 - (int)(tr.flFraction * 4.0f)); // radius (x10): smaller further away
                    g_WriteByte(255);
                    g_WriteByte(250);
                    g_WriteByte(225);
                    g_WriteByte(2); // life (x0.1 s)
                    g_WriteByte(0); // decay
                    g_MessageEnd();
                }
            }
        }
    }
    g_hdJoker = joker;
    static float reportAt = -1;
    if (humans && (now < reportAt || now - reportAt >= 30.0f))
    {
        reportAt = now;
        DLog("Hidden: flashlights: %d of %d human bots have it on (%s)", lit, humans,
             g_roomOpts.flashlights == 0 ? "off" : g_roomOpts.flashlights == 2 ? "always on" : "when alert");
    }
}

// ---- the Betrayer's blow, with any melee weapon
// User, 2026-12-29: "I was the traitor, hit somebody with my melee weapon and did no damage". The rules' CanTakeDamage 0x1142abc0
// (thiscall: victim, inflictor's and attacker's pev, float* damage, int* kind; not 0: no damage) lets a Betrayer's hit through only when
// the weapon in his hand has the knife's class (+0xe4, 0x1d) and he himself is the inflictor. Most melee weapons of the game, the ones
// botassist makes and the mods' have another class. For whatever he carries in the knife's place, the question is asked as with a knife.
// Theirs was another: a Murasame, moved by our own code (murasame_fixes.inl), whose blows left out everybody of one's team: HdOfOneTeam.
typedef int(__fastcall* HdCanHurtFn)(void* rules, void* edx, unsigned char* victim, unsigned char* inflictor, unsigned char* attacker, float* damage, unsigned* kind, void* more); // (ret 18h: six of them)
static HdCanHurtFn g_HdCanHurt;
static const int HD_ITEM_CLASS = 0xe4, HD_CLASS_KNIFE = 0x1d;
static unsigned char* HdBetrayerMelee(unsigned char* attacker, unsigned char* inflictor)
{
    __try
    {
        if (!attacker || !Readable(attacker + 0x238, 4))
            return nullptr;
        void* e = *(void**)(attacker + 0x238);
        if (!e || !HdBetrayer(e) || !HdKnifeInHand(e))
            return nullptr;
        unsigned char* item = *(unsigned char**)((unsigned char*)PrivateOf(e) + HD_ACTIVE_ITEM);
        if (!item || !Readable(item, HD_ITEM_CLASS + 4))
            return nullptr;
        unsigned char* own = *(unsigned char**)(item + 8); // (its pev)
        return inflictor == attacker || inflictor == own ? item : nullptr;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return nullptr;
    }
}
static int __fastcall HookedHdCanHurt(void* rules, void* edx, unsigned char* victim, unsigned char* inflictor, unsigned char* attacker, float* damage, unsigned* kind, void* more)
{
    unsigned char* item = HdBetrayerMelee(attacker, inflictor);
    if (!item)
        return g_HdCanHurt(rules, edx, victim, inflictor, attacker, damage, kind, more);
    int was = *(int*)(item + HD_ITEM_CLASS);
    *(int*)(item + HD_ITEM_CLASS) = HD_CLASS_KNIFE;
    int no = g_HdCanHurt(rules, edx, victim, attacker, attacker, damage, kind, more);
    *(int*)(item + HD_ITEM_CLASS) = was;
    static int reports = 0;
    if (reports++ < 12)
        Log("Hidden: the Betrayer's blow with a melee weapon of class %d: %s, %.0f", was, (no & 0xff) ? "refused" : "hurts", damage ? *damage : 0.0f);
    return no;
}
static void InstallHiddenBlow()
{
    static const unsigned char code[] = { 0x55, 0x8b, 0xec, 0xf3, 0x0f, 0x10, 0x81, 0xac, 0x02, 0x00, 0x00 }; // ...; movss xmm0, [ecx+2ac]
    if (!g_HdCanHurt)
        g_HdCanHurt = (HdCanHurtFn)DetourChecked(0x1142abc0, code, sizeof(code), (void*)HookedHdCanHurt, "Hidden's blows");
}
