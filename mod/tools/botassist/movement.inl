// ---------------------------------------------------------------- how people move in the room (Extra Settings > Moving)
// Two things every server of Counter-Strike 1.6 could have, as options of the room (off unless it turns them on), for the people
// only. They work by themselves in every mode, zombies too; where a mode moves its players some other way (movetype) nothing is done.
//  - parachute: whoever falls with USE held comes down slowly, and lands unhurt.
//  - autoJump: with JUMP held, another jump each time they touch the ground, and without getting tired. The engine jumps when the
//    button is new (pev oldbuttons), and jumps lower while pev fuser2 lasts. Done here for whoever's game doesn't have
//    jump_rules.inl, which does it on the screen too.
//  - noFallDamage (studio_player.inl) is in the same card.
static const int MV_OLDBUTTONS = 0x26c, MV_FUSER2 = 0x288, MV_IN_JUMP = 2, MV_IN_USE = 32, MV_WALK = 3, MV_ONGROUND = 0x200;
static const float MV_PARACHUTE = -110.0f; // how fast they come down (without it, up to -2000)

static void MovementFrame()
{
    static int level = -1;
    static unsigned told = 0;
    if (!g_roomOpts.parachute && !g_roomOpts.autoJump)
        return;
    if (level != g_nav.level)
    {
        level = g_nav.level;
        told = 0;
        static int reports = 0;
        if (reports++ < 40)
            Log("movement: parachute %s, jumps in a row %s", g_roomOpts.parachute ? "on" : "off", g_roomOpts.autoJump ? "on" : "off");
    }
    for (int i = 1; i < DC_PLAYERS; i++)
    {
        void* e = DcEdict(i);
        if (!e || !IsHuman(e) || !Alive(e))
            continue;
        unsigned char* v = (unsigned char*)Vars(e);
        if (F<int>(v, EV_MOVETYPE) != MV_WALK)
            continue;
        int buttons = F<int>(v, CW_EV_BUTTON);
        bool ground = (F<int>(v, EV_FLAGS) & MV_ONGROUND) != 0;
        if (g_roomOpts.autoJump && ground && (buttons & MV_IN_JUMP))
        {
            F<int>(v, MV_OLDBUTTONS) &= ~MV_IN_JUMP;
            F<float>(v, MV_FUSER2) = 0;
        }
        float& fall = F<float>(v, EV_VELOCITY + 8);
        if (g_roomOpts.parachute && !ground && (buttons & MV_IN_USE) && fall < MV_PARACHUTE)
            fall = (std::min)(MV_PARACHUTE, fall + 90.0f); // (it opens: a fall doesn't stop dead)
        if (!(told >> i & 1))
        {
            told |= 1u << i;
            DcChat(e, std::string("[Room] ") + (g_roomOpts.parachute ? "Hold USE while you fall: a parachute. " : "") + (g_roomOpts.autoJump ? "Hold JUMP to keep jumping." : ""));
        }
    }
}

static void SafeMovementFrame()
{
    __try
    {
        MovementFrame();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        static int reports = 0;
        if (reports++ < 3)
            Log("movement: an error in the frame");
    }
}
