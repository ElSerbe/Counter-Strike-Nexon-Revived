// The textures of models that share a name. The engine keeps every texture by its name and its size alone (0x023f2f70), and a model's
// go in with no more than the name they have inside it: of two models with a "01_512.BMP" of the same size, whichever loads second is
// drawn with the first one's (the AutoMag V with the AutoMag V Blank's, #380; and any mod made over one of the game's models, or over
// the same Counter-Strike 1.6 one as another). So before a model's textures go in (0x02429820: model, header, path, 0), one whose name
// and size have been seen with other pixels gets a name of its own, the same each time that model is loaded.
static const DWORD TN_MODEL_TEXTURES = 0x02429820;
static const DWORD TN_PAINT_FOLDER = 0x020e9860, TN_PAINT_EXISTS = 0x020e9980; // of a paint by its number (model +0x1f4); a picture of one
typedef void(__cdecl* TnModelFn)(void* model, unsigned char* header, const char* path, int free);
static TnModelFn g_tnModel = nullptr;
static std::unordered_map<std::string, unsigned> g_tnSeen; // name and size -> what it looks like
static int g_tnRenamed = 0;

static const char* MhLayout(const char* name); // mod_hands.inl: the hands it draws by the texture's name

// (a sample is enough: some 2,000 pixels and the colours)
static unsigned TnLook(const unsigned char* pixels, int size)
{
    unsigned h = 2166136261u;
    for (int i = 0, step = (std::max)(1, size / 2048); i < size; i += step)
        h = (h ^ pixels[i]) * 16777619u;
    for (int i = 0; i < 768; i++)
        h = (h ^ pixels[size + i]) * 16777619u;
    return h;
}

// a painted weapon's picture is looked for by the texture's name: that one stays
static bool TnPainted(void* model, const char* name)
{
    int paint = Readable((char*)model + 0x1f4, 4) ? *(int*)((char*)model + 0x1f4) : 0;
    const char* folder = nullptr;
    DWORD hw = VcDelta(GetModuleHandleA("hw.dll"));
    if (paint <= 0 || !((int(__cdecl*)(int, const char**))(TN_PAINT_FOLDER + hw))(paint, &folder) || !folder)
        return false;
    return ((unsigned char(__cdecl*)(const char*))(TN_PAINT_EXISTS + hw))((std::string(folder) + name).c_str()) == 1;
}

static void TnNames(void* model, unsigned char* header, const char* path)
{
    if (!Readable(header, 0xc0) || *(int*)header != 0x54534449) // "IDST"
        return;
    int length = *(int*)(header + 0x48), count = *(int*)(header + 0xb4), first = *(int*)(header + 0xb8);
    if (count <= 0 || count > 512 || first <= 0 || length <= 0 || first + count * 80 > length || !Readable(header, length))
        return;
    for (int i = 0; i < count; i++)
    {
        char* name = (char*)header + first + i * 80;
        int w = *(int*)(name + 68), h = *(int*)(name + 72), at = *(int*)(name + 76);
        // (with # or $ its picture is another file's, and the engine colours DM_Base and Remap by their name)
        if (!*name || strnlen(name, 64) > 63 || strchr(name, '#') || *name == '$' || !_strnicmp(name, "DM_Base", 7) || !_strnicmp(name, "Remap", 5) || MhLayout(name) ||
            w < 1 || h < 1 || w > 4096 || h > 4096 || at < 0xf4 || at > length - w * h - 768 || TnPainted(model, name))
            continue;
        std::string key = std::string(name) + "|" + std::to_string(w) + "x" + std::to_string(h);
        for (char& c : key)
            c = (char)tolower((unsigned char)c);
        unsigned look = TnLook(header + at, w * h);
        auto seen = g_tnSeen.emplace(key, look);
        if (seen.second || seen.first->second == look)
            continue;
        char own[64];
        _snprintf_s(own, sizeof(own), _TRUNCATE, "%08x_%s", look, name);
        if (g_tnRenamed++ < 40)
            Log("textures: %s has a \"%s\" that isn't the one loaded before: its own is used", path ? path : "a model", name);
        memcpy(name, own, sizeof(own));
    }
}

static void __cdecl HookedTnModel(void* model, unsigned char* header, const char* path, int free)
{
    TnNames(model, header, path);
    g_tnModel(model, header, path, free);
}

static void InstallTextureNames()
{
    static const unsigned char code[] = { 0x55, 0x8b, 0xec, 0x81, 0xec, 0x1c, 0x03, 0x00, 0x00 };
    HMODULE hw = GetModuleHandleA("hw.dll");
    if (!g_tnModel && hw && !VcHook(TN_MODEL_TEXTURES + VcDelta(hw), code, sizeof(code), 9, (void*)HookedTnModel, (void**)&g_tnModel))
        Log("textures: hw.dll isn't the expected one: two models with a texture of the same name share it");
}
