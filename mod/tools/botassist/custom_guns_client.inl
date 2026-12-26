// ---------------------------------------------------------------- custom guns: this PC's prediction (mods)
// client.dll doesn't wait for the server to fire: it plays the shots of the weapon in hand at once, by itself. With a mod's
// gun that has its own "shot" it knows only the carrier, so it showed and sounded the carrier's bullets besides ours, also
// while reloading (user, 2026-12-20: the flamethrower fired a P90's bullets). The server's timers (custom_guns.inl,
// CgShotFrame: kept at a second) don't reach it: HUD_TxferPredictionData keeps the client's own.
// So around HUD_PostRunCmd (0x025d9b80: from, to, usercmd, runfuncs, time, seed; all of the prediction of weapons) the
// buttons of the attacks we play are taken off and the timers of the state it starts from are held, then both put back:
// the server still gets the buttons as they were pressed. Only for your own match, where the server's frame says what is
// in your hand; in somebody else's match custom_guns_guest.inl does.
// Untested in game (2026-12-20).
static const DWORD CL_POST_RUN_CMD = 0x025d9b80;
static const int CL_CMD_BUTTONS = 0x1e, CL_ST_WEAPON_ID = 0x1d8, CL_ST_NEXT_PRIMARY = 0x360, CL_ST_NEXT_SECONDARY = 0x364,
                 CL_ST_IDLE = 0x368;
typedef void (*ClPostRunCmdFn)(void* from, void* to, void* cmd, int runfuncs, double time, unsigned seed);
static ClPostRunCmdFn g_clPostRunCmd;
static int g_cgHold = 0, g_cgHoldId = 0; // 1: the left button, 2: the right one, 4: the left one, but not the reload; of the weapon with this number
static DWORD g_cgHoldAt = 0;

static void HookedClPostRunCmd(void* from, void* to, void* cmd, int runfuncs, double time, unsigned seed)
{
    int hold = g_cgHold && GetTickCount() - g_cgHoldAt < 1000 && from && to && from != to && cmd ? g_cgHold : 0;
    if (!hold || *(int*)((char*)from + CL_ST_WEAPON_ID) != g_cgHoldId)
    {
        g_clPostRunCmd(from, to, cmd, runfuncs, time, seed);
        return;
    }
    unsigned short* buttons = (unsigned short*)((char*)cmd + CL_CMD_BUTTONS);
    float* timers[3] = { (float*)((char*)from + CL_ST_NEXT_PRIMARY), (float*)((char*)from + CL_ST_NEXT_SECONDARY),
                         (float*)((char*)from + CL_ST_IDLE) };
    unsigned short pressed = *buttons;
    float was[3] = { *timers[0], *timers[1], *timers[2] };
    if (hold & 1)
    {
        *buttons &= ~(IN_ATTACK | CG_IN_RELOAD);
        *timers[0] = *timers[2] = 1.0f;
    }
    if (hold & 4)
    {
        *buttons &= ~IN_ATTACK;
        *timers[0] = 1.0f;
    }
    if (hold & 2)
    {
        *buttons &= ~CW_IN_ATTACK2;
        *timers[1] = 1.0f;
    }
    g_clPostRunCmd(from, to, cmd, runfuncs, time, seed);
    *buttons = pressed;
    for (int k = 0; k < 3; k++)
        *timers[k] = was[k];
}

static bool CgHookPrediction()
{
    static bool tried = false;
    HMODULE cl = GetModuleHandleA("client.dll");
    if (!tried && cl)
    {
        tried = true;
        static const unsigned char code[] = { 0x55, 0x8b, 0xec, 0x8d, 0x45, 0x20, 0x50 };
        IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)((unsigned char*)cl + ((IMAGE_DOS_HEADER*)cl)->e_lfanew);
        unsigned char* fn = (unsigned char*)(CL_POST_RUN_CMD + (DWORD)cl - nt->OptionalHeader.ImageBase);
        if (Readable(fn, sizeof(code)) && !memcmp(fn, code, sizeof(code)))
            g_clPostRunCmd = (ClPostRunCmdFn)DetourCdecl(fn, sizeof(code), (void*)HookedClPostRunCmd);
        Log("custom guns: %s", g_clPostRunCmd ? "this PC doesn't play their carrier's shots any more"
                                              : "client.dll isn't the expected one: their carrier's shots are seen too");
    }
    return g_clPostRunCmd != nullptr;
}

