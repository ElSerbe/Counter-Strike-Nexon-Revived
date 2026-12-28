// ---------------------------------------------------------------- a crosshair on a sniper rifle of a mod ("gun": { "crosshair": true })
// client.dll draws no crosshair for the weapons whose entry has the bit 4 at +0x64: the sniper rifles (CHudAmmo::Draw, 0x02a1bb00, before
// it calls DrawCrosshair). Their HUD files do name one. A mod's rifle that is meant to be fired without its scope (Nexon's Barrett M95 High
// Elf) rides on one of them: while the HUD is drawn with it in this PC's hands, its carrier's entry is without that bit. With the scope on there's
// none, as always: that goes by how far it sees.
// Untested in game (2026-12-28).
static const DWORD UC_DRAW = 0x02a1bb00, UC_WEAPONS = 0x03a83c6c;
static const int UC_FLAGS = 0x64, UC_NO_CROSSHAIR = 4;
typedef int(__fastcall* UcDrawFn)(void* hud, void* edx, int time);
static UcDrawFn g_ucDraw;
static DWORD g_ucClient = 0;

static unsigned char* UcFlags()
{
    if (g_cgDefs.empty())
        return nullptr;
    unsigned char*(__cdecl * local)() = *(unsigned char*(__cdecl**)())(MP_LOCAL + g_ucClient);
    unsigned char* me = local ? local() : nullptr;
    int player = me && Readable(me, 4) ? *(int*)me : 0, d = player > 0 && player < 33 ? CgHeldBy(player) : -1;
    if (d < 0 || d >= (int)g_cgDefs.size() || !g_cgDefs[d].crosshair)
        return nullptr;
    unsigned char* held = *(unsigned char**)(MP_AMMO_HUD + g_ucClient + 0x1c); // the weapon the HUD shows
    int id = held && Readable(held + CL_WEAPON_ID, 4) ? *(int*)(held + CL_WEAPON_ID) : 0;
    void*(__cdecl * list)() = *(void*(__cdecl**)())(UC_WEAPONS + g_ucClient);
    void* weapons = id > 0 && list ? list() : nullptr;
    typedef unsigned char*(__fastcall * InfoFn)(void* self, void* edx, int id);
    unsigned char* info = weapons ? (*(InfoFn**)weapons)[1](weapons, nullptr, id) : nullptr;
    return info && Readable(info + UC_FLAGS, 1) ? info + UC_FLAGS : nullptr;
}
static unsigned char* SafeUcFlags()
{
    static int faults = 0;
    __try { return faults > 3 ? nullptr : UcFlags(); }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        if (!faults++)
            Log("unscoped crosshair: exception 0x%08lX (ignored)", GetExceptionCode());
        return nullptr;
    }
}

static int __fastcall HookedUcDraw(void* hud, void* edx, int time)
{
    unsigned char *flags = SafeUcFlags(), was = flags ? *flags : 0;
    if (flags)
        *flags = was & ~UC_NO_CROSSHAIR;
    int got = g_ucDraw(hud, edx, time);
    if (flags)
        *flags = was;
    return got;
}

static void InstallUnscopedCrosshair(HMODULE client)
{
    static const unsigned char code[] = { 0x55, 0x8b, 0xec, 0x6a, 0xff };
    g_ucClient = VcDelta(client);
    bool ok = g_mpDeath && VcHook(UC_DRAW + g_ucClient, code, sizeof(code), sizeof(code), (void*)HookedUcDraw, (void**)&g_ucDraw);
    Log("unscoped crosshair: %s", ok ? "ok" : "client.dll isn't the expected one: the mods' sniper rifles have none");
}
