// ---------------------------------------------------------------- the marks bullets leave, by what they hit (#357)
// The game leaves one of five black dots, 16 pixels wide, on concrete, metal, wood and everything else. The client knows what was
// hit (the letter of the texture in sound/materials.txt: it chooses the smoke and the sound with it) when it asks for the mark
// (client.dll 0x0256c110: trace, name of the mark, letter). Ours are in spray/csnzr_holes.wad (tools/gen_bullet_holes.py draws them; the
// launcher packs it with the mods), 128 pixels wide, four of each kind, and they're drawn at the size of a real one: the engine's
// function takes a scale (hw.dll 0x02408560, the seventh number), which the game always leaves at 1. The engine loads the wads of its
// DecalFileList.txt when it starts and then every spray/*.wad, but that search doesn't look in our archive (tried, 2026-12-26): ours is
// loaded with its own function.
// The launcher's Crosshair and camera > Effects, or cl_holes 0 in the console, leaves the game's own.
static const DWORD BH_MARK = 0x0256c110, BH_EFFECTS = 0x03a83ae8, BH_EVENTS = 0x03a83aec, BH_LETTER = 0x02aaf390, // client.dll
    BH_DRAW = 0x02408560, BH_TEXTURE = 0x023e4d20;                                                                // hw.dll
static const DWORD BH_LOAD = 0x023e3690, BH_LIST = 0x031bf3dc; // hw.dll: loads a wad of marks (name, search path); all of them
static const char* BH_WAD = "spray/csnzr_holes.wad";
static const int BH_SHOOT = 0xe0, BH_INDEX = 0xdc; // in the engine's table of effects
static const int BH_SURFACE = 0x4c;                // and in the one of events: the texture between two points of what was hit
typedef void(__cdecl* BhMarkFn)(void* trace, const char* name, int letter);
typedef void(__cdecl* BhShootFn)(int mark, int entity, int model, float* at, int flags, int life);
static BhMarkFn g_bhMark = nullptr;
static float g_bhScale = 1;
static int g_bhBullet = 0; // of the shot being drawn (HookedOeFire, own_effects.inl)

// The engine has just let go of the marks it had (none, when it starts) and is opening the list of its wads: every file the game opens
// comes by here (model_aliases.inl). Ours goes in before them, which puts it at the end of the list: nobody else's number changes.
static void BhListAsked(const char* name)
{
    static const unsigned char load[] = { 0x55, 0x8b, 0xec };
    size_t len = name ? strlen(name) : 0;
    if (len < 17 || _stricmp(name + len - 17, "DecalFileList.txt"))
        return;
    DWORD hw = (DWORD)GetModuleHandleA("hw.dll");
    if (!hw)
        return;
    hw -= HW_IMAGE_BASE;
    InstallNewSprays(); // (hw.dll often wasn't there yet when Nexon's last files were mounted: their pictures were missing)
    if (*(void**)(BH_LIST + hw) || memcmp((void*)(BH_LOAD + hw), load, 3))
        return;
    if (GameFileExists(BH_WAD)) // (one that isn't there closes the game: "Couldn't find '%s'")
        ((void(__cdecl*)(const char*, const char*))(BH_LOAD + hw))(BH_WAD, "DEFAULTGAME");
}

struct BhKind
{
    char ours;   // the letter in our names
    float width; // of its picture in the world, in units (its hole is a quarter to a half of it)
};
static BhKind BhKindOf(char letter)
{
    switch (letter & ~0x20) // (a few textures have it in lower case)
    {
    case 'M': case 'V': case 'G': return { 'm', 5.0f }; // metal, ducts, gratings
    case 'W': return { 'w', 6.5f };
    case 'T': return { 't', 8.0f };
    case 'D': case 'X': return { 'd', 7.5f }; // earth, grass
    case 'P': return { 'p', 5.0f };           // computers, plastic
    case 'Y': return { 'g', 16.0f };
    case 'N': return { 'n', 7.0f };
    case 'S': return { 0, 0 }; // water
    }
    return { 'c', 6.5f };
}

