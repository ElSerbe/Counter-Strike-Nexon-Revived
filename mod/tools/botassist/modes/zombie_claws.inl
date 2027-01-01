// botassist: a zombie bot at arm's length of a human (the PvP zombie modes: Zombie, Mutation, Hero and its versions, Darkness, Evolution...).
// Included by botassist.cpp at this point (one translation unit: it uses the shared helpers defined before it).
//
// The recordings of 2026-12-28..30 (11 matches of Zombie Hero and Zombie Z): a bot needed 4.3 s beside a human to turn
// them, a person playing the zombie 2.5 s. Within 75 units people press forward 8 times out of 10 and keep clawing;
// the game's AI pressed forward 4 times out of 10, let the human slip past and stopped between one swipe and the next.
// Within CLAW_RANGE of a human in sight and on its level, the bot goes for where they are about to be, keeps them in front and claws
// as long as they are in reach. How soon it starts and how well it turns with them is its skill's.
// On its way up to somebody (zombie_pile.inl, zombie_route.inl) or with a bomb in hand it's left alone.
static const float CLAW_RANGE = 115.0f, CLAW_KEEP = 150.0f, CLAW_REACH = 90.0f, CLAW_LEVEL = 58.0f, CLAW_CONE = 38.0f;

static void PvpApplyView(unsigned char* v, float* aim); // pvp/pvp_state.inl

struct ZombieClaw
{
    void* human = nullptr;
    float since = 0, last = -100, err = 0, errAt = 0;
};
static std::map<void*, ZombieClaw> g_zombieClaws;

static bool ZombieClawStep(void* bot, BotState& st, unsigned char* v, float* aim, float& fwd, float& side, unsigned short& buttons)
{
    if ((!PileMode() && GameMode() != MODE_Z4) || GameMode() == MODE_ZE)
        return false;
    unsigned char* p = (unsigned char*)PrivateOf(bot);
    if (!p || !Readable(p, 0x2200) || !p[ZS_ZOMBIE] || F<int>(v, EV_DEADFLAG) != 0 || HeldStill(bot) ||
        F<int>(v, NAV_EV_MOVETYPE) == NAV_MOVETYPE_FLY)
        return false;
    unsigned char* w = ItemHandle(p + PLAYER_ACTIVE_ITEM);
    if (!w || w != ItemHandle(p + PLAYER_ITEMS + 16 * 3))
        return false;
    ZombieClaw& c = g_zombieClaws[bot];
    float now = Now();
    if (now < c.last)
        c = ZombieClaw{}; // a new map
    V3 me = Origin(bot), eye = Eye(bot);
    void* human = nullptr;
    float nearest = 1e9f;
    for (const ZfPlayer& pl : ZfPlayers())
    {
        if (pl.e == bot || pl.zombie || fabsf(pl.at.z - me.z) > CLAW_LEVEL)
            continue;
        if (ZWarMode(GameMode()) && TeamOf(pl.e) == TeamOf(bot))
            continue; // Zombie War: both sides have humans and zombies
        float d = Len2D(pl.at - me);
        if (d > (pl.e == c.human ? CLAW_KEEP : CLAW_RANGE))
            continue;
        if (pl.e == c.human)
            d -= 40.0f; // (not from one to the other and back)
        if (d < nearest && ZfSees(bot, eye, pl.e))
        {
            nearest = d;
            human = pl.e;
        }
    }
    if (!human)
    {
        c.human = nullptr;
        return false;
    }
    MatchBot* rb = RoomBotOf(bot, st);
    Skill skill = CurrentSkill(rb ? rb->skill : -1);
    if (human != c.human)
    {
        if (now - c.last > 1.0f)
            c.since = now; // (the next one of a group: at once)
        c.human = human;
    }
    c.last = now;
    if (now - c.since < skill.reaction * 0.5f)
        return false;
    if (now >= c.errAt || c.errAt > now + 1.0f)
    {
        c.errAt = now + 0.3f + Rnd() * 0.3f;
        c.err = (Rnd() * 2.0f - 1.0f) * skill.error * 1.5f;
    }
    // where they'll be when the swipe lands
    V3 at = Center(human) + Vec((float*)(Vars(human) + EV_VELOCITY)) * 0.12f, to = at - eye;
    float d = Len2D(Origin(human) - me);
    float dy = AngleDiff(YawOf(to) + c.err, aim[1]), dp = PitchOf(to) - aim[0];
    auto turn = [](float a) {
        float most = (std::min)(14.0f, 2.0f + fabsf(a) * 0.35f);
        return a > most ? most : a < -most ? -most : a;
    };
    aim[1] = AngleDiff(aim[1] + turn(dy), 0.0f);
    aim[0] = (std::max)(-70.0f, (std::min)(70.0f, aim[0] + turn(dp)));
    float way = WalkYaw(bot, me, YawOf(at - me), 32.0f);
    if (d > 34.0f && !DropAhead(bot, me, way, 48.0f, 160.0f))
    {
        float rel = (way - aim[1]) / RAD;
        fwd = cosf(rel) * 250.0f;
        side = -sinf(rel) * 250.0f;
    }
    else
        fwd = side = 0;
    buttons &= ~(IN_ATTACK | 0x800 /* attack2 */ | IN_DUCK);
    if (d < CLAW_REACH && fabsf(AngleDiff(YawOf(Center(human) - eye), aim[1])) < CLAW_CONE)
        buttons |= IN_ATTACK;
    PvpApplyView(v, aim);
    st.driven = true;
    st.pvpControl = true; // (HoldFire keeps off the trigger)
    static int reports = 0;
    static void *lastBot = nullptr, *lastHuman = nullptr;
    if (reports < 10 && (buttons & IN_ATTACK) && (bot != lastBot || human != lastHuman))
    {
        reports++;
        lastBot = bot;
        lastHuman = human;
        Log("zombie claws: '%s' has '%s' at arm's length (%.0f u)", String(F<int>(v, EV_NETNAME)), String(F<int>(Vars(human), EV_NETNAME)), d);
    }
    return true;
}
