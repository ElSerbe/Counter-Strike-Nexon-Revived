// Mixed control in bomb defusal and hostage rescue (game mode 0, the de_ and cs_ maps): the game's own AI keeps its
// strategy (where it goes, the bomb, the hostages, buying, its movement), botassist takes the aim and the trigger when an
// enemy is in view or just was, with each bot's personality-scaled aim (PsAim, as botassist's own bots) and perception:
// - spotting: an enemy in its line of sight is noticed after a while, longer far away (0.12 s close .. 1.3 s at 2500 u),
//   when the enemy stands still (x1.5), in the dark (a player's light level under 40: x1.8; bots' own light level isn't
//   known, so it doesn't count for them), shorter when the enemy fires (x0.5); its reaction trait scales it (x0.7..1.3).
//   Until then it looks where it was going (the game's AI would turn to it at once: that's what is held);
// - memory: an enemy it lost sight of is remembered where it was last seen for 2.5..6.5 s (its patience): it keeps its
//   aim there (no shots), then hands the view back;
// - the game's own firing is held all the while (and HoldFire's keeping it), botassist pressing the trigger itself only
//   with the crosshair on the enemy and the line clear of teammates.
// Not while the game's bot uses something (IN_USE: planting, defusing, a hostage) or holds a grenade, the C4 or the knife.
// Its spots are logged (botassist_ai.log with ai_debug; a summary in botassist.log every minute).

static const int PVP_IN_USE = 32;
struct PvpSeen
{
    float aware = 0;      // 0..1: 1 = spotted
    float lastSeen = -100;
    float since = -1;     // when it first came into view this time
    V3 lastPos{};
    bool spotted = false;
    float spotTime = 0;   // how long noticing it takes now (the last look)
    // heard (phase 1 of AI_ROADMAP.md): when, where it thinks the sound was (off by a margin), what, and whether a
    // teammate called it out (then it doesn't call it out again)
    float heardAt = -100;
    V3 heardPos{};
    const char* heardWhat = "";
    bool heardFromMate = false;
    float calledAt = -100;    // phase 3: when it last called this enemy out on sight
    float lookedAt = -100;    // its last line-of-sight check (far, unnoticed enemies: 4 a second)
};
// what each bot does now, for the console's ai_show / ai_look
struct PvpView
{
    int state = 0;        // 0 the game's AI, 1 an enemy in view not noticed yet, 2 aiming (reaction), 3 ready to fire, 4 remembering
    void* about = nullptr;
    float until = 0;      // remembering: till then
    float at = -100;      // when this was last set
    int plan = 0;         // remembering: what it does about it (PvpPlanKind)
};
static std::map<void*, PvpView> g_pvpView;
static int g_aiShow = 0, g_aiLook = 0;
static std::map<void*, std::map<void*, PvpSeen>> g_pvpSeen; // bot -> enemy -> what it knows
static int g_pvpLevel = -1;
// the minute's numbers (botassist.log)
static int g_pvpSpots = 0, g_pvpTakeovers = 0, g_pvpLightMin = 999, g_pvpLightMax = -1, g_pvpDark = 0;
static float g_pvpSpotSum = 0, g_pvpNextReport = 0;

// the modes the game's own AI plays against people (RoomGamemode, the server's definitions.h): 0 original (bomb
// defusal, hostage rescue), 1 deathmatch, 2 team deathmatch, 3 original with bots, 4 and 5 deathmatch and team
// deathmatch with bots, 6 and 7 official matches. Phase 5 of AI_ROADMAP.md: the same mixed control in all of them
// (deathmatch is free for all: PvpFfa, everyone else an enemy).
static bool PvpMode()
{
    int m = GameMode();
    return m >= 0 && m <= 7 && !CoopMode();
}
static bool PvpFfa();

// every player (FL_CLIENT) within radius of center: the player slots only (1..maxClients, listed once a frame), not the
// engine's search through every entity of the map (~2000 on cs_estate_child: with 32 bots the mixed control's look,
// team counts and callouts walked them 400+ times a second, 185 ms a second, 2026-11-29)
static std::vector<void*> g_pvpPlayers;
static float g_pvpPlayersAt = -1;
template <class Fn> static void PvpForPlayers(V3 center, float radius, Fn fn)
{
    float now = Now();
    if (now != g_pvpPlayersAt)
    {
        g_pvpPlayersAt = now;
        g_pvpPlayers.clear();
        auto entOf = (EntityOfIndexFn)((void**)(MP_ENGFUNCS + g_mpDelta))[ENG_PENTITYOFENTINDEX];
        int maxClients = *(int*)((DWORD)*g_pGlobals + GV_MAXCLIENTS);
        for (int i = 1; i <= maxClients && i <= 64; i++)
        {
            void* e = entOf(i);
            if (e && (F<int>(Vars(e), EV_FLAGS) & FL_CLIENT))
                g_pvpPlayers.push_back(e);
        }
    }
    float r2 = radius * radius;
    for (void* e : g_pvpPlayers)
    {
        V3 d = Origin(e) - center;
        if (d.x * d.x + d.y * d.y + d.z * d.z <= r2)
            fn(e);
    }
}
// an enemy of the bot (of team "team"): the other team, or in deathmatch anyone else
static bool PvpIsEnemy(void* bot, void* e, int team)
{
    if (e == bot)
        return false;
    if (PvpFfa())
        return true;
    int t = TeamOf(e);
    return t > 0 && t != team;
}

// what it holds: a gun (aim and fire are ours), or something the game's AI must use itself
static bool PvpGunInHand(void* bot)
{
    const char* m = String(F<int>(Vars(bot), EV_WEAPONMODEL));
    if (!m || !*m)
        return false;
    std::string s = m;
    for (auto& c : s)
        c = (char)tolower(c);
    for (const char* no : { "knife", "grenade", "flashbang", "smoke", "c4", "bomb", "hegren" })
        if (s.find(no) != std::string::npos)
            return false;
    return true;
}

// its difficulty tier 0..7 (the room AI player's skill, else the room's difficulty: as CurrentSkill). The difficulty sets how
// good a bot is (how fast it notices, how long it keeps track, how clean its fundamentals are), its personality how it
// plays: an Easy hothead still rushes the corner, clumsily (2026-11-29)
static int PvpTier(void* bot)
{
    MatchBot* rb = nullptr;
    if (BotState* st = FindBotState(bot))
        rb = RoomBotOf(bot, *st);
    float d = rb && rb->skill >= 0 ? (float)rb->skill : cfg.skill >= 0 ? (float)cfg.skill : g_difficulty;
    d = d < 0 ? 0 : d > 7 ? 7 : d;
    return (int)(d + 0.5f);
}
static float PvpSpotScale(int tier)   // noticing: x1.5 on Easy .. x0.7 on Elite
{
    return 1.5f - 0.115f * tier;
}
static float PvpMemoryScale(int tier) // keeping track: x0.7 on Easy .. x1.19 on Elite
{
    return 0.7f + 0.07f * tier;
}

// how long it takes to notice this enemy now (seconds)
static float PvpSpotTime(void* bot, void* enemy, float dist, const Personality& ps, bool& dark, int& light)
{
    float t = 0.12f + (dist > 2500.0f ? 1.0f : dist / 2500.0f) * 1.18f;
    V3 vel = Vec((float*)(Vars(enemy) + EV_VELOCITY));
    if (Len2D(vel) < 40.0f)
        t *= 1.5f; // standing still
    V3 punch = Vec((float*)(Vars(enemy) + EV_PUNCHANGLE));
    if (fabsf(punch.x) + fabsf(punch.y) > 0.3f)
        t *= 0.5f; // firing: the muzzle flash and the noise
    dark = false;
    light = -1;
    if (IsHuman(enemy))
    {
        light = F<int>(Vars(enemy), 0x134); // pev->light_level (the client's, sent each command)
        if (light >= 0 && light <= 255)
        {
            g_pvpLightMin = (std::min)(g_pvpLightMin, light);
            g_pvpLightMax = (std::max)(g_pvpLightMax, light);
            if (light < 40)
            {
                dark = true;
                t *= 1.8f;
            }
        }
    }
    return t * (1.3f - 0.6f * ps.reaction);
}

enum PvpPlanKind
{
    PLAN_NONE,
    PLAN_HOLD,
    PLAN_WAIT,
    PLAN_FOLLOW,
    PLAN_PUSH,
    PLAN_FLANK,
    PLAN_INVESTIGATE, // heard: walks to the sound pre-aimed
    PLAN_LISTEN,      // heard: turns to it and holds (escalates to investigating unless careful or hurt)
    PLAN_SEARCH,      // the spot reached with nobody, or the memory run out: checks the angles round it a moment
    PLAN_ANCHOR,      // phase 6, bomb defusal, no enemy known yet: a careful CT holding its site
    PLAN_INFO,        // an aggressive CT out towards the T side for information, then to its site
    PLAN_TO_SITE,     // the other CTs walking to the site they were given
    PLAN_LET_LEAD,    // a careful T letting a bolder one take the entry
    PLAN_CORNER,      // phase 7: on the move, nobody known, a glance at a hiding spot (a corner) it hasn't cleared
    PLAN_KINDS
};
static const char* const g_pvpPlanNames[] = { "", "hold", "wait", "follow", "push", "flank", "investigate", "listen", "search",
                                              "anchor", "info", "to site", "let lead", "check corner" };
struct PvpPlan
{
    int kind = PLAN_NONE;
    void* enemy = nullptr;
    void* follow = nullptr;
    V3 spot{}, via{};
    bool viaDone = true;
    float since = 0, until = 0, prefireLeft = 0;
    // a hold or a wait is the start of a decision, not all of it (two bots that lost each other both held their angle and
    // nothing came of it; holds took 18 times the time pushes did, 2026-11-29): till escalateAt, then a push
    float escalateAt = 0;
    float peekUntil = 0, nextPeek = 0, peekSide = 1; // holding: a quarter-second step out now and then (a jiggle peek)
    float searchYaw = 0;  // searching: the way it looks first (towards the spot, or where it was looking)
    int searches = 0;     // searches this plan led to (one only)
    bool nadeDone = false; // a grenade thrown (or tried) in this plan
};
struct PvpMood
{
    float hp = -1, hitAt = -100;
    bool strafing = false;      // its fight steps: strafing in the last command
    float counterUntil = 0, counterYaw = 0; // stopping: a step the other way till then (counter-strafe)
    // phase 2: suppression 0..1 (shots coming its way, hits), and cover: reloading or badly hurt in a fight, it goes to
    // a spot out of the enemy's sight till then
    float supp = 0;
    bool suppressed = false;    // (over 0.5: counted once each time)
    float coverUntil = 0;
    V3 coverPt{};
    bool hasCover = false, inCover = false, reloading = false;
    // phase 3: moods that last through the match (confidence from kills, tilt from deaths; both fade over ~2 min) and
    // stress now (hurt, outnumbered, the bomb down); a trade asked for (a teammate died near: after its killer)
    float confidence = 0, tilt = 0, stress = 0;
    void* lastFireTarget = nullptr;
    float lastFiredAt = -100, lastCmd = -100, tradeUntil = 0, matesAt = -100;
    int mates = 0;
    // phase 4: away from an HE till then (that way), turned from a flash till then (that way)
    float evadeUntil = 0, evadeYaw = 0, flashUntil = 0, flashYaw = 0;
    // the batch test's tuning (2026-11-29): blinded by a flash till then; the next sound it may act on and the next search;
    // the grenades it already reacted to (once each), and since when it has seen each flashbang (noticing it takes a moment)
    float blindUntil = 0, nextHearPlan = 0, nextSearch = 0;
    // its last full look (12 a second at most) and what it found
    // its own throws (phase 4, 2026-11-29): the grenade (1 HE, 2 flash, 3 smoke), the stage (1 drawing it, 2 pin pulled,
    // 3 let go), since when, the view it throws along, the next throw it may make; the round it was supplied for
    int nadeKind = 0, nadeStage = 0;
    float nadeStageAt = 0, nadePitch = 0, nadeYaw = 0, nextThrow = 0, suppliedRound = -100;
    bool supplyBought = false;
    // phase 7, corners: the hiding spot it glances at (-1 none) till when, from when, the next look for one, the spots it
    // cleared this round (and the round they're for)
    int cornerSpot = -1;
    float cornerUntil = 0, cornerFrom = 0, nextCorner = 0, cornerRound = -100, cornerYaw = 0;
    std::set<int> cleared;
    float lastScanAt = -100;
    void* scanTarget = nullptr;
    void* scanNoticing = nullptr;
    bool scanUnnoticed = false;
    std::set<void*> nadesDone;
    std::map<void*, float> flashSeenAt;
    // phase 6: the round it's in (since a spawn: a jump of 400 u in one command), its site and role in it
    V3 lastPos{};
    float roundStart = -100;
    int site = -1, role = 0;  // role: a PvpPlanKind of phase 6, or 0
    bool roleLogged = false;
};
static std::map<void*, PvpPlan> g_pvpPlan;
static std::map<void*, PvpMood> g_pvpMood;
static int g_pvpPlans[PLAN_KINDS] = {}, g_pvpPrefires = 0, g_pvpEscalations = 0, g_pvpHeldStock = 0;
static int g_pvpHeardSteps = 0, g_pvpHeardShots = 0, g_pvpCallouts = 0;
static int g_pvpSuppressions = 0, g_pvpFlinches = 0, g_pvpReloads = 0, g_pvpReloadsCovered = 0, g_pvpHurtCovers = 0;
static int g_pvpSpotCallouts = 0, g_pvpTrades = 0, g_pvpKills = 0, g_pvpDeaths = 0;
static int g_pvpThrowsHe = 0, g_pvpThrowsFlash = 0, g_pvpThrowsSmoke = 0, g_pvpThrowsByBots = 0, g_pvpEvades = 0, g_pvpTurnAways = 0;
static int g_pvpRoles[PLAN_KINDS] = {};
static int g_pvpBlinded = 0;
static int g_pvpNadeTries = 0, g_pvpNadeThrown = 0, g_pvpNadeAborts = 0, g_pvpNadeNoArc = 0, g_pvpNadeBought = 0, g_pvpNadeGiven = 0;
// where its time goes (ms a second in the minute's report): the trade watch, the grenade watch, the look, the rest
static double g_pvpT[5] = {};
static const char* const g_pvpTNames[] = { "trade watch", "grenade watch", "look", "rest", "corners" };
static int g_cornerGlances = 0, g_cornerBlocked = 0, g_cornerPassed = 0, g_cornerTeamSkips = 0;

