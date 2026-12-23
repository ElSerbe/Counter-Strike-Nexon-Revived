// ---------------------------------------------------------------- a sprite that a model asks for and isn't there
// Models have a .json beside them that puts sprites on their textures (models/ef_x.json, "bindSpr"). hw.dll keeps each model's
// in a CTexSpriteMgr and loads them the first time the model is loaded (its third function, 0x0201aba0): for each one,
// Mod_ForName and then the sprite's number of frames, without looking at whether it was found. A missing file was a crash at
// hw.dll+0x31ac32, reading 0x200, in the middle of the match: the first shot of the Blackwater did it (2026-12-23), and any
// mod with a name misspelled would. This does the same as that function, and a sprite that isn't there is left out: the
// numbers of its sequences are changed for one that no model has, so the drawing (0x02018380) doesn't find it and the texture
// stays as it is in the model.
static const DWORD MSP_TABLE = 0x02b78694, MSP_LOAD = 0x0201aba0, MSP_FORNAME = 0x023a95e0; // hw.dll
static DWORD g_mspDelta = 0;

static void __fastcall MspLoad(unsigned char* mgr, void*, int model)
{
    // std::unordered_map: the list's end at +0xc; a node: next, previous, key, value
    unsigned char* end = *(unsigned char**)(mgr + 0xc);
    unsigned char* its = *(unsigned char**)end;
    while (its != end && *(int*)(its + 8) != model)
        its = *(unsigned char**)its;
    if (its == end)
        return;
    unsigned char* last = *(unsigned char**)(its + 0x10);
    for (unsigned char* n = *(unsigned char**)last; n != last; n = *(unsigned char**)n)
    {
        if (*(void**)(n + 0x2c))
            continue;
        const char* name = *(DWORD*)(n + 0x24) > 15 ? *(const char**)(n + 0x10) : (const char*)(n + 0x10);
        typedef unsigned char*(__cdecl* ForNameFn)(const char*, int*);
        unsigned char* sprite = ((ForNameFn)(MSP_FORNAME + g_mspDelta))(name, nullptr);
        unsigned char* data = sprite ? *(unsigned char**)(sprite + 0x200) : nullptr;
        if (data)
        {
            *(void**)(n + 0x2c) = sprite;
            *(int*)(n + 0x30) = *(int*)(data + 0xc) - 1;
            SbSpriteOf(model, *(int*)(n + 8), name); // sprite_blend.inl
            continue;
        }
        unsigned char* stop = *(unsigned char**)(n + 0x38); // its sequences
        for (unsigned char* s = *(unsigned char**)stop; s != stop; s = *(unsigned char**)s)
            *(int*)(s + 8) = 0x7fffffff;
        static int told = 0;
        if (told++ < 40)
            Log("missing sprites: %s isn't there: the model that asks for it is drawn without it (it used to close the game)", name);
    }
}

static void InstallMissingSprites()
{
    HMODULE hw = GetModuleHandleA("hw.dll");
    if (!hw)
        return;
    g_mspDelta = (DWORD)hw - HW_IMAGE_BASE;
    DWORD* slot = (DWORD*)(MSP_TABLE + g_mspDelta) + 2;
    if (!Readable(slot, 4) || *slot != MSP_LOAD + g_mspDelta)
    {
        Log("missing sprites: hw.dll isn't the known one, no guard");
        return;
    }
    DWORD old;
    VirtualProtect(slot, 4, PAGE_EXECUTE_READWRITE, &old);
    *slot = (DWORD)MspLoad;
    VirtualProtect(slot, 4, old, &old);
    Log("missing sprites: a model whose sprite isn't there no longer closes the game");
}
