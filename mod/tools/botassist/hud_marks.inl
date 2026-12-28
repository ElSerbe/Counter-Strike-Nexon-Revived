// ---------------------------------------------------------------- places marked on the screen, for the plugins' modes
// A diamond with a few words and how far it is, over whatever is in between; at the edge of the screen when it's out of sight. A
// plugin of AMX Mod X sends it to each player as a console command (mark() and unmark() of csnz_modes.inc):
//     csnz_mark <0-7> <x> <y> <z> <r> <g> <b> <seconds> <words>        a place
//     csnz_mark <0-7> @<number> 0 0 <r> <g> <b> <seconds> <words>      a player, wherever they go
//     csnz_mark <0-7>                                                  no more
// Drawn from client.dll's HUD_Redraw (attack_on_titan_hud.inl has it detoured), with the engine's own filled rectangles and letters.
static const DWORD HM_PRINT = 0x03a83a08 /* DrawConsoleString(x, y, text) */, HM_TEXT_COLOR = 0x03a83a0c /* DrawSetTextColor */, HM_TEXT_SIZE = 0x03a83a10 /* DrawConsoleStringLen(text, w, h) */,
                   HM_ENTITY = 0x03a83a70 /* GetEntityByIndex */;
struct HmMark
{
    DWORD until = 0;
    int who = 0, color[3] = {};
    float at[3] = {};
    char text[48] = {};
};
static HmMark g_hmMarks[8];
static unsigned HmFont(); // modes/attack_on_titan_hud.inl: a letter of the game's windows, and its surface
static int HmText(int x, int y, const char* text, const int* color, int alpha, bool draw);
static float g_hmView[6]; // the last picture's eyes and angles
static DWORD g_hmViewAt = 0;
static void AotHudInstall(); // modes/attack_on_titan_hud.inl

static void HmView(const float* ref)
{
    memcpy(g_hmView, ref, sizeof(g_hmView));
    g_hmViewAt = GetTickCount() | 1;
    static bool once = false;
    if (!once)
        once = true, AotHudInstall();
}

static void HmCommand()
{
    auto argv = (const char* (*)(int))VcC<void*>(VW_ARGV);
    int count = ((int (*)())VcC<void*>(VW_ARGC))(), n = count > 1 ? atoi(argv(1)) : -1;
    if (n < 0 || n > 7)
        return;
    HmMark& m = g_hmMarks[n];
    if (count < 9)
    {
        m.until = 0;
        return;
    }
    HmMark f;
    const char* x = argv(2);
    if (*x == '@')
        f.who = atoi(x + 1);
    for (int k = 0; k < 3; k++)
    {
        f.at[k] = (float)atof(argv(2 + k));
        f.color[k] = (std::max)(0, (std::min)(255, atoi(argv(5 + k))));
    }
    for (int k = 9; k < count; k++)
    {
        if (k > 9)
            strcat_s(f.text, " ");
        if (strlen(f.text) + strlen(argv(k)) > sizeof(f.text) - 3)
            break;
        strcat_s(f.text, argv(k));
    }
    f.until = (GetTickCount() + (DWORD)(1000 * (std::max)(0.5f, (std::min)(600.0f, (float)atof(argv(8)))))) | 1;
    m = f;
}

