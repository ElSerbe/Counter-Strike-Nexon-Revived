// botassist: Attack on Titan's 3D Maneuver Gear gauge on this PC's HUD (included at the end of modes/attack_on_titan.inl).
//
// 2014's videos show the gas at the bottom centre: a dial with the gas left as a number and a blue bar beside it. Its
// pictures are in the lost content (resource/attackontitan/gasbg.tga 359x97: the frame, the bar's slot at 108,46;
// gasleft.tga 108x97: the dial's blue disc; gasgauge.tga 210x16: the bar; gaspoint.tga 5x20: the bar's end), but the
// client code that drew them is gone (client.dll registers the "maneuvergear" event to an empty function). botassist
// draws them the way today's client draws its own HUD pictures (the halo gun's sight, 0x02abebc0): during HUD_Redraw,
// with the VGUI surface (client.dll 0x02c7ce00 returns it): CreateNewTextureID +0x174, DrawSetTextureFile +0x128 (id,
// name, 1, 0, 0, 1), DrawSetColor +0xe0, DrawSetTexture +0x140, DrawTexturedRect +0x158 (x0, y0, x1, y1); text with
// DrawSetTextFont +0xf8, DrawSetTextColor +0xfc (a Color), DrawSetTextPos +0x104, DrawPrintText +0x10c, GetCharacterWidth +0x218;
// the font from the scheme manager (0x02c7cdf0: GetScheme +0x10 "ClientScheme", GetIScheme +0x30, its GetFont +0xc).
// HUD_Redraw (0x02a26b80, cdecl time, intermission) is detoured. The gas is the server's (g_aot), so the gauge shows on
// the PC that hosts the match; other players keep the centre text.
static const DWORD CL_HUD_REDRAW = 0x02a26b80, CL_SURFACE = 0x02c7ce00, CL_SCHEMES = 0x03e3b380, CL_SCREEN_W = 0x03b60b54,
                   CL_SCREEN_H = 0x03b60b58;
typedef int (*ClHudRedrawFn)(float time, int intermission);
typedef void* (*ClGetSurfaceFn)();

struct AotHud
{
    bool checked = false, ok = false;
    DWORD delta = 0;
    int tex[4] = { -1, -1, -1, -1 }; // gasbg, gasleft, gasgauge, gaspoint
    unsigned font = 0;
    DWORD drawnAt = 0; // GetTickCount of the last gauge drawn (the centre text stays off meanwhile)
};
static AotHud g_aotHud;
static ClHudRedrawFn g_clHudRedraw;

template <typename R = void, typename... A> static R Vcall(void* obj, int offset, A... args)
{
    typedef R(__thiscall * Fn)(void*, A...);
    return ((Fn)(*(void***)obj)[offset / 4])(obj, args...);
}

static void AotHudDraw()
{
    AotHud& h = g_aotHud;
    if (!AotActive())
        return;
    void* you = YourEdict();
    int idx = you && g_IndexOfEdict ? g_IndexOfEdict(you) : 0;
    if (idx < 1 || idx > 64 || !Alive(you))
        return;
    unsigned char* p = (unsigned char*)PrivateOf(you);
    if (!p || !Readable(p, 0x2170) || p[0x2166])
        return; // (a zombie has no gear)
    void* surf = ((ClGetSurfaceFn)(CL_SURFACE + h.delta))();
    if (!surf || !Readable(surf, 4))
        return;
    static const char* kFiles[4] = { "resource/attackontitan/gasbg", "resource/attackontitan/gasleft",
                                     "resource/attackontitan/gasgauge", "resource/attackontitan/gaspoint" };
    for (int i = 0; i < 4; i++)
        if (h.tex[i] < 0)
        {
            h.tex[i] = Vcall<int>(surf, 0x174, 0);
            Vcall(surf, 0x128, h.tex[i], kFiles[i], 1, 0, 0, 1);
        }
    if (!h.font)
    {
        void* schemes = *(void**)(CL_SCHEMES + h.delta);
        if (schemes)
        {
            unsigned scheme = Vcall<unsigned>(schemes, 0x10, "ClientScheme");
            void* is = Vcall<void*>(schemes, 0x30, scheme);
            if (is)
            {
                h.font = Vcall<unsigned>(is, 0xc, "CreditsFont", 0);
                if (!h.font)
                    h.font = Vcall<unsigned>(is, 0xc, "Default", 0);
            }
        }
    }
    int sw = *(int*)(CL_SCREEN_W + h.delta), sh = *(int*)(CL_SCREEN_H + h.delta);
    if (sw < 320 || sh < 240)
        return;
    float s = sh / 768.0f; // (the pictures are made for 1024x768)
    int w = (int)(359 * s), ht = (int)(97 * s);
    int x = (sw - w) / 2, y = sh - ht - (int)(4 * s);
    auto rect = [&](int tex, float x0, float y0, float x1, float y1) {
        Vcall(surf, 0x140, tex);
        Vcall(surf, 0x158, x + (int)(x0 * s), y + (int)(y0 * s), x + (int)(x1 * s), y + (int)(y1 * s));
    };
    float gas = (std::max)(0.0f, (std::min)(100.0f, g_aot[idx].gas));
    Vcall(surf, 0xe0, 255, 255, 255, 255);
    rect(h.tex[0], 0, 0, 359, 97);
    // the dial's disc dims as the gas runs out; the bar is the gas left
    Vcall(surf, 0xe0, 255, 255, 255, (int)(90 + 165 * gas / 100.0f));
    rect(h.tex[1], 0, 0, 108, 97);
    Vcall(surf, 0xe0, 255, 255, 255, 255);
    float fill = 210.0f * gas / 100.0f;
    if (fill >= 1.0f)
        rect(h.tex[2], 108, 46, 108 + fill, 62);
    rect(h.tex[3], 108 + fill - 2, 44, 108 + fill + 3, 64);
    if (h.font)
    {
        wchar_t text[8];
        int n = swprintf(text, 8, L"%d", (int)(gas + 0.5f));
        int tw = 0;
        for (int i = 0; i < n; i++)
            tw += Vcall<int>(surf, 0x218, h.font, (int)text[i]);
        Vcall(surf, 0xf8, h.font);
        Vcall(surf, 0xfc, 0xffffffffu); // (white: the Color form, as the game calls it)
        Vcall(surf, 0x104, x + (int)(74 * s) - tw / 2, y + (int)(48 * s) - (int)(9 * s));
        Vcall(surf, 0x10c, (const wchar_t*)text, n);
    }
    h.drawnAt = GetTickCount();
}

