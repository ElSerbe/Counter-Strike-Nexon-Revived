// ---------------------------------------------------------------- the camera's shake and the player's own crosshair
// For whoever plays on this PC, in their own matches and as a guest. Set in the launcher (More > Crosshair and camera), which
// writes Bin\botassist_view.txt; read again as soon as it changes. In a match of one's own also from the chat: /crosshair
// <code>, /crosshair off, /kick 60, /shake 60.
//   kick=60         how much the shots (and the blows) turn the camera, % of the game's
//   shake=60        the same for the tremor of explosions
//   crosshair=CSGO-...   the crosshair (crosshair_code.inl); crosshair_on=0: the game's
//   crosshair_moves=spread   it opens as far as the weapon's bullets can go (crosshair_spread.inl), the game's crosshair too;
//                   without it, as its code says: still, when shooting, as the aim gets worse
//   crosshair_amount=100    how much it opens, %
//   crosshair_stretch=0     how much longer its lines get as it opens, % of what it opens
//   crosshair_jump=0        a jump at each shot, %
//   crosshair_close=200     what it takes to close, thousandths of a second
//   gun_..., camera_walk    the weapon in hand (view_weapon.inl)
//   tracers, feet, combos   what else is seen (own_effects.inl)
//   shoulder, third, third_distance   third person (view_third.inl)
//   mvp_music       1: the music kit of whoever is the best of the round is heard (music_kit.inl)
//   hud             0: as the mode has it, 1: the new one, 2: the old one (hud_style.inl)
//   filter          2 to 16: textures sharp in the distance (texture_filter.inl); 0: the game's
//   holes           1: the marks of bullets by what they hit (bullet_holes.inl); 0: the game's
//
// The kick. A shot leaves along the view + punchangle, and client.dll's V_CalcNormalRefdef (0x02afb1d0) adds that punch to
// the camera. Where the shot goes is the server's and isn't touched: what the camera doesn't turn, the crosshair and the
// weapon in hand do, so the shots always go where the crosshair is. With a scope on the camera turns as always: its cross is
// a picture in the middle of the screen.
// The tremor: the user message ScreenShake (hw.dll 0x024b8b70), only its strength.
// The crosshair: CHudAmmo::DrawCrosshair (client.dll 0x02a1d3a0) works out how open it is and calls one or more of three
// functions that draw it; ours takes their place. The weapons with a sprite of their own for a crosshair keep it (hw.dll
// 0x02425cd0 draws it at the view + crosshairangle: moved with the kick too).
// Untested in game (2026-12-22).
#include "crosshair_code.inl"
#include "frame_rate.inl" // counted at each picture

struct VcSettings
{
    float kick = 1, shake = 1;
    bool on = false, spread = false;
    float amount = 1, stretch = 0, jump = 0, close = 0.2f;
    std::string code;
    VcCross cross;
    float gunRight = 0, gunForward = 0, gunUp = 0, gunFov = 90, gunWalk = 1, cameraWalk = 1, gunLag = 0, gunCamera = 1; // view_weapon.inl
    bool gunSide = false;
    float tracers = 0, feet = 1, combos = 0; // own_effects.inl
    float holes = 1;                         // bullet_holes.inl
    float hud = 0;                           // hud_style.inl
    float mvpMusic = 1;                      // music_kit.inl
    float filter = 0;                        // texture_filter.inl
    float shoulder = 1, third = 0, thirdBack = 110;    // view_third.inl
    float fovAngle = 0, fovHorPlus = -1, fovLerp = 0; // view_fov.inl: degrees (0 the game's), 0/1 (-1 the game's), seconds (0 at once)
};
static VcSettings g_vcSets[2];
static volatile LONG g_vcNow = 0; // the one in use: the other is filled and then they change places
static const VcSettings& Vc() { return g_vcSets[g_vcNow & 1]; }

static std::string VcFile()
{
    std::string dir = g_dir;
    if (!dir.empty() && dir.back() != '\\' && dir.back() != '/')
        dir += "\\";
    return dir + "botassist_view.txt";
}

