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

static void* ShopItemOf(int item)
{
    typedef void*(__cdecl * GetFn)();
    typedef void*(__fastcall * ItemFn)(void*, void*, int);
    char* game = *(char**)(GAMEUI_GAME + g_shopPoseDelta);
    void* items = game ? (*(GetFn*)(game + 600))() : nullptr;
    return items ? (*(ItemFn*)(*(char**)items + 0xc))(items, nullptr, item) : nullptr;
}

static std::string ShopItemName(int item)
{
    typedef const char*(__fastcall * NameFn)(void*, void*);
    void* it = ShopItemOf(item);
    const char* name = it ? (*(NameFn*)(*(char**)it + 0x18))(it, nullptr) : nullptr;
    return name ? name : "";
}

static bool ShopItem(int item, int& weapon, int& category)
{
    typedef int(__fastcall * NumFn)(void*, void*);
    void* it = ShopItemOf(item);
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

// Which model: "models/shop/s_weapon/s_<item>.mdl", unless the in-game number has one of its own (the Frost Viper's has). A gun of ours
// goes by the number of the one it's made from, so the Demonic Vipers were seen as the blue Frost Viper (#353): its own is used when
// there is one. (0x10613340, where it puts the number's over the name it had made)
static int MiNumberOf(const std::string& id); // mod_items.inl
static const DWORD GAMEUI_SHOP_MODEL = 0x1061355b, GAMEUI_ASSIGN = 0x10136ac0;
typedef void*(__fastcall* ShopAssignFn)(void* own, void*, const char* numbers, unsigned length);

static void* __fastcall ShopModel(void* own, void*, const char* numbers, unsigned length)
{
    const char* text = *(unsigned*)((char*)own + 0x14) > 15 ? *(const char**)own : (const char*)own; // (a std::string)
    std::string path = text;
    size_t at = path.rfind("/s_"), end = path.rfind(".mdl");
    if (at != std::string::npos && end != std::string::npos && end > at + 3 && MiNumberOf(path.substr(at + 3, end - at - 3)) > 0 && GameFileExists(path.c_str()))
        return own;
    return ((ShopAssignFn)(GAMEUI_ASSIGN + g_shopPoseDelta))(own, nullptr, numbers, length);
}

static void HookShopModel()
{
    unsigned char* at = (unsigned char*)(GAMEUI_SHOP_MODEL + g_shopPoseDelta);
    DWORD old;
    if (!Readable(at, 5) || *at != 0xe8 || *(DWORD*)(at + 1) != GAMEUI_ASSIGN - (GAMEUI_SHOP_MODEL + 5) || !VirtualProtect(at + 1, 4, PAGE_EXECUTE_READWRITE, &old))
    {
        Log("GameUI: the model the character holds: NOT hooked");
        return;
    }
    *(DWORD*)(at + 1) = (DWORD)ShopModel - (DWORD)(at + 5);
    VirtualProtect(at + 1, 4, old, &old);
    FlushInstructionCache(GetCurrentProcess(), at, 5);
}

#include "shop_models.inl" // guns with no model of their own for it, and the Season Pass's view

static void HookShopPoses(HMODULE gameUi)
{
    g_shopPoseDelta = (DWORD)gameUi - 0x10000000;
    HookShopModel();
    HookShopModels();
    unsigned char* fn = (unsigned char*)(GAMEUI_POSE + g_shopPoseDelta);
    static const unsigned char code[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x0c, 0x8d, 0x45, 0x08, 0xb9 };
    if (Readable(fn, sizeof(code)) && !memcmp(fn, code, sizeof(code)))
        g_shopPose = (ShopPoseFn)DetourCdecl(fn, 6, (void*)HookedShopPose);
    if (!g_shopPose)
        Log("GameUI: how the character holds each weapon: NOT hooked");
}