// ---- the same letters for the marks (hud_marks.inl)
static void HudMarksDraw();
static unsigned HmFont()
{
    static unsigned font = 0;
    static bool asked = false;
    AotHud& h = g_aotHud;
    if (!asked && h.ok)
    {
        asked = true;
        void* schemes = *(void**)(CL_SCHEMES + h.delta);
        void* is = schemes ? Vcall<void*>(schemes, 0x30, Vcall<unsigned>(schemes, 0x10, "ClientScheme")) : nullptr;
        for (const char* name : { "DefaultLarge", "CreditsFont", "Default" })
            if (is && !font)
                font = Vcall<unsigned>(is, 0xc, name, 0);
    }
    return font;
}

// how wide it is
static int HmText(int x, int y, const char* text, const int* color, int alpha, bool draw)
{
    void* surf = ((ClGetSurfaceFn)(CL_SURFACE + g_aotHud.delta))();
    unsigned font = HmFont();
    if (!surf || !font)
        return 0;
    wchar_t wide[72];
    int n = 0, w = 0;
    for (; text[n] && n < 71; n++)
        wide[n] = (unsigned char)text[n];
    wide[n] = 0;
    for (int i = 0; i < n; i++)
        w += Vcall<int>(surf, 0x218, font, (int)wide[i]);
    if (draw)
    {
        Vcall(surf, 0xf8, font);
        Vcall(surf, 0xfc, (unsigned)color[0] | (unsigned)color[1] << 8 | (unsigned)color[2] << 16 | (unsigned)alpha << 24);
        Vcall(surf, 0x104, x, y);
        Vcall(surf, 0x10c, (const wchar_t*)wide, n);
    }
    return w;
}

static void HcDraw(); // hud_custom.inl: the player's own HUD
static void MpDraw(); // mission_panel.inl: the orders and missions, with a key
static void TfFrame(); // texture_filter.inl: textures sharp in the distance
static void KtFrame(); // music_kit.inl: songs of the player's own
static int HookedClHudRedraw(float time, int intermission)
{
    int r = g_clHudRedraw(time, intermission);
    if (intermission)
        return r;
    HudMarksDraw();
    HcDraw();
    MpDraw();
    KtFrame();
    TfFrame();
    __try
    {
        AotHudDraw();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        static int faults = 0;
        if (faults++ < 5)
            Log("Attack on Titan: exception 0x%08lX drawing the gas gauge (left to the centre text)", GetExceptionCode());
        g_aotHud.ok = false;
    }
    return r;
}

// from AotFrame and the first picture of a match (HmView): the HUD hook, once client.dll is there and as expected
static void AotHudInstall()
{
    AotHud& h = g_aotHud;
    if (h.checked)
        return;
    HMODULE cl = GetModuleHandleA("client.dll");
    if (!cl)
        return;
    h.checked = true;
    IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)((unsigned char*)cl + ((IMAGE_DOS_HEADER*)cl)->e_lfanew);
    h.delta = (DWORD)cl - nt->OptionalHeader.ImageBase;
    unsigned char* redraw = (unsigned char*)(CL_HUD_REDRAW + h.delta);
    unsigned char* surface = (unsigned char*)(CL_SURFACE + h.delta);
    const unsigned char r[] = { 0x55, 0x8b, 0xec, 0x8d, 0x45, 0x0c, 0x50, 0x8d, 0x45, 0x08, 0x50 };
    const unsigned char sfc[] = { 0xa1 }; // mov eax, [surface]
    h.ok = Readable(redraw, sizeof(r)) && !memcmp(redraw, r, sizeof(r)) && Readable(surface, 6) &&
           !memcmp(surface, sfc, 1) && *(DWORD*)(surface + 1) == 0x03e3b384 + h.delta;
    if (h.ok)
        g_clHudRedraw = (ClHudRedrawFn)DetourCdecl(redraw, 6, (void*)HookedClHudRedraw);
    h.ok = h.ok && g_clHudRedraw;
    Log("HUD: %s", h.ok ? "the marks of the plugins' modes and Attack on Titan's gas gauge are drawn on it"
                        : "client.dll isn't the expected one: no marks, and Attack on Titan's gas stays a centre text");
}

// the centre text is for players whose screen doesn't show the gauge
static bool AotHudShown(void* e)
{
    return g_aotHud.ok && e == YourEdict() && GetTickCount() - g_aotHud.drawnAt < 1000;
}