static void VcTake(const VcSettings& s)
{
    int next = 1 - (g_vcNow & 1);
    g_vcSets[next] = s;
    InterlockedExchange(&g_vcNow, next);
}

// from the watcher, twice a second
static void VcReadFile()
{
    static FILETIME seen = {};
    static bool there = false;
    WIN32_FILE_ATTRIBUTE_DATA a;
    if (!GetFileAttributesExA(VcFile().c_str(), GetFileExInfoStandard, &a))
    {
        if (there)
            VcTake(VcSettings());
        there = false;
        return;
    }
    if (there && !CompareFileTime(&seen, &a.ftLastWriteTime))
        return;
    FILE* f = fopen(VcFile().c_str(), "rb");
    if (!f)
        return; // being written: the next time
    seen = a.ftLastWriteTime;
    there = true;
    VcSettings s;
    char line[256];
    bool wanted = true;
    while (fgets(line, sizeof(line), f))
    {
        char* v = strchr(line, '=');
        if (!v)
            continue;
        *v++ = 0;
        v[strcspn(v, " \t\r\n")] = 0;
        if (!strcmp(line, "kick"))
            s.kick = (std::max)(0, (std::min)(100, atoi(v))) / 100.0f;
        else if (!strcmp(line, "shake"))
            s.shake = (std::max)(0, (std::min)(100, atoi(v))) / 100.0f;
        else if (!strcmp(line, "crosshair"))
            s.code = v;
        else if (!strcmp(line, "crosshair_on"))
            wanted = atoi(v) != 0;
        else if (!strcmp(line, "crosshair_moves"))
            s.spread = !strcmp(v, "spread");
        else if (!strcmp(line, "crosshair_amount"))
            s.amount = (std::max)(0, (std::min)(300, atoi(v))) / 100.0f;
        else if (!strcmp(line, "crosshair_stretch"))
            s.stretch = (std::max)(0, (std::min)(200, atoi(v))) / 100.0f;
        else if (!strcmp(line, "crosshair_jump"))
            s.jump = (std::max)(0, (std::min)(200, atoi(v))) / 100.0f;
        else if (!strcmp(line, "crosshair_close"))
            s.close = (std::max)(0, (std::min)(2000, atoi(v))) / 1000.0f;
        else if (!strcmp(line, "gun_right"))
            s.gunRight = (std::max)(-100, (std::min)(100, atoi(v))) / 10.0f;
        else if (!strcmp(line, "gun_forward"))
            s.gunForward = (std::max)(-100, (std::min)(100, atoi(v))) / 10.0f;
        else if (!strcmp(line, "gun_up"))
            s.gunUp = (std::max)(-100, (std::min)(100, atoi(v))) / 10.0f;
        else if (!strcmp(line, "gun_fov"))
            s.gunFov = (float)(std::max)(54, (std::min)(150, atoi(v)));
        else if (!strcmp(line, "gun_walk"))
            s.gunWalk = (std::max)(0, (std::min)(300, atoi(v))) / 100.0f;
        else if (!strcmp(line, "gun_walk_style"))
            s.gunSide = !strcmp(v, "side");
        else if (!strcmp(line, "camera_walk"))
            s.cameraWalk = (std::max)(0, (std::min)(100, atoi(v))) / 100.0f;
        else if (!strcmp(line, "gun_lag"))
            s.gunLag = (std::max)(0, (std::min)(300, atoi(v))) / 100.0f;
        else if (!strcmp(line, "gun_camera"))
            s.gunCamera = (std::max)(0, (std::min)(200, atoi(v))) / 100.0f;
        else if (!strcmp(line, "tracers"))
            s.tracers = (float)(std::max)(0, (std::min)(10, atoi(v)));
        else if (!strcmp(line, "feet"))
            s.feet = (float)(std::max)(0, (std::min)(1, atoi(v)));
        else if (!strcmp(line, "combos"))
            s.combos = (float)(std::max)(0, (std::min)(2, atoi(v)));
        else if (!strcmp(line, "holes"))
            s.holes = (float)(std::max)(0, (std::min)(1, atoi(v)));
        else if (!strcmp(line, "filter"))
            s.filter = (float)(std::max)(0, (std::min)(16, atoi(v)));
        else if (!strcmp(line, "mvp_music"))
            s.mvpMusic = atoi(v) ? 1.0f : 0.0f;
        else if (!strcmp(line, "hud"))
            s.hud = (float)(std::max)(0, (std::min)(2, atoi(v)));
        else if (!strcmp(line, "shoulder"))
            s.shoulder = (float)(std::max)(0, (std::min)(2, atoi(v)));
        else if (!strcmp(line, "third"))
            s.third = (float)(std::max)(0, (std::min)(1, atoi(v)));
        else if (!strcmp(line, "third_distance"))
            s.thirdBack = (float)(std::max)(50, (std::min)(250, atoi(v)));
        else if (!strcmp(line, "fov_angle"))
            s.fovAngle = atof(v) <= 0 ? 0.0f : (std::max)(90.0f, (std::min)(110.0f, (float)atof(v)));
        else if (!strcmp(line, "fov_horplus"))
            s.fovHorPlus = atoi(v) ? 1.0f : 0.0f;
        else if (!strcmp(line, "fov_lerp"))
            s.fovLerp = atof(v) <= 0 ? 0.0f : (std::max)(0.1f, (std::min)(1.0f, (float)atof(v)));
    }
    fclose(f);
    bool good = !s.code.empty() && VcReadCode(s.code, s.cross);
    s.on = wanted && good;
    VcTake(s);
    Log("view: camera kick %d%%, shake %d%%, crosshair %s, opens %s x%.2f (lines +%.2f, jump %.2f, closes in %.2f s)", (int)(s.kick * 100 + 0.5f), (int)(s.shake * 100 + 0.5f),
        s.on ? s.code.c_str() : !s.code.empty() && !good ? "the game's (the code can't be read)" : "the game's", s.spread ? "by the spread" : "as its code says", s.amount, s.stretch,
        s.jump, s.close);
    if (s.gunRight || s.gunForward || s.gunUp || s.gunFov != 90 || s.gunWalk != 1 || s.gunSide || s.cameraWalk != 1 || s.gunLag || s.gunCamera != 1)
        Log("view: weapon in hand %.1f %.1f %.1f, field of view %.0f, walking %.0f%% %s (camera %.0f%%), lag %.0f%%, its camera %.0f%%", s.gunRight, s.gunForward, s.gunUp, s.gunFov,
            s.gunWalk * 100, s.gunSide ? "from side to side" : "as the game", s.cameraWalk * 100, s.gunLag * 100, s.gunCamera * 100);
    if (s.tracers || !s.feet || s.combos)
        Log("view: tracers %.0f, own feet %.0f, combos %.0f", s.tracers, s.feet, s.combos);
    if (s.shoulder != 1 || s.third)
        Log("view: third person %s, the camera %s, %.0f behind", s.third ? "in every mode" : "when the mode has it", s.shoulder == 2 ? "over the left shoulder" : s.shoulder ? "over the right shoulder" : "as the game", s.thirdBack);
    if (s.fovAngle || s.fovHorPlus >= 0 || s.fovLerp)
        Log("view: fov_angle %g, fov_horplus %g, fov_lerp %g", s.fovAngle, s.fovHorPlus, s.fovLerp);
}

