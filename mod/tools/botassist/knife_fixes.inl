// Shared server weapon animation entry point.
static const DWORD MP_SEND_WEAPON_ANIM = 0x1152d030;
static const DWORD MP_KNIFE_STUB_DEPLOY = 0x106581d0;
static const int EV_VIEWMODEL = 0xcc, EV_WEAPONANIM = 0x248;

static unsigned char* CustomActiveItem(unsigned char* player)
{
    return player && Readable(player + PLAYER_ACTIVE_ITEM, 8) ? ItemHandle(player + PLAYER_ACTIVE_ITEM) : nullptr;
}
typedef void(__fastcall* SendWeaponAnimFn)(void*, void*, int, int);
static SendWeaponAnimFn g_sendWeaponAnim;

static void InitKnifeAnimations(DWORD delta)
{
    auto code = (unsigned char*)(MP_SEND_WEAPON_ANIM + delta);
    static const unsigned char expected[] = {0x55, 0x8b, 0xec, 0x83, 0x7d, 0x0c, 0x00};
    if (Readable(code, sizeof(expected)) && !memcmp(code, expected, sizeof(expected)))
        g_sendWeaponAnim = (SendWeaponAnimFn)code;
}
