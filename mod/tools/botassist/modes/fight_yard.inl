// ---------------------------------------------------------------- Fight Yard (mode 31, CSOGameRulesIceWorld, fy_iceworld)
// Team rounds, won by killing the other side. Everyone starts with a knife; 24 guns lie on the floor (maps/FY_WPNBOX_<map>.cso,
// made again each round, 0x1082d160), two rows by each side's spawn. The game's bots knew nothing of them, and the map's own
// .nav belongs to another map (nav/fy_iceworld.navtxt is ours).
// A bot runs to a gun nobody closer goes for (the better ones are worth a longer walk), then plays like in Gun Deathmatch:
// GdmMove walks it, the game's AI aims and shoots. Out of rounds, it drops its gun and looks for another. With no gun left, the
// knife at the nearest enemy.
static const int MODE_FY = 31;

// knife only: to a gun, or at an enemy. false: it has a gun (FyMove)
static bool DriveFightYard(void* bot, BotState& st, float& yaw, float& pitch, float& fwd, float& side, unsigned short& buttons)
{
    float now = Now();
    GgBot* bp = nullptr;
    if (!GgBegin(bot, st, bp, now))
        return false;
    GgBot& b = *bp;
    V3 me = Origin(bot), eye = Eye(bot);
    const char* name = String(F<int>(Vars(bot), EV_NETNAME));
    int slot = GgGun(bot);
    if (slot != b.gunSlot)
    {
        static int reports = 0;
        if (slot && reports++ < 80)
            Log("Fight Yard: bot '%s' has %s %.1f s after the start of its round", name, SlotClass(bot, slot).c_str(), now - b.bornAt);
        b.gunSlot = slot;
    }
    if (slot)
    {
        b.box = nullptr;
        GgDraw(bot, b, SlotClass(bot, slot).c_str(), now);
        return false;
    }
    GdmBot& z = g_gdmBots[bot];
    if (now >= z.retargetAt || !z.target || z.retargetAt - now > 5.0f)
    {
        z.retargetAt = now + 0.5f;
        GdmPickTarget(bot, z, me, eye, z.team);
    }
    if (z.target && (!(F<int>(Vars(z.target), EV_FLAGS) & FL_CLIENT) || !Alive(z.target)))
        z.target = nullptr;
    float d = z.target ? Len(Origin(z.target) - me) : 1e9f;
    bool seen = z.target && CanSee(bot, eye, z.target);
    GgPickBox(bot, b, me, now, 2500.0f, 1, [](void*, int) { return true; });
    GgBoxRefused(b, me, now);
    if (b.box && Len2D(Origin(b.box) - me) < 90.0f && !SlotClass(bot, GgPistol(b.boxId) ? 2 : 1).empty())
        FreeSlot(bot, GgPistol(b.boxId) ? 2 : 1); // an empty gun there: the box only goes to a free slot
    // an enemy at arm's length first, then the gun, then whoever there is
    bool knife = seen && d < 130.0f;
    if (!b.box && !z.target)
        return false;
    V3 goal = b.box && !knife ? Origin(b.box) + V3{ 0, 0, 36 } : Origin(z.target);
    if (now >= b.reportAt)
    {
        b.reportAt = now + 10.0f;
        static int reports = 0;
        if (reports++ < 60)
            Log("Fight Yard: bot '%s' (team %d) %s at %.0f u", name, z.team,
                b.box && !knife ? "goes for a gun" : "goes at an enemy with the knife", Len(goal - me));
    }
    return GgKnifeRun(bot, st, b, me, now, goal, z.target, seen, yaw, pitch, fwd, side, buttons);
}

// with a gun: Gun Deathmatch's walk
static bool FyMove(void* bot, BotState& st, float& viewYaw, bool& setView, float& fwd, float& side, unsigned short& buttons)
{
    setView = false;
    return !GgDriven(bot) && GdmMove(bot, st, viewYaw, setView, fwd, side, buttons);
}
