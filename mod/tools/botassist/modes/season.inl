// botassist: the tournament and ranked versions of other modes. Included by botassist.cpp at this point (one translation
// unit: it uses the shared helpers defined before it). They play by another mode's rules, so each one's bots are that
// mode's; this file only holds what is theirs.
//
//   35 Zombie War Tournament and 36 its overtime: Zombie War's own rules class (factory 0x11412000, cases 0x20, 0x23, 0x24)
//   43 Ranked Zombie War: CSOGameRulesSeasonZombieEx (vtable 0x117a0d34), derived from Zombie War's
//      -> ZWarMode (botassist.cpp): modes/zombie_war.inl
//   42 Ranked Original: CSOGameRulesSeasonOriginal (0x117a082c), derived from Original's
//      -> BombRoundsMode (botassist.cpp): the bots' money, the bomb to a player, waiting snipers, advanced PvP, the score
//   44 Ranked Zombie Hero: CSOGameRulesSeasonZombieHero (0x117a1314) -> HeroMode: modes/zombie_hero.inl
//
// What the ranked rules change: the match waits up to 120 s for everybody before it starts, and 42 and 43 put a player in
// the team of the matchmaking (room user vfunc 0x12c, hw.dll CGameUser +0x255) instead of the room's (vfunc 0x124, +0x254).
// Nobody is matched here: that team is 0 in every room, and their join function (rules vfunc 0x1cc) left the player at the
// team choice forever. Both now read the room's team, as Original and Zombie War do.
static void SeasonRoomTeams(DWORD delta)
{
    static const struct
    {
        DWORD at;
        const char* name;
    } sites[] = { { 0x10835f8c, "Ranked Original" }, { 0x10836368, "Ranked Zombie War" } };
    static const unsigned char matched[] = { 0x2c, 0x01, 0x00, 0x00 }, room[] = { 0x24, 0x01, 0x00, 0x00 };
    for (auto& s : sites)
    {
        unsigned char* p = (unsigned char*)(s.at + delta); // call [eax/edx + 0x12c]
        if (!Readable(p, 6) || p[0] != 0xff || (p[1] != 0x90 && p[1] != 0x92) ||
            (memcmp(p + 2, matched, 4) && memcmp(p + 2, room, 4)))
        {
            Log("%s: unexpected code at the team choice, left as it is", s.name);
            continue;
        }
        if (!memcmp(p + 2, room, 4))
            continue;
        DWORD old;
        if (!VirtualProtect(p + 2, 4, PAGE_EXECUTE_READWRITE, &old))
            continue;
        memcpy(p + 2, room, 4);
        VirtualProtect(p + 2, 4, old, &old);
        FlushInstructionCache(GetCurrentProcess(), p, 6);
        Log("%s: players join the room's team", s.name);
    }
}
