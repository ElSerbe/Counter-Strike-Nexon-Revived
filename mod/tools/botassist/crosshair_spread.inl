// ---------------------------------------------------------------- the crosshair opens as far as the bullets can go
// The game's crosshair opens by a table of its own: so much for each weapon, twice as much in the air, half as much crouched, and
// a little more at each shot. Where the bullets go is another thing. "crosshair_moves=spread" (view_options.inl, for the player's
// own crosshair and for the game's) opens it to the edge of the cone the weapon's bullets really fall in, standing, crouched,
// walking, running or in the air, and as it grows while the trigger is held.
//
// The spread is the one of the shots themselves: this PC works out the player's own shots before the host answers, so a guest has
// them too. client.dll 0x025d4790 = FireBullets3 (thiscall, "ret 0x48": where to, from 1-3, direction 4-6, spread 7, ..., whether
// it has a seed 13, the seed 15), once for each bullet and again while the host hasn't answered (the same seed: not another shot).
// 0x02569990 = the shots of the events (cdecl: whose 0, how many 4, spread 7: a pointer): the shotguns, whose pellets don't go
// through the other. A bullet falls within "spread" of where it's aimed at, in tangents: on the screen, that by the pixels
// a tangent takes (asked to the game with two points, so it's right with any field of view).
// What a weapon has before the first shot, in each way of standing, is what its first shot had there; until it has fired there,
// what it had in another one by VS_LIKE. The weapons without bullets (projectiles, beams) open as the game's does.
enum { VS_STAND, VS_DUCK, VS_WALK, VS_RUN, VS_AIR, VS_WAYS };
static const float VS_LIKE[VS_WAYS] = { 1, 0.8f, 1, 3, 8 };
struct VsAim
{
    float rest[VS_WAYS] = { -1, -1, -1, -1, -1 };
    int told = 0;
};
static std::unordered_map<int, VsAim> g_vsAims; // by the weapon's number
static int g_vsWeapon = 0, g_vsWay = VS_STAND, g_vsShots = 0;
static float g_vsWide = 0, g_vsShot = 0;    // how open it is now, and what the last shot had (tangents)
static float g_vsSmooth = 0, g_vsJump = 0;  // the opening of what isn't by the spread (pixels); 1 at each shot, and down
static double g_vsShotAt = -10, g_vsAt = 0;
static float g_vsAhead[3], g_vsBeside[3];   // two points 0.1 apart, in tangents

static float VsRest(const VsAim& a, int way)
{
    if (a.rest[way] >= 0)
        return a.rest[way];
    for (int k : { VS_STAND, VS_WALK, VS_DUCK, VS_RUN, VS_AIR })
        if (a.rest[k] >= 0)
            return (std::min)(0.25f, a.rest[k] * VS_LIKE[way] / VS_LIKE[k]);
    return -1;
}

// a shot of the player's, with that spread
static void VsFired(float spread, double now)
{
    if (!(spread >= 0 && spread < 2) || !g_vsWeapon)
        return;
    VsAim& a = g_vsAims[g_vsWeapon];
    float& r = a.rest[g_vsWay];
    if (now - g_vsShotAt > 0.35 || r < 0 || spread < r)
        r = spread;
    if (now - g_vsShotAt < 0.001 && spread < g_vsShot) // (several at once: the widest)
        return;
    g_vsShot = spread;
    g_vsShotAt = now;
}

static float VsEase(float from, float to, double dt, double seconds) { return to + (from - to) * (float)exp(-dt / seconds); }

// once for each picture. close: seconds it takes to close
static void VsStep(int weapon, int way, int shots, float close, double now)
{
    double dt = (std::max)(0.0, (std::min)(0.1, now - g_vsAt));
    g_vsAt = now;
    if (weapon != g_vsWeapon)
    {
        g_vsWeapon = weapon;
        g_vsWide = g_vsSmooth = g_vsJump = 0;
        g_vsShotAt = -10;
    }
    g_vsWay = way;
    g_vsJump = shots > g_vsShots ? 1.0f : VsEase(g_vsJump, 0, dt, 0.05);
    g_vsShots = shots;
    auto it = g_vsAims.find(weapon);
    float to = it == g_vsAims.end() ? -1 : VsRest(it->second, way);
    if (to >= 0 && now - g_vsShotAt < 0.12)
        to = (std::max)(to, g_vsShot);
    g_vsWide = to < 0 ? -1 : VsEase((std::max)(0.0f, g_vsWide), to, dt, to > g_vsWide ? 0.025 : (std::max)(0.01f, close / 3));
}

// how much more open it is than still, in pixels. gap: what separates its lines when still; perTan: pixels in a tangent;
// game: what the game's opening would be
static float VsOpen(bool spread, float amount, float jump, float close, float gap, float perTan, float game, int height, double dt)
{
    float open;
    if (spread && g_vsWide >= 0)
        open = (std::max)(0.0f, g_vsWide * perTan * amount - gap);
    else
        open = g_vsSmooth = game * amount >= g_vsSmooth ? game * amount : VsEase(g_vsSmooth, game * amount, dt, (std::max)(0.01f, close / 3));
    return (std::min)(open + g_vsJump * jump * height / 60.0f, height / 2.5f);
}

