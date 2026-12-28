// ---------------------------------------------------------------- the view's width: fov_angle, fov_horplus, fov_lerp
// Console commands, for whoever plays on this PC, in anybody's match; kept in Bin\botassist_view.txt.
//   fov_angle 90-110    the first-person view without a scope. The game's is 90 (or the launcher's More > Field of view); scopes,
//                       and zombies that see wider than 90, stay as the game has them. "fov_angle 0": the game's again
//   fov_horplus 0/1     1: a screen wider than 4:3 shows more at the sides. 0: the same width as at 4:3, with less above and
//                       below. The engine has it (hw.dll 0x03570000), on when 16:9 is chosen in the game's video options;
//                       until this is typed it's whatever that says
//   fov_lerp 0.1-1      how long the view takes from one width to another (a scope), seconds. "fov_lerp 0": at once, the game's
//
// The engine asks client.dll for the width at each picture (HUD_UpdateClientData, client_data_t::fov): what it answers is changed
// here. Its own number (VC_HUD_FOV) isn't touched: it says what's a scope, and how fast the mouse turns.
static const DWORD VF_HW_WIDE = 0x03570000;
static const int VF_DATA_FOV = 0x28;             // client_data_t::fov
static const int VF_CODE = 6;                    // the function's first three instructions
static const float VF_GAME = 90, VF_LEAST = 90, VF_MOST = 110, VF_LERP_LEAST = 0.1f, VF_LERP_MOST = 1;
typedef int (*VfDataFn)(void* data, float time);
static VfDataFn g_vfData;
static float g_vfNow = 0, g_vfFrom = 0, g_vfTo = 0; // what's shown; from where to where it's going
static double g_vfSince = 0, g_vfLast = 0;
static int g_vfGameWide = -1;                       // the engine's own switch before ours (-1: it has it)

// the game's without a scope: 90, or what default_fov says
static bool VfBare(float fov)
{
    typedef float (*CvarFn)(const char*);
    float own = ((CvarFn)VcC<void*>(0x03a839d8))("default_fov");
    return fabsf(fov - VF_GAME) < 0.5f || fabsf(fov - own) < 0.5f;
}

static float VfWanted(float fov, const VcSettings& s)
{
    return s.fovAngle >= VF_LEAST && VfBare(fov) ? s.fovAngle : fov;
}

static float VfShown(float to, const VcSettings& s)
{
    double now = PerfNow();
    bool gap = now - g_vfLast > 0.5; // another match, or a loading: nothing to go from
    g_vfLast = now;
    if (s.fovLerp < VF_LERP_LEAST || gap || g_vfNow <= 0)
    {
        g_vfTo = to;
        return g_vfNow = to;
    }
    if (fabsf(to - g_vfTo) > 0.01f)
    {
        g_vfFrom = g_vfNow;
        g_vfTo = to;
        g_vfSince = now;
    }
    float t = (float)((now - g_vfSince) / s.fovLerp);
    if (t >= 1)
        return g_vfNow = to;
    t = t * t * (3 - 2 * t);
    // by the tangents: it's what a picture's size goes by
    float a = tanf(g_vfFrom / 2 / RAD), b = tanf(to / 2 / RAD);
    return g_vfNow = atanf(a + (b - a) * t) * 2 * RAD;
}

static void VfWide(const VcSettings& s)
{
    int& wide = *(int*)(VF_HW_WIDE + g_vcHw);
    if (s.fovHorPlus >= 0)
    {
        if (g_vfGameWide < 0)
            g_vfGameWide = wide;
        wide = s.fovHorPlus >= 1;
    }
    else if (g_vfGameWide >= 0)
    {
        wide = g_vfGameWide;
        g_vfGameWide = -1;
    }
}

static void SafeVfData(void* data)
{
    __try
    {
        const VcSettings& s = Vc();
        float& fov = *(float*)((char*)data + VF_DATA_FOV);
        if (fov > 1 && fov < 179)
            fov = VfShown(VfWanted(fov, s), s);
        if (g_vcHwKnown)
            VfWide(s);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        static int faults = 0;
        if (faults++ < 3)
            Log("view: field of view, exception 0x%08lX", GetExceptionCode());
    }
}

static int HookedVfData(void* data, float time)
{
    int changed = g_vfData(data, time);
    SafeJumpRules(g_jrClient); // jump_rules.inl: this match's rules for jumping, on this screen
    if (changed && data)
        SafeVfData(data);
    return changed;
}

// the console: what's typed, tidied up. false: it isn't one of these three
static bool VfCommand(const char* name, const char* value, VcSettings& s, void (*print)(const char*, ...))
{
    float v = (float)atof(value);
    bool ask = !*value;
    if (!_stricmp(name, "fov_angle"))
    {
        if (ask)
            print(s.fovAngle ? "\"fov_angle\" is \"%g\" (from 90 to 110; 0: the game's)\n" : "\"fov_angle\" is \"0\": the game's field of view (from 90 to 110 for yours)\n", s.fovAngle);
        else
            s.fovAngle = v <= 0 ? 0 : (std::max)(VF_LEAST, (std::min)(VF_MOST, v));
    }
    else if (!_stricmp(name, "fov_horplus"))
    {
        if (ask)
            print("\"fov_horplus\" is \"%d\"%s (1: a wide screen shows more at the sides)\n", s.fovHorPlus >= 0 ? (int)s.fovHorPlus : g_vcHw ? *(int*)(VF_HW_WIDE + g_vcHw) != 0 : 0,
                  s.fovHorPlus < 0 ? ", as the game's video options say" : "");
        else
            s.fovHorPlus = v >= 1 ? 1.0f : 0.0f;
    }
    else if (!_stricmp(name, "fov_lerp"))
    {
        if (ask)
            print(s.fovLerp ? "\"fov_lerp\" is \"%g\" seconds (from 0.1 to 1; 0: at once)\n" : "\"fov_lerp\" is \"0\": the view changes at once (from 0.1 to 1 seconds)\n", s.fovLerp);
        else
            s.fovLerp = v <= 0 ? 0 : (std::max)(VF_LERP_LEAST, (std::min)(VF_LERP_MOST, v));
    }
    else
        return false;
    return true;
}

static void InstallViewFov(HMODULE client)
{
    unsigned char* fn = (unsigned char*)GetProcAddress(client, "HUD_UpdateClientData");
    static const unsigned char code[VF_CODE] = { 0x55, 0x8b, 0xec, 0x8d, 0x45, 0x0c }; // push ebp; mov ebp, esp; lea eax, [ebp + 12]
    Log("view: field of view %s", fn && VcHook((DWORD)fn, code, VF_CODE, VF_CODE, (void*)HookedVfData, (void**)&g_vfData) ? "ok" : "NOT hooked");
}
