// ---------------------------------------------------------------- "the best weapon it has": the Equipment's too (#373)
// Every few seconds, between fights, the game's own bot puts its best weapon in hand (mp 0x11313780): what it has in the main
// weapon's slot when that's a shotgun, a submachine gun, a rifle, a sniper rifle or a machine gun (classes 4 to 8), else its pistol.
// The Ripper, the Leviathan, the Arbalest... are of another class (9), so a bot with one of those fought with the pistol, with the
// other one full on its back (seen in Zombie Disaster Zone, 2026-12-27). What is in that slot is a main weapon, whatever its class.
typedef int(__cdecl* WeaponClassFn)(int);
static WeaponClassFn g_weaponClassOf;

static int __cdecl MainGunClass(int weapon)
{
    int c = g_weaponClassOf(weapon);
    return c >= 4 && c <= 8 ? c : 7; // (7: a rifle)
}

static void FixBestWeapon(DWORD delta)
{
    static const DWORD CLASS_OF = 0x10ab9860, CALL = 0x113138b5; // (push [edi + 0xe4], and this call)
    unsigned char* at = (unsigned char*)(CALL + delta);
    static const unsigned char push[] = { 0xff, 0xb7, 0xe4, 0, 0, 0, 0xe8 };
    if (!Readable(at - 6, 11) || memcmp(at - 6, push, sizeof(push)) || *(int*)(at + 1) != (int)(CLASS_OF - (CALL + 5)))
    {
        Log("best weapon: unexpected code, left as it is");
        return;
    }
    g_weaponClassOf = (WeaponClassFn)(CLASS_OF + delta);
    DWORD old;
    if (!VirtualProtect(at, 5, PAGE_EXECUTE_READWRITE, &old))
        return;
    *(int*)(at + 1) = (int)((DWORD)&MainGunClass - (DWORD)(at + 5));
    VirtualProtect(at, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), at, 5);
    Log("best weapon: the Equipment's main weapons count as one for the AI players");
}