static bool PvpCarries(void* bot, const char* what);
static void PvpReport(float now)
{
    if (now < g_pvpNextReport && now > g_pvpNextReport - 120.0f)
        return;
    if (g_pvpNextReport > 0 && (g_pvpSpots || g_pvpTakeovers))
        Log("pvp mixed control: %d enemies spotted (%.2f s on average, %d in the dark), %d takeovers of the aim; players' light "
            "levels %d..%d; lost sight: %d hold, %d wait, %d follow, %d push (%d pre-fired, %d after a hold or wait), %d flank", g_pvpSpots,
            g_pvpSpots ? g_pvpSpotSum / g_pvpSpots : 0.0f, g_pvpDark, g_pvpTakeovers, g_pvpLightMax < 0 ? -1 : g_pvpLightMin,
            g_pvpLightMax, g_pvpPlans[PLAN_HOLD], g_pvpPlans[PLAN_WAIT], g_pvpPlans[PLAN_FOLLOW], g_pvpPlans[PLAN_PUSH], g_pvpPrefires,
            g_pvpEscalations, g_pvpPlans[PLAN_FLANK]);
    if (g_pvpNextReport > 0 && (g_pvpHeardSteps || g_pvpHeardShots || g_pvpCallouts || g_pvpPlans[PLAN_SEARCH]))
        Log("pvp mixed control: heard %d footsteps, %d gunfire; %d callouts; %d investigate, %d listen, %d search",
            g_pvpHeardSteps, g_pvpHeardShots, g_pvpCallouts, g_pvpPlans[PLAN_INVESTIGATE], g_pvpPlans[PLAN_LISTEN],
            g_pvpPlans[PLAN_SEARCH]);
    g_pvpHeardSteps = g_pvpHeardShots = g_pvpCallouts = 0;
    for (int k = PLAN_INVESTIGATE; k < PLAN_KINDS; k++)
        g_pvpPlans[k] = 0;
    if (g_pvpNextReport > 0 && (g_pvpSuppressions || g_pvpReloads || g_pvpHurtCovers))
        Log("pvp mixed control: %d suppressed, %d flinches; %d reloads in a fight, %d of them in cover; %d fell back to cover hurt",
            g_pvpSuppressions, g_pvpFlinches, g_pvpReloads, g_pvpReloadsCovered, g_pvpHurtCovers);
    g_pvpSuppressions = g_pvpFlinches = g_pvpReloads = g_pvpReloadsCovered = g_pvpHurtCovers = 0;
    if (g_pvpNextReport > 0 && (g_pvpSpotCallouts || g_pvpTrades || g_pvpKills || g_pvpDeaths))
    {
        float conf = 0, tilt = 0;
        int n = 0;
        for (auto& kv : g_pvpMood)
            if (Alive(kv.first) && now - kv.second.lastCmd < 2.0f)
                conf += kv.second.confidence, tilt += kv.second.tilt, n++;
        Log("pvp mixed control: %d spot callouts, %d trades; %d kills, %d deaths seen; confidence %.2f, tilt %.2f on average",
            g_pvpSpotCallouts, g_pvpTrades, g_pvpKills, g_pvpDeaths, n ? conf / n : 0.0f, n ? tilt / n : 0.0f);
    }
    g_pvpSpotCallouts = g_pvpTrades = g_pvpKills = g_pvpDeaths = 0;
    if (g_pvpNextReport > 0)
    {
        // (no grenade thrown in the batch test: do the game's bots carry any? slot 4, the living bots now)
        int alive = 0, he = 0, flash = 0, smoke = 0;
        for (auto& kv : g_pvpMood)
        {
            if (!Alive(kv.first) || now - kv.second.lastCmd > 2.0f)
                continue;
            alive++;
            he += PvpCarries(kv.first, "hegrenade");
            flash += PvpCarries(kv.first, "flashbang");
            smoke += PvpCarries(kv.first, "smokegrenade");
        }
        if (alive)
            Log("pvp mixed control: %d living bots carry %d HE, %d flash, %d smoke", alive, he, flash, smoke);
    }
    if (g_pvpNextReport > 0 && (g_pvpThrowsHe || g_pvpThrowsFlash || g_pvpThrowsSmoke || g_pvpEvades || g_pvpTurnAways))
        Log("pvp mixed control: grenades thrown: %d HE, %d flash, %d smoke (%d by bots); %d ran from an HE, %d turned from a flash",
            g_pvpThrowsHe, g_pvpThrowsFlash, g_pvpThrowsSmoke, g_pvpThrowsByBots, g_pvpEvades, g_pvpTurnAways);
    if (g_pvpNextReport > 0 && g_pvpBlinded)
        Log("pvp mixed control: %d bots blinded by flashbangs", g_pvpBlinded);
    g_pvpThrowsHe = g_pvpThrowsFlash = g_pvpThrowsSmoke = g_pvpThrowsByBots = g_pvpEvades = g_pvpTurnAways = g_pvpBlinded = 0;
    if (g_pvpNextReport > 0 && (g_pvpNadeTries || g_pvpNadeBought || g_pvpNadeGiven))
        Log("pvp mixed control: botassist's throws: %d tried, %d let go, %d gave up (not drawn or pin not pulled in time), %d with no clear arc; "
            "grenades at round start: %d bought, %d given (no buy took)",
            g_pvpNadeTries, g_pvpNadeThrown, g_pvpNadeAborts, g_pvpNadeNoArc, g_pvpNadeBought, g_pvpNadeGiven);
    g_pvpNadeTries = g_pvpNadeThrown = g_pvpNadeAborts = g_pvpNadeNoArc = g_pvpNadeBought = g_pvpNadeGiven = 0;
    if (g_pvpNextReport > 0 && (g_pvpRoles[PLAN_ANCHOR] || g_pvpRoles[PLAN_INFO] || g_pvpRoles[PLAN_TO_SITE] || g_pvpRoles[PLAN_LET_LEAD]))
        Log("pvp mixed control: round roles: %d CT anchors, %d CT info pushes, %d CTs to their site, %d careful Ts letting a bolder one lead",
            g_pvpRoles[PLAN_ANCHOR], g_pvpRoles[PLAN_INFO], g_pvpRoles[PLAN_TO_SITE], g_pvpRoles[PLAN_LET_LEAD]);
    for (int& r : g_pvpRoles)
        r = 0;
    if (g_pvpNextReport > 0)
        Log("pvp mixed control: time (ms a second): %s %.1f, %s %.1f, %s %.1f, %s %.1f, %s %.1f", g_pvpTNames[0],
            g_pvpT[0] * 1000.0 / 60.0, g_pvpTNames[1], g_pvpT[1] * 1000.0 / 60.0, g_pvpTNames[2], g_pvpT[2] * 1000.0 / 60.0,
            g_pvpTNames[3], g_pvpT[3] * 1000.0 / 60.0, g_pvpTNames[4], g_pvpT[4] * 1000.0 / 60.0);
    if (g_pvpNextReport > 0 && (g_cornerGlances || g_cornerPassed))
        Log("pvp mixed control: corners: %d glances at hiding spots, %d spots cleared by walking past, %d not in sight when "
            "chosen, %d left to a teammate who just cleared them (%u hiding spots on the map)",
            g_cornerGlances, g_cornerPassed, g_cornerBlocked, g_cornerTeamSkips, (unsigned)g_navSpots.size());
    g_cornerGlances = g_cornerPassed = g_cornerBlocked = g_cornerTeamSkips = 0;
    for (double& t : g_pvpT)
        t = 0;
    if (g_pvpNextReport > 0 && g_pvpHeldStock)
        Log("pvp mixed control: the game's AI's trigger held %d times (no enemy botassist had noticed)", g_pvpHeldStock);
    g_pvpHeldStock = 0;
    for (int& k : g_pvpPlans)
        k = 0;
    g_pvpPrefires = 0;
    g_pvpEscalations = 0;
    g_pvpSpots = g_pvpTakeovers = g_pvpDark = 0;
    g_pvpSpotSum = 0;
    g_pvpLightMin = 999;
    g_pvpLightMax = -1;
    g_pvpNextReport = now + 60.0f;
}


// ---------------------------------------------------------------- acting on memory (and moving like a player in a fight)
// When a bot loses sight of an enemy it had spotted (within 1.5 s), it picks what to do by its personality and its mood
// (hurt: under 40 health; shaken: hit in the last 3 s; outnumbered: more enemies it knows of near than teammates near it):
// - hold: careful bots and shaken or hurt ones stay put with the angle held (crouched when careful);
// - flank: patient lone wolves walk round to the last-seen spot by another way (a point 400-900 u to its side, on the mesh,
//   reached by a path not much longer than the straight one), then to the spot;
// - wait / follow: team players hold until a teammate near pushes or flanks the same spot, then follow 120 u behind;
// - push: bold bots walk to the spot pre-aimed, the most aggressive pre-firing it for a moment when the peek was fresh.
// The plan ends when the enemy shows (the fight takes over), at the spot, or in 2.5..12 s; once the bomb is planted no
// plan moves a bot (the defuse comes first), and its legs go back to the game's AI after it. In a fight: its feet stop
// while it fires (and it fires in bursts beyond 600 u, crouched when careful past 800 u), it strafes between bursts and
// while it reacts.

static void PvpPlanEnd(void* bot, PvpPlan& plan, const char* why)
{
    if (plan.kind && g_aiDebug)
        AiLog("pvp: '%s' ends its %s (%s, %.1f s)", AiName(bot).c_str(), g_pvpPlanNames[plan.kind], why, Now() - plan.since);
    plan = PvpPlan();
}

// a point to come at the spot from another side, or false
static bool PvpFlankPoint(V3 me, V3 spot, V3& out)
{
    if (g_nav.areas.empty())
        return false;
    V3 toMe = me - spot;
    toMe.z = 0;
    float dMe = Len2D(toMe);
    if (dMe < 1.0f)
        return false;
    struct Cand
    {
        float score;
        V3 p;
    };
    std::vector<Cand> c;
    for (int i = 0; i < 60; i++)
    {
        const NavArea& a = g_nav.areas[rand() % g_nav.areas.size()];
        V3 p = a.center;
        V3 d = p - spot;
        d.z = 0;
        float r = Len2D(d);
        if (r < 400.0f || r > 900.0f || fabsf(p.z - spot.z) > 150.0f)
            continue;
        float cosA = (d.x * toMe.x + d.y * toMe.y) / (r * dMe);
        if (cosA > 0.35f) // (not from about where it is now: 70 degrees or more round)
            continue;
        c.push_back({ Len2D(p - me), p });
    }
    std::sort(c.begin(), c.end(), [](const Cand& a, const Cand& b) { return a.score < b.score; });
    for (size_t i = 0; i < c.size() && i < 4; i++)
    {
        std::vector<V3> path;
        if (!FindPath(me, c[i].p, path) || path.size() < 2)
            continue;
        float len = 0;
        for (size_t k = 1; k < path.size(); k++)
            len += Len(path[k] - path[k - 1]);
        if (len <= 2.5f * dMe + 800.0f)
        {
            out = c[i].p + V3{ 0, 0, 36 };
            return true;
        }
    }
    return false;
}

static void PvpPlanStart(void* bot, PvpPlan& plan, void* enemy, const PvpSeen& mem, const Personality& ps, const PvpMood& mood,
                         int team, V3 me, int known, float now, int tier)
{
    float hp = F<float>(Vars(bot), EV_HEALTH);
    bool hurt = hp < 40.0f, shaken = now - mood.hitAt < 3.0f && hp < 70.0f; // (a healthy one hit hits back)
    int mates = 0;
    PvpForPlayers(me, 800.0f, [&](void* e) {
        if (e != bot && (F<int>(Vars(e), EV_FLAGS) & FL_CLIENT) && Alive(e) && !PvpFfa() && TeamOf(e) == team)
            mates++;
    });
    bool outnumbered = known > mates + 2; // (outnumbered by 2 or more)
    bool planted = !g_meBombs.empty();
    plan = PvpPlan();
    plan.enemy = enemy;
    plan.spot = mem.lastPos;
    plan.since = now;
    int kind;
    if (hurt || shaken || planted)
        kind = PLAN_HOLD;
    else if (ps.teamwork < 0.38f && ps.patience >= 0.55f && tier >= 2) // (flanking: Normal and up)
        kind = PLAN_FLANK;
    else if (ps.teamwork >= 0.6f && !PvpFfa()) // (deathmatch: nobody to wait for)
        kind = PLAN_WAIT;
    else if ((ps.aggression >= 0.6f || PsBold(ps) >= 0.15f) && !outnumbered)
        kind = PLAN_PUSH;
    else
        kind = PLAN_HOLD;
    if (kind == PLAN_FLANK && !PvpFlankPoint(me, plan.spot, plan.via))
        kind = ps.aggression >= 0.5f ? PLAN_PUSH : PLAN_HOLD;
    plan.viaDone = kind != PLAN_FLANK;
    plan.kind = kind;
    float len = kind == PLAN_PUSH ? 4.0f + 4.0f * ps.aggression : kind == PLAN_FLANK ? 6.0f + 6.0f * ps.patience
              : kind == PLAN_WAIT ? 2.0f + 5.0f * ps.teamwork : 2.5f + 4.0f * ps.patience;
    plan.until = now + (len > 12.0f ? 12.0f : len);
    // how long it holds or waits before it pushes: careful or hurt ones (and with the bomb planted) not at all; the rest
    // 1..3 s (patience); team players waiting for a teammate 1.5..4.5 s (teamwork)
    bool stays = hurt || planted || ps.caution > 0.6f;
    plan.escalateAt = stays ? plan.until + 1.0f
                    : kind == PLAN_HOLD ? now + 1.0f + 2.0f * ps.patience
                    : kind == PLAN_WAIT ? now + 1.5f + 3.0f * ps.teamwork
                                        : plan.until + 1.0f;
    if (plan.escalateAt < plan.until + 1.0f && plan.escalateAt + 2.0f > plan.until)
        plan.until = plan.escalateAt + 2.0f; // (room for the push after it)
    plan.nextPeek = now + 0.6f + (rand() % 80) / 100.0f;
    plan.prefireLeft = kind == PLAN_PUSH && ps.aggression >= 0.65f && tier >= 4 ? 0.35f : 0.0f; // (pre-firing: Hard and up)
    g_pvpPlans[kind]++;
    if (g_aiDebug)
        AiLog("pvp: '%s' lost sight of '%s': %s (%.0f u away; aggression %.2f, caution %.2f, teamwork %.2f, patience %.2f%s%s%s%s)",
              AiName(bot).c_str(), AiName(enemy).c_str(), g_pvpPlanNames[kind], Len(plan.spot - me), ps.aggression, ps.caution,
              ps.teamwork, ps.patience, hurt ? ", hurt" : "", shaken ? ", shaken" : "", outnumbered ? ", outnumbered" : "",
              planted ? ", bomb planted" : "");
}

