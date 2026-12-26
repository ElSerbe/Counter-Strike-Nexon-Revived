// ---------------------------------------------------------------- the new effects' black squares and solid flames
// Nexon's newest effects (sprites and the textures of effect models) were made for a newer engine, and this one's hw.dll drew
// two kinds of them wrong. Both seen in the game itself (2026-12-23):
//
// 1. A model's .json can fade a texture in and out ("fadeTex"). While it fades, CTexFadeMgr (0x02017eb0) blends it by its
//    alpha, whatever its name says; an additive one ("$0b...": black is nothing) has no alpha, so its black background was
//    seen: the Eclipse Shifter's flash at each shot, the Blackwater's rain of cannonballs, the Viper Fang's. It goes on being
//    added, with the fade as its strength: the name's fourth letter "a" is the engine's own way to say so.
// 2. Some sprites have a real alpha, with the colour whole up to their edges. Added without looking at the alpha (as every
//    explosion is, and the textures "$0b") they were solid blobs with white and coloured crumbs: the Demonic Viper's
//    explosion and ground, the Eclipse Shifter's ball of light. They are blended by their alpha, as Nexon's own table
//    (materials/common.json: "RenderMode": 4) says of the Frost Viper's black one. That table only has the old ones, and is
//    only read with Hardware Acceleration.
//
// 3. The Demonic Vipers' ray (both, "Demon Ray") has both things in one sheet: columns with a real alpha, and columns on solid
//    black, which are all black in the last frames. By its alpha it went black before it vanished (#353), and added without it
//    the first columns were blobs. It's added by its alpha: what's black adds nothing, what's see-through neither.
//
// Which sprites: the ones below, found by looking at each one's pixels (colour above its alpha where it's see-through), and
// those that a mod lists in "alphaSprites" of its mod.json.
static const DWORD SB_FADE_SLOT = 0x02b786ac, SB_FADE = 0x02017eb0, SB_SPRITE_SLOT = 0x02b786a0, SB_SPRITE = 0x02018380, // hw.dll
    SB_DRAW = 0x023ff810, SB_FLAGS = 0x03d791ac, SB_MODE = 0x03d791ad, SB_BLENDFUNC = 0x02f2ac1c;
static const char* const SB_ALPHA[] = { "ef_frostbiteex_amode", "ef_frostbiteex_bmode_exp", "ef_frostbiteex_charge", "ef_frostbiteex_lava",
    "ef_frostbiteex_shield02", "ef_frostbiteex_skill_ground", "ef_frostbiteex_v", "ef_frostbiteexle_amode",
    "ef_frostbiteexle_bmode_exp", "ef_frostbiteexle_charge", "ef_frostbiteexle_lava", "ef_frostbiteexle_shield02",
    "ef_frostbiteexle_skill_ground", "ef_frostbiteexle_v", "ef_frostbiteexcos_pelvis", "ef_radiant_v_ball",
    "ef_radiant_v_round", "ef_radiantle_v_ball", "ef_radiantle_v_round", "ef_splitbomb_hit1" };
static const char* const SB_ADDED[] = { "ef_frostbiteex_shoot_c", "ef_frostbiteexle_shoot_c" };
static DWORD g_sbDelta = 0;
static std::set<std::string> g_sbAlpha; // names without "sprites/" and ".spr", in small letters
static std::unordered_map<const void*, bool> g_sbKnown; // a sprite's model_t -> is it one of those
static std::set<int> g_sbTextures; // model's number << 8 | texture: the ones with such a sprite
static std::set<int> g_sbAddedTextures; // and those with one of SB_ADDED

static std::string SbName(const char* name)
{
    char s[72];
    const char* p = !_strnicmp(name, "sprites/", 8) || !_strnicmp(name, "sprites\\", 8) ? name + 8 : name;
    strncpy_s(s, p, _TRUNCATE);
    _strlwr_s(s);
    size_t n = strlen(s);
    if (n > 4 && !strcmp(s + n - 4, ".spr"))
        s[n - 4] = 0;
    return s;
}

static bool SbIsAlpha(const char* name)
{
    return g_sbAlpha.count(SbName(name)) != 0;
}

static bool SbIsAdded(const char* name)
{
    std::string s = SbName(name);
    for (const char* added : SB_ADDED)
        if (s == added)
            return true;
    return false;
}

static void SbAddAlpha(const std::string& name) // a mod's
{
    std::string s = name;
    for (char& c : s)
        c = (char)tolower((unsigned char)c);
    if (s.compare(0, 8, "sprites/") == 0)
        s.erase(0, 8);
    if (s.size() > 4 && s.compare(s.size() - 4, 4, ".spr") == 0)
        s.erase(s.size() - 4);
    if (!s.empty())
        g_sbAlpha.insert(s);
    g_sbKnown.clear();
}