static bool VcWriteFile(const VcSettings& s, bool on)
{
    std::string to = VcFile(), fresh = to + ".new";
    FILE* f = fopen(fresh.c_str(), "wb");
    if (!f)
        return false;
    auto n = [](float v, int by) { return (int)floorf(v * by + 0.5f); };
    fprintf(f, "kick=%d\r\nshake=%d\r\ncrosshair=%s\r\ncrosshair_on=%d\r\ncrosshair_moves=%s\r\ncrosshair_amount=%d\r\ncrosshair_stretch=%d\r\ncrosshair_jump=%d\r\ncrosshair_close=%d\r\n",
            n(s.kick, 100), n(s.shake, 100), s.code.c_str(), on ? 1 : 0, s.spread ? "spread" : "code", n(s.amount, 100), n(s.stretch, 100), n(s.jump, 100), n(s.close, 1000));
    fprintf(f, "gun_right=%d\r\ngun_forward=%d\r\ngun_up=%d\r\ngun_fov=%d\r\ngun_walk=%d\r\ngun_walk_style=%s\r\ncamera_walk=%d\r\ngun_lag=%d\r\ngun_camera=%d\r\n", n(s.gunRight, 10),
            n(s.gunForward, 10), n(s.gunUp, 10), n(s.gunFov, 1), n(s.gunWalk, 100), s.gunSide ? "side" : "game", n(s.cameraWalk, 100), n(s.gunLag, 100), n(s.gunCamera, 100));
    fprintf(f, "tracers=%d\r\nfeet=%d\r\ncombos=%d\r\nholes=%d\r\nhud=%d\r\nfilter=%d\r\nmvp_music=%d\r\n", n(s.tracers, 1), n(s.feet, 1), n(s.combos, 1), n(s.holes, 1), n(s.hud, 1), n(s.filter, 1), n(s.mvpMusic, 1));
    fprintf(f, "shoulder=%d\r\nthird=%d\r\nthird_distance=%d\r\n", n(s.shoulder, 1), n(s.third, 1), n(s.thirdBack, 1));
    if (s.fovAngle || s.fovHorPlus >= 0 || s.fovLerp)
        fprintf(f, "fov_angle=%g\r\nfov_lerp=%g\r\n", s.fovAngle, s.fovLerp);
    if (s.fovHorPlus >= 0)
        fprintf(f, "fov_horplus=%d\r\n", n(s.fovHorPlus, 1));
    bool ok = !ferror(f);
    fclose(f);
    return ok && MoveFileExA(fresh.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING);
}

