// ---------------------------------------------------------------- the hands of a mod's character ("handTexture", #272)
// The first-person models of the game share a few pictures of hands, in three layouts for a man and two for a woman. The
// launcher (ModHands.cs) makes all of them from the mod's one: csnzmods/hands/<the character's model>_<layout>.png.
// hw.dll 0x020e6f40 (__thiscall, its skins' table in ecx: studio header, texture number) is asked for each texture of a model before it's drawn; it returns
// 1 when it has put another in its place, as it does with the weapon paints and the hands of the zombies' costumes. For the
// weapon in hand, a texture of hands and somebody whose "model" is one of a mod's, ours is put there.
// On the PC of whoever plays, host or guest, with nothing asked of the server. Watching somebody through their eyes, their hands.
// Before that one, 0x025ca130 is asked: the tattoos (a costume of the inventory) are pictures of hands too, and whoever had one on
// saw it over the ordinary soldier's hands instead of the character's (the Postal Dude with the tattoo 8626, 2026-12-23). It's
// told there's none while ours are to be drawn.
// Seen in the game, 2026-12-23.
static const DWORD MH_SKIN = 0x020e6f40, MH_TATTOO = 0x025ca130, MH_LOAD_IMAGE = 0x025c33a0, MH_FREE_IMAGE = 0x025c3470, MH_LOAD_TEXTURE = 0x023f2f70, MH_BIND = 0x023f2860,
                   MH_ENTITY = 0x04ba4a98 /* the one being drawn */, MH_LOCAL = 0x06209a24, MH_MAX = 0x06219a5c, MH_MODEL = 0x0621acec /* cl.players[].model */;
static const DWORD MH_OBSERVER = 0x039e6540 /* client.dll: g_iUser1, g_iUser2 */;
static const int MH_PLAYER_SIZE = 0x3d4, MH_IN_EYE = 4;
static DWORD g_mhHw = 0, g_mhClient = 0;
template <typename T> static T& MhHw(DWORD at) { return *(T*)(at + g_mhHw); }
typedef int(__fastcall* MhSkinFn)(void* skins, void* edx, unsigned char* header, int texture);
static MhSkinFn g_mhSkin;
typedef int(__cdecl* MhTattooFn)(unsigned char* header, int texture);
static MhTattooFn g_mhTattoo;

// the layout of a texture of hands; null: it isn't one of people's
static const char* MhLayout(const char* name)
{
    char n[65] = {};
    for (int i = 0; i < 64 && name[i]; i++)
        n[i] = (char)tolower((unsigned char)name[i]);
    const char* p = n;
    if (*p == '#') // (#512512: its size)
        for (p++; isdigit((unsigned char)*p); p++) {}
    if (!strncmp(p, "cso_girl_hand", 13))
        return !strncmp(p + 13, "_long", 5) ? "wl" : p[13] == '.' ? "ws" : nullptr;
    if (!strncmp(p, "cso_highq_hand", 14))
        return strstr(p + 14, "_long") ? "ml" : "ms";
    return !strcmp(p, "hand.bmp") ? "mo" : nullptr;
}

static int MhTexture(const std::string& path)
{
    if (!GameFileExists(path.c_str()))
        return 0;
    void* pixels = nullptr;
    int size = 0, w = 0, h = 0, kind = 0;
    if (!((int (*)(const char*, void**, int*, int*, int*, int*))(MH_LOAD_IMAGE + g_mhHw))(path.c_str(), &pixels, &size, &w, &h, &kind) || !pixels)
    {
        Log("mod hands: %s can't be read", path.c_str());
        return 0;
    }
    std::string name = path; // (the engine may write in it)
    int t = ((int (*)(char*, int, int, int, void*, int, int, int, int))(MH_LOAD_TEXTURE + g_mhHw))(&name[0], 5, w, h, pixels, 0, kind, 0, 0x2601);
    ((void (*)(void**))(MH_FREE_IMAGE + g_mhHw))(&pixels);
    Log("mod hands: %s is texture %d (%dx%d)", path.c_str(), t, w, h);
    return t;
}