// the name of a model's texture, in the model as it is loaded now
static char* SbTexture(int model, int index)
{
    unsigned char* header = model ? *(unsigned char**)(model + 0x200) : nullptr; // studiohdr_t
    if (!header || index < 0 || index >= *(int*)(header + 0xb4))
        return nullptr;
    char* name = (char*)(header + *(int*)(header + 0xb8) + index * 0x50);
    return name[0] == '$' ? name : nullptr;
}

using SbApplyFn = int(__fastcall*)(void* manager, void* edx, int model, int texture);

static int __fastcall SbFade(void* manager, void* edx, int model, int texture)
{
    char* mode = (char*)(SB_MODE + g_sbDelta);
    char before = *mode;
    int done = ((SbApplyFn)(SB_FADE + g_sbDelta))(manager, edx, model, texture);
    if (!(done & 0xff) || *mode != 'a' || before == 'a')
        return done;
    char* name = SbTexture(model, texture);
    if (!name || name[2] != 'b' || name[3] == '@')
        return done;
    name[3] = 'a'; // added by its alpha, which is the fade
    *(char*)(SB_FLAGS + g_sbDelta) = name[1];
    *mode = 'b';
    (*(void(__stdcall**)(unsigned, unsigned))(SB_BLENDFUNC + g_sbDelta))(0x302, 1); // GL_SRC_ALPHA, GL_ONE
    return done;
}

static int __fastcall SbSprite(void* manager, void* edx, int model, int texture)
{
    int key = model ? *(short*)(model + 0x1c8) << 8 | (texture & 0xff) : -1;
    if (model && g_sbTextures.count(key))
    {
        if (char* name = SbTexture(model, texture))
            if (name[2] == 'b' || name[2] == '0')
                name[2] = 'a';
    }
    else if (model && g_sbAddedTextures.count(key))
    {
        if (char* name = SbTexture(model, texture))
            if (name[2] == 'b' && name[3] != '@')
                name[3] = 'a';
    }
    return ((SbApplyFn)(SB_SPRITE + g_sbDelta))(manager, edx, model, texture);
}

// missing_sprites.inl, as it loads a model's sprites
static void SbSpriteOf(int model, int texture, const char* sprite)
{
    if (g_sbDelta && SbIsAlpha(sprite))
        g_sbTextures.insert(model << 8 | (texture & 0xff));
    else if (g_sbDelta && SbIsAdded(sprite))
        g_sbAddedTextures.insert(model << 8 | (texture & 0xff));
}

using SbDrawFn = void(__cdecl*)(unsigned char* entity);
static SbDrawFn g_sbDraw = nullptr;

static void __cdecl SbDraw(unsigned char* entity)
{
    int* mode = (int*)(entity + 0x328); // curstate.rendermode
    const char* model = *(const char**)(entity + 0xf9c);
    if (*mode != 5 || !model)
        return g_sbDraw(entity);
    auto it = g_sbKnown.find(model);
    if (it == g_sbKnown.end())
        it = g_sbKnown.emplace(model, SbIsAlpha(model)).first;
    if (!it->second)
        return g_sbDraw(entity);
    *mode = 4; // by its alpha
    g_sbDraw(entity);
    *mode = 5;
}

static void InstallSpriteBlend()
{
    HMODULE hw = GetModuleHandleA("hw.dll");
    if (!hw)
        return;
    DWORD delta = (DWORD)hw - HW_IMAGE_BASE;
    static const unsigned char draw[] = { 0x55, 0x8b, 0xec, 0x81, 0xec, 0x8c, 0, 0, 0 }; // push ebp; mov ebp, esp; sub esp, 0x8c
    DWORD* fade = (DWORD*)(SB_FADE_SLOT + delta), *sprite = (DWORD*)(SB_SPRITE_SLOT + delta);
    unsigned char* fn = (unsigned char*)(SB_DRAW + delta);
    if (!Readable(fade, 4) || *fade != SB_FADE + delta || *sprite != SB_SPRITE + delta || !Readable(fn, 16) || memcmp(fn, draw, sizeof(draw)))
    {
        Log("sprite blend: hw.dll isn't the known one, the new effects stay as it draws them");
        return;
    }
    for (const char* name : SB_ALPHA)
        g_sbAlpha.insert(name);
    g_sbDelta = delta;
    g_sbDraw = (SbDrawFn)DetourCdecl(fn, sizeof(draw), (void*)SbDraw);
    DWORD old;
    VirtualProtect(sprite, 16, PAGE_EXECUTE_READWRITE, &old);
    *fade = (DWORD)SbFade;
    *sprite = (DWORD)SbSprite;
    VirtualProtect(sprite, 16, old, &old);
    Log("sprite blend: textures that fade keep their black see-through, and %d sprites are blended by their alpha%s", (int)g_sbAlpha.size(),
        g_sbDraw ? "" : " (NOT the loose ones)");
}