// ---- client.dll and hw.dll
static const DWORD VC_CALC_VIEW = 0x02afb1d0, VC_DRAW = 0x02a1d3a0, VC_DRAW_CROSS = 0x02a1e350, VC_DRAW_DOT = 0x02a1e590, VC_DRAW_CIRCLE = 0x02a1dd00,
                   VC_PUNCH = 0x03e39558 /* what was added to the camera */, VC_V_ANGLES = 0x03e38cd8, VC_HUD_FOV = 0x03a83df0, VC_WIDTH = 0x03b60b54,
                   VC_HEIGHT = 0x03b60b58, VC_FILL_BLEND = 0x03a83ba4, VC_GET_VIEW_MODEL = 0x03a83a6c, VC_TRIAPI = 0x03a83ae4;
static const DWORD VC_HW_SHAKE = 0x024b8b70, VC_HW_SPRITE = 0x02425cd0, VC_HW_CROSS_ANGLE = 0x05943874;
static DWORD g_vcClient = 0, g_vcHw = 0; // loaded at - its base in the file (0 where Windows gives it the place it asks for)
static bool g_vcHwKnown = false;
template <typename T> static T& VcC(DWORD at) { return *(T*)(at + g_vcClient); }

typedef void (*VcCalcViewFn)(float* ref);
typedef int(__fastcall* VcDrawFn)(void* hud, void* edx, float time, int weapon);
typedef void(__fastcall* VcDrawPartFn)(void* hud, void* edx, float gap, int length, int r, int g, int b, int a);
typedef int (*VcShakeFn)(const char* name, int size, void* data);
typedef void (*VcSpriteFn)();
typedef int (*VcThirdPersonFn)();
static VcCalcViewFn g_vcCalcView;
static VcDrawFn g_vcDraw;
static VcDrawPartFn g_vcDrawCross, g_vcDrawDot, g_vcDrawCircle;
static VcShakeFn g_vcShake;
static VcSpriteFn g_vcSprite;
static VcThirdPersonFn g_vcThirdPerson;
static float g_vcAhead[3], g_vcLeft[3]; // a point the shots go to; what the camera didn't turn, degrees
static DWORD g_vcAimAt = 0;             // when (0: the camera turned all of it); "| 1" may be a millisecond ahead: compare it signed
static bool g_vcDrawn = false;

