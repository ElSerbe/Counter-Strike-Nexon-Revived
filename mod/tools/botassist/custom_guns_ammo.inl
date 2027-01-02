// ---------------------------------------------------------------- custom guns: the second ammunition and the icons on the HUD (mods)
// An "altShot" with "rounds" carries its own ammunition. The game's HUD still has Half-Life's second ammunition, which no weapon of
// today uses: client.dll 0x02a1cc57 draws it above the bullets when the weapon's entry (0x39f1348 + 0x30c * its number) has a second
// ammo type (+0x84 above 0) and some left (+0xa4; 255 is drawn as endless), with the icon at +0xf8 (sprite) and +0xfc (left, right,
// top, bottom). The bullets' icon is the same at +0xe4 and +0xe8. So while this PC's player holds a mod's gun, its entry has the
// mod's rounds and icons, and the game's own values are back when it's put away: the carrier uses the same entry.
// The icons are the mod's pictures, made sprites by the launcher (ModItems.cs, Sprite): sprites/csnzmods/a1_<id>.spr the bullets',
// a2_<id>.spr the second ammunition's. Only on the PC hosting the match, which knows the rounds; anybody else reads them in the
// centre of the screen, as before.
// Untested in game (2026-12-22).
static const int CL_COUNT2 = 0xa4, CL_ICON1 = 0xe4, CL_ICON2 = 0xf8, CG_ICON_SIDE = 24;
static const DWORD CL_DRAW_AMMO2 = 0x02a1cc5a, CL_DRAW_ICON2 = 0x02a1ce60, CL_DRAW_ICON1 = 0x02a1cbd9;

struct CgHud
{
    int state = 0;     // 1: client.dll is the expected one, -1: it isn't
    DWORD delta = 0;
    int weapon = 0;    // whose entry is ours now
    int was[2][5] = {}, ours[2][5] = {}; // the icons: sprite and rectangle
    bool icon[2] = {};
    int type2 = 0, count2 = 0;
    bool second = false;
    int level = -1;
    std::map<std::string, int> sprites; // loaded for this map
};
static CgHud g_cgHud;

static bool CgHudReady()
{
    CgHud& h = g_cgHud;
    if (h.state)
        return h.state > 0;
    HMODULE cl = GetModuleHandleA("client.dll");
    if (!cl)
        return false;
    IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)((unsigned char*)cl + ((IMAGE_DOS_HEADER*)cl)->e_lfanew);
    h.delta = (DWORD)cl - nt->OptionalHeader.ImageBase;
    static const unsigned char ammo2[] = { 0x83, 0xb9, 0x84, 0, 0, 0, 0 }, icon2[] = { 0xff, 0xb0, 0xf8, 0, 0, 0 }, icon1[] = { 0xff, 0xb1, 0xe4, 0, 0, 0 };
    auto same = [&](DWORD at, const unsigned char* code, int n) { return Readable((void*)(at + h.delta), n) && !memcmp((void*)(at + h.delta), code, n); };
    h.state = same(CL_DRAW_AMMO2, ammo2, sizeof(ammo2)) && same(CL_DRAW_ICON2, icon2, sizeof(icon2)) && same(CL_DRAW_ICON1, icon1, sizeof(icon1)) ? 1 : -1;
    Log("custom guns: %s", h.state > 0 ? "a second ammunition and the mods' icons show on this PC's HUD" : "client.dll isn't the expected one: a second ammunition shows as text");
    return h.state > 0;
}

static int CgSprite(const std::string& name)
{
    CgHud& h = g_cgHud;
    auto it = h.sprites.find(name);
    if (it != h.sprites.end())
        return it->second;
    ClSprLoadFn load = *(ClSprLoadFn*)(CL_SPR_LOAD + h.delta);
    int got = load ? load(name.c_str()) : 0;
    Log("custom guns: icon %s: %s", name.c_str(), got > 0 ? "loaded" : "can't be loaded");
    return h.sprites[name] = got;
}

// the game's values back in the entry, where ours still are (a new map loads them all again)
static void CgHudUndo()
{
    CgHud& h = g_cgHud;
    if (h.weapon)
    {
        unsigned char* w = (unsigned char*)(CL_WEAPONS + h.delta) + h.weapon * CL_WEAPON_SIZE;
        for (int k = 0; k < 2; k++)
            if (h.icon[k] && !memcmp(w + (k ? CL_ICON2 : CL_ICON1), h.ours[k], sizeof(h.ours[k])))
                memcpy(w + (k ? CL_ICON2 : CL_ICON1), h.was[k], sizeof(h.was[k]));
        if (h.second)
        {
            *(int*)(w + CL_AMMO2) = h.type2;
            *(int*)(w + CL_COUNT2) = h.count2;
        }
    }
    h.weapon = 0;
    h.icon[0] = h.icon[1] = h.second = false;
}

