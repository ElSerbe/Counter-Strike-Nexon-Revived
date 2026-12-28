// ---------------------------------------------------------------- walking through your own side (Extra Settings > Moving, passMates)
// Asked for after the event of 2026-12-27: with a full room the narrow places of a map are shut by one's own side. Off unless the
// room turns it on, or the plugin of an "Other" mode does (csnz_pass_mates 1). It's Hide and Seek's way (modes/zombie_tag.inl, its hooks): the engine gathers
// what a move collides with right after PlayerPreThink, so those who don't count aren't solid from there to PlayerPostThink, and
// the entity everybody else's game gets says the same, or its prediction would bump into them. Only moving is touched: shots, knives
// and what the AI players see find everybody as always.
//
// Two of different sides who are already inside each other (somebody infected among friends) go through each other too, until they
// part: solid, neither could move again. In Deathmatch there are no sides.
static bool g_passMates = false;

static void PassMatesFrame()
{
    g_passMates = (g_roomOpts.passMates || (g_omPlaying && g_CVarGetFloat && g_CVarGetFloat("csnz_pass_mates") != 0)) && GameMode() != 1 && GameMode() != 4;
    static int told = -1;
    if (g_passMates && told != g_nav.level)
    {
        told = g_nav.level;
        static int reports = 0;
        if (reports++ < 20)
            Log("players of one side go through each other in this match");
    }
}

static bool PmThrough(void* a, void* b)
{
    if (!g_passMates)
        return false;
    int team = TeamOf(a);
    if ((team == 1 || team == 2) && team == TeamOf(b))
        return true;
    float *a0 = (float*)(Vars(a) + EV_ABSMIN), *a1 = (float*)(Vars(a) + EV_ABSMAX), *b0 = (float*)(Vars(b) + EV_ABSMIN), *b1 = (float*)(Vars(b) + EV_ABSMAX);
    for (int i = 0; i < 3; i++)
        if (a0[i] + 3.0f > b1[i] || b0[i] + 3.0f > a1[i]) // (the boxes of the entities are a unit bigger on each side)
            return false;
    return true;
}
