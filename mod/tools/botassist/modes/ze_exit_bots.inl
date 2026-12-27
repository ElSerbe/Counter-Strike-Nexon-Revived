// botassist: the exit of Zombie Escape, used by an AI player. Included by zombie_escape.inl.
//
// The vehicle's button ends in the ze_exit's use (CZBEExit::ExitUse 0x1145c560), a few seconds later: whoever is inside its
// box has escaped, the others die, and the humans win. But the game only listens when who pressed the button counts as a
// player (Classify, vfunc 0x30, == 2), and its AI players count as 15 (CCSBot 0x107f8c40). So when one of them pressed the
// last button the vehicle left, nobody had escaped, and the zombies won when the time was up: on every map. Seen with eight
// humans aboard in Blood Castle (#361). An AI player's press does here what a person's does.
static const DWORD MP_ZE_EXIT_USE = 0x1145c560;    // __thiscall (exit, activator, caller, type, value)
static const DWORD MP_ZE_EXIT_ESCAPE = 0x1145d090; // void __cdecl (absmin x y z, absmax x y z): who's inside has escaped
static const DWORD ZE_SHARE = 0x121d3ec4;          // the shared state: +0x27c a round is on, +0x309 it's over
static const int ZE_PLAYER_CLASS = 2, ZE_BOT_CLASS = 15;

typedef void(__fastcall* ZeExitUseFn)(unsigned char* exit, void*, unsigned char* activator, void* caller, int type, float value);
static ZeExitUseFn g_zeExitUse;

static void __fastcall HookedZeExitUse(unsigned char* exit, void* edx, unsigned char* activator, void* caller, int type, float value)
{
    __try
    {
        void** vt = activator ? *(void***)activator : nullptr;
        unsigned char* share = *(unsigned char**)(ZE_SHARE + g_mpDelta);
        // (0xa8: is it somebody's body; +0x6c the team, 2 the humans)
        if (vt && share && share[0x27c] && !share[0x309] && ((int(__thiscall*)(void*))vt[0x30 / 4])(activator) != ZE_PLAYER_CLASS &&
            ((int(__thiscall*)(void*))vt[0xa8 / 4])(activator) && *(int*)(activator + 0x6c) == 2)
        {
            const float* box = (const float*)(*(unsigned char**)(exit + 8) + 0xd4); // its pev's absmin and absmax
            *(void**)(exit + 0x50) = nullptr;                                       // no more touches, like the game's
            Log("ZE: the vehicle leaves: an AI player pressed its button, whoever is aboard has escaped");
            ((void(__cdecl*)(float, float, float, float, float, float))(MP_ZE_EXIT_ESCAPE + g_mpDelta))(box[0], box[1], box[2], box[3], box[4], box[5]);
            return;
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        Log("ZE: the exit's use failed (0x%08lx)", GetExceptionCode());
        return;
    }
    g_zeExitUse(exit, edx, activator, caller, type, value);
}

static void HookZeExit()
{
    static bool done = false;
    if (done)
        return;
    done = true;
    // push ebp; mov ebp, esp; mov eax, [0x121d3ec4]
    unsigned char code[] = { 0x55, 0x8b, 0xec, 0xa1, 0, 0, 0, 0 };
    *(DWORD*)(code + 4) = ZE_SHARE + g_mpDelta;
    g_zeExitUse = (ZeExitUseFn)DetourChecked(MP_ZE_EXIT_USE, code, sizeof(code), (void*)&HookedZeExitUse, "Zombie Escape's exit");
}
