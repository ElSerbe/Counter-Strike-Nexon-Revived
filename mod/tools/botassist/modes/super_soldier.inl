// botassist: Super Soldier (mode 57, "SuperSoldier"; rules CSOGameRulesSuperSoldier, vtable 0x11789d2c). Included by
// botassist.cpp at this point (one translation unit: it uses the shared helpers defined before it). Only runs in its own mode:
// SSWatch returns unless GameMode() == MODE_SS.
//
// The mode (https://cso.fandom.com/wiki/Super_Soldier): team deathmatch where each player is an Expert (Fighter, Striker,
// Supporter, Sniper, chosen at every spawn) with skills, S.V.P. boxes appear around the map, and a revived player is
// invincible for a moment. The game has its own AI for it: bots run the behavior trees of
// resource/supersoldier/supersoldier_bot_bt.xml (buying by Expert from supersoldier_bot.json, skills, targets, movement).
//
// What botassist does: little, to leave that AI's weapons, skills and aim alone.
//   - Teams: the match waits until both sides have players (rules vfunc 0x104, 0x10778350), and the room lists every AI
//     player on the host's side, so the requests for T bots were refused. RoomBotQuota (shared, see there) balances them:
//     here the game's request doesn't decide the side, it asks for CT until the room's list is used up.
//   - Weapons: their BuyWeapon node buys by Expert. Room weapons are skipped here (UpdateBuying) and their purchases aren't
//     dropped (OnBotCommand).
//   - Movement: their Move node goes straight for a target, so everybody ended up in one group. GdmMove (Gun Deathmatch's: routes
//     of their own, spreading over the map) moves them instead, called from the shared bot hook; with no target it leaves it to them.
//   - SSWatch: botassist.log "SS: n T and m CT alive" and each bot's Expert, to read a test.
//   - SsFire: near an S.V.P. box the game's AI looks at the box and stops shooting, with an enemy in front (#265). When a bot
//     has had its enemy in sight for a moment and the AI hasn't pulled the trigger, botassist aims and fires until it does.
static const int SS_MODULE = 0x17;
static const float SS_FIRE_RANGE = 1800.0f, SS_FIRE_SEEN = 0.8f, SS_FIRE_IDLE = 1.2f, SS_FIRE_TURN = 260.0f;

struct SsGunner
{
    float aiFire = -100, seen = 0, at = 0, yaw = 0, pitch = 0;
};

static void SsFire(void* bot, unsigned char* v, float* aim, float& fwd, float& side, unsigned short& buttons, unsigned char msec)
{
    static std::map<void*, SsGunner> gunners;
    SsGunner& g = gunners[bot];
    float now = Now();
    if (now < g.aiFire || now < g.seen) // another map
        g = SsGunner();
    auto it = g_gdmBots.find(bot);
    void* target = it != g_gdmBots.end() ? it->second.target : nullptr;
    if (buttons & IN_ATTACK)
        g.aiFire = now;
    if (!target || !Alive(bot) || !Alive(target) || Len(Origin(target) - Origin(bot)) > SS_FIRE_RANGE || !CanSee(bot, Eye(bot), target))
    {
        g.seen = 0;
        return;
    }
    if (!g.seen)
        g.seen = now;
    if (now - g.seen < SS_FIRE_SEEN || now - g.aiFire < SS_FIRE_IDLE || (buttons & IN_RELOAD))
        return;
    unsigned char* p = (unsigned char*)PrivateOf(bot);
    unsigned char* w = p && Readable(p, 0x2170) ? ItemHandle(p + PLAYER_ACTIVE_ITEM) : nullptr;
    if (!w || !Readable(w + 0x160, 4) || *(int*)(w + 0x160) <= 0)
        return; // (a knife, a grenade, an empty gun: the AI's)
    if (now - g.at > 0.3f)
        g.yaw = aim[1], g.pitch = aim[0];
    g.at = now;
    V3 to = AimPoint(target) - Eye(bot);
    float turn = SS_FIRE_TURN * (msec ? msec : 16) / 1000.0f;
    g.yaw = AngleDiff(Approach(g.yaw, YawOf(to), turn), 0.0f);
    g.pitch = Approach(g.pitch, PitchOf(to), turn);
    float d = (g.yaw - aim[1]) / RAD, c = cosf(d), s = sinf(d), f = fwd;
    fwd = f * c - side * s; // the same way, from the new view
    side = f * s + side * c;
    aim[0] = g.pitch;
    aim[1] = g.yaw;
    float* va = (float*)(v + EV_VANGLE);
    float* ang = (float*)(v + EV_ANGLES);
    va[0] = g.pitch, va[1] = g.yaw, va[2] = 0;
    ang[0] = g.pitch / -3.0f, ang[1] = g.yaw;
    if (fabsf(AngleDiff(YawOf(to), g.yaw)) < 4.0f && fabsf(PitchOf(to) - g.pitch) < 4.0f && fmodf(now, 0.24f) < 0.16f) // (let go in between: pistols)
        buttons |= IN_ATTACK;
    static int reports = 0;
    static float told = 0;
    if (reports < 20 && (now - told > 5.0f || now < told))
    {
        told = now;
        reports++;
        Log("SS: '%s' had its enemy in sight and didn't shoot: botassist fires for it", String(F<int>(Vars(bot), EV_NETNAME)));
    }
}

static void SSWatch()
{
    static float next = 0;
    if (!g_mpDelta || !g_pGlobals || !*g_pGlobals || g_edictToVars < 0 || GameMode() != MODE_SS)
        return;
    float now = Now();
    if (now >= next - 60.0f && now < next)
        return;
    next = now + 15.0f;
    static int reports = 0;
    if (reports >= 60)
        return;
    reports++;
    int alive[3] = { 0, 0, 0 }, dead = 0;
    std::string experts;
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        if (!(F<int>(Vars(e), EV_FLAGS) & FL_CLIENT))
            return;
        unsigned char* q = (unsigned char*)PrivateOf(e);
        if (!q || !Readable(q, 0x2170))
            return;
        int team = *(int*)(q + 0x6c);
        if (team != 1 && team != 2)
            return;
        if (!Alive(e))
            dead++;
        else
            alive[team]++;
        unsigned char* mod = (unsigned char*)((PlayerModuleFn)(MP_PLAYER_MODULE + g_mpDelta))(q, SS_MODULE);
        char one[16];
        snprintf(one, sizeof(one), "%d ", mod && Readable(mod, 0x18) ? *(int*)(mod + 0x14) : -1);
        experts += one;
    });
    Log("SS: %d T and %d CT alive, %d dead; Experts: %s", alive[1], alive[2], dead, experts.c_str());
}
