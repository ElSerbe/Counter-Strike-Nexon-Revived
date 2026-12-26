// ---------------------------------------------------------------- the engine no longer asks the graphics driver what it knows
// While it draws, the engine asks OpenGL two things over and over: "is the depth test on?" before each surface of the map (glIsEnabled,
// hw 0x0240a7d5: up to 400 times a frame) and "what's the projection matrix?" before each panel of the interface (glGetDoublev, hw
// 0x024af510: 40-160 times a frame). A driver that works in a thread of its own (NVIDIA's "threaded optimization", Mesa's glthread)
// can't answer until it has done all it was told before, so each question stops the game: 1.5-4 ms of a 12 ms frame measured on an
// RTX 2080, and 20-57 ms at once when the card is busy with something new (a texture, an explosion). With the questions and without
// them, 4 s each in turns in one match of de_dust2 (2026-12-26): 63 and 94 fps in its first seconds, 36 and 77 while things were still
// loading, 82 and 92 after that. Neither needs an answer:
//   - the first only wants the test to be on (when it's off, it turns it on): it's turned on, which waits for nobody.
//   - the second keeps the matrix to put it back when the panel ends (popMakeCurrent, hw 0x024af448: glLoadMatrixd): the card keeps it
//     itself (glPushMatrix / glPopMatrix). A panel inside another, which the engine doesn't do, is done as before.
// botassist.ini DriverQuestions=1 leaves the engine asking.
static const DWORD HW_ASK_DEPTH = 0x0240a7d5, HW_ASK_MATRIX = 0x024af510, HW_BACK_MATRIX = 0x024af448; // call dword ptr [slot], 6 bytes
static const DWORD HW_GL_ISENABLED = 0x04567910, HW_GL_ENABLE = 0x04567a2c, HW_GL_GETDOUBLEV = 0x045679b0, HW_GL_LOADMATRIXD = 0x045678d0,
                   HW_GL_PUSHMATRIX = 0x04567804, HW_GL_POPMATRIX = 0x04567818; // the engine's own table of OpenGL's functions
static const DWORD DQ_DEPTH_TEST = 0x0b71;
static bool g_dqOn = false, g_dqPushed = false, g_dqNested = false;
template <typename T> static T DqGl(DWORD slot) { return *(T*)(slot + g_mhHw); }

static unsigned char __stdcall DqIsEnabled(DWORD what)
{
    if (!g_dqOn || what != DQ_DEPTH_TEST)
        return DqGl<unsigned char(__stdcall*)(DWORD)>(HW_GL_ISENABLED)(what);
    DqGl<void(__stdcall*)(DWORD)>(HW_GL_ENABLE)(what);
    return 1;
}

static void __stdcall DqGetMatrix(DWORD what, double* to) // (the projection is the matrix being changed: glMatrixMode, just before)
{
    if (g_dqOn && !g_dqPushed)
    {
        g_dqPushed = true;
        DqGl<void(__stdcall*)()>(HW_GL_PUSHMATRIX)();
        return;
    }
    if (g_dqPushed && !g_dqNested)
    {
        g_dqNested = true;
        Log("driver questions: a panel inside another; that one is asked for as before");
    }
    DqGl<void(__stdcall*)(DWORD, double*)>(HW_GL_GETDOUBLEV)(what, to);
}

static void __stdcall DqLoadMatrix(const double* from)
{
    if (!g_dqPushed)
        return DqGl<void(__stdcall*)(const double*)>(HW_GL_LOADMATRIXD)(from);
    g_dqPushed = false;
    DqGl<void(__stdcall*)()>(HW_GL_POPMATRIX)();
}

static void* g_dqTo[3] = { (void*)DqIsEnabled, (void*)DqGetMatrix, (void*)DqLoadMatrix };
static void InstallDriverQuestions()
{
    if (!g_mhHw || GetPrivateProfileIntA("BotAssist", "DriverQuestions", 0, (std::string(g_dir) + "botassist.ini").c_str()))
        return;
    const DWORD at[3] = { HW_ASK_DEPTH, HW_ASK_MATRIX, HW_BACK_MATRIX }, slot[3] = { HW_GL_ISENABLED, HW_GL_GETDOUBLEV, HW_GL_LOADMATRIXD };
    for (int i = 0; i < 3; i++)
    {
        unsigned char* c = (unsigned char*)(at[i] + g_mhHw);
        if (!Readable(c, 6) || c[0] != 0xff || c[1] != 0x15 || *(DWORD*)(c + 2) != slot[i] + g_mhHw)
        {
            Log("driver questions: the engine isn't the one known; it goes on asking");
            return;
        }
    }
    for (int i = 0; i < 3; i++)
    {
        unsigned char* c = (unsigned char*)(at[i] + g_mhHw);
        DWORD old, mine = (DWORD)&g_dqTo[i];
        VirtualProtect(c, 6, PAGE_EXECUTE_READWRITE, &old);
        memcpy(c + 2, &mine, 4);
        VirtualProtect(c, 6, old, &old);
        FlushInstructionCache(GetCurrentProcess(), c, 6);
    }
    g_dqOn = true;
    Log("driver questions: the engine no longer waits for the graphics driver before each surface and each panel");
}
