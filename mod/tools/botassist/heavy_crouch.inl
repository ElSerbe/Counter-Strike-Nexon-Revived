// ---------------------------------------------------------------- crouching with a gun too heavy to walk with
// The game's ground takes 300 units/s off a slow body each second (sv_friction 4 x sv_stopspeed 75) and a crouched one gains 5 x a third
// of its weapon's speed: with a weapon of 180 or less (the M134, 160) that's less than what it loses, so it creeps at 10 units/s. In
// Hitchhiking's truck an AI player with the M134 spent the whole round in a passage of 100 units the others crossed in two seconds
// (2026-12-27). A person takes the knife out for it; now they do as well, in every mode, and take the gun back on the other side.
static const float HC_WEIGHT = 181.0f, HC_CREEPS = 30.0f, HC_AFTER = 0.6f, HC_KEEP = 1.0f, HC_AGAIN = 0.5f;

struct HcBot
{
    float slowSince = 0, firedAt = -100, until = 0, nextTry = 0;
    bool ours = false; // the knife is out for this
};
static std::map<void*, HcBot> g_hc;

static bool HcKnifeInHand(void* bot)
{
    unsigned char* p = (unsigned char*)PrivateOf(bot);
    unsigned char* w = p && Readable(p + PLAYER_ACTIVE_ITEM, 8) ? ItemHandle(p + PLAYER_ACTIVE_ITEM) : nullptr;
    return w && w == ItemHandle(p + PLAYER_ITEMS + 16 * 3);
}

// the last thing before the move goes to the game (HookedRunPlayerMove)
static void HeavyCrouch(void* bot, float fwd, float side, unsigned short buttons, float now)
{
    unsigned char* v = Vars(bot);
    int flags = F<int>(v, EV_FLAGS);
    const bool ducks = (flags & 0x4000 /* FL_DUCKING */) != 0, wants = fwd * fwd + side * side > 50.0f * 50.0f;
    HcBot& h = g_hc[bot];
    if (h.firedAt > now || h.until > now + 5.0f) // another map
        h = HcBot();
    if (buttons & IN_ATTACK)
        h.firedAt = now;
    if (h.ours)
    {
        if (ducks && wants)
            h.until = now + HC_KEEP;
        if (now < h.until && Alive(bot))
        {
            if (now >= h.nextTry && !HcKnifeInHand(bot)) // (the game's AI has taken its gun back)
            {
                h.nextTry = now + HC_AGAIN;
                FakeCommand(bot, "weapon_knife");
            }
            return;
        }
        h.ours = false;
        if (Alive(bot) && HcKnifeInHand(bot))
            FakeCommand(bot, "slot1");
        return;
    }
    float most = F<float>(v, EV_MAXSPEED);
    V3 speed = Vec((float*)(v + EV_VELOCITY));
    if (!ducks || !(flags & 0x200 /* FL_ONGROUND */) || !wants || most < 2.0f || most > HC_WEIGHT || Len2D(speed) > HC_CREEPS ||
        now - h.firedAt < 1.0f || HcKnifeInHand(bot))
    {
        // (a hop or a turn on the way through doesn't start it again)
        if (!ducks || most > HC_WEIGHT || now - h.firedAt < 1.0f)
            h.slowSince = 0;
        return;
    }
    if (h.slowSince <= 0 || h.slowSince > now)
        h.slowSince = now;
    if (now - h.slowSince < HC_AFTER)
        return;
    h.slowSince = 0;
    h.ours = true;
    h.until = now + HC_KEEP;
    h.nextTry = now + HC_AGAIN;
    FakeCommand(bot, "weapon_knife");
    static int told = 0;
    if (told++ < 20)
    {
        V3 me = Origin(bot);
        Log("crouching: '%s' takes the knife out at (%.0f %.0f %.0f): with its gun (%.0f) it hardly moves", String(F<int>(v, EV_NETNAME)), me.x,
            me.y, me.z, most);
    }
}