// ---------------------------------------------------------------- mode strategy by personality (phase 6)
// Bomb defusal (mode 0 or 3 with bomb targets), no enemy known yet, the bomb not down, the round young:
// - CTs split between the sites: each is given the site the fewest CTs were given this round (the nearest on a tie);
//   careful ones (caution 0.55+) anchor it (walk there, hold till 30..40 s of the round), aggressive ones (aggression
//   0.6+) push out towards the T spawn for information the first 15 s, then go to their site; the rest walk to their site
//   and the game's AI has them after;
// - Ts: in the first 45 s, a careful T (caution 0.55+) that would be first to the nearest site slows to 40% while a bolder
//   T (aggression 0.1 higher) is within 900 u: the bold lead the entries.
// Only its legs: the view and the trigger stay as they are (the game's AI looks; botassist takes over when an enemy is
// known, which ends the role).
struct PvpSites
{
    int level = -1;
    std::vector<V3> sites;
    V3 tSpawn{}, ctSpawn{};
    bool ok = false;
};
static PvpSites g_pvpSites;
static std::map<void*, std::pair<float, int>> g_pvpSiteOf; // CT -> (its round's start, site index)
static const PvpSites& PvpSitesNow()
{
    if (g_pvpSites.level == g_nav.level)
        return g_pvpSites;
    g_pvpSites = PvpSites();
    g_pvpSites.level = g_nav.level;
    V3 t{}, ct{};
    int nt = 0, nct = 0;
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        const char* cls = ClassName(e);
        if (!cls)
            return;
        if (!strcmp(cls, "func_bomb_target"))
        {
            V3 lo = Vec((float*)(Vars(e) + EV_ABSMIN)), hi = Vec((float*)(Vars(e) + EV_ABSMAX));
            g_pvpSites.sites.push_back((lo + hi) * 0.5f);
        }
        else if (!strcmp(cls, "info_bomb_target"))
            g_pvpSites.sites.push_back(Origin(e));
        else if (!strcmp(cls, "info_player_deathmatch"))
            t = t + Origin(e), nt++;
        else if (!strcmp(cls, "info_player_start"))
            ct = ct + Origin(e), nct++;
    });
    if (nt)
        g_pvpSites.tSpawn = t * (1.0f / nt);
    if (nct)
        g_pvpSites.ctSpawn = ct * (1.0f / nct);
    g_pvpSites.ok = !g_pvpSites.sites.empty() && nt && nct;
    Log("pvp mixed control: %s: %d bomb sites%s", g_nav.map.c_str(), (int)g_pvpSites.sites.size(),
        g_pvpSites.ok ? ", spawns found: round roles on" : ": no round roles");
    return g_pvpSites;
}

// its legs for its round role (no enemy known): true when it set fwd/side; role into view.plan
static bool PvpRoundRole(void* bot, BotState& st, PvpMood& mood, const Personality& ps, int team, V3 me, float now, float viewYaw,
                         float& fwd, float& side, int& role)
{
    role = 0;
    if (!PvpMode() || PvpFfa() || !g_meBombs.empty())
        return false;
    const PvpSites& ps_ = PvpSitesNow();
    if (!ps_.ok)
        return false;
    float age = now - mood.roundStart;
    if (team == 2)
    {
        auto& so = g_pvpSiteOf[bot];
        if (so.first != mood.roundStart)
        {
            std::vector<int> count(ps_.sites.size(), 0);
            for (auto& kv : g_pvpSiteOf)
                if (kv.first != bot && Alive(kv.first) && kv.second.second >= 0 && kv.second.second < (int)count.size() &&
                    fabsf(kv.second.first - mood.roundStart) < 5.0f)
                    count[kv.second.second]++;
            int best = 0;
            for (int i = 1; i < (int)count.size(); i++)
                if (count[i] < count[best] || (count[i] == count[best] && Len(ps_.sites[i] - me) < Len(ps_.sites[best] - me)))
                    best = i;
            so = { mood.roundStart, best };
            mood.roleLogged = false;
        }
        int site = so.second;
        int kind = ps.caution > 0.55f ? PLAN_ANCHOR : ps.aggression > 0.6f ? PLAN_INFO : PLAN_TO_SITE;
        float until = kind == PLAN_ANCHOR ? 30.0f + 10.0f * ps.patience : 30.0f;
        if (age > until)
            return false;
        V3 goal = ps_.sites[site];
        if (kind == PLAN_INFO && age < 15.0f)
        {
            V3 mid{};
            for (const V3& v : ps_.sites)
                mid = mid + v;
            mid = mid * (1.0f / ps_.sites.size());
            goal = mid + (ps_.tSpawn - mid) * 0.4f; // (out towards the T side)
        }
        if (!mood.roleLogged)
        {
            mood.roleLogged = true;
            g_pvpRoles[kind]++;
            if (g_aiDebug)
                AiLog("pvp: '%s' (CT) round role: %s, site %d of %d (caution %.2f, aggression %.2f)", AiName(bot).c_str(),
                      g_pvpPlanNames[kind], site + 1, (int)ps_.sites.size(), ps.caution, ps.aggression);
        }
        role = kind;
        V3 wp;
        float arrive = kind == PLAN_ANCHOR ? 120.0f : 150.0f;
        if (!NextWaypoint(bot, st, me, goal, arrive, wp))
        {
            if (kind == PLAN_TO_SITE)
                return false; // (there: the game's AI has it)
            fwd = side = 0; // (an anchor holds; an info push at its point waits for its 15 s)
            return true;
        }
        float rel = (WalkYaw(bot, me, YawOf(wp - me), 40.0f) - viewYaw) / RAD;
        fwd = cosf(rel) * 250.0f;
        side = -sinf(rel) * 250.0f;
        return true;
    }
    if (team == 1 && age < 45.0f && ps.caution > 0.55f && (fwd != 0 || side != 0))
    {
        // the nearest site, and whether it would be the first T to it with a bolder one near
        int site = 0;
        for (int i = 1; i < (int)ps_.sites.size(); i++)
            if (Len(ps_.sites[i] - me) < Len(ps_.sites[site] - me))
                site = i;
        float mine = Len(ps_.sites[site] - me);
        bool first = true, bolder = false;
        PvpForPlayers(me, 900.0f, [&](void* m) {
            if (m == bot || !(F<int>(Vars(m), EV_FLAGS) & FL_CLIENT) || !Alive(m) || TeamOf(m) != 1)
                return;
            if (Len(ps_.sites[site] - Origin(m)) < mine)
                first = false;
            if ((F<int>(Vars(m), EV_FLAGS) & FL_FAKECLIENT) && PersonalityOf(m).aggression > ps.aggression + 0.1f)
                bolder = true;
        });
        if (first && bolder)
        {
            role = PLAN_LET_LEAD;
            if (!mood.roleLogged)
            {
                mood.roleLogged = true;
                g_pvpRoles[PLAN_LET_LEAD]++;
                if (g_aiDebug)
                    AiLog("pvp: '%s' (T) lets a bolder teammate lead the entry (caution %.2f)", AiName(bot).c_str(), ps.caution);
            }
            fwd *= 0.4f;
            side *= 0.4f;
            return true;
        }
    }
    return false;
}

// ---------------------------------------------------------------- grenades (phase 4)
// The game's own AI throws its grenades (with one in hand the bot is the game's, above), so botassist adds what was
// missing around them: an HE within 350 u it didn't throw sends a bot running straight away for 1.2 s (no shots); a
// flashbang within 900 u in its sight and in front of it (60 degrees) turns it away for 1 s; a smoke stops sight (a line
// within 160 u of a smoke that has been out 1.5 s or more doesn't see; hearing still does). Throws are counted (by kind,
// and those of bots).
static int PvpGrenadeKind(void* e) // 1 HE, 2 flash, 3 smoke, 0 not a grenade
{
    const char* cls = ClassName(e);
    if (!cls || strcmp(cls, "grenade"))
        return 0;
    const char* m = String(F<int>(Vars(e), ME_EV_MODEL));
    if (!m)
        return 0;
    return strstr(m, "hegrenade") ? 1 : strstr(m, "flashbang") ? 2 : strstr(m, "smokegrenade") ? 3 : 0;
}
struct PvpNade
{
    int kind;
    V3 at;
    float since;
};
static std::map<void*, PvpNade> g_pvpNades;
static float g_pvpNadesAt = -100;
static void PvpNadeWatch(float now)
{
    if (now - g_pvpNadesAt < 0.2f && now >= g_pvpNadesAt) // (the whole map's entities: 5 times a second)
        return;
    g_pvpNadesAt = now;
    std::map<void*, PvpNade> seen;
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        int k = PvpGrenadeKind(e);
        if (!k)
            return;
        auto it = g_pvpNades.find(e);
        PvpNade n{ k, Origin(e), it != g_pvpNades.end() ? it->second.since : now };
        if (it == g_pvpNades.end())
        {
            (k == 1 ? g_pvpThrowsHe : k == 2 ? g_pvpThrowsFlash : g_pvpThrowsSmoke)++;
            void* owner = *(void**)(Vars(e) + ME_EV_OWNER);
            if (owner && Readable(owner, 4) && (F<int>(Vars(owner), EV_FLAGS) & FL_FAKECLIENT))
                g_pvpThrowsByBots++;
            if (g_aiDebug)
                AiLog("pvp: a %s thrown%s", k == 1 ? "HE" : k == 2 ? "flashbang" : "smoke",
                      owner && Readable(owner, 4) ? (" by '" + AiName(owner) + "'").c_str() : "");
        }
        seen[e] = n;
    });
    // a flashbang gone: it went off; the bots that saw it are blinded by how they faced it and how near it was (facing it
    // up to 2.5 s, from the side 1 s, behind nothing; less with distance, none beyond 1500 u)
    for (auto& kv : g_pvpNades)
    {
        if (kv.second.kind != 2 || seen.count(kv.first))
            continue;
        V3 at = kv.second.at;
        int blinded = 0;
        PvpForPlayers(at, 1500.0f, [&](void* b) {
            if (!(F<int>(Vars(b), EV_FLAGS) & FL_FAKECLIENT) || !Alive(b))
                return;
            V3 eye = Eye(b);
            TraceResult tr;
            if (!(Trace(eye, at, b, 1, tr) || tr.flFraction > 0.95f))
                return;
            float yaw = F<float>(Vars(b), EV_VANGLE + 4);
            float off = fabsf(AngleDiff(YawOf(at - eye), yaw));
            float t = off < 60.0f ? 2.5f : off < 110.0f ? 1.0f : 0.0f;
            t *= 1.0f - Len(at - eye) / 2000.0f;
            if (t <= 0.2f)
                return;
            PvpMood& md = g_pvpMood[b];
            md.blindUntil = (std::max)(md.blindUntil, now + t);
            blinded++;
            if (g_aiDebug)
                AiLog("pvp: '%s' is flashed for %.1f s (%.0f degrees off, %.0f u)", AiName(b).c_str(), t, off, Len(at - eye));
        });
        g_pvpBlinded += blinded;
    }
    g_pvpNades.swap(seen);
}
// a line from a to b through a smoke that's out
static bool PvpSmokeBlocks(V3 a, V3 b, float now)
{
    for (auto& kv : g_pvpNades)
    {
        const PvpNade& n = kv.second;
        if (n.kind != 3 || now - n.since < 1.5f)
            continue;
        V3 ab = b - a, ac = n.at - a;
        float l2 = ab.x * ab.x + ab.y * ab.y + ab.z * ab.z;
        float t = l2 > 1.0f ? (ac.x * ab.x + ac.y * ab.y + ac.z * ab.z) / l2 : 0.0f;
        t = t < 0 ? 0 : t > 1 ? 1 : t;
        V3 c = a + ab * t;
        if (Len(n.at - c) < 160.0f)
            return true;
    }
    return false;
}

// ---------------------------------------------------------------- botassist's own throws (phase 4, 2026-11-29)
// The game's own AI threw no grenade in the batch test (16 minutes, 32 bots), so botassist throws. At round start a bot
// buys by its personality (the buy commands, as a player would: an HE; a flashbang if bold; a smoke if careful or a
// team player; Easy one only); a buy that didn't take in 3 s is given instead. A bot pushing, flanking or investigating a
// spot it can't see (350..1500 u, no teammate there) pops a flash (bold) or an HE first; a careful one holding an angle
// smokes the enemy's last spot. The throw: the arc found by the game's throw (CS: the view's pitch -10 degrees, speed
// (90 - pitch) x 6 up to 750, gravity 800 x 0.5) with its way clear; drawn, pin pulled 0.35 s, let go, then the gun again.
// One per plan, then 25 s (less from Normal up) till the next.
static bool PvpFfa();
static const char* const g_pvpNadeClass[] = { "", "weapon_hegrenade", "weapon_flashbang", "weapon_smokegrenade" };
static const char* const g_pvpNadeShort[] = { "", "hegrenade", "flashbang", "smokegrenade" };

