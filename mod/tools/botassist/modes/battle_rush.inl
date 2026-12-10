// botassist: Battle Rush (mode 25; rules CSOGameRulesBattleRush, vtable 0x1195efcc, made by the rules factory's case 0x19
// -> 0x1141ec90). Included by botassist.cpp after the other mode files (one translation unit).
//
// The mode: CT escort the transport (br_transport) along br_urban, TR break the restraint devices (br_shackle / br_c4zone);
// the rules give bots the br_bot_* models (0x11420670) and send superbots now and then (0x11423390). Bots are the game's
// own CCSBots, so the room's AI players play it.
//
// First test (2026-12-10): the match ended the moment it started and the bots left with it. The rules' team check
// (slot 0xf0, 0x1141f260) counts only people (player vfunc 0x21c, IsBot, skips bots): with no person on one side the other
// side wins at once (vfunc 0x20c) - the mode was made for rooms full of people. BrCountBots drops the jnz after the IsBot
// call (0x1141f2da, 75 19) so bots count too: a side ends only when nobody is on it.
static const DWORD BR_TEAM_CHECK_SKIP_BOTS = 0x1141f2da;

static void BrCountBots(DWORD delta)
{
    unsigned char* p = (unsigned char*)(BR_TEAM_CHECK_SKIP_BOTS + delta);
    if (!Readable(p, 2))
        return;
    if (p[0] == 0x90 && p[1] == 0x90)
        return;
    if (p[0] != 0x75 || p[1] != 0x19)
    {
        Log("Battle Rush: unexpected code in the team check: bots don't count for it (a side without people loses at once)");
        return;
    }
    DWORD old;
    VirtualProtect(p, 2, PAGE_EXECUTE_READWRITE, &old);
    p[0] = p[1] = 0x90;
    VirtualProtect(p, 2, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, 2);
    Log("Battle Rush: bots count in the team check (a side ends only when nobody is on it)");
}
