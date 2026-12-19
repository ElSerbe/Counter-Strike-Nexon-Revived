// ---------------------------------------------------------------- "hold this position" remembered from round to round
// A bot told to hold a position goes back to it every round, until it gets another order. An order ends when the bot and
// whoever gave it stop being on one team (OrderTeamCheck, issue #227: an infected bot stayed on its spot as a zombie), so
// in the zombie modes the first infection ended every "hold": the next round nobody went back. The spot is kept now, and
// the order comes back once both are again what they were when it was given: alive, on one team, humans (or zombies).
// The modes where the sides swap (or have their own half of the map) also need the bot on the same side as then.
static const int HO_ZOMBIE = 0x2166; // player: is a zombie (every zombie mode)

static int GameMode();
static bool Readable(const void* p, size_t n);

static bool HoZombie(void* e)
{
    unsigned char* p = (unsigned char*)PrivateOf(e);
    return p && Readable(p + HO_ZOMBIE, 1) && p[HO_ZOMBIE];
}

// an order was just given to this bot
static void HoldGiven(void* bot, BotState& st)
{
    st.holdKept = false;
    st.orderTeam = TeamOf(bot);
    st.orderZombie = HoZombie(bot);
}

// the order ends: a "hold" is kept for later
static void HoldEnds(BotState& st)
{
    st.holdKept = st.order == ORDER_HOLD;
}

// whoever gave a "hold" gave another order: the bots it can't reach now (zombies, say) don't go back to the old spot either
static void HoldForget(void* by)
{
    for (auto& b : g_bots)
        if (b.edict && b.holdKept && b.commander == by)
            b.holdKept = false;
}

static void HoldComesBack(void* bot, BotState& st)
{
    if (!st.holdKept || st.ordered || !st.commander || !IsHuman(st.commander) || !Alive(bot) || !Alive(st.commander))
        return;
    int team = TeamOf(bot), mode = GameMode();
    if (TeamOf(st.commander) != team || HoZombie(bot) != st.orderZombie || HoZombie(st.commander) != st.orderZombie)
        return;
    if (mode >= 0 && mode <= 7 && team != st.orderTeam)
        return;
    st.holdKept = false;
    st.ordered = true;
    st.order = ORDER_HOLD;
    st.path.clear();
    static int reports = 0;
    if (reports++ < 60)
        Log("order: '%s' goes back to hold its position (%.0f %.0f %.0f)", String(F<int>(Vars(bot), EV_NETNAME)), st.holdSpot.x,
            st.holdSpot.y, st.holdSpot.z);
}