static bool PvpCarries(void* bot, const char* what)
{
    __try
    {
        unsigned char* pl = (unsigned char*)PrivateOf(bot);
        unsigned char* it = pl ? ItemHandle(pl + PLAYER_ITEMS + 16 * 4) : nullptr;
        for (int n = 0; it && n < 8; n++)
        {
            unsigned char* pev = *(unsigned char**)(it + 8);
            if (pev && Readable(pev, 4))
            {
                const char* c = String(*(int*)pev);
                if (c && strstr(c, what))
                    return true;
            }
            it = ItemHandle(it + ITEM_NEXT);
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
    return false;
}

// the view pitch whose throw lands at `to` (the flattest whose way is clear), false if none
static bool PvpThrowArc(void* bot, V3 eye, V3 to, float& pitchOut)
{
    V3 flat = to - eye;
    flat.z = 0;
    float dx = Len(flat), dz = to.z - eye.z, g = 800.0f * 0.5f;
    if (dx < 50.0f)
        return false;
    flat = flat * (1.0f / dx);
    for (int p = 20; p >= -70; p -= 2)
    {
        float tp = p < 0 ? -10.0f + p * 80.0f / 90.0f : -10.0f + p * 100.0f / 90.0f;
        float vel = (90.0f - tp) * 6.0f;
        if (vel > 750.0f)
            vel = 750.0f;
        float e = -tp / RAD, vx = vel * cosf(e), vz = vel * sinf(e);
        float disc = vz * vz - 2.0f * g * dz;
        if (disc < 0)
            continue;
        float t = (vz + sqrtf(disc)) / g;
        if (fabsf(vx * t - dx) > 100.0f)
            continue;
        bool clear = true;
        V3 prev = eye;
        for (int k = 1; k <= 6 && clear; k++)
        {
            float tt = t * 0.92f * k / 6.0f;
            V3 pt = eye + flat * (vx * tt);
            pt.z = eye.z + vz * tt - 0.5f * g * tt * tt;
            TraceResult tr;
            clear = Trace(prev, pt, bot, 1, tr);
            prev = pt;
        }
        if (clear)
        {
            pitchOut = (float)p;
            return true;
        }
    }
    return false;
}

// at round start: buy (then give) the grenades its personality wants
static void PvpNadeSupply(void* bot, PvpMood& md, const Personality& ps, int tier, float now)
{
    if (md.suppliedRound == md.roundStart)
        return;
    float age = now - md.roundStart;
    if (age < 0.5f)
        return;
    bool flash = ps.aggression >= 0.5f || PsBold(ps) >= 0.2f, smoke = ps.caution >= 0.55f || ps.teamwork >= 0.65f;
    bool want[4] = { false, true, flash, smoke };
    if (tier < 1) // (Easy: one grenade, its kind)
        want[1] = !flash && !smoke, want[3] = smoke && !flash;
    static const char* const buy[] = { "", "hegren", "flash", "sgren" };
    if (!md.supplyBought)
    {
        // (about 30% of the bots a round: every bot buying them made round starts a barrage, 2026-11-29; the bold more
        // often, 15% at aggression 0 .. 45% at 1)
        float chance = 0.15f + 0.3f * ps.aggression;
        if ((rand() % 1000) / 1000.0f >= chance)
        {
            md.suppliedRound = md.roundStart;
            return;
        }
        md.supplyBought = true;
        for (int k = 1; k <= 3; k++)
            if (want[k] && !PvpCarries(bot, g_pvpNadeShort[k]))
                FakeCommand(bot, buy[k]);
        return;
    }
    if (age < 3.0f)
        return;
    md.suppliedRound = md.roundStart;
    md.supplyBought = false;
    void* pl = PrivateOf(bot);
    for (int k = 1; k <= 3; k++)
    {
        if (!want[k])
            continue;
        if (PvpCarries(bot, g_pvpNadeShort[k]))
            g_pvpNadeBought++;
        else if (pl && GiveItem(pl, g_pvpNadeClass[k]) && PvpCarries(bot, g_pvpNadeShort[k]))
            g_pvpNadeGiven++;
    }
}

// a throw now? (on a plan, nobody in sight)
static void PvpNadeDecide(void* bot, PvpPlan& plan, const Personality& ps, int team, V3 eye, float now, int tier)
{
    PvpMood& md = g_pvpMood[bot];
    if (md.nadeStage || plan.nadeDone || (now < md.nextThrow && now > md.nextThrow - 60.0f))
        return;
    bool push = plan.kind == PLAN_PUSH || plan.kind == PLAN_FLANK || plan.kind == PLAN_INVESTIGATE;
    bool hold = plan.kind == PLAN_HOLD || plan.kind == PLAN_WAIT || plan.kind == PLAN_LISTEN;
    int kind = 0;
    if (push)
        kind = ps.aggression >= 0.45f && PvpCarries(bot, "flashbang") ? 2 : PvpCarries(bot, "hegrenade") ? 1 : 0;
    else if (hold && (ps.caution >= 0.5f || ps.teamwork >= 0.65f))
        kind = PvpCarries(bot, "smokegrenade") ? 3 : 0;
    if (!kind)
        return;
    V3 spot = plan.spot;
    float d = Len(spot - eye);
    if (d < (kind == 3 ? 500.0f : 350.0f) || d > 1500.0f)
        return;
    TraceResult tr;
    if (kind != 3 && Trace(eye, spot, bot, 1, tr))
        return; // (the spot in sight: nothing hides there to flush out)
    bool mates = false;
    if (kind != 3 && !PvpFfa())
        PvpForPlayers(spot, 350.0f, [&](void* m) {
            if (m != bot && Alive(m) && TeamOf(m) == team)
                mates = true;
        });
    plan.nadeDone = true;
    // (one throw a team in 3 s: the first round on cs_estate_child, 2026-11-29, was a barrage)
    static float teamLast[4] = { -100, -100, -100, -100 };
    float& tl = teamLast[team >= 0 && team < 4 ? team : 0];
    if (mates || (now - tl < 3.0f && now >= tl))
        return;
    tl = now;
    // an HE or smoke lands short (it rolls on), a flash at the spot a little up (it goes off in the air)
    V3 to = kind == 2 ? spot + V3{ 0, 0, 40 } : eye + (spot - eye) * 0.85f;
    if (kind != 2)
        to.z = spot.z;
    float pitch;
    if (!PvpThrowArc(bot, eye, to, pitch))
    {
        g_pvpNadeNoArc++;
        return;
    }
    md.nadeKind = kind;
    md.nadeStage = 1;
    md.nadeStageAt = now;
    md.nadePitch = pitch;
    md.nadeYaw = YawOf(to - eye);
    md.nextThrow = now + 25.0f - 2.0f * (tier > 2 ? tier - 2 : 0);
    g_pvpNadeTries++;
    FakeCommand(bot, g_pvpNadeClass[kind]);
    if (g_aiDebug)
        AiLog("pvp: '%s' throws a %s at '%s' (%.0f u, pitch %.0f, plan %s)", AiName(bot).c_str(), g_pvpNadeShort[kind],
              AiName(plan.enemy).c_str(), d, pitch, g_pvpPlanNames[plan.kind]);
}

// the throw itself, while it holds the grenade (the game's AI would have it otherwise)
static bool PvpThrowStep(void* bot, BotState& st, unsigned char* v, float* aim, float& fwd, float& side, unsigned short& buttons,
                         float now)
{
    PvpMood& md = g_pvpMood[bot];
    if (!md.nadeStage)
        return false;
    float in = now - md.nadeStageAt;
    const char* m = String(F<int>(v, EV_WEAPONMODEL));
    bool holding = m && strstr(m, g_pvpNadeShort[md.nadeKind]);
    if (!Alive(bot) || in < 0 || in > 3.0f || (md.nadeStage == 1 && !holding && in > 1.2f))
    {
        g_pvpNadeAborts++;
        md.nadeStage = 0;
        if (Alive(bot))
            FakeCommand(bot, "slot1");
        return false;
    }
    // the pin pulled: the grenade's m_flStartThrow (+0x5c) set (attack held while it was still being drawn did nothing:
    // a throw "let go" with no grenade in the world, 2026-11-29)
    bool pinned = false;
    if (md.nadeStage == 2)
    {
        unsigned char* p = (unsigned char*)PrivateOf(bot);
        unsigned char* w = p && Readable(p + PL_ACTIVE_ITEM, 4) ? *(unsigned char**)(p + PL_ACTIVE_ITEM) : nullptr;
        pinned = w && Readable(w + WPN_START_THROW, 4) && *(float*)(w + WPN_START_THROW) != 0.0f;
    }
    if (md.nadeStage == 1 && holding)
        md.nadeStage = 2, md.nadeStageAt = now, in = 0;
    else if (md.nadeStage == 2 && pinned && in > 0.3f)
        md.nadeStage = 3, md.nadeStageAt = now, in = 0, g_pvpNadeThrown++;
    else if (md.nadeStage == 2 && in > 1.5f)
    {
        g_pvpNadeAborts++; // (the pin never came out)
        md.nadeStage = 0;
        FakeCommand(bot, "slot1");
        return false;
    }
    else if (md.nadeStage == 3 && in > 0.6f)
    {
        md.nadeStage = 0;
        FakeCommand(bot, "slot1");
        return false;
    }
    buttons &= ~IN_ATTACK;
    if (md.nadeStage == 2)
        buttons |= IN_ATTACK;
    if (md.nadeStage >= 2)
        fwd = side = 0;
    aim[0] = md.nadePitch;
    aim[1] = AngleDiff(md.nadeYaw, 0.0f);
    float* va = (float*)(v + EV_VANGLE);
    float* ang = (float*)(v + EV_ANGLES);
    va[0] = aim[0];
    va[1] = aim[1];
    va[2] = 0;
    ang[0] = aim[0] / -3.0f;
    ang[1] = aim[1];
    ang[2] = 0;
    st.driven = true;
    st.pvpControl = true;
    return true;
}

// ---------------------------------------------------------------- checking corners (phase 7, 2026-11-30)
// The .nav's hiding spots (g_navSpots, read with the mesh) in 512 u cells, once per map. A bot the game's AI moves, with
// nobody seen, heard or remembered, looks for a corner every so often (careful bots more often, Easy less often and not
// every time): the nearest hiding spot 150..1200 u away within 75 degrees of where it walks, on about its floor, not
// cleared by it this round nor by a teammate in the last 8 s, in sight (one trace, at the choice). It turns its view
// there for a moment (its legs keep the game's course: the move is turned with the view), then the spot is cleared for it
// and its team. Spots it passes within 150 u are cleared too. Nothing runs every frame but the glance itself.
static std::unordered_map<long long, std::vector<int>> g_cornerGrid;
static int g_cornerLevel = -1;
static std::vector<float> g_cornerTeam[4]; // per team: when each spot was last cleared
static long long CornerCell(int cx, int cy)
{
    return ((long long)cx << 32) ^ (unsigned)cy;
}
static void CornerGridBuild()
{
    if (g_cornerLevel == g_nav.level)
        return;
    g_cornerLevel = g_nav.level;
    g_cornerGrid.clear();
    for (auto& t : g_cornerTeam)
        t.assign(g_navSpots.size(), -100.0f);
    for (size_t i = 0; i < g_navSpots.size(); i++)
        g_cornerGrid[CornerCell((int)floorf(g_navSpots[i].pos.x / 512.0f), (int)floorf(g_navSpots[i].pos.y / 512.0f))].push_back((int)i);
    Log("pvp mixed control: %u hiding spots on %s for checking corners", (unsigned)g_navSpots.size(), g_nav.map.c_str());
}

// a glance now? true with the view to take (yaw, pitch)
static bool PvpCorner(void* bot, PvpMood& md, const Personality& ps, int team, V3 eye, float moveYaw, bool moving, float viewYaw,
                      float now, int tier, float dt, float& yaw, float& pitch)
{
    if (g_navSpots.empty())
        return false;
    CornerGridBuild();
    if (md.cornerRound != md.roundStart)
    {
        md.cornerRound = md.roundStart;
        md.cleared.clear();
        md.cornerSpot = -1;
    }
    std::vector<float>& tc = g_cornerTeam[team >= 0 && team < 4 ? team : 0];
    if (tc.size() != g_navSpots.size())
        return false;
    if (md.cornerSpot >= 0 && md.cornerSpot < (int)g_navSpots.size())
    {
        if (now < md.cornerUntil && now >= md.cornerFrom)
        {
            V3 at = g_navSpots[md.cornerSpot].pos + V3{ 0, 0, 36 };
            // turned at 300 (Easy) .. 580 (Elite) degrees a second
            float rate = (300.0f + 40.0f * tier) * dt, d = AngleDiff(YawOf(at - eye), md.cornerYaw);
            md.cornerYaw += d > rate ? rate : d < -rate ? -rate : d;
            yaw = md.cornerYaw;
            pitch = PitchOf(at - eye) * 0.7f;
            return true;
        }
        md.cleared.insert(md.cornerSpot);
        tc[md.cornerSpot] = now;
        md.cornerSpot = -1;
        return false;
    }
    md.cornerSpot = -1;
    if (!moving || (now < md.nextCorner && now > md.nextCorner - 30.0f))
        return false;
    // the next look for one: 1.4 s (careless, Easy) .. 0.5 s (careful, Elite); Easy skips some
    md.nextCorner = now + (1.2f - 0.6f * ps.caution) * (1.4f - 0.08f * tier) + (rand() % 30) / 100.0f;
    if (rand() % 100 >= 45 + 8 * tier)
        return false;
    int cx = (int)floorf(eye.x / 512.0f), cy = (int)floorf(eye.y / 512.0f);
    int best[2] = { -1, -1 };
    float bestScore[2] = { 1e9f, 1e9f };
    bool teamSkip = false;
    for (int gx = cx - 3; gx <= cx + 3; gx++)
        for (int gy = cy - 3; gy <= cy + 3; gy++)
        {
            auto it = g_cornerGrid.find(CornerCell(gx, gy));
            if (it == g_cornerGrid.end())
                continue;
            for (int idx : it->second)
            {
                const NavHideSpot& hs = g_navSpots[idx];
                V3 at = hs.pos + V3{ 0, 0, 36 };
                float dd = Len(at - eye);
                if (dd > 1200.0f || md.cleared.count(idx) || fabsf(hs.pos.z - (eye.z - 64.0f)) > 160.0f)
                    continue;
                if (dd < 150.0f)
                {
                    md.cleared.insert(idx); // (walked past it)
                    tc[idx] = now;
                    g_cornerPassed++;
                    continue;
                }
                if (fabsf(AngleDiff(YawOf(at - eye), moveYaw)) > 75.0f)
                    continue;
                if (now - tc[idx] < 8.0f && now >= tc[idx])
                {
                    teamSkip = true;
                    continue;
                }
                float score = dd * ((hs.flags & 1) ? 0.8f : 1.0f);
                if (score < bestScore[0])
                {
                    best[1] = best[0], bestScore[1] = bestScore[0];
                    best[0] = idx, bestScore[0] = score;
                }
                else if (score < bestScore[1])
                    best[1] = idx, bestScore[1] = score;
            }
        }
    g_cornerTeamSkips += teamSkip;
    for (int k = 0; k < 2; k++)
    {
        if (best[k] < 0)
            break;
        TraceResult tr;
        if (!Trace(eye, g_navSpots[best[k]].pos + V3{ 0, 0, 36 }, bot, 1, tr))
        {
            g_cornerBlocked++;
            continue;
        }
        md.cornerSpot = best[k];
        md.cornerFrom = now;
        md.cornerUntil = now + 0.35f + 0.35f * ps.caution + 0.15f * ps.patience;
        md.cornerYaw = viewYaw;
        g_cornerGlances++;
        if (g_aiDebug)
            AiLog("pvp: '%s' checks a corner %.0f u away (hiding spot %d%s)", AiName(bot).c_str(),
                  Len(g_navSpots[best[k]].pos - eye), best[k], (g_navSpots[best[k]].flags & 1) ? ", in cover" : "");
        break;
    }
    return false;
}

// ---------------------------------------------------------------- team play and moods (phase 3)
// Callouts: a team player (teamwork 0.5+) that notices an enemy tells teammates within 1500 u where (once in 3 s per
// enemy); they react to it as to a sound (phase 1: investigate or listen by their own personality). Trades: a player
// dying, its team players within 1000 u (teamwork 0.5+, not under 40 health) go after its killer (for a bot the enemy
// it fought, else the nearest enemy that could see it). Moods: a kill (the enemy it fired at in the last second died)
// adds 0.15 confidence, a death 0.2 tilt (both up to 1, fading over ~2 min); confidence makes it bolder (aggression up,
// caution down), tilt more careful. Stress (under 40 health 0.4, outnumbered 0.3, the bomb down 0.3) shakes the aim (error
// up to x1.5) and quickens it (reaction down to x0.8, patience down). Deathmatch (free for all): no callouts, no trades.
static bool PvpFfa()
{
    int m = GameMode();
    return m == 1 || m == 4;
}

static std::map<void*, bool> g_pvpAlive;
static void PvpTradeWatch(float now)
{
    static float next = 0;
    if (now < next && now > next - 2.0f)
        return;
    next = now + 0.25f;
    std::vector<void*> died;
    PvpForPlayers(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        if (!(F<int>(Vars(e), EV_FLAGS) & FL_CLIENT))
            return;
        bool alive = Alive(e);
        auto it = g_pvpAlive.find(e);
        if (it != g_pvpAlive.end() && it->second && !alive)
            died.push_back(e);
        g_pvpAlive[e] = alive;
    });
    if (PvpFfa())
        return;
    for (void* victim : died)
    {
        g_pvpDeaths++;
        int team = TeamOf(victim);
        V3 at = Origin(victim);
        void* killer = nullptr;
        auto v = g_pvpView.find(victim);
        if (v != g_pvpView.end() && v->second.about && Alive(v->second.about) && TeamOf(v->second.about) != team &&
            now - v->second.at < 1.0f)
            killer = v->second.about;
        if (!killer)
        {
            float best = 2000.0f;
            PvpForPlayers(at, 2000.0f, [&](void* e) {
                if (!(F<int>(Vars(e), EV_FLAGS) & FL_CLIENT) || !Alive(e) || TeamOf(e) == team || TeamOf(e) <= 0)
                    return;
                TraceResult tr;
                float d = Len(Origin(e) - at);
                if (d < best && (Trace(Eye(e), at, e, 1, tr) || tr.flFraction > 0.95f))
                    best = d, killer = e;
            });
        }
        if (!killer)
            continue;
        int sent = 0;
        PvpForPlayers(at, 1000.0f, [&](void* m) {
            if (m == victim || !(F<int>(Vars(m), EV_FLAGS) & FL_FAKECLIENT) || !Alive(m) || TeamOf(m) != team)
                return;
            if (PersonalityOf(m).teamwork < 0.5f || F<float>(Vars(m), EV_HEALTH) < 40.0f)
                return;
            PvpSeen& ms = g_pvpSeen[m][killer];
            ms.heardAt = now;
            ms.heardPos = AimPoint(killer);
            ms.heardWhat = "trade";
            ms.heardFromMate = true;
            g_pvpMood[m].tradeUntil = now + 1.5f;
            sent++;
        });
        if (sent)
        {
            g_pvpTrades++;
            if (g_aiDebug)
                AiLog("pvp: '%s' died: %d teammate(s) go after '%s' (a trade)", AiName(victim).c_str(), sent, AiName(killer).c_str());
        }
    }
}

// ---------------------------------------------------------------- hearing and searching (phase 1)
// SAIN's idea (github.com/Solarint/SAIN): how far a bot hears depends on the sound, on walls between, and on the listener
// itself (moving, hurt). Here, decided by botassist from what the enemy does (the game's sounds aren't hooked):
// - running footsteps (on the ground, over 150 u/s, not crouched: walking and crouching are silent, as in CS): 1100 u;
// - gunfire (a bot's trigger, a player's recoil kick): 2600 u;
// times 0.6 behind something (0.8 for gunfire), 0.75 when it runs itself, 0.85 under 40 health, and 0.8..1.15 by its
// difficulty tier. Where it thinks the sound was is off by up to 25% of the distance (Easy) .. 11% (Elite), at least 40 u.
// A heard enemy is noticed faster when it shows (x0.6 within 2 s). What it does about it (by personality):
// - investigate: bold ones walk to it pre-aimed; listen: the others turn to it and hold, escalating to investigating
//   after a moment unless careful or hurt; team players call it out to teammates within 1200 u (they decide for
//   themselves; a called-out sound isn't called out again).
// Searching: a push, flank or investigation at its spot with nobody there, or a plan run out for a bot that isn't
// careful, ends in a short search: it looks ahead, left and right round the spot (1.5..4 s by patience; Easy and Fair
// shorter) before the game's AI gets it back.
static bool PvpEnemyFiring(void* e)
{
    if (F<int>(Vars(e), EV_FLAGS) & FL_FAKECLIENT)
    {
        BotState* es = FindBotState(e);
        return es && es->wasFiring;
    }
    V3 punch = Vec((float*)(Vars(e) + EV_PUNCHANGLE));
    return fabsf(punch.x) + fabsf(punch.y) > 0.3f;
}

// heard it now? (where and what into s)
static bool PvpHear(void* bot, void* e, PvpSeen& s, float dist, bool los, int tier, float now)
{
    const char* what = nullptr;
    float range = 0;
    V3 vel = Vec((float*)(Vars(e) + EV_VELOCITY));
    int ef = F<int>(Vars(e), EV_FLAGS);
    if (PvpEnemyFiring(e))
        what = "gunfire", range = 2000.0f; // (2600 reached nearly all of de_vertigo, through walls: the batch test)
    else if (Len2D(vel) > 150.0f && (ef & FL_ONGROUND) && !(ef & FL_DUCKING))
        what = "footsteps", range = 1100.0f;
    if (!what)
        return false;
    if (!los)
        range *= 0.5f; // (behind something: half)
    V3 myVel = Vec((float*)(Vars(bot) + EV_VELOCITY));
    if (Len2D(myVel) > 150.0f)
        range *= 0.75f;
    if (F<float>(Vars(bot), EV_HEALTH) < 40.0f)
        range *= 0.85f;
    range *= 0.8f + 0.05f * tier;
    if (dist > range)
        return false;
    bool fresh = now - s.heardAt > 1.0f;
    float err = (std::max)(40.0f, dist * (0.25f - 0.02f * tier));
    float a = (rand() % 6283) / 1000.0f, r = err * (rand() % 1001) / 1000.0f;
    s.heardAt = now;
    s.heardPos = AimPoint(e) + V3{ cosf(a) * r, sinf(a) * r, 0 };
    s.heardWhat = what;
    s.heardFromMate = false;
    if (fresh)
        (what[0] == 'g' ? g_pvpHeardShots : g_pvpHeardSteps)++;
    return true;
}

// what it does about a sound
static void PvpHearStart(void* bot, PvpPlan& plan, void* enemy, PvpSeen& s, const Personality& ps, int team, V3 me, float now,
                         int tier)
{
    float hp = F<float>(Vars(bot), EV_HEALTH);
    bool hurt = hp < 40.0f, planted = !g_meBombs.empty();
    plan = PvpPlan();
    plan.enemy = enemy;
    plan.spot = s.heardPos;
    plan.since = now;
    bool trade = now < g_pvpMood[bot].tradeUntil;
    int kind = !hurt && !planted && (trade || ps.aggression >= 0.55f || PsBold(ps) >= 0.2f) ? PLAN_INVESTIGATE : PLAN_LISTEN;
    if (kind == PLAN_INVESTIGATE)
    {
        // (one investigates a spot: five bots walked at the same sounds and piled up on cs_estate_child's balcony)
        for (auto& kv : g_pvpPlan)
            if (kv.first != bot && (kv.second.kind == PLAN_INVESTIGATE || kv.second.kind == PLAN_SEARCH || kv.second.kind == PLAN_PUSH) &&
                Alive(kv.first) && !PvpFfa() && TeamOf(kv.first) == team && Len(kv.second.spot - s.heardPos) < 500.0f)
            {
                kind = PLAN_LISTEN;
                break;
            }
    }
    if (kind == PLAN_INVESTIGATE)
    {
        // (a spot it can walk to by a fair way: the heard spot, off by a margin, fell where no path went)
        std::vector<V3> path;
        float straight = Len(s.heardPos - me), len = 0;
        if (FindPath(me, s.heardPos, path) && path.size() >= 2)
            for (size_t k = 1; k < path.size(); k++)
                len += Len(path[k] - path[k - 1]);
        if (len <= 0 || len > 2.5f * straight + 600.0f || Len(path.back() - s.heardPos) > 200.0f)
            kind = PLAN_LISTEN;
    }
    plan.kind = kind;
    float len = kind == PLAN_INVESTIGATE ? 4.0f + 4.0f * ps.aggression : 3.0f + 4.0f * ps.patience;
    plan.until = now + (len > 10.0f ? 10.0f : len);
    bool stays = hurt || planted || ps.caution > 0.6f;
    plan.escalateAt = kind == PLAN_LISTEN && !stays ? now + 1.5f + 2.0f * ps.patience : plan.until + 1.0f;
    if (plan.escalateAt < plan.until + 1.0f && plan.escalateAt + 2.5f > plan.until)
        plan.until = plan.escalateAt + 2.5f;
    plan.nextPeek = now + 0.6f + (rand() % 80) / 100.0f;
    g_pvpPlans[kind]++;
    if (g_aiDebug)
        AiLog("pvp: '%s' hears %s ('%s', %.0f u%s): %s (aggression %.2f, caution %.2f)", AiName(bot).c_str(), s.heardWhat,
              AiName(enemy).c_str(), Len(s.heardPos - me), s.heardFromMate ? ", called out" : "", g_pvpPlanNames[kind],
              ps.aggression, ps.caution);
    // a team player calls it out: teammates near learn where (they decide what to do themselves)
    if (ps.teamwork >= 0.6f && !s.heardFromMate && !PvpFfa())
    {
        int told = 0;
        PvpForPlayers(me, 1200.0f, [&](void* m) {
            if (m == bot || !(F<int>(Vars(m), EV_FLAGS) & FL_FAKECLIENT) || !Alive(m) || TeamOf(m) != team)
                return;
            PvpSeen& ms = g_pvpSeen[m][enemy];
            if (ms.spotted || now - ms.heardAt < 1.0f)
                return;
            ms.heardAt = now;
            ms.heardPos = s.heardPos;
            ms.heardWhat = s.heardWhat;
            ms.heardFromMate = true;
            told++;
        });
        if (told)
        {
            g_pvpCallouts++;
            if (g_aiDebug)
                AiLog("pvp: '%s' calls out '%s' to %d teammate(s)", AiName(bot).c_str(), AiName(enemy).c_str(), told);
        }
    }
}

// a short search round the spot (one per plan)
static bool PvpSearchStart(void* bot, PvpPlan& plan, const Personality& ps, V3 me, float lookYaw, float now, int tier,
                           const char* why)
{
    PvpMood& md = g_pvpMood[bot];
    if (plan.searches || ps.caution > 0.6f || plan.kind == PLAN_SEARCH || !g_meBombs.empty() || now < md.nextSearch)
        return false;
    md.nextSearch = now + 15.0f; // (one search in 15 s)
    int searches = plan.searches + 1;
    void* enemy = plan.enemy;
    V3 spot = plan.spot;
    plan = PvpPlan();
    plan.kind = PLAN_SEARCH;
    plan.enemy = enemy;
    plan.spot = spot;
    plan.since = now;
    plan.searches = searches;
    plan.searchYaw = Len2D(spot - me) > 120.0f ? YawOf(spot - me) : lookYaw;
    float len = (1.5f + 2.5f * ps.patience) * (tier >= 2 ? 1.0f : 0.6f);
    plan.until = now + len;
    plan.escalateAt = plan.until + 1.0f;
    g_pvpPlans[PLAN_SEARCH]++;
    if (g_aiDebug)
        AiLog("pvp: '%s' searches round where '%s' was (%s, %.1f s)", AiName(bot).c_str(), AiName(enemy).c_str(), why, len);
    return true;
}

// where a search looks now: ahead, left, right, ahead (0.8 s each)
static float PvpSearchYaw(const PvpPlan& plan, float now)
{
    static const float offs[] = { 0.0f, -60.0f, 60.0f, 0.0f };
    int i = (int)((now - plan.since) / 0.8f) % 4;
    return plan.searchYaw + offs[i];
}

// ---------------------------------------------------------------- suppression and cover (phase 2)
// SAIN's idea: bullets passing near suppress (aim worse, a flinch, ducking). Here: an enemy in sight firing with its view
// within 5 degrees of the bot (shots coming its way) raises its suppression (less for aggressive ones and at higher
// difficulty), a hit raises it by 0.3 and flinches its aim; it fades 0.4 a second. Suppression widens its aim error (up
// to x2.2) and spread (up to x2); a careful bot suppressed over 0.6 backs off between bursts and ducks while firing.
// Cover: an empty clip in a fight (or the game's AI reloading) and, for bots that aren't aggressive, under 35 health in a
// fight: it walks to the nearest mesh spot within 450 u that the enemy can't see (not closer to it), reloads or waits
// there (2.5 s), then fights on. Counted: reloads in a fight and how many were done in cover.
static int PvpClip(void* bot)
{
    unsigned char* p = (unsigned char*)PrivateOf(bot);
    if (!p || !Readable(p + PLAYER_ACTIVE_ITEM, 4))
        return -1;
    unsigned char* w = ItemHandle(p + PLAYER_ACTIVE_ITEM);
    if (!w || !Readable(w + 0x160, 4))
        return -1;
    return *(int*)(w + 0x160);
}

static bool PvpCoverPoint(void* bot, V3 me, V3 threat, V3& out)
{
    if (g_nav.areas.empty())
        return false;
    float best = 1e9f, threatD = Len(me - threat);
    for (const NavArea& a : g_nav.areas)
    {
        V3 c = a.center + V3{ 0, 0, 36 };
        float d = Len2D(c - me);
        if (d < 60.0f || d > 450.0f || fabsf(c.z - me.z) > 100.0f || d >= best)
            continue;
        if (Len(c - threat) < threatD - 100.0f)
            continue; // (not towards it)
        TraceResult tr;
        if (Trace(threat, c + V3{ 0, 0, 10 }, bot, 1, tr) || tr.flFraction > 0.95f)
            continue; // (it sees there)
        best = d;
        out = c;
    }
    return best < 1e9f;
}

// where its legs take it for its plan: false when they stay the game's (or still)
static bool PvpPlanMove(void* bot, BotState& st, PvpPlan& plan, const Personality& ps, int team, V3 me, float now,
                        float& moveYaw, bool& still, bool& duck)
{
    still = false;
    duck = false;
    if (!g_meBombs.empty())
        return false; // (the bomb is down: the game's AI goes for it)
    if (plan.kind == PLAN_WAIT)
    {
        // a teammate near that pushes or flanks the same spot: after it
        for (auto& kv : g_pvpPlan)
            if (kv.first != bot && (kv.second.kind == PLAN_PUSH || kv.second.kind == PLAN_FLANK || kv.second.kind == PLAN_INVESTIGATE) &&
                Alive(kv.first) &&
                !PvpFfa() && TeamOf(kv.first) == team && Len(Origin(kv.first) - me) < 900.0f && Len(kv.second.spot - plan.spot) < 600.0f)
            {
                plan.kind = PLAN_FOLLOW;
                plan.follow = kv.first;
                g_pvpPlans[PLAN_FOLLOW]++;
                if (g_aiDebug)
                    AiLog("pvp: '%s' follows '%s' in", AiName(bot).c_str(), AiName(kv.first).c_str());
                break;
            }
    }
    if (plan.kind == PLAN_FOLLOW)
    {
        auto f = g_pvpPlan.find(plan.follow);
        if (!plan.follow || !Alive(plan.follow) || f == g_pvpPlan.end() ||
            (f->second.kind != PLAN_PUSH && f->second.kind != PLAN_FLANK && f->second.kind != PLAN_INVESTIGATE))
            plan.kind = PLAN_HOLD;
    }
    // held or waited long enough: it goes to take the fight back
    if ((plan.kind == PLAN_HOLD || plan.kind == PLAN_WAIT || plan.kind == PLAN_LISTEN) && now >= plan.escalateAt && plan.escalateAt < plan.until)
    {
        if (plan.kind == PLAN_LISTEN)
        {
            if (g_aiDebug)
                AiLog("pvp: '%s' listened %.1f s, now goes to see", AiName(bot).c_str(), now - plan.since);
            g_pvpPlans[PLAN_INVESTIGATE]++;
            g_pvpEscalations++;
            plan.kind = PLAN_INVESTIGATE;
            plan.until = now + 4.0f + 4.0f * ps.aggression;
            st.path.clear();
        }
    }
    if ((plan.kind == PLAN_HOLD || plan.kind == PLAN_WAIT) && now >= plan.escalateAt && plan.escalateAt < plan.until)
    {
        if (g_aiDebug)
            AiLog("pvp: '%s' %s %.1f s, now pushes where '%s' was", AiName(bot).c_str(), plan.kind == PLAN_HOLD ? "held" : "waited",
                  now - plan.since, AiName(plan.enemy).c_str());
        g_pvpPlans[PLAN_PUSH]++;
        g_pvpEscalations++;
        plan.kind = PLAN_PUSH;
        plan.until = now + 4.0f + 4.0f * ps.aggression;
        plan.prefireLeft = 0;
        st.path.clear();
    }
    if (plan.kind == PLAN_SEARCH)
    {
        if (Len2D(me - plan.spot) < 200.0f)
        {
            still = true;
            return true;
        }
    }
    else if (plan.kind == PLAN_HOLD || plan.kind == PLAN_WAIT || plan.kind == PLAN_LISTEN)
    {
        if (ps.caution > 0.6f || F<float>(Vars(bot), EV_HEALTH) < 40.0f)
        {
            still = true; // (careful or hurt: crouched and still)
            duck = true;
            return true;
        }
        // a jiggle peek: a quarter second out to one side, a quarter second back, then still a while
        if (now >= plan.nextPeek && now >= plan.peekUntil + 0.25f)
        {
            plan.peekSide = rand() % 2 ? 1.0f : -1.0f;
            plan.peekUntil = now + 0.25f;
            plan.nextPeek = plan.peekUntil + 0.25f + 0.8f + (rand() % 100) / 100.0f;
        }
        if (now < plan.peekUntil)
            moveYaw = ClearYaw(bot, me, st.yaw + 90.0f * plan.peekSide, 64.0f);
        else if (now < plan.peekUntil + 0.25f)
            moveYaw = ClearYaw(bot, me, st.yaw - 90.0f * plan.peekSide, 64.0f); // (back in)
        else
            still = true;
        return true;
    }
    V3 goal = plan.spot;
    float arrive = 90.0f;
    if (plan.kind == PLAN_FOLLOW)
    {
        V3 lead = Origin(plan.follow);
        V3 back = me - lead;
        back.z = 0;
        float d = Len2D(back);
        goal = d > 1.0f ? lead + back * (120.0f / d) : lead;
        arrive = 60.0f;
    }
    else if (plan.kind == PLAN_FLANK && !plan.viaDone)
    {
        goal = plan.via;
        arrive = 120.0f;
        if (Len2D(me - plan.via) < arrive)
            plan.viaDone = true;
    }
    V3 wp;
    if (!NextWaypoint(bot, st, me, goal, arrive, wp))
    {
        if (plan.kind == PLAN_PUSH || plan.kind == PLAN_INVESTIGATE || (plan.kind == PLAN_FLANK && plan.viaDone))
        {
            if (!PvpSearchStart(bot, plan, ps, me, st.yaw, now, PvpTier(bot), "at the spot, nobody there"))
            {
                PvpPlanEnd(bot, plan, "at the spot, nobody there");
                return false;
            }
            still = true;
            return true;
        }
        if (plan.kind == PLAN_SEARCH)
        {
            still = true;
            return true;
        }
        still = true;
        return true;
    }
    if (st.navStuck >= 3)
    {
        // (stuck on its way: bots in each other's way at a railing, cs_estate_child: the plan is given up)
        PvpPlanEnd(bot, plan, "stuck on its way");
        st.path.clear();
        return false;
    }
    moveYaw = WalkYaw(bot, me, YawOf(wp - me), 40.0f);
    return true;
}

// each command of a bot in mode 0: true when botassist set the aim and the buttons
static bool PvpMixedCore(void* bot, BotState& st, unsigned char* v, float* aim, float& fwd, float& side, unsigned short& buttons,
                         unsigned char msec);
static void PvpDraw(void* bot, const PvpView& view, const std::map<void*, PvpSeen>& seen, void* you);
static void PvpLook(void* you);
static bool PvpMixed(void* bot, BotState& st, unsigned char* v, float* aim, float& fwd, float& side, unsigned short& buttons,
                     unsigned char msec)
{
    double t0 = PerfNow();
    PvpTradeWatch(Now());
    double t1 = PerfNow();
    PvpNadeWatch(Now());
    double t2 = PerfNow();
    if (PvpThrowStep(bot, st, v, aim, fwd, side, buttons, Now()))
        return true;
    bool ours = PvpMixedCore(bot, st, v, aim, fwd, side, buttons, msec);
    g_pvpT[0] += t1 - t0;
    g_pvpT[1] += t2 - t1;
    g_pvpT[3] += PerfNow() - t2; // (the look's time is taken out of it below)
    if (g_aiShow || g_aiLook)
    {
        static std::map<void*, float> nextDraw;
        float now = Now();
        void* you = YourEdict();
        float& nd = nextDraw[bot];
        if (g_aiShow && (now >= nd || now < nd - 1.0f))
        {
            nd = now + 0.2f;
            PvpDraw(bot, g_pvpView[bot], g_pvpSeen[bot], you);
        }
        PvpLook(you);
    }
    return ours;
}

static bool PvpMixedCore(void* bot, BotState& st, unsigned char* v, float* aim, float& fwd, float& side, unsigned short& buttons,
                         unsigned char msec)
{
    float now = Now();
    bool was = st.pvpControl; // (the last command's: st.driven is cleared before each one)
    st.pvpControl = false;
    if (g_pvpLevel != g_nav.level)
    {
        g_pvpLevel = g_nav.level;
        g_pvpSeen.clear();
    }
    PvpReport(now);
    if ((buttons & PVP_IN_USE) || !PvpGunInHand(bot))
        return false;
    float dt = msec ? msec / 1000.0f : 0.016f;
    Personality ps = PersonalityOf(bot); // (a copy: its moods move it below, phase 3)
    int team = TeamOf(bot);
    V3 eye = Eye(bot);
    auto& seen = g_pvpSeen[bot];

    int tier = PvpTier(bot);
    float viewYawNow = F<float>(v, EV_VANGLE + 4); // (where it looks now: its field of view)
    // what it sees, and what it notices
    void* target = nullptr;
    float targetScore = 1e9f;
    bool unnoticed = false;
    void* noticing = nullptr; // (the one it's closest to noticing: ai_show, ai_record)
    float noticingAware = -1;
    // the full look at most 12 times a second (20+ commands a second each, with 32 bots, cost too much): between looks it
    // keeps the target it has (alive, still an enemy) and what it found; noticing builds by the time since the last look
    PvpMood& look = g_pvpMood[bot];
    float sdt = now - look.lastScanAt;
    bool doScan = sdt >= 0.08f || sdt < 0 || !look.scanTarget || !Alive(look.scanTarget) ||
                  !PvpIsEnemy(bot, look.scanTarget, team);
    if (!doScan)
    {
        target = look.scanTarget;
        unnoticed = look.scanUnnoticed;
        noticing = look.scanNoticing;
    }
    double lookStart = PerfNow();
    if (doScan)
    {
        sdt = sdt < 0 || sdt > 0.25f ? dt : sdt;
        look.lastScanAt = now;
    PvpForPlayers(eye, 4000.0f, [&](void* e) {
        if (e == bot || !(F<int>(Vars(e), EV_FLAGS) & FL_CLIENT) || !Alive(e))
            return;
        if (!PvpIsEnemy(bot, e, team))
            return;
        PvpSeen& s = seen[e];
        TraceResult tr;
        V3 at = AimPoint(e);
        // its field of view: 75 degrees either side of where it looks (120 while it tracks one it saw in the last 0.5 s),
        // within 3500 u; outside it only hearing. (It saw all round it, and the lines of sight to every enemy, every
        // command, cost 676 ms a second with 32 bots on cs_estate_child, 2026-11-29: most enemies now cost no trace.)
        bool tracking = s.spotted && now - s.lastSeen < 0.5f;
        float off = fabsf(AngleDiff(YawOf(at - eye), viewYawNow));
        bool inView = Len(at - eye) < 3500.0f && off < (tracking ? 120.0f : 75.0f) && now >= g_pvpMood[bot].blindUntil;
        // (the look was still 104 ms a second with 32 bots, 2026-11-29: the lines of sight are traced against the world
        // only, not every entity, and a far enemy it hasn't begun to notice is looked at 4 times a second, not 12)
        float pdt = sdt;
        if (inView && !s.spotted && s.aware <= 0.0f && Len(at - eye) > 1200.0f)
        {
            float since = now - s.lookedAt;
            if (since >= 0.0f && since < 0.25f)
                return;
            pdt = since > 0.3f || since < 0.0f ? sdt : since;
        }
        if (inView)
            s.lookedAt = now;
        bool los = inView && (Trace(eye, at, bot, 1, tr) || tr.pHit == e);
        if (los && PvpSmokeBlocks(eye, at, now))
            los = false; // (a smoke between: it can't see, phase 4)
        // (a head over cover or legs under it count: the chest alone missed them, and the game's AI shot at what botassist
        // didn't see, 2026-11-29; the extra lines only for one behind something, within 3000 u)
        if (inView && !los && Len(at - eye) < 3000.0f)
        {
            V3 head = Eye(e), legs = Origin(e) - V3{ 0, 0, 22 };
            if (Trace(eye, head, bot, 1, tr) || tr.pHit == e)
                los = true, at = head;
            else if (Trace(eye, legs, bot, 1, tr) || tr.pHit == e)
                los = true, at = legs;
        }
        float dist = Len(at - eye);
        if (los)
        {
            if (s.since < 0 || now - s.lastSeen > 1.0f)
                s.since = now;
            bool dark;
            int light;
            float spot = PvpSpotTime(bot, e, dist, ps, dark, light) * PvpSpotScale(tier);
            if (now - s.heardAt < 2.0f)
                spot *= 0.6f; // (heard first: it knew where to look)
            s.spotTime = spot;
            if (!s.spotted)
            {
                s.aware += pdt / (spot > 0.05f ? spot : 0.05f);
                if (s.aware >= 1.0f)
                {
                    s.aware = 1.0f;
                    s.spotted = true;
                    if (!PvpFfa() && ps.teamwork >= 0.5f && now - s.calledAt > 3.0f)
                    {
                        s.calledAt = now;
                        int told = 0;
                        V3 where = at;
                        PvpForPlayers(eye, 1500.0f, [&](void* m) {
                            if (m == bot || !(F<int>(Vars(m), EV_FLAGS) & FL_FAKECLIENT) || !Alive(m) || TeamOf(m) != team)
                                return;
                            PvpSeen& ms = g_pvpSeen[m][e];
                            if (ms.spotted || now - ms.heardAt < 1.0f)
                                return;
                            ms.heardAt = now;
                            ms.heardPos = where;
                            ms.heardWhat = "a callout";
                            ms.heardFromMate = true;
                            told++;
                        });
                        if (told)
                        {
                            g_pvpSpotCallouts++;
                            if (g_aiDebug)
                                AiLog("pvp: '%s' calls out '%s' on sight to %d teammate(s)", AiName(bot).c_str(), AiName(e).c_str(), told);
                        }
                    }
                    g_pvpSpots++;
                    g_pvpSpotSum += now - s.since;
                    g_pvpDark += dark;
                    if (g_aiDebug)
                    {
                        char lt[32] = "";
                        if (light >= 0)
                            snprintf(lt, sizeof(lt), ", light %d", light);
                        AiLog("pvp: '%s' spots '%s' after %.2f s (%.0f u%s%s; reaction %.2f)", AiName(bot).c_str(), AiName(e).c_str(),
                              now - s.since, dist, dark ? ", in the dark" : "", lt, ps.reaction);
                    }
                }
            }
            s.lastSeen = now;
            s.lastPos = at;
            if (s.spotted && PvpEnemyFiring(e))
            {
                V3 ef = Forward(F<float>(Vars(e), EV_VANGLE), F<float>(Vars(e), EV_VANGLE + 4));
                V3 toMe = Center(bot) - Eye(e);
                float l = Len(toMe);
                if (l > 1.0f && (ef.x * toMe.x + ef.y * toMe.y + ef.z * toMe.z) / l > 0.996f) // (within 5 degrees)
                    g_pvpMood[bot].supp += sdt * 1.2f * (1.0f - 0.4f * ps.aggression) * (1.3f - 0.08f * tier);
            }
            if (s.spotted)
            {
                if (dist < targetScore)
                {
                    targetScore = dist;
                    target = e;
                }
            }
            else
            {
                unnoticed = true;
                if (s.aware > noticingAware)
                {
                    noticingAware = s.aware;
                    noticing = e;
                }
            }
        }
        else
        {
            PvpHear(bot, e, s, dist, false, tier, now);
            // out of sight: what it hadn't noticed fades, what it had is remembered a while (its patience)
            if (!s.spotted)
                s.aware = (std::max)(0.0f, s.aware - sdt * 0.5f);
            else if (now - s.lastSeen > (2.5f + 4.0f * ps.patience) * PvpMemoryScale(tier))
            {
                s.spotted = false;
                s.aware = 0;
                if (g_aiDebug)
                    AiLog("pvp: '%s' forgets where '%s' was", AiName(bot).c_str(), AiName(e).c_str());
            }
        }
    });
        look.scanTarget = target;
        look.scanUnnoticed = unnoticed;
        look.scanNoticing = noticing;
    }
    {
        double lt = PerfNow() - lookStart;
        g_pvpT[2] += lt;
        g_pvpT[3] -= lt;
    }
    // remembered, out of sight: the latest one
    const PvpSeen* memory = nullptr;
    if (!target)
        for (auto& kv : seen)
            if (kv.second.spotted && now - kv.second.lastSeen > 0.05f && (!memory || kv.second.lastSeen > memory->lastSeen) &&
                Alive(kv.first))
                memory = &kv.second;
    void* memEnemy = nullptr;
    if (memory)
        for (auto& kv : seen)
            if (&kv.second == memory)
                memEnemy = kv.first;
    int known = 0;
    for (auto& kv : seen)
        known += kv.second.spotted && Alive(kv.first);
    PvpMood& mood = g_pvpMood[bot];
    {
        float hp = F<float>(v, EV_HEALTH);
        if (mood.hp >= 0 && hp < mood.hp - 0.5f)
        {
            mood.hitAt = now;
            mood.supp += 0.3f * (1.3f - 0.08f * tier);
            float k = 2.0f + 3.0f * (mood.supp > 1.0f ? 1.0f : mood.supp);
            st.flickYaw += ((rand() % 2001) / 1000.0f - 1.0f) * k; // (a flinch)
            st.flickPitch -= k * 0.5f;
            g_pvpFlinches++;
        }
        // (a gap of 3 s with low health last seen: it died meanwhile)
        if (mood.lastCmd > 0 && now - mood.lastCmd > 3.0f && mood.hp >= 0 && mood.hp < 50.0f)
        {
            mood.tilt = (std::min)(1.0f, mood.tilt + 0.15f);
            if (g_aiDebug)
                AiLog("pvp: '%s' died: tilt %.2f", AiName(bot).c_str(), mood.tilt);
        }
        mood.lastCmd = now;
        V3 here = Origin(bot);
        if (mood.roundStart < 0 || Len(here - mood.lastPos) > 400.0f)
        {
            mood.roundStart = now;
            mood.roleLogged = false;
        }
        mood.lastPos = here;
        PvpNadeSupply(bot, mood, ps, tier, now);
        if (mood.lastFireTarget && !Alive(mood.lastFireTarget) && now - mood.lastFiredAt < 1.0f)
        {
            mood.confidence = (std::min)(1.0f, mood.confidence + 0.1f);
            g_pvpKills++;
            if (g_aiDebug)
                AiLog("pvp: '%s' got '%s': confidence %.2f", AiName(bot).c_str(), AiName(mood.lastFireTarget).c_str(), mood.confidence);
            mood.lastFireTarget = nullptr;
        }
        float fade = expf(-dt / 60.0f); // (over 2 min they sat at 0.5-0.6: the batch test)
        mood.confidence *= fade;
        mood.tilt *= fade;
        mood.hp = hp;
        mood.supp -= dt * 0.4f;
        mood.supp = mood.supp < 0 ? 0 : mood.supp > 1.0f ? 1.0f : mood.supp;
        if (mood.supp > 0.5f && !mood.suppressed)
        {
            mood.suppressed = true;
            g_pvpSuppressions++;
            if (g_aiDebug)
                AiLog("pvp: '%s' is suppressed (%.2f)", AiName(bot).c_str(), mood.supp);
        }
        else if (mood.supp < 0.25f)
            mood.suppressed = false;
    }
    // stress now, and its personality moved by its moods
    if (now - mood.matesAt > 0.5f || now < mood.matesAt)
    {
        mood.matesAt = now;
        mood.mates = 0;
        PvpForPlayers(eye, 800.0f, [&](void* m) {
            if (m != bot && (F<int>(Vars(m), EV_FLAGS) & FL_CLIENT) && Alive(m) && !PvpFfa() && TeamOf(m) == team)
                mood.mates++;
        });
    }
    mood.stress = (F<float>(v, EV_HEALTH) < 40.0f ? 0.4f : 0.0f) + (known > mood.mates + 1 ? 0.3f : 0.0f) +
                  (!g_meBombs.empty() ? 0.3f : 0.0f);
    {
        auto clamp01 = [](float x) { return x < 0 ? 0.0f : x > 1 ? 1.0f : x; };
        ps.aggression = clamp01(ps.aggression + 0.5f * mood.confidence - 0.5f * mood.tilt);
        ps.caution = clamp01(ps.caution + 0.4f * mood.tilt - 0.3f * mood.confidence);
        ps.patience = clamp01(ps.patience - 0.3f * mood.stress);
    }
    PvpPlan& plan = g_pvpPlan[bot];
    if (target && plan.kind)
        PvpPlanEnd(bot, plan, "the enemy showed");
    else if (!target && memEnemy && now - memory->lastSeen < 1.5f && (plan.kind == PLAN_NONE || plan.enemy != memEnemy))
        PvpPlanStart(bot, plan, memEnemy, *memory, ps, mood, team, eye, known, now, tier);
    if (plan.kind && (now > plan.until || !Alive(plan.enemy)))
    {
        bool timeUp = now > plan.until && Alive(plan.enemy);
        if (!(timeUp && PvpSearchStart(bot, plan, ps, Origin(bot), st.yaw, now, tier, "its time up")))
            PvpPlanEnd(bot, plan, timeUp ? "its time" : "the enemy is dead");
    }
    // nothing on: a sound it heard just now (the latest)
    if (!target && plan.kind == PLAN_NONE && !(memory && now - memory->lastSeen < 1.5f))
    {
        void* heardE = nullptr;
        PvpSeen* heardS = nullptr;
        for (auto& kv : seen)
            if (!kv.second.spotted && now - kv.second.heardAt < 1.0f && Alive(kv.first) &&
                (!heardS || kv.second.heardAt > heardS->heardAt))
                heardE = kv.first, heardS = &kv.second;
        if (heardS && now >= mood.nextHearPlan)
        {
            PvpHearStart(bot, plan, heardE, *heardS, ps, team, eye, now, tier);
            mood.nextHearPlan = now + 6.0f + 6.0f * ps.patience; // (then deaf to new ones a while: 378 investigations in 13 min)
        }
    }
    bool planOn = plan.kind != PLAN_NONE;
    if (planOn && !target)
        PvpNadeDecide(bot, plan, ps, team, eye, now, tier);
    if (!planOn && !st.path.empty() && !target)
        st.path.clear(); // (its legs are the game's again: no old path for NavTraverse)

    // a breakable in its way (its last stuck report ran into it): shot open, nobody in sight (cs_estate_child's windows and
    // crates, func_breakable *183 and *186: 460 stuck reports in one match, 2026-11-29)
    if (!target && st.navHit && now - st.navHitAt < 2.0f && now >= st.navHitAt)
    {
        void* b = st.navHit;
        const char* cls = ClassName(b);
        unsigned char* bv = cls && !strcmp(cls, "func_breakable") ? Vars(b) : nullptr;
        V3 c = bv ? Center(b) : V3{};
        if (bv && F<int>(bv, EV_SOLID) && F<float>(bv, EV_TAKEDAMAGE) > 0.0f && F<float>(bv, EV_HEALTH) > 0.0f &&
            Len(c - eye) < 200.0f)
        {
            // (2 s after each stuck report: still stuck, another report, it keeps at it)
            static std::map<void*, void*> logged;
            static int reports = 0;
            if (logged[bot] != b && reports++ < 30)
            {
                logged[bot] = b;
                const char* model = String(F<int>(bv, 0xc8));
                Log("pvp mixed control: '%s' shoots open the breakable in its way (%s, health %.0f)", AiName(bot).c_str(),
                    model ? model : "?", F<float>(bv, EV_HEALTH));
            }
            aim[0] = PitchOf(c - eye);
            aim[1] = AngleDiff(YawOf(c - eye), 0.0f);
            float* va = (float*)(v + EV_VANGLE);
            float* ang = (float*)(v + EV_ANGLES);
            va[0] = aim[0], va[1] = aim[1], va[2] = 0;
            ang[0] = aim[0] / -3.0f, ang[1] = aim[1], ang[2] = 0;
            buttons &= ~IN_ATTACK;
            if (fmodf(now, 0.25f) < 0.12f)
                buttons |= IN_ATTACK;
            fwd = side = 0;
            st.driven = true;
            st.pvpControl = true;
            return true;
        }
    }

    PvpView& view = g_pvpView[bot];
    view.at = now;
    if (!target && !unnoticed && !memory && !planOn)
    {
        // the game's AI moves and looks, but doesn't shoot: a shot is botassist's, at an enemy it has seen and noticed
        // (the game's AI fired at what botassist hadn't noticed, a third of the shots, 2026-11-29)
        if (buttons & IN_ATTACK)
            g_pvpHeldStock++;
        buttons &= ~IN_ATTACK;
        if (was)
            st.aimInit = false; // (the game's view again; ours starts from it next time)
        view.state = 0;
        view.about = nullptr;
        int role = 0;
        PvpRoundRole(bot, st, mood, ps, team, Origin(bot), now, aim[1], fwd, side, role);
        view.plan = role;
        // a corner to check on the way (phase 7): the view turned there, the game's move turned with it
        double ct = PerfNow();
        float speed = sqrtf(fwd * fwd + side * side);
        float mvYaw = speed > 1.0f ? aim[1] + atan2f(-side, fwd) * RAD : aim[1];
        float gy = 0, gp = 0;
        bool glance = PvpCorner(bot, mood, ps, team, eye, mvYaw, speed > 60.0f, F<float>(v, EV_VANGLE + 4), now, tier, dt, gy, gp);
        {
            double t = PerfNow() - ct;
            g_pvpT[4] += t;
            g_pvpT[3] -= t;
        }
        if (glance)
        {
            aim[0] = gp;
            aim[1] = AngleDiff(gy, 0.0f);
            if (speed > 1.0f)
            {
                float rel = (mvYaw - aim[1]) / RAD;
                fwd = cosf(rel) * speed;
                side = -sinf(rel) * speed;
            }
            float* va = (float*)(v + EV_VANGLE);
            float* ang = (float*)(v + EV_ANGLES);
            va[0] = aim[0], va[1] = aim[1], va[2] = 0;
            ang[0] = aim[0] / -3.0f, ang[1] = aim[1], ang[2] = 0;
            st.driven = true;
            view.plan = PLAN_CORNER;
        }
        return false;
    }

    // ours: the view (the game's AI keeps moving; its move is turned to our view below)
    if (!st.aimInit || !was)
    {
        st.yaw = F<float>(v, EV_VANGLE + 4);
        st.pitch = F<float>(v, EV_VANGLE);
        st.aimInit = true;
        g_pvpTakeovers++;
    }
    float stockYaw = aim[1];
    float speed = sqrtf(fwd * fwd + side * side);
    float moveYaw = speed > 1.0f ? stockYaw + atan2f(-side, fwd) * RAD : st.yaw;
    float lookYaw = st.yaw, lookPitch = 0;
    MatchBot* rb = RoomBotOf(bot, st);
    Skill skill = CurrentSkill(rb ? rb->skill : -1);
    PsAim(bot, skill);
    skill.error *= 1.0f + 1.2f * mood.supp;
    skill.flick *= 1.0f + 1.2f * mood.supp;
    skill.spread *= 1.0f + 1.0f * mood.supp;
    skill.error *= 1.0f + 0.5f * mood.stress;
    skill.reaction *= 1.0f - 0.2f * mood.stress;
    void* fireAt = nullptr;
    if (target)
    {
        V3 d = AimPoint(target) - eye;
        lookYaw = YawOf(d);
        lookPitch = PitchOf(d);
        fireAt = target;
    }
    else if (planOn && plan.kind == PLAN_SEARCH)
    {
        lookYaw = PvpSearchYaw(plan, now);
        lookPitch = 0;
    }
    else if (memory)
    {
        V3 d = memory->lastPos - eye;
        lookYaw = YawOf(d);
        lookPitch = PitchOf(d);
    }
    else if (planOn)
    {
        V3 d = plan.spot - eye;
        lookYaw = YawOf(d);
        lookPitch = PitchOf(d);
    }
    else
    {
        lookYaw = moveYaw; // (in view, not noticed yet: it looks where it's going)
        lookPitch = 0;
    }
    // the aim of botassist's own bots (Drive): an error that wanders, the snap's overshoot, the reaction time, the turn
    if (now >= st.nextErr)
    {
        st.errYaw = ((rand() % 2001) / 1000.0f - 1.0f) * skill.error;
        st.errPitch = ((rand() % 2001) / 1000.0f - 1.0f) * skill.error * 0.6f;
        st.nextErr = now + 0.25f + (rand() % 30) / 100.0f;
    }
    if (fireAt != st.lastTarget)
    {
        st.lastTarget = fireAt;
        st.targetSince = now;
        float r = (rand() % 2001) / 1000.0f - 1.0f;
        st.flickYaw = (r >= 0 ? 0.5f + r * 0.5f : -0.5f + r * 0.5f) * skill.flick;
        st.flickPitch = ((rand() % 2001) / 1000.0f - 1.0f) * skill.flick * 0.4f;
    }
    float fade = expf(-dt / (skill.settle > 0.05f ? skill.settle : 0.05f));
    st.flickYaw *= fade;
    st.flickPitch *= fade;
    if (fireAt)
    {
        lookYaw += st.errYaw + st.flickYaw;
        lookPitch += st.errPitch + st.flickPitch;
    }
    float step = skill.turn * dt * (fireAt ? 1.8f : 1.0f);
    st.yaw = Approach(st.yaw, lookYaw, step);
    st.pitch = Approach(st.pitch, lookPitch, step);
    V3 punch = Vec((float*)(v + EV_PUNCHANGLE));
    aim[0] = st.pitch - punch.x * skill.recoil + st.shotPitch;
    aim[1] = AngleDiff(st.yaw - punch.y * skill.recoil + st.shotYaw, 0.0f);
    aim[0] = aim[0] < -89.0f ? -89.0f : aim[0] > 89.0f ? 89.0f : aim[0];

    // the trigger: ours only (the game's AI's is held), on the enemy with the line clear
    bool reload = (buttons & IN_RELOAD) != 0;
    buttons &= ~(IN_ATTACK | IN_RELOAD);
    bool firing = false;
    // (beyond 600 u: bursts with short pauses, the recoil settling; it strafes in the pauses, below)
    bool pausing = false;
    if (fireAt && Len(AimPoint(fireAt) - eye) > 600.0f)
    {
        if (now >= st.burstPause && now >= st.burstEnd)
        {
            st.burstEnd = now + skill.burst * (0.7f + (rand() % 60) / 100.0f);
            st.burstPause = st.burstEnd + 0.25f + (rand() % 25) / 100.0f;
        }
        pausing = now >= st.burstEnd && now < st.burstPause;
    }
    if (fireAt && !pausing && now - st.targetSince >= skill.reaction)
    {
        float dist = Len(AimPoint(fireAt) - eye);
        float cone = HitCone(fireAt, dist);
        if (fabsf(AngleDiff(lookYaw, st.yaw)) < cone * 2.0f && fabsf(AngleDiff(lookPitch, st.pitch)) < cone * 2.0f)
        {
            TraceResult tr;
            Trace(eye, eye + Forward(st.pitch, st.yaw) * (dist + 64.0f), bot, 0, tr);
            bool clear = tr.pHit == fireAt || (tr.flFraction >= 0.99f) ||
                         (tr.pHit && (F<int>(Vars(tr.pHit), EV_FLAGS) & FL_CLIENT) && PvpIsEnemy(bot, tr.pHit, team));
            if (clear)
            {
                bool hold = HoldsTrigger(bot, st, now);
                if (hold || ++st.fireTick % 3 != 0)
                {
                    buttons |= IN_ATTACK;
                    firing = true;
                }
                st.lastOnTarget = now;
            }
        }
    }
    if (firing && fireAt)
    {
        mood.lastFireTarget = fireAt;
        mood.lastFiredAt = now;
    }
    if (firing && (!st.wasFiring || (st.fireTick % 4) == 0))
    {
        st.shotYaw = ((rand() % 2001) / 1000.0f - 1.0f) * skill.spread;
        st.shotPitch = ((rand() % 2001) / 1000.0f - 1.0f) * skill.spread * 0.7f;
    }
    else if (!firing)
    {
        st.shotYaw *= 0.8f;
        st.shotPitch *= 0.8f;
    }
    // pushing a fresh peek: the most aggressive pre-fire the spot a moment (once a plan)
    if (!firing && planOn && plan.kind == PLAN_PUSH && plan.prefireLeft > 0 && memory && now - memory->lastSeen < 1.2f &&
        Len(plan.spot - eye) < 700.0f && fabsf(AngleDiff(lookYaw, st.yaw)) < 4.0f)
    {
        TraceResult tr;
        if (Trace(eye, plan.spot, bot, 0, tr) || tr.flFraction > 0.95f)
        {
            if (plan.prefireLeft >= 0.35f)
            {
                g_pvpPrefires++;
                if (g_aiDebug)
                    AiLog("pvp: '%s' pre-fires where '%s' was", AiName(bot).c_str(), AiName(plan.enemy).c_str());
            }
            buttons |= IN_ATTACK;
            firing = true;
            plan.prefireLeft -= dt;
        }
    }
    st.wasFiring = firing;
    if (!firing && reload)
        buttons |= IN_RELOAD; // (the game's AI reloads when it wants, between our shots)

    // its move: in a fight its own (feet still while it fires, strafing between bursts and while it reacts, crouched
    // spraying far when careful); with a plan the plan's; else the game's AI's, turned to our view
    bool ownMove = false, still = false, duck = false;
    float myYaw = moveYaw;
    V3 me = Origin(bot);
    // grenades near: run from an HE, turn from a flash (phase 4)
    for (auto& kv : g_pvpNades)
    {
        const PvpNade& n = kv.second;
        float d = Len(n.at - eye);
        void* owner = *(void**)(Vars(kv.first) + ME_EV_OWNER);
        if (n.kind == 1 && d < 350.0f && owner != bot && now >= mood.evadeUntil && !mood.nadesDone.count(kv.first))
        {
            mood.nadesDone.insert(kv.first);
            mood.evadeUntil = now + 1.2f;
            mood.evadeYaw = YawOf(me - n.at);
            g_pvpEvades++;
            if (g_aiDebug)
                AiLog("pvp: '%s' runs from an HE (%.0f u)", AiName(bot).c_str(), d);
        }
        else if (n.kind == 2 && d < 900.0f && now >= mood.flashUntil && fabsf(AngleDiff(YawOf(n.at - eye), st.yaw)) < 60.0f &&
                 !mood.nadesDone.count(kv.first))
        {
            TraceResult tr;
            float& seenAt = mood.flashSeenAt[kv.first];
            bool sees = Trace(eye, n.at, bot, 1, tr) || tr.flFraction > 0.95f;
            if (!sees)
                seenAt = 0;
            else if (seenAt == 0)
                seenAt = now;
            // (noticing it takes 0.3..0.7 s by its reaction, longer at lower difficulty: every bot dodged every flash)
            float notice = (0.3f + 0.4f * (1.0f - ps.reaction)) * (1.3f - 0.08f * tier);
            if (sees && seenAt > 0 && now - seenAt >= notice)
            {
                mood.nadesDone.insert(kv.first);
                mood.flashUntil = now + 1.0f;
                mood.flashYaw = YawOf(eye - n.at);
                g_pvpTurnAways++;
                if (g_aiDebug)
                    AiLog("pvp: '%s' turns from a flashbang (%.0f u)", AiName(bot).c_str(), d);
            }
        }
    }
    // blinded: no shots, except the aggressive spraying where they last saw someone
    if (now < mood.blindUntil)
    {
        bool spray = ps.aggression > 0.6f && memory && fmodf(now, 0.3f) < 0.15f;
        buttons &= ~IN_ATTACK;
        if (spray)
            buttons |= IN_ATTACK;
    }
    if (now < mood.flashUntil)
    {
        // (looking away: the aim turns, no shots)
        st.yaw = Approach(st.yaw, mood.flashYaw, skill.turn * dt * 2.0f);
        aim[1] = AngleDiff(st.yaw, 0.0f);
        buttons &= ~IN_ATTACK;
        firing = false;
    }
    if (now < mood.evadeUntil)
    {
        ownMove = true;
        myYaw = WalkYaw(bot, me, mood.evadeYaw, 40.0f);
        buttons &= ~IN_ATTACK;
    }
    bool evading = now < mood.evadeUntil; // (running from an HE comes first)
    // cover: an empty clip (or the game's AI reloading) or, not aggressive, badly hurt: to a spot the enemy can't see
    if (target)
    {
        int clip = PvpClip(bot);
        bool needReload = clip == 0 || reload;
        bool hurtBad = F<float>(v, EV_HEALTH) < 35.0f && ps.aggression < 0.6f;
        if ((needReload || hurtBad) && now >= mood.coverUntil)
        {
            mood.hasCover = PvpCoverPoint(bot, me, Eye(target), mood.coverPt);
            mood.coverUntil = now + 2.5f;
            mood.reloading = needReload;
            mood.inCover = false;
            if (needReload)
                g_pvpReloads++;
            else
                g_pvpHurtCovers++;
            if (g_aiDebug)
                AiLog("pvp: '%s' %s: %s", AiName(bot).c_str(), needReload ? "reloads" : "is hurt",
                      mood.hasCover ? "to cover" : "no cover near, in the open");
        }
    }
    if (!evading && now < mood.coverUntil && mood.hasCover && (target || memory))
    {
        ownMove = true;
        bool there = Len2D(me - mood.coverPt) < 40.0f;
        if (there && !mood.inCover)
        {
            mood.inCover = true;
            if (mood.reloading)
                g_pvpReloadsCovered++;
        }
        V3 wp;
        if (!there && NextWaypoint(bot, st, me, mood.coverPt, 40.0f, wp))
            myYaw = WalkYaw(bot, me, YawOf(wp - me), 40.0f);
        else
            still = true;
        if (mood.reloading)
        {
            buttons &= ~IN_ATTACK;
            buttons |= IN_RELOAD;
        }
    }
    else if (target && !evading)
    {
        ownMove = true;
        // shooting: from the end of its reaction through the burst while it's been on target (a tapped weapon fires two
        // commands of three: the third isn't a step; the strafe between taps made 39% of the shots moving, 2026-11-29)
        bool shooting = firing || (!pausing && now - st.targetSince >= skill.reaction && now - st.lastOnTarget < 0.4f);
        if (shooting)
        {
            if (mood.strafing && tier >= 4) // (the counter-strafe: Hard and up; below it slides into its shots)
            {
                mood.counterUntil = now + 0.08f; // (a step the other way stops it dead)
                mood.counterYaw = st.yaw - 90.0f * st.strafeSide;
            }
            mood.strafing = false;
            if (now < mood.counterUntil)
                myYaw = mood.counterYaw;
            else
                still = true;
            duck = (Len(AimPoint(target) - eye) > 800.0f && ps.caution > 0.55f) || (mood.supp > 0.6f && ps.caution > 0.55f);
        }
        else if (mood.supp > 0.6f && ps.caution > 0.55f)
            myYaw = ClearYaw(bot, me, YawOf(me - Origin(target)), 64.0f); // (suppressed and careful: backs off)
        else if (tier < 1)
            still = true; // (Easy: it stands and trades)
        else
        {
            if (now >= st.nextStrafe)
            {
                st.strafeSide = -st.strafeSide;
                st.nextStrafe = now + 0.4f + (rand() % 50) / 100.0f;
            }
            myYaw = ClearYaw(bot, me, st.yaw + 90.0f * st.strafeSide, 64.0f);
            mood.strafing = true;
        }
    }
    else if (planOn && !evading)
        ownMove = PvpPlanMove(bot, st, plan, ps, team, me, now, myYaw, still, duck);
    if (ownMove)
    {
        float spd = still ? 0.0f : 250.0f;
        float rel = (myYaw - aim[1]) / RAD;
        fwd = cosf(rel) * spd;
        side = -sinf(rel) * spd;
        if (duck)
            buttons |= IN_DUCK;
    }
    else if (speed > 1.0f)
    {
        float rel = (moveYaw - aim[1]) / RAD;
        fwd = cosf(rel) * speed;
        side = -sinf(rel) * speed;
    }
    // fixangle: the engine keeps pev->v_angle for bots, so ours goes there (as in Drive)
    float* va = (float*)(v + EV_VANGLE);
    float* ang = (float*)(v + EV_ANGLES);
    va[0] = aim[0];
    va[1] = aim[1];
    va[2] = 0;
    ang[0] = aim[0] / -3.0f;
    ang[1] = aim[1];
    ang[2] = 0;
    st.driven = true;
    st.pvpControl = true;
    if (target)
    {
        view.state = now - st.targetSince >= skill.reaction ? 3 : 2;
        view.about = target;
    }
    else if (memory || planOn)
    {
        view.state = 4;
        view.about = memory ? memEnemy : plan.enemy;
        view.until = planOn ? plan.until : memory->lastSeen + (2.5f + 4.0f * ps.patience) * PvpMemoryScale(tier);
    }
    else
    {
        view.state = 1;
        view.about = noticing;
    }
    view.plan = planOn ? plan.kind : 0;
    return true;
}

// ---------------------------------------------------------------- the console's views of it
// ai_show 1: beams from each bot near you (5 a second): yellow toward an enemy it sees and hasn't noticed (as long as
// how far it got noticing it), orange aiming within its reaction time, red ready to fire, blue to where it remembers one
// (and a post there). ai_look 1: the bot nearest your crosshair, in the middle of your screen: who, what it does, how
// far it got noticing you, its spot and reaction times, the memory left.
static void BeamW(V3 a, V3 b, int r, int g, int bl, int life, int width)
{
    short sprite = *(short*)(MP_BEAM_SPRITE + g_mpDelta);
    if (sprite <= 0 || !g_MessageBegin)
        return;
    g_MessageBegin(0 /* MSG_BROADCAST */, 23 /* SVC_TEMPENTITY */, nullptr, nullptr);
    g_WriteByte(0); // TE_BEAMPOINTS
    g_WriteCoord(a.x);
    g_WriteCoord(a.y);
    g_WriteCoord(a.z);
    g_WriteCoord(b.x);
    g_WriteCoord(b.y);
    g_WriteCoord(b.z);
    g_WriteShort(sprite);
    g_WriteByte(0);
    g_WriteByte(10);
    g_WriteByte(life);
    g_WriteByte(width);
    g_WriteByte(0);
    g_WriteByte(r);
    g_WriteByte(g);
    g_WriteByte(bl);
    g_WriteByte(200);
    g_WriteByte(0);
    g_MessageEnd();
}

static void PvpDraw(void* bot, const PvpView& view, const std::map<void*, PvpSeen>& seen, void* you)
{
    if (!g_aiShow || !you || Len(Origin(bot) - Origin(you)) > 3000.0f)
        return;
    V3 eye = Eye(bot) + V3{ 0, 0, -4 };
    float now = Now();
    for (auto& kv : seen)
    {
        const PvpSeen& s = kv.second;
        if (!s.spotted && s.aware > 0.02f && now - s.lastSeen < 0.3f)
            BeamW(eye, eye + (s.lastPos - eye) * s.aware, 255, 220, 40, 2, 6); // noticing: yellow, growing
    }
    if ((view.state == 2 || view.state == 3) && view.about)
        BeamW(eye, AimPoint(view.about), 255, view.state == 3 ? 30 : 130, 30, 2, view.state == 3 ? 12 : 8);
    else if (view.state == 4 && view.about)
    {
        auto it = seen.find(view.about);
        if (it != seen.end())
        {
            V3 p = it->second.lastPos;
            BeamW(eye, p, 60, 120, 255, 2, 6);
            BeamW(p - V3{ 0, 0, 40 }, p + V3{ 0, 0, 40 }, 60, 120, 255, 2, 16);
        }
    }
}

static void PvpLook(void* you)
{
    static float next = 0;
    float now = Now();
    if (!g_aiLook || !you || (now < next && now > next - 2.0f))
        return;
    next = now + 0.25f;
    V3 eye = Eye(you);
    V3 fwd = Forward(F<float>(Vars(you), EV_VANGLE), F<float>(Vars(you), EV_VANGLE + 4));
    void* best = nullptr;
    float bestAng = 10.0f;
    for (auto& kv : g_pvpView)
    {
        void* b = kv.first;
        if (!Alive(b) || now - kv.second.at > 1.0f)
            continue;
        V3 d = Center(b) - eye;
        float len = Len(d);
        if (len < 1.0f)
            continue;
        float cosA = (d.x * fwd.x + d.y * fwd.y + d.z * fwd.z) / len;
        float ang = acosf(cosA > 1.0f ? 1.0f : cosA < -1.0f ? -1.0f : cosA) * RAD;
        if (ang < bestAng)
        {
            bestAng = ang;
            best = b;
        }
    }
    if (!best)
        return;
    const PvpView& v = g_pvpView[best];
    const Personality& ps = PersonalityOf(best);
    static const char* const states[] = { "moving (the game's AI)", "sees someone, hasn't noticed", "aiming (reaction)", "ready to fire",
                                          "remembering" };
    char what[96];
    if (v.state >= 1 && v.state <= 4 && v.about)
        snprintf(what, sizeof(what), "%s: %s", states[v.state], v.about == you ? "YOU" : AiName(v.about).c_str());
    else
        snprintf(what, sizeof(what), "%s", states[v.state < 0 || v.state > 4 ? 0 : v.state]);
    float aware = 0, spot = 0;
    auto sb = g_pvpSeen.find(best);
    if (sb != g_pvpSeen.end())
    {
        auto me = sb->second.find(you);
        if (me != sb->second.end())
        {
            aware = me->second.spotted ? 1.0f : me->second.aware;
            spot = me->second.spotTime;
        }
    }
    MatchBot* rb = nullptr;
    if (BotState* st = FindBotState(best))
        rb = RoomBotOf(best, *st);
    Skill sk = CurrentSkill(rb ? rb->skill : -1);
    PsAim(best, sk);
    char text[400];
    static const char* const tiers[] = { "Easy", "Fair", "Normal", "Tough", "Hard", "Very Hard", "Expert", "Elite" };
    char needs[24] = "-";
    if (spot > 0.0f)
        snprintf(needs, sizeof(needs), "%.2f s", spot);
    int n = snprintf(text, sizeof(text), "%s [%s] %s  |  %s  |  noticed you %.0f%% (needs %s), reaction %.2f s", AiName(best).c_str(),
                     PsKind(ps).c_str(), tiers[PvpTier(best)], what, aware * 100.0f, needs, sk.reaction);
    if (v.state == 4 && n > 0 && n < (int)sizeof(text))
        snprintf(text + n, sizeof(text) - n, "  |  %s%s, %.1f s left", v.plan ? "its plan: " : "memory", v.plan ? g_pvpPlanNames[v.plan] : "",
                 v.until - now > 0 ? v.until - now : 0.0f);
    ShPrintAs(you, 4 /* HUD_PRINTCENTER */, text);
}

static void CmdAiShow()
{
    const char* a = g_CmdArgv(1);
    g_aiShow = a && *a ? atoi(a) : !g_aiShow;
    Con("ai_show %d: %s\n", g_aiShow, g_aiShow ? "bots' perception as beams (yellow noticing, orange aiming, red firing, blue memory)"
                                               : "off");
}

static void CmdAiLook()
{
    const char* a = g_CmdArgv(1);
    g_aiLook = a && *a ? atoi(a) : !g_aiLook;
    Con("ai_look %d: %s\n", g_aiLook, g_aiLook ? "the bot nearest your crosshair, in the middle of the screen" : "off");
}