// `rounds`: of the second ammunition, -1 without one
static bool CgHudShow(int weapon, const std::string icons[2], int rounds)
{
    CgHud& h = g_cgHud;
    if (weapon < 1 || weapon >= CL_WEAPONS_MAX || !CgHudReady())
        return false;
    if (h.weapon && h.weapon != weapon)
        CgHudUndo();
    unsigned char* w = (unsigned char*)(CL_WEAPONS + h.delta) + weapon * CL_WEAPON_SIZE;
    h.weapon = weapon;
    for (int k = 0; k < 2; k++)
    {
        unsigned char* at = w + (k ? CL_ICON2 : CL_ICON1);
        int sprite = icons[k].empty() ? 0 : CgSprite(icons[k]);
        if (h.icon[k] && !memcmp(at, h.ours[k], sizeof(h.ours[k])))
        {
            if (sprite > 0 && sprite == h.ours[k][0])
                continue; // there already
            memcpy(at, h.was[k], sizeof(h.was[k])); // (another gun on the same carrier)
        }
        h.icon[k] = false;
        if (sprite <= 0)
            continue;
        int ours[5] = { sprite, 0, CG_ICON_SIDE, 0, CG_ICON_SIDE };
        memcpy(h.was[k], at, sizeof(h.was[k]));
        memcpy(h.ours[k], ours, sizeof(ours));
        memcpy(at, ours, sizeof(ours));
        h.icon[k] = true;
    }
    int &type2 = *(int*)(w + CL_AMMO2), &count2 = *(int*)(w + CL_COUNT2);
    if (rounds >= 0)
    {
        if (!h.second)
            h.type2 = type2, h.count2 = count2;
        int type = *(int*)(w + CL_AMMO1);
        type2 = type > 0 ? type : 1; // (any: only whether there's one is looked at)
        count2 = (std::min)(rounds, 254);
        h.second = true;
    }
    else if (h.second)
    {
        type2 = h.type2;
        count2 = h.count2;
        h.second = false;
    }
    return true;
}

// how much ammunition a mod's gun takes besides its magazine (0: as its carrier), and how much its carrier does: the classics' is known
// (CgReadGun), and what each weapon of the game takes is in the client's entry for it, next to its kind (+0x88)
static int CgReserveOf(const CgDef& g, unsigned char* w, int& own)
{
    own = g.reserveOwn;
    if (!own && (g.reserve > 0 || g.magazines > 0))
    {
        const int weapon = *(int*)(w + CG_WPN_ID);
        if (weapon > 0 && weapon < CL_WEAPONS_MAX && CgHudReady())
            own = *(int*)((unsigned char*)(CL_WEAPONS + g_cgHud.delta) + weapon * CL_WEAPON_SIZE + 0x88);
        if (own < 1 || own > 999)
            own = g.reserve > 0 && !strcmp(g_cgCarriers[g.carrier].name, "m249") ? 200 : 0;
    }
    if (g.reserve > 0)
        return g.reserve;
    const CgTag* tag = g.magazines > 0 ? CgTagOf(CgEdict(w)) : nullptr;
    return tag ? tag->reserve : 0;
}

// each frame of the server: what this PC's player has in hand
static void CfOwnGauges(void* you); // custom_effects.inl
static float CpGrenadePart(int i);  // custom_powers.inl
static void CgHudFrame(void* you)
{
    CfOwnGauges(you);
    if (g_cgHud.level != g_nav.level) // (a new map: every entry was loaded again)
    {
        g_cgHud.level = g_nav.level;
        g_cgHud.sprites.clear();
        g_cgHud.weapon = 0;
        g_cgHud.icon[0] = g_cgHud.icon[1] = g_cgHud.second = false;
    }
    int i = you ? CwIndex(you) : 0, d = i ? g_cgPlayers[i].def : -1;
    unsigned char* w = d >= 0 && d < (int)g_cgDefs.size() ? (unsigned char*)g_cgPlayers[i].weapon : nullptr;
    const CgDef* g = w && Readable(w + CG_WPN_ID, 4) ? &g_cgDefs[d] : nullptr;
    CgTag* tag = g && CgPool(*g) ? CgTagOf(CgEdict(w)) : nullptr;
    int rounds = tag && CgPool(*g)->counter ? (std::max)(0, tag->rounds) : -1; // (a gauge that isn't ammunition has no number: the Blood Pact)
    if (g && rounds < 0 && g->recharge > 0) // a grenade that comes back: how near the next one is, in the hundred, as the game's
        rounds = (int)(CpGrenadePart(i) * 100);
    if (!g || (rounds < 0 && g->icons[0].empty() && g->icons[1].empty()))
        CgHudUndo();
    else
        CgHudShow(*(int*)(w + CG_WPN_ID), g->icons, rounds);
}

// what's left, in words: for whoever hasn't it on the HUD, and when there's nothing left
static void CgTellRounds(void* e, const CsShot& s, int left)
{
    if (!s.counter || (left > 0 && g_cgHud.state > 0 && e == YourEdict()))
        return;
    std::string t = !s.ammoName.empty() ? s.ammoName + ": " : s.type == CS_PROJECTILE && s.radius > 0 ? "Grenades: " : "Right button: ";
    ShPrint(e, (left > 0 ? t + std::to_string(left) : t + "none left").c_str());
}
