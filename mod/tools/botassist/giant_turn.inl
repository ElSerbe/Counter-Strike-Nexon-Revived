// The body of those who fly turns with their view (#346). A player's model is turned by the direction of the legs, which the match's
// server works out for those with an animation of the legs. Angra and the Comanche (Zombie Giant) have none: the client gives them
// the direction of the view (0x02a3d7e0, the giants asked by 0x02a3cb10; All Star's 0x11 and 0x14 too) and its last line writes the
// server's over it, the one they had before they became what they are, so they flew sideways or backwards. Here it's put back.
static const DWORD VC_GAIT = 0x02a3d7e0, VC_IS_GIANT = 0x02a3cb10, VC_MATCH = 0x03a83be8, VC_PLAYER_KIND = 0x03de93fc;
typedef void(__fastcall* VcGaitFn)(unsigned char* renderer, void* edx, unsigned char* state);
static VcGaitFn g_vcGait;

static bool VcFlies(int player)
{
    if (player < 1 || player > 64)
        return false;
    if (((char(__cdecl*)(int))(VC_IS_GIANT + g_vcClient))(player))
        return true;
    void* match = VcC<void*(__cdecl*)()>(VC_MATCH)();
    int kind = *(int*)(VC_PLAYER_KIND + g_vcClient + player * 0x298);
    return match && (kind == 0x11 || kind == 0x14) && (*(int(__fastcall***)(void*))match)[0x188 / 4](match) == 40;
}

static void __fastcall HookedVcGait(unsigned char* renderer, void* edx, unsigned char* state)
{
    g_vcGait(renderer, edx, state);
    unsigned char *entity = *(unsigned char**)(renderer + 0x30), *info = *(unsigned char**)(renderer + 0x38);
    if (*(int*)(state + 0xc4) == 0 && entity && info && VcFlies(*(int*)entity)) // (0xc4: the legs' animation)
        *(float*)(info + 0x2c8) = *(float*)(entity + 0xc8c);
}

static void InstallGiantTurn()
{
    static const unsigned char gait[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x10, 0x56, 0x8b, 0xf1 };
    if (!VcHook(VC_GAIT + g_vcClient, gait, sizeof(gait), 6, (void*)HookedVcGait, (void**)&g_vcGait))
        Log("flying giants: NOT hooked");
}