static void SafeMpHudFrame();
static void SafeCgGuestFrame();
static void SafeMcMineFrame();
static bool VcHook(DWORD at, const unsigned char* code, int size, int len, void* hook, void** original);
static void InstallNoTeams(); // modes/gun_deathmatch_ffa.inl
#include "crosshair_spread.inl"

// the point the shots go to, by what the camera didn't turn
static void VcAhead(const float* ref)
{
    float p = (ref[3] + g_vcLeft[0]) / RAD, y = (ref[4] + g_vcLeft[1]) / RAD;
    g_vcAhead[0] = ref[0] + cosf(p) * cosf(y) * 2048;
    g_vcAhead[1] = ref[1] + cosf(p) * sinf(y) * 2048;
    g_vcAhead[2] = ref[2] - sinf(p) * 2048;
    g_vcAimAt = GetTickCount() | 1;
}

// something else has turned it (view_weapon.inl): the shots don't go there
static void VcCameraTurned(const float* ref, const float* by)
{
    for (int k = 0; k < 3; k++)
        g_vcLeft[k] = (g_vcAimAt ? g_vcLeft[k] : 0) - by[k];
    VcAhead(ref);
}

static float g_vcSpeed = 0; // over the ground, for the HUDs (hud_custom.inl)
static void VcTurnCamera(float* ref)
{
    g_vcSpeed = sqrtf(ref[22] * ref[22] + ref[23] * ref[23]); // (simvel)
    g_vcAimAt = 0;
    float keep = 1 - Vc().kick;
    int* n = (int*)ref; // ref_params_t: vieworg 0, viewangles 3, health 35, maxclients 43, viewentity 44
    if (keep <= 0 || n[35] <= 0 || n[44] > n[43] || (g_vcThirdPerson && g_vcThirdPerson()) || VcC<int>(VC_HUD_FOV) < 55)
        return;
    const float* punch = &VcC<float>(VC_PUNCH);
    for (int k = 0; k < 3; k++)
        if (!(fabsf(punch[k]) < 90))
            return;
    float* saved = &VcC<float>(VC_V_ANGLES); // (the effects that go by the camera)
    for (int k = 0; k < 3; k++)
    {
        g_vcLeft[k] = punch[k] * keep;
        ref[3 + k] -= g_vcLeft[k];
        saved[k] -= g_vcLeft[k];
    }
    // the weapon in hand turns what the camera doesn't. Its pitch is kept the other way round
    char* gun = ((char* (*)())VcC<void*>(VC_GET_VIEW_MODEL))();
    if (gun)
        for (int at : { 0xc88, 0x2f0, 0xb5c }) // angles, curstate.angles, latched.prevangles
        {
            float* v = (float*)(gun + at);
            v[0] -= g_vcLeft[0];
            v[1] += g_vcLeft[1];
            v[2] += g_vcLeft[2];
        }
    VcAhead(ref);
}

#include "hud_style.inl" // the old HUD or the new one
#include "bullet_holes.inl" // the marks of bullets
#include "own_effects.inl" // tracers, own feet, combos
#include "view_fov.inl"    // how wide the view is: fov_angle, fov_horplus, fov_lerp
#include "view_weapon.inl" // where the weapon in hand is and how it moves
static unsigned g_vcViews = 0; // pictures of a match so far (menu_left_open.inl)
#include "view_third.inl"  // third person: over the shoulder, and in any mode
#include "hud_marks.inl"   // places marked on the screen, for the plugins' modes

#include "host_idle.inl" // whoever hosts isn't thrown out for standing still
#include "scoreboard_ready.inl" // the scoreboard of a match whose mode came late

static void HookedVcCalcView(float* ref)
{
    g_vcViews++;
    FrameRateTick();
    HostIdleView();
    SafeMpHudFrame(); // mod_pictures.inl
    SafeCgGuestFrame(); // custom_guns_guest.inl
    SafeMcMineFrame(); // mod_characters.inl
    SrFrame(); // scoreboard_ready.inl
    g_vcCalcView(ref);
    VcTurnCamera(ref);
    SafeVt(2, ref); // view_third.inl
    VwView(ref);
    VsView(ref);
    SafeOwnEffects(ref); // own_effects.inl
    HmView(ref);         // hud_marks.inl
}

