// ---------------------------------------------------------------- textures that stay sharp in the distance (anisotropic filtering)
// The engine has a command for it, gl_anisotropic (hw.dll 0x023f0610), that only reaches the textures already loaded: with the next map, or
// the next weapon seen, they're as before, so it seemed not to work (Discord). Here what's chosen (cl_anisotropic 2 to 16, kept in
// botassist_view.txt; launcher > Crosshair and camera > Camera) is given to each texture as it comes. 0: the game's.
// hw.dll 0x051ec940: the engine's textures, 0xa0 bytes each: +0 the texture's number (low 16 bits), +0x14 whether it has smaller copies of
// itself for the distance (the ones it's any use for); 0x031bf8b8 how many
static const DWORD TF_LIST = 0x051ec940, TF_COUNT = 0x031bf8b8;
static std::vector<std::pair<int, int>> g_tfDone; // by place in the list: the texture's number and what it was given
static int g_tfLevel = -1;

static void TfApply(int want)
{
    typedef void(APIENTRY * BindFn)(unsigned, unsigned);
    typedef void(APIENTRY * ParamFn)(unsigned, unsigned, float);
    typedef void(APIENTRY * GetIntFn)(unsigned, int*);
    typedef void(APIENTRY * GetFloatFn)(unsigned, float*);
    static HMODULE gl = GetModuleHandleA("opengl32.dll");
    static BindFn bind = gl ? (BindFn)GetProcAddress(gl, "glBindTexture") : nullptr;
    static ParamFn param = gl ? (ParamFn)GetProcAddress(gl, "glTexParameterf") : nullptr;
    static GetIntFn getInt = gl ? (GetIntFn)GetProcAddress(gl, "glGetIntegerv") : nullptr;
    static GetFloatFn getFloat = gl ? (GetFloatFn)GetProcAddress(gl, "glGetFloatv") : nullptr;
    if (!bind || !param || !getInt || !getFloat)
        return;
    static float most = -1;
    if (most < 0)
    {
        most = 0;
        getFloat(0x84FF /* GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT */, &most);
        Log("texture filter: this graphics card goes up to %.0f", most);
    }
    if (most < 2)
        return;
    const int value = (std::max)(1, (std::min)(want, (int)most));
    const int count = *(int*)(TF_COUNT + g_trHw);
    if (count <= 0 || count > 20000)
        return;
    g_tfDone.resize(count, { 0, 1 });
    int before = -1, given = 0;
    for (int i = 0; i < count; i++)
    {
        const int* t = (const int*)(TF_LIST + g_trHw + 0xa0 * i);
        const int number = t[0] & 0xffff;
        std::pair<int, int>& d = g_tfDone[i];
        if (d.first != number)
            d = { number, 1 };
        if (!t[5] || !number || d.second == value)
            continue;
        if (before < 0)
            getInt(0x8069 /* GL_TEXTURE_BINDING_2D */, &before);
        bind(0x0DE1, number);
        param(0x0DE1, 0x84FE /* GL_TEXTURE_MAX_ANISOTROPY_EXT */, (float)value);
        d.second = value;
        given++;
    }
    if (before >= 0)
        bind(0x0DE1, before);
    static int told = 0;
    if (given > 20 && told++ < 10)
        Log("texture filter: %dx given to %d of %d textures", value, given, count);
}

// each picture of a match: once a second what's new
static void TfFrame()
{
    const int want = (int)Vc().filter;
    static bool was = false;
    static DWORD next = 0;
    if (!g_trHw || (want < 2 && !was) || (int)(GetTickCount() - next) < 0)
        return;
    next = GetTickCount() + 1000;
    if (g_tfLevel != g_nav.level) // (another map's textures may have the numbers of the last one's)
    {
        g_tfLevel = g_nav.level;
        g_tfDone.clear();
    }
    was = want >= 2;
    __try
    {
        TfApply(want);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        next = GetTickCount() + 60000;
    }
}
