// botassist: Zombie Shelter, the people who die. Included by modes/zombie_shelter.inl before ShelterRespawnBots.
//
// The rules bring a dead player back from their own death think (0x1083f450): dead flag 2 until the wait is over (50 s at
// most), then 3 and the command "respawn" said for them. Two things kept people dead for good:
//     * the build menu open when they died (the buy menu, player +0xe10 14: building or upgrading the shelter) blocks it. It's
//       closed 3 s after the death (reports 2026-11-23/25: "I died while upgrading the shelter and couldn't respawn";
//       meanwhile that menu kept placing blueprints for the dead player's camera).
//     * the "respawn" refused, which the rules say only once (#362: "respawn timer ended, but I couldn't respawn"; the cause
//       and its fix are in command_mark.inl). The bots have been brought back by us since 2026-11-11 when a minute has gone
//       by; people get the same now, whatever the reason, and the log says in which state the game had left them.
struct ShPersonDead
{
    float since = 0, lastTry = 0, nextLog = 0;
    int tries = 0;
};
static std::map<void*, ShPersonDead> g_shPeopleDead;
static const float SH_PERSON_WAIT = 56.0f; // the game's own wait is 50 s at most, and the bots' minute

static void ShPersonLog(void* e, unsigned char* p, unsigned char* rules, float dead, const char* what)
{
    static int reports = 0;
    if (reports++ >= 120)
        return;
    bool deathThink = *(DWORD*)(p + 0x4c) == MP_PLAYER_DEATH_THINK + g_mpDelta;
    Log("Shelter: player '%s' %.0f s after dying: %s (dead flag %d, joining %d, menu %d, its death over %d, death think %s, "
        "next think in %.1f, day %d%s, team %d)",
        ShBotName(e).c_str(), dead, what, F<int>(Vars(e), EV_DEADFLAG), *(int*)(p + 0xcc0), *(int*)(p + 0xe10), *(int*)(p + 0xc4),
        deathThink ? "on" : "off", F<float>(Vars(e), 0x114) - Now(), ShDay(rules), ShNight(rules) ? " night" : "", TeamOf(e));
}

static void ShelterRespawnPeople(unsigned char* rules, float now)
{
    std::set<void*> seen;
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        unsigned char* v = Vars(e);
        int flags = F<int>(v, EV_FLAGS);
        if (!(flags & FL_CLIENT) || (flags & FL_FAKECLIENT) || F<int>(v, EV_DEADFLAG) == 0)
            return;
        unsigned char* p = (unsigned char*)PrivateOf(e);
        int team = TeamOf(e);
        if (!p || team < 1 || team > 2 || !Readable(p + 0xf74, 4))
            return;
        if (*(int*)(p + 0xcc0) != 0 && !g_shPeopleDead.count(e))
            return; // still at the menus: hasn't come in yet
        seen.insert(e);
        ShPersonDead& d = g_shPeopleDead[e];
        if (d.since == 0 || now < d.since)
        {
            d = ShPersonDead();
            d.since = now;
            d.nextLog = now + 5.0f;
        }
        float dead = now - d.since;
        if (dead >= 3.0f && *(int*)(p + 0xe10) == 14)
        {
            *(int*)(p + 0xe10) = 0;
            Log("Shelter: player '%s' died with the build menu open: closed, so they can respawn", ShBotName(e).c_str());
        }
        if (now >= d.nextLog)
        {
            d.nextLog = now + 20.0f;
            ShPersonLog(e, p, rules, dead, "waiting");
        }
        if (dead < SH_PERSON_WAIT || now - d.lastTry < 2.0f || *(int*)(p + 0xcc0) != 0)
            return;
        d.lastTry = now;
        ShPersonLog(e, p, rules, dead, "the game doesn't bring them back, so botassist does");
        // first the game's own end of the wait (it also takes the "dead" screen off), then the respawn itself
        if (d.tries++ % 2 == 0)
        {
            *(int*)(p + 0xe10) = 0;
            F<int>(v, EV_DEADFLAG) = 3;
            CallPlayerDeathThink(p);
        }
        if (F<int>(v, EV_DEADFLAG) != 0)
            Z4Respawn(e);
        ShPersonLog(e, p, rules, dead, F<int>(v, EV_DEADFLAG) == 0 ? "back" : "still dead");
    });
    for (auto it = g_shPeopleDead.begin(); it != g_shPeopleDead.end();)
        it = seen.count(it->first) ? std::next(it) : g_shPeopleDead.erase(it);
}