// where the shots go on the screen, from its middle
static void VcAim(int& x, int& y)
{
    x = y = 0;
    if (!g_vcAimAt || (int)(GetTickCount() - g_vcAimAt) > 250)
        return;
    void** tri = VcC<void**>(VC_TRIAPI);
    float at[3] = {};
    if (!tri || ((int (*)(float*, float*))tri[12])(g_vcAhead, at) || !(fabsf(at[0]) < 1) || !(fabsf(at[1]) < 1))
        return;
    x = (int)floorf(at[0] * VcC<int>(VC_WIDTH) / 2 + 0.5f);
    y = (int)floorf(-at[1] * VcC<int>(VC_HEIGHT) / 2 + 0.5f);
}

static void SxNewMenus(); // screen_texts.inl
static void HcLetThrough(bool on); // hud_custom.inl
static int __fastcall HookedVcDraw(void* hud, void* edx, float time, int weapon)
{
    HcLetThrough(true); // (the game's ammunition may be hidden, and the crosshair is drawn with it)
    SxNewMenus();
    g_vcDrawn = false;
    void* held = *(void**)((char*)hud + 0x1c);
    VsPicture(held ? *(int*)((char*)held + 0x9c) : 0, Vc().close);
    int got = g_vcDraw(hud, edx, time, weapon);
    CfGauges(VcC<int>(VC_WIDTH), VcC<int>(VC_HEIGHT), (void (*)(int, int, int, int, int, int, int, int))VcC<void*>(VC_FILL_BLEND));
    HcLetThrough(false);
    return got;
}

static void VcDrawPart(VcDrawPartFn game, void* hud, void* edx, float gap, int length, int r, int g, int b, int a)
{
    int x, y;
    VcAim(x, y);
    int &w = VcC<int>(VC_WIDTH), &h = VcC<int>(VC_HEIGHT);
    const VcSettings& s = Vc();
    // the game's own opening: what's between its lines, over the least it has had with this weapon in hand
    static float least = 0;
    static int of = -1;
    if (g_vsWeapon != of || gap < least)
        of = g_vsWeapon, least = gap;
    static double at = 0;
    static float open = 0;
    float k = (float)w / (std::max)(1, *(int*)((char*)hud + 0x6c));
    if (!g_vcDrawn && (s.on || s.spread)) // (some of the game's shapes are two or three of the functions)
    {
        double now = PerfNow(), dt = (std::max)(0.0, (std::min)(0.1, now - at));
        at = now;
        // its lines get longer by half of what a shot opened it: 5 and that. (Taken for shorter until 2026-12-24, and "Opens when you
        // shoot" never opened)
        float still = s.on ? (std::max)(0.0f, (s.cross.gap + 4) * h / 480) : least,
              other = !s.on ? gap - least : s.cross.style == 5 ? 2 * length - 10 * k : s.cross.style != 1 && s.cross.style != 4 ? gap - least : 0;
        bool moves = s.spread || (s.cross.style != 1 && s.cross.style != 4);
        open = !moves ? 0 : VsOpen(s.spread, s.amount, s.jump, s.close, still, VsPerTan(w), (std::max)(0.0f, other), h, dt);
    }
    if (!s.on)
    {
        if (s.spread)
            gap = least + open, length = (int)(5 * k + open * s.stretch);
        g_vcDrawn = true;
        // the game's draws at half the width and the height of the screen
        w += 2 * x;
        h += 2 * y;
        game(hud, edx, gap, length, r, g, b, a);
        w -= 2 * x;
        h -= 2 * y;
        return;
    }
    if (g_vcDrawn)
        return;
    g_vcDrawn = true;
    VcRect all[10];
    int n = VcShape(s.cross, h, open, open * s.stretch, all);
    auto fill = (void (*)(int, int, int, int, int, int, int, int))VcC<void*>(VC_FILL_BLEND);
    for (int i = 0; i < n; i++)
    {
        const VcRect& q = all[i];
        fill(w / 2 + x + q.x, h / 2 + y + q.y, q.w, q.h, q.edge ? 0 : s.cross.r, q.edge ? 0 : s.cross.g, q.edge ? 0 : s.cross.b, s.cross.a);
    }
}
static void __fastcall HookedVcCross(void* hud, void* edx, float gap, int length, int r, int g, int b, int a) { VcDrawPart(g_vcDrawCross, hud, edx, gap, length, r, g, b, a); }
static void __fastcall HookedVcDot(void* hud, void* edx, float gap, int length, int r, int g, int b, int a) { VcDrawPart(g_vcDrawDot, hud, edx, gap, length, r, g, b, a); }
static void __fastcall HookedVcCircle(void* hud, void* edx, float gap, int length, int r, int g, int b, int a) { VcDrawPart(g_vcDrawCircle, hud, edx, gap, length, r, g, b, a); }