// The letter the client gives is of the map's own walls only (none for a door, a crate or a window that's an entity), and of the first
// thing the bullet met when it goes through. This one is of the place of the mark. "I" and "G" are on textures of all kinds in Nexon's
// maps, and what isn't in sound/materials.txt is "C": the texture's name says it better when it can.
static int BhLetter(unsigned char* trace, int letter)
{
    const float *at = (float*)(trace + 0x14), *out = (float*)(trace + 0x20);
    float from[3], to[3];
    for (int i = 0; i < 3; i++)
    {
        from[i] = at[i] + out[i] * 2;
        to[i] = at[i] - out[i] * 4;
    }
    auto surface = (const char*(__cdecl*)(int, float*, float*))*(void**)(*(unsigned char**)(BH_EVENTS + g_vcClient) + BH_SURFACE);
    const char* texture = surface(*(int*)(trace + 0x30), from, to);
    if (!texture || !*texture)
        return letter;
    char name[32];
    strncpy_s(name, texture, _TRUNCATE);
    char* n = name;
    if ((*n == '-' || *n == '+') && n[1]) // (one of several that change)
        n += 2;
    if (*n == '{' || *n == '!' || *n == '~' || *n == ' ')
        n++;
    n[strnlen(n, 16)] = 0;
    int found = ((char(__cdecl*)(const char*))(BH_LETTER + g_vcClient))(n);
    int kind = found & ~0x20;
    if (kind != 'C' && kind != 'I' && kind != 'G')
        return found;
    _strlwr_s(name);
    static const struct { const char* part; char letter; } PARTS[] = {
        { "wood", 'W' }, { "plank", 'W' }, { "metal", 'M' }, { "matal", 'M' }, { "steel", 'M' }, { "iron", 'M' }, { "container", 'M' }, { "glass", 'Y' }, { "window", 'Y' },
        { "grass", 'X' }, { "dirt", 'D' }, { "mud", 'D' }, { "sand", 'D' }, { "snow", 'N' }, { "tile", 'T' }, { "wall", 'C' }, { "ground", 'C' }, { "plaster", 'C' },
    };
    for (auto& p : PARTS)
        if (strstr(n, p.part))
            return p.letter;
    return kind == 'G' ? 'M' : 'C';
}

static float BhBullet(int bullet) // how big a hole each calibre makes (the numbers are Counter-Strike's: Bullet, weapons.h)
{
    switch (bullet)
    {
    case 1: case 15: return 0.85f;  // 9 mm, .357 SIG
    case 4: return 0.65f;           // each pellet of a shotgun
    case 10: return 1.45f;          // .338
    case 11: return 1.15f;          // 7.62
    case 13: return 1.2f;           // .50 AE
    case 14: return 0.75f;          // 5.7
    }
    return 1;
}

static void __cdecl BhShoot(int mark, int entity, int model, float* at, int flags, int life)
{
    DWORD hw = (DWORD)GetModuleHandleA("hw.dll") - HW_IMAGE_BASE;
    void* texture = ((void*(__cdecl*)(int))(BH_TEXTURE + hw))(mark);
    ((void(__cdecl*)(void*, int, int, int, float*, int, float, int))(BH_DRAW + hw))(texture, mark, entity, model, at, flags, g_bhScale, life);
}

static void __cdecl HookedBhMark(void* trace, const char* name, int letter)
{
    if (Vc().holes < 1 || !name || (strncmp(name, "{shot", 5) && strncmp(name, "{break", 6) && strncmp(name, "{bproof", 7)))
        return g_bhMark(trace, name, letter);
    letter = BhLetter((unsigned char*)trace, letter);
    BhKind kind = name[1] == 's' ? BhKindOf((char)letter) : BhKindOf('Y');
    if (!kind.ours)
        return g_bhMark(trace, name, letter);
    unsigned char* effects = *(unsigned char**)(BH_EFFECTS + g_vcClient);
    char ours[16];
    sprintf_s(ours, "{csnzr_%c%d", kind.ours, rand() % 4 + 1);
    // (0: a name that isn't in the list. In a match, the list is the host's: one with an older version doesn't have them)
    static int had = -1;
    int have = ((int(__cdecl*)(const char*))*(void**)(effects + BH_INDEX))(ours) > 0;
    if (have != had)
        Log("bullet holes: %s", (had = have) ? "by what's hit" : "ours aren't in this match's list: the game's");
    if (!have)
        return g_bhMark(trace, name, letter);
    g_bhScale = kind.width / 128 * BhBullet(g_bhBullet) * (0.8f + 0.4f * (rand() % 1000) / 1000.0f);
    void** shoot = (void**)(effects + BH_SHOOT);
    void* was = *shoot;
    *shoot = (void*)BhShoot;
    g_bhMark(trace, ours, letter);
    *shoot = was;
}

static void InstallBulletHoles()
{
    static const unsigned char mark[] = { 0x55, 0x8b, 0xec, 0x80, 0x7d, 0x10, 0x5a }, draw[] = { 0x55, 0x8b, 0xec }, texture[] = { 0x55, 0x8b, 0xec };
    unsigned char* hw = (unsigned char*)GetModuleHandleA("hw.dll");
    if (g_bhMark || !hw)
        return;
    if (memcmp(hw - HW_IMAGE_BASE + BH_DRAW, draw, 3) || memcmp(hw - HW_IMAGE_BASE + BH_TEXTURE, texture, 3) ||
        !VcHook(BH_MARK + g_vcClient, mark, sizeof(mark), 7, (void*)HookedBhMark, (void**)&g_bhMark))
        Log("bullet holes: these aren't the known DLLs: the game's own marks");
}