static int CgHoldOf(const CgDef& g) // which of the carrier's buttons this PC leaves alone
{
    return !g.shot[0] && !g.shot[1] ? 4 : (g.shot[0] ? 1 : 0) | (g.shot[1] || g_cgCarriers[g.carrier].group != 4 ? 2 : 0); // (a sniper rifle keeps its scope)
}

// each frame of the server: what this PC's player has in hand
static void CgClientFrame(void* you)
{
    static int told = 0;
    g_cgHold = 0;
    int i = you ? CwIndex(you) : 0, d = i ? g_cgPlayers[i].def : -1;
    if (d < 0 || d >= (int)g_cgDefs.size() || !g_cgPlayers[i].weapon)
        return;
    const CgDef& g = g_cgDefs[d];
    if (CgIsThrown(g) || (!g.shot[0] && !g.shot[1] && !CgScopeBlocked(you, g)))
        return;
    if (!CgHookPrediction())
        return;
    g_cgHoldId = *(int*)((unsigned char*)g_cgPlayers[i].weapon + CG_WPN_ID);
    g_cgHoldAt = GetTickCount();
    g_cgHold = CgHoldOf(g);
    if (told++ < 1)
        Log("custom guns: the %s in hand: held on this PC (%d, weapon %d)", g.base.name.c_str(), g_cgHold, g_cgHoldId);
}

// The game's flamethrower puts its fire at the first point of the model in your hands (its attachments, 0xc94 in the view entity). A gun
// with two barrels may have it in the other one: the Freezeburn fires its missiles from the first and the fire from the third (#353).
// "muzzle" in the flame's shot says which; while the event draws yours, that point is the first. (Other players' is drawn from
// their eyes, a little to a side, as the game does)
static const DWORD CL_FLAME = 0x0258ba50, CL_GET_VIEWMODEL = 0x03a83a6c;
static const int CL_ENT_ATTACHMENTS = 0xc94, CL_ENT_MODEL = 0xf9c;
static void(__cdecl* g_cgFlameGame)(void* args) = nullptr;
static DWORD VcDelta(HMODULE m); // view_options.inl

static int CgFlameMuzzle(unsigned char* view) // the one asked for by the gun in your hands
{
    const char* name = view && Readable(view + CL_ENT_MODEL, 4) ? *(const char**)(view + CL_ENT_MODEL) : nullptr;
    if (!name || !Readable(name, 64))
        return 0;
    for (auto& g : g_cgDefs)
        if (!_strnicmp(g.base.viewModel.c_str(), name, 63))
            for (auto& shot : g.shot)
                if (shot && shot->muzzle)
                    return shot->muzzle;
    return 0;
}

static void __cdecl CgFlame(void* args)
{
    unsigned char*(__cdecl * get)() = *(unsigned char*(__cdecl**)())(CL_GET_VIEWMODEL + VcDelta(GetModuleHandleA("client.dll")));
    unsigned char* view = get ? get() : nullptr;
    int n = CgFlameMuzzle(view);
    V3* points = n ? (V3*)(view + CL_ENT_ATTACHMENTS) : nullptr;
    V3 first = n ? points[0] : V3{};
    if (n)
        points[0] = points[n];
    g_cgFlameGame(args);
    if (n)
        points[0] = first;
}

static void CgHookFlame()
{
    static bool tried = false;
    HMODULE cl = GetModuleHandleA("client.dll");
    if (tried || !cl)
        return;
    tried = true;
    static const unsigned char code[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x68, 0x53, 0x56, 0x57 };
    unsigned char* fn = (unsigned char*)(CL_FLAME + VcDelta(cl));
    if (Readable(fn, sizeof(code)) && !memcmp(fn, code, sizeof(code)))
        g_cgFlameGame = (void(__cdecl*)(void*))DetourCdecl(fn, 6, (void*)CgFlame);
    Log("custom guns: %s", g_cgFlameGame ? "a flame can come from another barrel" : "client.dll isn't the expected one: flames come from the first barrel");
}
