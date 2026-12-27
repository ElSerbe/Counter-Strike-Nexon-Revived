// ---------------------------------------------------------------- a pistol's clicks in the log
// "You can't spam the fire, especially with pistols; it has a weird cooldown" (#345, Windows in Parallels). Here every click fires, and
// nothing in a log could say where theirs are lost. Counted for the person who hosts, with a pistol in hand and rounds in it, every
// CL_EVERY of a match in which there were enough clicks:
//   pistol: 41 clicks reached Windows' window, 41 the game, 38 shots; 3 clicks with no shot; 0.17 s between the two quickest shots
// Fewer in the game than in the window: a click shorter than a picture, or the keys. Fewer in the window than the person gave: the PC.
static const int CL_BUTTON = 0x1a4, CL_IN_ATTACK = 1, CL_CLIP = 0x160, CL_ENOUGH = 10;
static const float CL_EVERY = 30.0f, CL_ANSWER = 0.25f; // (a click's shot comes within this)

static void ClickFrame()
{
    static float since = 0, lastShot = 0, waits = 0, quickest = 99;
    static int window = 0, game = 0, shots = 0, silent = 0, clipWas = -1, reports = 0;
    static bool mouseWas = false, attackWas = false;
    static void* weaponWas = nullptr;
    float now = Now();
    if (now < since || now < lastShot) // another map
        since = now, lastShot = waits = 0, quickest = 99, window = game = shots = silent = 0;
    bool mouse = (GetKeyState(VK_LBUTTON) & 0x8000) != 0; // (what the game's window was told, not the mouse itself)
    void* me = YourEdict();
    unsigned char* p = me && F<int>(Vars(me), EV_DEADFLAG) == 0 ? (unsigned char*)PrivateOf(me) : nullptr;
    unsigned char* w = p && Readable(p + PLAYER_ACTIVE_ITEM, 8) ? ItemHandle(p + PLAYER_ACTIVE_ITEM) : nullptr;
    bool pistol = w && w == ItemHandle(p + PLAYER_ITEMS + 16 * 2) && Readable(w + CL_CLIP, 4);
    int clip = pistol ? *(int*)(w + CL_CLIP) : -1;
    bool attack = pistol && (F<int>(Vars(me), CL_BUTTON) & CL_IN_ATTACK);
    if (pistol && w == weaponWas)
    {
        window += mouse && !mouseWas && clip > 0;
        if (clip >= 0 && clip < clipWas)
        {
            shots++;
            if (lastShot > 0)
                quickest = (std::min)(quickest, now - lastShot);
            lastShot = now;
            waits = 0;
        }
        if (attack && !attackWas && clip > 0)
        {
            game++;
            if (now - lastShot > 0.02f) // (not the one that has just fired)
                waits = now;
        }
        if (waits > 0 && now - waits > CL_ANSWER)
            silent++, waits = 0;
    }
    else
        waits = 0;
    weaponWas = w, clipWas = clip, mouseWas = mouse, attackWas = attack;
    if (now - since < CL_EVERY)
        return;
    if (game >= CL_ENOUGH && reports++ < 100)
        Log("pistol: %d clicks reached the window, %d the game, %d shots; %d clicks with no shot; %.2f s between the two quickest shots", window,
            game, shots, silent, quickest);
    since = now, quickest = 99, window = game = shots = silent = 0;
}

static void SafeClickFrame()
{
    __try
    {
        ClickFrame();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        static int faults = 0;
        if (faults++ < 3)
            Log("pistol's clicks: exception 0x%08lX", GetExceptionCode());
    }
}
