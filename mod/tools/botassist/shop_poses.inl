// How the character of the inventory and the shop holds each weapon (#347). GameUI has a table of it (resource/
// shop_weapon_animation*.csv, one for each kind of body, read once) that doesn't have Nexon's last guns nor the mods'. Without a row
// the character was left as it held the gun before (0x10613340): an AK by the M249's handle, a machine gun as a shotgun. Now such a
// gun is held as another with its same in-game number (the one it's made from), or as the ordinary one of its kind. (Pistols have
// no row either, and need none: they're drawn in their holster.) The special weapons (6) go only by their number: the Demonic Viper
// is held as the Frost Viper it's made from, and those of no other's number are left as the game has them.
static const DWORD GAMEUI_POSE = 0x10612040, GAMEUI_GAME = 0x10b844c8;
typedef void*(__cdecl* ShopPoseFn)(int character, int item);
static ShopPoseFn g_shopPose;
static DWORD g_shopPoseDelta;

static bool ShopItem(int item, int& weapon, int& category)
{
    typedef void*(__cdecl * GetFn)();
    typedef void*(__fastcall * ItemFn)(void*, void*, int);
    typedef int(__fastcall * NumFn)(void*, void*);
    char* game = *(char**)(GAMEUI_GAME + g_shopPoseDelta);
    void* items = game ? (*(GetFn*)(game + 600))() : nullptr;
    void* it = items ? (*(ItemFn*)(*(char**)items + 0xc))(items, nullptr, item) : nullptr;
    if (!it)
        return false;
    weapon = (*(NumFn*)(*(char**)it + 0x30))(it, nullptr);
    category = (*(NumFn*)(*(char**)it + 0x44))(it, nullptr);
    return true;
}

static void* __cdecl HookedShopPose(int character, int item)
{
    void* row = g_shopPose(character, item);
    int weapon, category;
    if (row || item <= 0 || !ShopItem(item, weapon, category) || category < 2 || category > 6)
        return row;
    static std::map<int, int> like; // the first item of each in-game number that has a row
    if (like.empty())
        for (int i = 1, w, c; i < 10000; i++)
            if (g_shopPose(character, i) && ShopItem(i, w, c) && w > 0)
                like.emplace(w, i);
    auto same = like.find(weapon);
    if (same != like.end())
        row = g_shopPose(character, same->second);
    static const int usual[] = { 0, 0, 7, 10, 21, 14 }; // a shotgun, a submachine gun, a rifle, a machine gun
    return row || category > 5 ? row : g_shopPose(character, usual[category]);
}

static void HookShopPoses(HMODULE gameUi)
{
    g_shopPoseDelta = (DWORD)gameUi - 0x10000000;
    unsigned char* fn = (unsigned char*)(GAMEUI_POSE + g_shopPoseDelta);
    static const unsigned char code[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x0c, 0x8d, 0x45, 0x08, 0xb9 };
    if (Readable(fn, sizeof(code)) && !memcmp(fn, code, sizeof(code)))
        g_shopPose = (ShopPoseFn)DetourCdecl(fn, 6, (void*)HookedShopPose);
    if (!g_shopPose)
        Log("GameUI: how the character holds each weapon: NOT hooked");
}
