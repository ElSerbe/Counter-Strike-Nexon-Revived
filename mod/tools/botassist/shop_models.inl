// What the character of the inventory, the shop and the Season Pass holds, for weapons with no model of their own for it (#369).
// GameUI looks for models/shop/s_weapon/s_<weapon>.mdl. The guns of the seasons from 2023 on, and the "Zombie Hero" ones, never had
// one: the character stood with empty hands. They're drawn with the gun they're a version of. And in the Season Pass the character
// comes dressed in the player's own weapons first: over a pistol (holstered) or a knife (no shop model at all), what was in its
// hands was the player's own rifle, and it looked as if that were the prize. There the rifle is put away, and a knife is in the hand.
static const DWORD GAMEUI_HOLSTER = 0x10612f80, GAMEUI_HANDS = 0x106130b0, GAMEUI_SEASON_VIEW = 0x1034d010, GAMEUI_STAND = 0x10613010;
static const int SHOP_HANDS = 0x160, SHOP_HOLSTER = 0x1e0; // the view's own copies of the models' names (empty: none)
typedef void(__fastcall* ShopHoldFn)(char* view, void*, const char* model);
typedef void(__fastcall* ShopStandFn)(char* view, void*, int sequence, int gait, int at);
static ShopHoldFn g_shopHolster, g_shopHands;
typedef void(__fastcall* SeasonViewFn)(char* panel, void*, int* prize);
static SeasonViewFn g_seasonView;

// "y24s1crow1", "19s1m950", "skull4zhc": the gun it's a version of ("" when it's none's)
static std::string ShopPlainName(const std::string& id)
{
    auto digit = [&](size_t i) { return i < id.size() && id[i] >= '0' && id[i] <= '9'; };
    size_t i = !id.empty() && (id[0] == 'y' || id[0] == 'Y') ? 1 : 0;
    std::string plain = id;
    if (digit(i) && digit(i + 1) && i + 2 < id.size() && (id[i + 2] == 's' || id[i + 2] == 'S') && digit(i + 3) && i + 4 < id.size())
        plain = id.substr(i + 4);
    if (plain.size() > 3 && !_stricmp(plain.c_str() + plain.size() - 3, "zhc"))
        plain.resize(plain.size() - 3);
    return plain == id ? "" : plain;
}

static void ShopHold(ShopHoldFn own, char* view, int name, const char* model)
{
    own(view, nullptr, model);
    if (view[name] || !model)
        return;
    std::string path = model;
    size_t at = path.rfind("/s_"), end = path.rfind(".mdl");
    if (at == std::string::npos || end == std::string::npos || end <= at + 3)
        return;
    std::string plain = ShopPlainName(path.substr(at + 3, end - at - 3));
    if (!plain.empty())
        own(view, nullptr, (path.substr(0, at + 3) + plain + ".mdl").c_str());
}

static void __fastcall HookedShopHolster(char* view, void*, const char* model)
{
    ShopHold(g_shopHolster, view, SHOP_HOLSTER, model);
}

static void __fastcall HookedShopHands(char* view, void*, const char* model)
{
    ShopHold(g_shopHands, view, SHOP_HANDS, model);
}

static void __fastcall HookedSeasonView(char* panel, void*, int* prize)
{
    g_seasonView(panel, nullptr, prize);
    char* view = *(char**)(panel + 0x140);
    int weapon, category;
    if (!view || !prize || !ShopItem(*prize, weapon, category) || (category != 1 && category != 11))
        return;
    view[SHOP_HANDS] = 0;
    if (category == 11)
    {
        view[SHOP_HOLSTER] = 0;
        std::string id = ShopItemName(*prize), plain = ShopPlainName(id);
        g_shopHands(view, nullptr, ("models/p_" + id + ".mdl").c_str());
        if (!view[SHOP_HANDS] && !plain.empty())
            g_shopHands(view, nullptr, ("models/p_" + plain + ".mdl").c_str());
    }
    ((ShopStandFn)(GAMEUI_STAND + g_shopPoseDelta))(view, nullptr, 0, 1, 1);
}

// The Season Pass' arrows to the other seasons. The game shows them once the running season's last rank is reached (or that of the
// past one looked at); in ours the past seasons can always be bought. They came the first time only because no numbers had arrived
// yet (0 of 0 ranks), and from a past season there was no way back.
static void OpenPastSeasons()
{
    struct { DWORD at; unsigned char was[2], now[2]; } sites[] = {
        { 0x10339557, { 0x74, 0x5b }, { 0x90, 0x90 } }, // the window opens: asks for the list of seasons
        { 0x1033b7a4, { 0x75, 0x10 }, { 0xeb, 0x10 } }, // the arrows
    };
    for (auto& s : sites)
        if (!Readable((void*)(s.at + g_shopPoseDelta), 2) || memcmp((void*)(s.at + g_shopPoseDelta), s.was, 2))
        {
            Log("GameUI: the Season Pass' arrows (%08lx): unexpected code, left as they are", s.at);
            return;
        }
    for (auto& s : sites)
    {
        void* site = (void*)(s.at + g_shopPoseDelta);
        DWORD old;
        if (!VirtualProtect(site, 2, PAGE_EXECUTE_READWRITE, &old))
            return;
        memcpy(site, s.now, 2);
        VirtualProtect(site, 2, old, &old);
        FlushInstructionCache(GetCurrentProcess(), site, 2);
    }
}

static void HookShopModels()
{
    OpenPastSeasons();
    static const unsigned char code[] = { 0x55, 0x8b, 0xec, 0x53, 0x56 }, codeSeason[] = { 0x55, 0x8b, 0xec, 0x6a, 0xff };
    auto hook = [](DWORD at, const unsigned char* bytes, void* to) -> void* {
        unsigned char* fn = (unsigned char*)(at + g_shopPoseDelta);
        void* own = Readable(fn, 5) && !memcmp(fn, bytes, 5) ? DetourCdecl(fn, 5, to) : nullptr;
        if (!own)
            Log("GameUI: the models the character holds (%08lx): NOT hooked", at);
        return own;
    };
    g_shopHolster = (ShopHoldFn)hook(GAMEUI_HOLSTER, code, (void*)HookedShopHolster);
    g_shopHands = (ShopHoldFn)hook(GAMEUI_HANDS, code, (void*)HookedShopHands);
    g_seasonView = g_shopHands ? (SeasonViewFn)hook(GAMEUI_SEASON_VIEW, codeSeason, (void*)HookedSeasonView) : nullptr;
}
