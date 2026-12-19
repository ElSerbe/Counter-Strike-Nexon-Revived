// Hide-Out (41), Hide-Out 2 Scenario (48) and Hideout/Gun Range (55): places to try weapons, without an objective or an end.
// Untested in game (written 2026-12-19).
// The game (mp.dll):
// - 41 and 55: the bots are the shooting range's targets. Its bot maker (0x11306660) gives every bot of these modes the
//   class CPlayRoomBot (vtable 0x1179b8a4), and their rules (0x10832980, 0x10747ec0) turn every bot that spawns into a
//   zombie. "Call bot" in the V menu ("DSBot Add <route> <zombie>") places one on one of three routes; it walks there
//   by its own code (0x1081fa70: stand, walk or run, jump, crouch, as chosen in the menu);
// - 48: ordinary bots, on the players' side. A button opens the menu that summons a scenario boss.
// Here:
// - a target is left to the game: without this it went through botassist's driving like any zombie bot (skills, bombs,
//   characters, the stuck check, emotions), which could take it off its route;
// - 41 and 55 take no room AI players: they would be zombies that stand still next to the player;
// - 48 is played as a co-op mode: the room's AI players go with the player and shoot the boss.
static const DWORD MP_PLAYROOM_BOT_VT = 0x1179b8a4;

static bool HideoutRange()
{
    int m = GameMode();
    return m == 41 || m == 55;
}

static bool HideoutBossRoom() { return GameMode() == 48; }

// one of the shooting range's targets
static bool HideoutTarget(void* e)
{
    if (!HideoutRange())
        return false;
    void* p = PrivateOf(e);
    return p && Readable(p, sizeof(DWORD)) && *(DWORD*)p == MP_PLAYROOM_BOT_VT + g_mpDelta;
}

// RoomBotQuota: an automatic bot is refused (a called one never gets here)
static bool HideoutRefusesBot(const char* which)
{
    if (!HideoutRange())
        return false;
    static int level = -1;
    if (level != g_nav.level)
    {
        level = g_nav.level;
        Log("Hide-Out: the game's own bots (%s) are refused, every bot here is a target: use the V menu's Call bot", which);
    }
    return true;
}