static void HmDraw()
{
    DWORD now = GetTickCount();
    if (!g_hmViewAt || (int)(now - g_hmViewAt) > 500)
        return;
    int w = VcC<int>(VC_WIDTH), h = VcC<int>(VC_HEIGHT);
    void** tri = VcC<void**>(VC_TRIAPI);
    if (w < 320 || h < 240 || !tri)
        return;
    auto fill = (void (*)(int, int, int, int, int, int, int, int))VcC<void*>(VC_FILL_BLEND);
    int wrote = 0;
    for (auto& m : g_hmMarks)
    {
        if (!m.until || (int)(now - m.until) > 0)
            continue;
        float at[3] = { m.at[0], m.at[1], m.at[2] };
        if (m.who > 0)
        {
            unsigned char* e = ((unsigned char* (*)(int))VcC<void*>(HM_ENTITY))(m.who);
            if (!e || !Readable(e + OE_ENT_ORIGIN, 12))
                continue;
            memcpy(at, e + OE_ENT_ORIGIN, 12);
            at[2] += 46;
        }
        float d[3] = { at[0] - g_hmView[0], at[1] - g_hmView[1], at[2] - g_hmView[2] }, away = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]), on[3] = {};
        float f[3], r[3], u[3];
        VtAxes(g_hmView + 3, f, r, u);
        bool behind = ((int (*)(float*, float*))tri[12])(at, on) != 0 || d[0] * f[0] + d[1] * f[1] + d[2] * f[2] <= 0;
        float x = on[0], y = on[1], most = 0.9f;
        bool edge = behind || fabsf(x) > most || fabsf(y) > most;
        if (edge)
        {
            x = d[0] * r[0] + d[1] * r[1] + d[2] * r[2];
            y = d[0] * u[0] + d[1] * u[1] + d[2] * u[2];
            if (behind && fabsf(y) > fabsf(x)) // (right behind: below, not in the sky)
                y = -fabsf(y);
            float big = (std::max)(1.0f, (std::max)(fabsf(x), fabsf(y)));
            x = x / big * most, y = y / big * most * 0.85f;
        }
        int cx = (int)((x + 1) * w / 2), cy = (int)((1 - y) * h / 2), size = (std::max)(6, h / (edge ? 85 : 65));
        float mid = sqrtf(x * x + y * y);
        int a = mid < 0.12f ? 90 : 220; // (where one aims it's hardly there)
        for (int k = -size - 1; k <= size + 1; k++) // the dark edge, and the diamond
            fill(cx - (size + 1 - abs(k)), cy + k, 2 * (size + 1 - abs(k)) + 1, 1, 0, 0, 0, a / 2);
        for (int k = -size; k <= size; k++)
            fill(cx - (size - abs(k)), cy + k, 2 * (size - abs(k)) + 1, 1, m.color[0], m.color[1], m.color[2], a);
        char text[72];
        sprintf_s(text, "%s%s%d m", m.text, *m.text ? "  " : "", (int)(away / 40 + 0.5f));
        int tw = 0, th = 0;
        if (HmFont())
        {
            tw = HmText(0, 0, text, m.color, a, false);
            int x0 = (std::max)(4, (std::min)(w - tw - 4, cx - tw / 2));
            int light[3];
            for (int k = 0; k < 3; k++)
                light[k] = m.color[k] + (255 - m.color[k]) / 3;
            if (!wrote++) // (the first text after another font comes out some lines lower: that one isn't seen)
                HmText(-900, 0, ".", light, 0, true);
            fill(x0 - 4, cy + size + 3, tw + 8, th ? th : h / 50, 0, 0, 0, a / 2);
            HmText(x0, cy + size + 3, text, light, (std::min)(255, a + 60), true);
            continue;
        }
        ((void (*)(const char*, int*, int*))VcC<void*>(HM_TEXT_SIZE))(text, &tw, &th);
        int tx = (std::max)(4, (std::min)(w - tw - 4, cx - tw / 2)), ty = cy + size + 4;
        for (int k = 0; k < 2; k++) // (its shadow first)
        {
            float c = k ? 1.0f / 255 : 0;
            ((void (*)(float, float, float))VcC<void*>(HM_TEXT_COLOR))(m.color[0] * c, m.color[1] * c, m.color[2] * c);
            ((int (*)(int, int, const char*))VcC<void*>(HM_PRINT))(tx + 1 - k, ty + 1 - k, text);
        }
        ((void (*)(float, float, float))VcC<void*>(HM_TEXT_COLOR))(1, 0.7f, 0);
    }
}

static void HudMarksDraw()
{
    __try
    {
        HmDraw();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        static int faults = 0;
        memset(g_hmMarks, 0, sizeof(g_hmMarks));
        if (faults++ < 3)
            Log("marks on the screen: exception 0x%08lX", GetExceptionCode());
    }
}
