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

static void HmDraw(HmMark* marks, int count)
{
    DWORD now = GetTickCount();
    if (!g_hmViewAt || static_cast<LONG>(now - g_hmViewAt) > 500)
        return;
    int w = VcC<int>(VC_WIDTH), h = VcC<int>(VC_HEIGHT);
    void** tri = VcC<void**>(VC_TRIAPI);
    if (w < 320 || h < 240 || !tri)
        return;
    auto fill = (void (*)(int, int, int, int, int, int, int, int))VcC<void*>(VC_FILL_BLEND);
    int wrote = 0;
    for (int i = 0; i < count; ++i)
    {
        auto& m = marks[i];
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

#include "../debug/bridge.h"

// Local debug overlay. Server snapshots provide bounds even when a bot is
// occluded. Model bones come from the renderer and expire when it stops drawing.
struct DebugVisual
{
    DWORD until = 0;
    int slot = 0;
    V3 low{}, high{};
    int health = 0, maximum = 0;
    unsigned bits = 0;
    int color[3]{};
    char name[48]{};
};
static DebugVisual g_debugVisuals[32];

struct DebugBones
{
    DWORD until = 0;
    int count = 0, head = -1, headPointCount = 0;
    int parent[128]{};
    V3 at[128]{};
    V3 headPoints[28]{};
};
static DebugBones g_debugBones[65];

static void DebugCaptureBones(unsigned char* renderer)
{
    __try
    {
        const unsigned char* entity = *(unsigned char**)(renderer + 0x30);
        if (!entity || !Readable(entity, 8))
            return;
        const int slot = *reinterpret_cast<const int*>(entity);
        if (slot < 1 || slot >= _countof(g_debugBones))
            return;
        bool tracked = false;
        const DWORD now = GetTickCount();
        for (const auto& v : g_debugVisuals)
            if (v.slot == slot && v.until && static_cast<LONG>(v.until - now) > 0 &&
                (v.bits & (Debug::Skeleton | Debug::Head)))
                tracked = true;
        if (!tracked)
            return;
        const auto header = *(const unsigned char**)(renderer + 0x44);
        const auto matrix = *(const float(**)[4])(renderer + 0x40a8);
        if (!header || !matrix || !Readable(header, 0xa4))
            return;
        const int count = F<int>(const_cast<unsigned char*>(header), 0x8c);
        const int offset = F<int>(const_cast<unsigned char*>(header), 0x90);
        if (count <= 0 || count > 128 || offset < 0x94 || offset > 0x100000 ||
            !Readable(header + offset, count * 0x70) || !Readable(matrix, count * 3 * sizeof(*matrix)))
            return;
        DebugBones& bones = g_debugBones[slot];
        bones.count = count;
        bones.head = -1;
        bones.headPointCount = 0;
        for (int i = 0; i < count; ++i)
        {
            const char* name = reinterpret_cast<const char*>(header + offset + i * 0x70);
            if (!_strnicmp(name, "Bip01 Head", 32) || !_strnicmp(name, "head", 32) ||
                (bones.head < 0 && !_strnicmp(name, "Bip02 Head", 32)))
                bones.head = i;
            bones.parent[i] = *reinterpret_cast<const int*>(header + offset + i * 0x70 + 0x20);
            bones.at[i] = {matrix[i * 3][3], matrix[i * 3 + 1][3], matrix[i * 3 + 2][3]};
        }
        struct HeadHitbox
        {
            int bone, group;
            V3 low, high;
        };
        static_assert(sizeof(HeadHitbox) == 32, "Studio hitbox layout");
        const int hitboxCount = *reinterpret_cast<const int*>(header + 0x9c);
        const int hitboxOffset = *reinterpret_cast<const int*>(header + 0xa0);
        if (hitboxCount > 0 && hitboxCount <= 512 && hitboxOffset >= 0xa4 && hitboxOffset <= 0x100000 &&
            Readable(header + hitboxOffset, hitboxCount * sizeof(HeadHitbox)))
        {
            const auto hitboxes = reinterpret_cast<const HeadHitbox*>(header + hitboxOffset);
            for (int i = 0; i < hitboxCount && bones.headPointCount + 7 <= _countof(bones.headPoints); ++i)
            {
                const auto& box = hitboxes[i];
                if (box.group != 1 || box.bone < 0 || box.bone >= count)
                    continue;
                const V3 center = (box.low + box.high) * 0.5f, inset = (box.high - box.low) * 0.22f;
                if (inset.x < 0 || inset.y < 0 || inset.z < 0 || Len(inset) > 32.0f)
                    continue;
                const auto transform = matrix + box.bone * 3;
                const V3 sample[] = {center, center + V3{inset.x, 0, 0}, center - V3{inset.x, 0, 0},
                    center + V3{0, inset.y, 0}, center - V3{0, inset.y, 0},
                    center + V3{0, 0, inset.z}, center - V3{0, 0, inset.z}};
                for (V3 p : sample)
                    bones.headPoints[bones.headPointCount++] = {
                        transform[0][0] * p.x + transform[0][1] * p.y + transform[0][2] * p.z + transform[0][3],
                        transform[1][0] * p.x + transform[1][1] * p.y + transform[1][2] * p.z + transform[1][3],
                        transform[2][0] * p.x + transform[2][1] * p.y + transform[2][2] * p.z + transform[2][3]};
            }
        }
        bones.until = now + 300;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

using DebugFill = void (*)(int, int, int, int, int, int, int, int);
using DebugProject = int (*)(float*, float*);

static bool DebugHudProject(DebugProject project, V3 at, int w, int h, int& x, int& y)
{
    float position[]{at.x, at.y, at.z}, screen[3]{};
    if (project(position, screen) || !std::isfinite(screen[0]) || !std::isfinite(screen[1]) ||
        fabsf(screen[0]) > 2.0f || fabsf(screen[1]) > 2.0f)
        return false;
    x = static_cast<int>((1 + screen[0]) * w / 2);
    y = static_cast<int>((1 - screen[1]) * h / 2);
    return true;
}

static void DebugHudLine(DebugFill fill, int x0, int y0, int x1, int y1, int w, int h, const int* rgb, int alpha)
{
    const int dx = x1 - x0, dy = y1 - y0;
    const int steps = (std::max)(1, (std::min)(180, (std::max)(abs(dx), abs(dy))));
    for (int i = 0; i <= steps; ++i)
    {
        const int x = x0 + dx * i / steps, y = y0 + dy * i / steps;
        if (x >= 0 && x < w - 1 && y >= 0 && y < h - 1)
            fill(x, y, 2, 2, rgb[0], rgb[1], rgb[2], alpha);
    }
}

static SRWLOCK g_overlayLock = SRWLOCK_INIT;
static Debug::OverlayMark g_overlayFrame[Debug::OverlayCapacity];
static Debug::OverlayMark g_overlayWork[Debug::OverlayCapacity];
static DWORD g_overlayAt;
static int g_overlayCount, g_overlayW, g_overlayH, g_overlayWorkCount;

extern "C" __declspec(dllexport) int __cdecl RevivedDebugReadOverlay(Debug::OverlayMark* out, int limit, int* w, int* h)
{
    if (!out || limit <= 0 || !w || !h)
        return 0;
    AcquireSRWLockShared(&g_overlayLock);
    const int count = g_overlayAt && GetTickCount() - g_overlayAt <= 180
        ? (std::min)(limit, g_overlayCount) : 0;
    memcpy(out, g_overlayFrame, count * sizeof(*out));
    *w = g_overlayW;
    *h = g_overlayH;
    ReleaseSRWLockShared(&g_overlayLock);
    return count;
}

static void DebugPublishOverlay(int w, int h)
{
    AcquireSRWLockExclusive(&g_overlayLock);
    g_overlayCount = g_overlayWorkCount;
    memcpy(g_overlayFrame, g_overlayWork, g_overlayCount * sizeof(*g_overlayWork));
    g_overlayW = w;
    g_overlayH = h;
    g_overlayAt = GetTickCount();
    ReleaseSRWLockExclusive(&g_overlayLock);
}

static void DebugQueueOverlay(int kind, int x, int y, int a, int b, const int* rgb, const char* label = nullptr)
{
    if (g_overlayWorkCount == Debug::OverlayCapacity)
        return;
    auto& item = g_overlayWork[g_overlayWorkCount++];
    item = {kind, x, y, a, b, RGB(rgb[0], rgb[1], rgb[2]), {}};
    if (label)
        snprintf(item.text, sizeof(item.text), "%.47s", label);
}

struct DebugCanvas
{
    DebugFill fill;
    bool separate;
    int width, height;

    void Rect(int x, int y, int w, int h, const int* rgb, int alpha) const
    {
        if (separate)
            DebugQueueOverlay(Debug::OverlayRect, x, y, w, h, rgb);
        else
            fill(x, y, w, h, rgb[0], rgb[1], rgb[2], alpha);
    }

    void Line(int x, int y, int a, int b, const int* rgb, int alpha) const
    {
        if (separate)
            DebugQueueOverlay(Debug::OverlayLine, x, y, a, b, rgb);
        else
            DebugHudLine(fill, x, y, a, b, width, height, rgb, alpha);
    }

    void Text(int x, int y, const char* text, const int* rgb) const
    {
        if (separate)
            DebugQueueOverlay(Debug::OverlayText, x, y, 0, 0, rgb, text);
        else
            HmText(x, y, text, rgb, 235, true);
    }
};

static void DebugHudDraw()
{
    const DWORD now = GetTickCount();
    if (!g_hmViewAt || static_cast<LONG>(now - g_hmViewAt) > 500)
        return;
    const int w = VcC<int>(VC_WIDTH), h = VcC<int>(VC_HEIGHT);
    void** tri = VcC<void**>(VC_TRIAPI);
    if (w < 320 || h < 240 || !tri)
        return;
    auto fill = reinterpret_cast<DebugFill>(VcC<void*>(VC_FILL_BLEND));
    auto project = reinterpret_cast<DebugProject>(tri[12]);
    if (!fill || !project)
        return;
    g_overlayWorkCount = 0;
    for (const auto& v : g_debugVisuals)
    {
        if (!(v.bits & Debug::Overlay) || !v.until || static_cast<LONG>(v.until - now) <= 0)
            continue;
        int x0 = w, y0 = h, x1 = 0, y1 = 0, corners = 0;
        for (int i = 0; i < 8; ++i)
        {
            int x, y;
            if (!DebugHudProject(project, {i & 1 ? v.high.x : v.low.x, i & 2 ? v.high.y : v.low.y,
                                             i & 4 ? v.high.z : v.low.z}, w, h, x, y))
                continue;
            x0 = (std::min)(x0, x);
            x1 = (std::max)(x1, x);
            y0 = (std::min)(y0, y);
            y1 = (std::max)(y1, y);
            ++corners;
        }
        if (corners < 4 || x1 < 2 || y1 < 2 || x0 >= w - 2 || y0 >= h - 2)
            continue;
        x0 = (std::max)(3, x0);
        y0 = (std::max)(3, y0);
        x1 = (std::min)(w - 3, x1);
        y1 = (std::min)(h - 3, y1);
        if (x1 - x0 < 4)
            x1 = (std::min)(w - 2, x0 + 4);
        if (y1 - y0 < 8)
            y1 = (std::min)(h - 2, y0 + 8);
        const int* rgb = v.color;
        const DebugCanvas canvas{fill, (v.bits & Debug::Stream) != 0, w, h};
        if (v.bits & Debug::Box)
        {
            canvas.Rect(x0, y0, x1 - x0, 2, rgb, 220);
            canvas.Rect(x0, y1, x1 - x0, 2, rgb, 220);
            canvas.Rect(x0, y0, 2, y1 - y0, rgb, 220);
            canvas.Rect(x1, y0, 2, y1 - y0, rgb, 220);
        }
        if (v.bits & Debug::Snap)
            canvas.Line(w / 2, h - 4, (x0 + x1) / 2, y1, rgb, 185);
        if (v.bits & Debug::Health)
        {
            if (v.maximum > 0)
            {
                const int hp = (std::max)(0, (std::min)(v.maximum, v.health));
                const int height = (y1 - y0) * hp / v.maximum;
                const int barBackground[] = {12, 18, 28}, barHealth[] = {86, 237, 140};
                canvas.Rect(x0 - 3, y0, 3, y1 - y0, barBackground, 190);
                if (height)
                    canvas.Rect(x0 - 3, y1 - height, 3, height, barHealth, 255);
            }
            char health[24];
            snprintf(health, sizeof(health), "%d HP", v.health);
            canvas.Text(x0, y1 + 3, health, rgb);
        }
        if ((v.bits & Debug::Names) && *v.name)
            canvas.Text(x0, (std::max)(0, y0 - 19), v.name, rgb);
        if ((v.bits & Debug::Skeleton) && v.slot > 0 && v.slot < _countof(g_debugBones))
        {
            const auto& bones = g_debugBones[v.slot];
            if (static_cast<LONG>(bones.until - now) <= 0)
                continue;
            for (int i = 0; i < bones.count; ++i)
            {
                const int parent = bones.parent[i];
                int a, b, c, d;
                if (parent >= 0 && parent < bones.count &&
                    DebugHudProject(project, bones.at[i], w, h, a, b) &&
                    DebugHudProject(project, bones.at[parent], w, h, c, d))
                    canvas.Line(a, b, c, d, rgb, 230);
            }
        }
    }
    DebugPublishOverlay(w, h);
}

static void HudMarksDraw()
{
    __try
    {
        HmDraw(g_hmMarks, _countof(g_hmMarks));
        DebugHudDraw();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        static int faults = 0;
        memset(g_hmMarks, 0, sizeof(g_hmMarks));
        if (faults++ < 3)
            Log("marks on the screen: exception 0x%08lX", GetExceptionCode());
    }
}