static int HookedVcShake(const char* name, int size, void* data)
{
    unsigned short copy[8] = {}; // strength, how long, how fast
    float k = Vc().shake;
    if (k >= 1 || !data || size < 6 || size > (int)sizeof(copy))
        return g_vcShake(name, size, data);
    memcpy(copy, data, size);
    copy[0] = (unsigned short)(copy[0] * k);
    return g_vcShake(name, size, copy);
}

static void HookedVcSprite()
{
    float *angle = (float*)(VC_HW_CROSS_ANGLE + g_vcHw), was[3] = { angle[0], angle[1], angle[2] };
    if (g_vcAimAt && (int)(GetTickCount() - g_vcAimAt) < 250)
        for (int k = 0; k < 2; k++)
            angle[k] += g_vcLeft[k];
    g_vcSprite();
    memcpy(angle, was, sizeof(was));
}

static bool VcHook(DWORD at, const unsigned char* code, int size, int len, void* hook, void** original)
{
    unsigned char* fn = (unsigned char*)at;
    if (!Readable(fn, size) || memcmp(fn, code, size))
        return false;
    *original = DetourCdecl(fn, len, hook);
    return *original != nullptr;
}

static DWORD VcDelta(HMODULE m)
{
    IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)((unsigned char*)m + ((IMAGE_DOS_HEADER*)m)->e_lfanew);
    return (DWORD)m - nt->OptionalHeader.ImageBase;
}

#include "wheel_keys.inl" // the wheel's own keys in third person
#include "screen_texts.inl" // several of the server's texts at once
#include "giant_turn.inl" // Angra and the Comanche turn with their view

static void InstallViewOptions(HMODULE client)
{
    g_vcClient = VcDelta(client);
    g_vcThirdPerson = (VcThirdPersonFn)GetProcAddress(client, "CL_IsThirdPerson");
    static const unsigned char view[] = { 0x53, 0x8b, 0xdc, 0x83, 0xec, 0x08, 0x83, 0xe4, 0xf8 }, draw[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x14, 0x56, 0x57 },
        cross[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x08, 0xa1 }, dot[] = { 0x55, 0x8b, 0xec, 0x83, 0x3d }, circle[] = { 0x55, 0x8b, 0xec, 0x83, 0xe4, 0xf8, 0x51 },
        shake[] = { 0x55, 0x8b, 0xec, 0x8b, 0x4d, 0x10, 0x0f, 0x57, 0xc0 }, sprite[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x34, 0xa1 };
    // all of the drawing or none of it: with the camera still and the crosshair in the middle the shots would go elsewhere
    bool drawing = Readable((void*)(VC_DRAW + g_vcClient), 8) && !memcmp((void*)(VC_DRAW + g_vcClient), draw, sizeof(draw)) &&
                   VcHook(VC_DRAW_CROSS + g_vcClient, cross, sizeof(cross), 6, (void*)HookedVcCross, (void**)&g_vcDrawCross) &&
                   VcHook(VC_DRAW_DOT + g_vcClient, dot, sizeof(dot), 10, (void*)HookedVcDot, (void**)&g_vcDrawDot) &&
                   VcHook(VC_DRAW_CIRCLE + g_vcClient, circle, sizeof(circle), 6, (void*)HookedVcCircle, (void**)&g_vcDrawCircle) &&
                   VcHook(VC_DRAW + g_vcClient, draw, sizeof(draw), 6, (void*)HookedVcDraw, (void**)&g_vcDraw);
    if (drawing)
        InstallCrosshairSpread();
    InstallScreenTexts();
    InstallScoreboardReady();
    InstallGiantTurn();
    InstallNoTeams();
    InstallOwnEffects();
    InstallBulletHoles();
    bool kick = drawing && VcHook(VC_CALC_VIEW + g_vcClient, view, sizeof(view), 6, (void*)HookedVcCalcView, (void**)&g_vcCalcView);
    if (kick)
        InstallViewWeapon();
    InstallViewFov(client);
    InstallViewThird();
    InstallJumpRules(g_vcClient); // jump_rules.inl
    HMODULE hw = GetModuleHandleA("hw.dll");
    if (hw && !g_vcShake)
    {
        g_vcHw = VcDelta(hw);
        g_vcHwKnown = true;
        InstallWheelKeys(g_vcHw);
        VcHook(VC_HW_SHAKE + g_vcHw, shake, sizeof(shake), 6, (void*)HookedVcShake, (void**)&g_vcShake);
        VcHook(VC_HW_SPRITE + g_vcHw, sprite, sizeof(sprite), 6, (void*)HookedVcSprite, (void**)&g_vcSprite);
    }
    Log("view: crosshair %s, camera kick %s, shake %s, sprite crosshairs %s", drawing ? "ok" : "NOT hooked", kick ? "ok" : "NOT hooked", g_vcShake ? "ok" : "NOT hooked",
        g_vcSprite ? "ok" : "NOT hooked");
}