static int MhOurs(unsigned char* header, int texture)
{
    int* drawn = MhHw<int*>(MH_ENTITY);
    void* (*viewModel)() = *(void* (**)())(VC_GET_VIEW_MODEL + g_mhClient);
    if (!header || !drawn || !viewModel || (void*)drawn != viewModel())
        return 0;
    const char* layout = MhLayout((const char*)header + *(int*)(header + 0xb8) + texture * 80);
    if (!layout)
        return 0;
    const int* observer = (const int*)(MH_OBSERVER + g_mhClient);
    int who = observer[0] == MH_IN_EYE ? observer[1] - 1 : MhHw<int>(MH_LOCAL);
    if (who < 0 || who >= MhHw<int>(MH_MAX) || who >= 64)
        return 0;
    const char* model = &MhHw<char>(MH_MODEL) + who * MH_PLAYER_SIZE;
    if (!*model || !memchr(model, 0, 64))
        return 0;
    static std::map<std::string, int> known; // 0: that one has none
    char key[80];
    sprintf_s(key, "%s_%s", model, layout);
    _strlwr_s(key);
    auto it = known.find(key);
    if (it == known.end())
    {
        if (!g_fsSelf || !g_customMounted) // (too soon to know)
            return 0;
        it = known.emplace(key, strpbrk(key, "/\\:") ? 0 : MhTexture(std::string("csnzmods/hands/") + key + ".png")).first;
    }
    return it->second;
}

static int __fastcall HookedMhSkin(void* skins, void* edx, unsigned char* header, int texture)
{
    if (int t = MhOurs(header, texture))
    {
        ((void (*)(int))(MH_BIND + g_mhHw))(t);
        return 1;
    }
    return g_mhSkin(skins, edx, header, texture); // (without the table: a crash at the first model drawn, 2026-12-23)
}

static int __cdecl HookedMhTattoo(unsigned char* header, int texture)
{
    return MhOurs(header, texture) ? 0 : g_mhTattoo(header, texture);
}

static void InstallModHands(HMODULE client)
{
    HMODULE hw = GetModuleHandleA("hw.dll");
    if (!hw || g_mhSkin)
        return;
    g_mhHw = VcDelta(hw);
    g_mhClient = VcDelta(client);
    static const unsigned char tattoo[] = { 0x55, 0x8b, 0xec, 0x56, 0x8b, 0x35 }; // (and the address it reads)
    static const unsigned char skin[] = { 0x55, 0x8b, 0xec, 0x81, 0xec, 0x0c, 0x01, 0x00, 0x00, 0xa1 }, image[] = { 0x55, 0x8b, 0xec, 0x51, 0x56, 0x8b, 0x75, 0x08 },
        free[] = { 0x55, 0x8b, 0xec, 0x8b, 0x45, 0x08, 0x85, 0xc0 }, load[] = { 0x55, 0x8b, 0xec, 0xb8, 0x34, 0x43, 0x00, 0x00 }, bind[] = { 0x55, 0x8b, 0xec, 0x8b, 0x45, 0x08, 0x56 };
    auto is = [](DWORD at, const unsigned char* code, int n) { return Readable((void*)(at + g_mhHw), n) && !memcmp((void*)(at + g_mhHw), code, n); };
    bool ok = is(MH_LOAD_IMAGE, image, sizeof(image)) && is(MH_FREE_IMAGE, free, sizeof(free)) && is(MH_LOAD_TEXTURE, load, sizeof(load)) && is(MH_BIND, bind, sizeof(bind)) &&
              VcHook(MH_SKIN + g_mhHw, skin, sizeof(skin), 9, (void*)HookedMhSkin, (void**)&g_mhSkin);
    if (ok && !VcHook(MH_TATTOO + g_mhHw, tattoo, sizeof(tattoo), 10, (void*)HookedMhTattoo, (void**)&g_mhTattoo))
        Log("mod hands: hw.dll's tattoos aren't the expected ones: they go over the mods' hands");
    Log("mod hands: %s", ok ? "ok" : "hw.dll isn't the expected one: the mods' characters have the game's hands");
}