// ---- client.dll
static const DWORD VS_BULLET = 0x025d4790, VS_EVENT = 0x02569990, VS_SHOTS = 0x03a835c4, VS_FLAGS = 0x03a835c8, VS_SPEED = 0x03a835d4, VS_LOCAL = 0x03a83a68;
static void *g_vsBullet = nullptr, *g_vsEvent = nullptr;
static int g_vsSeeds[16], g_vsSeed = 0;

static void __cdecl VsBullet(const DWORD* a) // a: its arguments
{
    int seed = (int)a[15];
    if (a[13])
    {
        for (int s : g_vsSeeds)
            if (s == seed)
                return;
        g_vsSeeds[g_vsSeed++ & 15] = seed;
    }
    VsFired(*(const float*)&a[7], PerfNow());
}

static void __cdecl VsEvent(const DWORD* a)
{
    if ((int)a[4] < 2 || !Readable((void*)a[7], 4))
        return;
    unsigned char* (__cdecl * local)() = VcC<unsigned char*(__cdecl*)()>(VS_LOCAL);
    unsigned char* e = local ? local() : nullptr;
    if (e && *(int*)e == (int)a[0])
        VsFired(*(const float*)a[7], PerfNow());
}

// (seen in passing: the registers and the arguments stay as they were)
static __declspec(naked) void HookedVsBullet()
{
    __asm {
        pushad
        lea eax, [esp + 36]
        push eax
        call VsBullet
        add esp, 4
        popad
        jmp dword ptr [g_vsBullet]
    }
}
static __declspec(naked) void HookedVsEvent()
{
    __asm {
        pushad
        lea eax, [esp + 36]
        push eax
        call VsEvent
        add esp, 4
        popad
        jmp dword ptr [g_vsEvent]
    }
}

// a gun of a mod with its own shots, in the hand of whoever plays on the host (custom_shots.inl): degrees to each side
static void VsOwnShot(void* owner, float degrees)
{
    if (g_vsBullet && g_IndexOfEdict && g_IndexOfEdict(owner) == 1)
        VsFired(tanf((std::min)(60.0f, degrees) / RAD), PerfNow());
}

static void VsView(const float* ref) // the picture's camera: ref_params_t, vieworg 0, viewangles 3
{
    float p = ref[3] / RAD, y = ref[4] / RAD, f[3] = { cosf(p) * cosf(y), cosf(p) * sinf(y), -sinf(p) }, r[3] = { sinf(y), -cosf(y), 0 };
    for (int k = 0; k < 3; k++)
    {
        g_vsAhead[k] = ref[k] + f[k] * 1000;
        g_vsBeside[k] = g_vsAhead[k] + r[k] * 100;
    }
}

static float VsPerTan(int width) // pixels
{
    void** tri = VcC<void**>(VC_TRIAPI);
    float a[3] = {}, b[3] = {}, k = width / 2.0f;
    if (tri && !((int (*)(float*, float*))tri[12])(g_vsAhead, a) && !((int (*)(float*, float*))tri[12])(g_vsBeside, b))
        k = fabsf(b[0] - a[0]) * width / 2 / 0.1f;
    return k > width / 8.0f && k < width * 8.0f ? k : width / 2.0f;
}

static void VsPicture(int weapon, float close)
{
    int flags = VcC<int>(VS_FLAGS);
    float speed = VcC<float>(VS_SPEED);
    VsStep(weapon, !(flags & 0x200) ? VS_AIR : speed > 140 ? VS_RUN : flags & 0x4000 ? VS_DUCK : speed > 5 ? VS_WALK : VS_STAND, VcC<int>(VS_SHOTS), close, PerfNow());
    static int told = 0;
    auto it = g_vsAims.find(weapon);
    if (it != g_vsAims.end() && it->second.told != 1 + g_vsWay && it->second.rest[g_vsWay] >= 0 && told < 40)
    {
        it->second.told = 1 + g_vsWay;
        told++;
        static const char* const ways[] = { "standing", "crouched", "walking", "running", "in the air" };
        Log("crosshair: weapon %d %s: spread %.4f, %.0f pixels a tangent", weapon, ways[g_vsWay], it->second.rest[g_vsWay], VsPerTan(VcC<int>(VC_WIDTH)));
    }
}

static void InstallCrosshairSpread() // (g_vcClient is set)
{
    static const unsigned char bullet[] = { 0x55, 0x8b, 0xec, 0x51, 0x56, 0x8b, 0xf1, 0xff, 0x15 }, event[] = { 0x55, 0x8b, 0xec, 0x6a, 0xff, 0x68 };
    bool a = VcHook(VS_BULLET + g_vcClient, bullet, sizeof(bullet), 5, (void*)HookedVsBullet, &g_vsBullet),
         b = VcHook(VS_EVENT + g_vcClient, event, sizeof(event), 5, (void*)HookedVsEvent, &g_vsEvent);
    if (!a || !b)
        Log("view: client.dll isn't the expected one: the crosshair can't open by the weapon's spread");
}