// ---- the chat of one's own match. true: done here
static bool VcChat(void* player, const std::string& text)
{
    size_t space = text.find(' ');
    std::string what = text.substr(0, space), value = space == std::string::npos ? "" : text.substr(space + 1);
    VcSettings s = Vc();
    if (what == "/crosshair")
    {
        if (value.empty())
        {
            ChatTell(player, s.code.empty() ? "No crosshair of your own yet. /crosshair <code> puts one on (Counter-Strike's codes work), or make it in the launcher: More > Crosshair and camera."
                                            : "Your crosshair: " + s.code + (s.on ? "" : " (off)") + ". /crosshair <code> changes it, /crosshair off and /crosshair on, /crosshair spread opens it as far as the bullets can go.");
            return true;
        }
        VcCross c;
        if (value == "spread") // on and off
        {
            s.spread = !s.spread;
            bool ok = VcWriteFile(s, s.on);
            ChatTell(player, !ok ? "Bin\\botassist_view.txt couldn't be written." : s.spread ? "The crosshair opens as far as the weapon's bullets can go." : "The crosshair opens as it did.");
            return true;
        }
        bool off = value == "off", on = value == "on";
        if (!off && !on && !VcReadCode(value, c))
        {
            ChatTell(player, "That code can't be read. They look like CSGO-xxxxx-xxxxx-xxxxx-xxxxx-xxxxx.");
            return true;
        }
        if (on && s.code.empty())
        {
            ChatTell(player, "There's no crosshair of your own to put on: /crosshair <code>.");
            return true;
        }
        if (!off && !on)
            s.code = value;
        bool ok = VcWriteFile(s, !off);
        ChatTell(player, !ok ? "Bin\\botassist_view.txt couldn't be written." : off ? "The game's crosshair again." : "Your crosshair is on.");
        return true;
    }
    if (what != "/kick" && what != "/shake")
        return false;
    float& f = what == "/kick" ? s.kick : s.shake;
    const char* name = what == "/kick" ? "The camera's kick when you shoot: " : "The camera's shake by explosions: ";
    if (!value.empty() && isdigit((unsigned char)value[0]))
    {
        f = (std::max)(0, (std::min)(100, atoi(value.c_str()))) / 100.0f;
        if (!VcWriteFile(s, s.on))
        {
            ChatTell(player, "Bin\\botassist_view.txt couldn't be written.");
            return true;
        }
    }
    ChatTell(player, name + std::to_string((int)(f * 100 + 0.5f)) + "% of the game's. " + what + " 60 changes it (0 to 100).");
    return true;
}
