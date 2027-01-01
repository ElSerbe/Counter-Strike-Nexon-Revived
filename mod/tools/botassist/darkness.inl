// The zombie modes in the dark (#432): the room option "Darkness" turns the map's own light down (the engine's light style 0, as the
// "Lights out" event of dice.inl does): 1 dusk, 2 night, 3 hardly anything. Everybody sees the same, guests too: the match sends it.
// From night on the human AI players carry their flashlights on, which light the ground around them; people have theirs (F). The AI
// players see as always. Zombie Darkness (29) has its own. A map that is already darker than that stays as it is.
static const char* const DK_LIGHT[4] = { nullptr, "e", "c", "b" }; // (m is the map's light as it is, a none at all; the modes go down to f by themselves as the zombies come)
static const char* g_dkWas = nullptr; // the map's own, while ours is on
static int g_dkNow = 0;

static bool DkOn()
{
    return g_dkNow != 0;
}

static void DarknessFrame()
{
    static DWORD next = 0;
    const DWORD now = GetTickCount();
    const int mode = GameMode();
    int level = g_roomOpts.darkness;
    if (mode == 29 || mode == 17 || !(ZombieMode(mode) || mode == 11 || mode == 30 || mode == 51))
        level = 0;
    if (!level && !g_dkNow)
        return;
    if ((int)(now - next) >= 0 && !g_dcLights) // (not in the middle of a blackout of the dice)
    {
        next = now + 1000;
        typedef void(__cdecl * LightFn)(int style, const char* light);
        unsigned char* hw = (unsigned char*)GetModuleHandleA("hw.dll");
        void** engine = (void**)(MP_ENGFUNCS + g_mpDelta);
        LightFn fn = Readable(engine + DC_ENG_LIGHTSTYLE, 4) ? (LightFn)engine[DC_ENG_LIGHTSTYLE] : nullptr;
        const char** style = hw ? (const char**)(hw + DC_HW_STYLES) : nullptr;
        if (!fn || !style || (unsigned char*)fn != hw + DC_HW_LIGHTSTYLE || !*style || !Readable((void*)*style, 1))
            return;
        bool ours = false;
        for (const char* l : DK_LIGHT)
            ours = ours || *style == l;
        if (!ours)
            g_dkWas = *style; // (a new map, or the mode changed it)
        const char* want = level && g_dkWas && g_dkWas[0] > DK_LIGHT[level][0] ? DK_LIGHT[level] : g_dkWas;
        if (want && *style != want)
        {
            fn(0, want);
            Log("darkness: level %d, the map's light goes from '%.8s' to '%.8s'", level, g_dkWas ? g_dkWas : "", want);
        }
        g_dkNow = level;
    }
    const bool lit = level >= 2;
    static bool was = false;
    if (!lit && !was)
        return;
    was = lit;
    for (int i = 1; i <= 32; i++)
    {
        void* e = SfEdictOf(i);
        if (!e || !PrivateOf(e) || !Vars(e) || !(F<int>(Vars(e), EV_FLAGS) & FL_FAKECLIENT))
            continue;
        int& effects = *(int*)(Vars(e) + 0x128);
        if (lit && Alive(e) && IsHuman(e))
            effects |= 8; // EF_DIMLIGHT
        else
            effects &= ~8;
    }
}
