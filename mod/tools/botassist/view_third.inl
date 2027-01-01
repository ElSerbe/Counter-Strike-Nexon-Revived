// ---------------------------------------------------------------- third person: a camera over the shoulder, and third person anywhere
// Console commands, for whoever plays on this PC, in anybody's match; kept in Bin\botassist_view.txt.
//   cl_shoulder 1           the camera of third person (Manhunt's, Beast's, a weapon's...) is over the right shoulder, a bit up, so the
//                           character isn't in the middle of what one aims at. 2: the left one. 0: behind the head, as the game
//   cl_thirdperson 0/1      third person in every mode ("cl_thirdperson toggle" for a key). First person while looking through a scope
//   cl_thirdperson_distance 110   how far behind, when it's that one: the wheel keeps changing weapons. In a mode's own the wheel does
//
// The game's third person (client.dll 0x02a58f10, stdcall, what the server's message MPToCL 0xbf calls) has two types: 1 behind the player and
// 2 from above (Scenario TX). Only the first is touched: cam_contain is 1 in it. V_CalcRefdef puts the camera straight behind the eyes;
// here it's put again, from the shoulder and then back, each stretch stopped by the walls.
// The shots leave the eyes along the angles of the usercmd. With the camera to one side they'd go beside the crosshair, so CL_CreateMove
// is hooked: what's in the middle of the screen is looked for from the camera, and the usercmd looks at it from the eyes. The way one
// walks is turned back as much. Nothing else of the game knows: the mouse turns the same angles as ever.
static const DWORD VT_SWITCH = 0x02a58f10, VT_CREATE_MOVE = 0x02a9d2e0, VT_CVAR_FLOAT = 0x03a839d8, VT_EVENTS = 0x03a83aec;
static const float VT_WALL = 6, VT_NEAREST = 120; // kept off the walls; nothing nearer than this is aimed at from the side
typedef void(__stdcall* VtSwitchFn)(unsigned type, int least, int most, int yaw, int pitch);
typedef void (*VtMoveFn)(float time, void* cmd, int active);
static VtMoveFn g_vtMove;
static VtSwitchFn g_vtSwitch;
static bool g_vtMine = false;          // the third person that's on is this one's, not the mode's
static float g_vtBack = 0;             // how far the camera is, after the walls
static float g_vtEye[3], g_vtCamera[3]; // of the last picture
static DWORD g_vtAt = 0;               // when (0: not from a shoulder)

static float VtCvar(const char* name) { return ((float (*)(const char*))VcC<void*>(VT_CVAR_FLOAT))(name); }

// how much of the way is free, 0-1; to: where it stops. With the engine's trace for the weapons' effects (event_api_t: +0x20 the entity
// of a trace, +0x28 prediction, +0x2c/+0x30 keep and give back, +0x34 the players, +0x38 hull, +0x3c trace), which knows the flags of
// pm_defs.h. PM_TraceLine doesn't: with "world only" it gives back the trace before, and it takes models for boxes, so in Manhunt,
// among trees, the camera never left the head
struct VtHit
{
    int t[32]; // pmtrace_t: allsolid, startsolid, inopen, inwater, fraction, end, plane (4), ent...
    float free() const
    {
        float f = t[1] ? 0 : *(const float*)(t + 4);
        return f >= 0 && f <= 1 ? f : 0;
    }
};
static unsigned char* VtApi() { return VcC<unsigned char*>(VT_EVENTS); }

static VtHit VtRay(const float* from, const float* to, int flags)
{
    float a[3] = { from[0], from[1], from[2] }, b[3] = { to[0], to[1], to[2] };
    VtHit h;
    memset(&h, 0, sizeof(h));
    (*(void (**)(int))(VtApi() + 0x38))(2); // a point
    (*(void (**)(float*, float*, int, int, void*))(VtApi() + 0x3c))(a, b, flags, -1, h.t);
    return h;
}

// for the camera: the walls and the map's own blocks, not the people (one standing on the shoulder's side put it behind the head) nor
// other models, nor the blocks nobody sees and the ones one is inside of
static float VtRoom(const float* from, const float* to, float* end)
{
    VtHit h = VtRay(from, to, 1 | 4 /* PM_STUDIO_IGNORE, PM_GLASS_IGNORE */);
    int who = h.free() < 1 ? (*(int (**)(void*))(VtApi() + 0x20))(h.t) : 0;
    unsigned char* e = who > 0 ? ((unsigned char* (*)(int))VcC<void*>(OE_ENTITY))(who) : nullptr;
    int mode = e ? *(int*)(e + OE_ENT_MODE) : 0, amount = e ? *(int*)(e + OE_ENT_AMOUNT) : 0;
    if ((who >= 1 && who <= 64) || (who > 0 && h.t[1]) || (mode && amount < 20))
        h = VtRay(from, to, 8 /* PM_WORLD_ONLY */);
    float f = h.free();
    for (int k = 0; k < 3; k++)
        end[k] = from[k] + (to[k] - from[k]) * f;
    return f;
}

static void VtAxes(const float* angles, float* f, float* r, float* u)
{
    float p = angles[0] / RAD, y = angles[1] / RAD, sp = sinf(p), cp = cosf(p), sy = sinf(y), cy = cosf(y);
    float axes[3][3] = { { cp * cy, cp * sy, -sp }, { sy, -cy, 0 }, { sp * cy, sp * sy, cp } };
    memcpy(f, axes[0], 12), memcpy(r, axes[1], 12), memcpy(u, axes[2], 12);
}

static void VtView(float* ref)
{
    const int* n = (const int*)ref; // ref_params_t: view_options.inl
    g_vtAt = 0;
    const VcSettings& s = Vc();
    if ((!s.shoulder && !g_vtMine) || n[35] <= 0 || n[19] || !g_vcThirdPerson || !g_vcThirdPerson() || !g_vtMove)
        return (void)(g_vtBack = 0);
    unsigned char* me = ((unsigned char* (*)())VcC<void*>(OE_LOCAL))();
    if (!me || *(int*)me != n[44] || VtCvar("cam_contain") < 0.5f)
        return (void)(g_vtBack = 0);
    float f[3], r[3], u[3], eye[3], side[3], back[3], want = g_vtMine ? s.thirdBack : (std::max)(40.0f, (std::min)(300.0f, VtCvar("cam_idealdist")));
    VtAxes(ref + 3, f, r, u);
    float right = (s.shoulder == 2 ? -1 : s.shoulder ? 1 : 0) * (22 + (std::max)(0.0f, want - 70) * 0.1f), up = s.shoulder ? 5.0f : 12.0f;
    for (int k = 0; k < 3; k++)
    {
        eye[k] = ref[25 + k] + ref[28 + k];
        side[k] = eye[k] + r[k] * right + (k == 2 ? up : 0);
    }
    // a wall at that side: nearer to the head
    float at[3], far1[3], len = sqrtf(right * right + up * up);
    for (int k = 0; k < 3; k++)
        far1[k] = eye[k] + (side[k] - eye[k]) * (len + VT_WALL) / len;
    float free1 = (std::max)(0.0f, VtRoom(eye, far1, at) * (len + VT_WALL) - VT_WALL) / len;
    for (int k = 0; k < 3; k++)
    {
        at[k] = eye[k] + (side[k] - eye[k]) * free1;
        back[k] = at[k] - f[k] * (want + VT_WALL);
    }
    float hit[3], room = (std::max)(0.0f, VtRoom(at, back, hit) * (want + VT_WALL) - VT_WALL), dt = (std::max)(0.0f, (std::min)(0.1f, ref[15]));
    g_vtBack = g_vtBack <= 0 || room < g_vtBack ? room : g_vtBack + (room - g_vtBack) * (1 - expf(-dt * 9)); // (nearer at once, farther little by little)
    for (int k = 0; k < 3; k++)
    {
        g_vtCamera[k] = ref[k] = at[k] - f[k] * g_vtBack;
        g_vtEye[k] = eye[k];
    }
    g_vtAt = GetTickCount() | 1;
    // so near that one would see the inside of the head: one's own body fades out (the next packet brings it back)
    float d[3] = { ref[0] - eye[0], ref[1] - eye[1], ref[2] - eye[2] }, away = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    static bool faded = false;
    if (away < 44)
        *(int*)(me + OE_ENT_MODE) = 2, *(int*)(me + OE_ENT_AMOUNT) = (std::max)(0, (std::min)(255, (int)((away - 26) * 14))), faded = true;
    else if (faded)
        *(int*)(me + OE_ENT_MODE) = 0, faded = false;
}

static int VtOwn()
{
    unsigned char* me = ((unsigned char* (*)())VcC<void*>(OE_LOCAL))();
    return me ? *(int*)me : 0;
}

// the angles from the eyes to what's in the middle of the screen
static bool VtAim(const float* view, float* out)
{
    float f[3], r[3], u[3], from[3], to[3], d[3];
    VtAxes(view, f, r, u);
    float ahead = 0;
    for (int k = 0; k < 3; k++)
        ahead += (g_vtEye[k] - g_vtCamera[k]) * f[k];
    ahead = (std::max)(0.0f, ahead);
    for (int k = 0; k < 3; k++) // (from beside the head on: what's between the camera and the player isn't aimed at)
    {
        from[k] = g_vtCamera[k] + f[k] * ahead;
        to[k] = from[k] + f[k] * 8000;
    }
    int own = VtOwn();
    (*(void (**)())(VtApi() + 0x2c))();
    (*(void (**)(int, int))(VtApi() + 0x28))(0, 1);
    (*(void (**)(int))(VtApi() + 0x34))(own - 1); // everybody but oneself
    float far0 = VtRay(from, to, 2 /* PM_STUDIO_BOX: people by their bodies, as a bullet */).free() * 8000;
    (*(void (**)())(VtApi() + 0x30))();
    if (far0 < VT_NEAREST)
        far0 = VT_NEAREST;
    float flat = 0;
    for (int k = 0; k < 3; k++)
        d[k] = from[k] + f[k] * far0 - g_vtEye[k];
    flat = sqrtf(d[0] * d[0] + d[1] * d[1]);
    if (flat < 1)
        return false;
    out[0] = -atan2f(d[2], flat) * RAD;
    out[1] = atan2f(d[1], d[0]) * RAD;
    return fabsf(OeTurn(out[0] - view[0])) < 40 && fabsf(OeTurn(out[1] - view[1])) < 40;
}

// with a weapon in hand: not while choosing a side or a class, nor watching others
static bool VtPlaying()
{
    char* gun = ((char* (*)())VcC<void*>(VC_GET_VIEW_MODEL))();
    return gun && *(void**)(gun + 0xf9c);
}

static void VtSwitch()
{
    const VcSettings& s = Vc();
    if (!g_vtSwitch || !g_vcThirdPerson)
        return;
    bool on = g_vcThirdPerson() != 0, scope = VcC<int>(VC_HUD_FOV) < 55;
    if (g_vtMine && !on) // (the mode's message, or another match)
        g_vtMine = false;
    if (g_vtMine && (!s.third || scope))
    {
        g_vtMine = false;
        g_vtSwitch(0, 0, 0, 0x7fffffff, 0x7fffffff);
    }
    else if (!on && s.third && !scope && g_vcViews > 5 && VtPlaying())
    {
        g_vtSwitch(1, 0, 0, 0x7fffffff, 0x7fffffff);
        g_vtMine = g_vcThirdPerson() != 0;
    }
}

static void VtTurn(unsigned char* cmd)
{
    if (!cmd || !g_vtAt || (int)(GetTickCount() - g_vtAt) > 250) // (from behind the head too: it's 12 u higher than the eyes, #425)
        return;
    float *angles = (float*)(cmd + 4), out[2], was = angles[1];
    if (!(fabsf(angles[0]) <= 90) || !VtAim(angles, out))
        return;
    angles[0] = (std::max)(-89.0f, (std::min)(89.0f, out[0]));
    angles[1] = out[1];
    float a = OeTurn(was - angles[1]) / RAD, *move = (float*)(cmd + 0x10), ahead = move[0], right = move[1];
    move[0] = ahead * cosf(a) + right * sinf(a);
    move[1] = right * cosf(a) - ahead * sinf(a);
}

static void SafeVt(int what, void* data)
{
    __try
    {
        if (what == 0)
            VtSwitch();
        else if (what == 1)
            VtTurn((unsigned char*)data);
        else
            VtView((float*)data);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        static int faults = 0;
        g_vtAt = 0;
        if (faults++ < 3)
            Log("view: exception in third person (%d)", what);
    }
}

static void HookedVtMove(float time, void* cmd, int active)
{
    SafeVt(0, nullptr);
    g_vtMove(time, cmd, active);
    SafeVt(1, cmd);
}

static void InstallViewThird()
{
    static const unsigned char move[] = { 0x55, 0x8b, 0xec, 0x83, 0xe4, 0xf8, 0x83, 0xec, 0x24 }, change[] = { 0x55, 0x8b, 0xec };
    if (g_vtMove)
        return;
    if (Readable((void*)(VT_SWITCH + g_vcClient), 3) && !memcmp((void*)(VT_SWITCH + g_vcClient), change, sizeof(change)))
        g_vtSwitch = (VtSwitchFn)(VT_SWITCH + g_vcClient);
    bool ok = VcHook(VT_CREATE_MOVE + g_vcClient, move, sizeof(move), 6, (void*)HookedVtMove, (void**)&g_vtMove);
    Log("view: third person %s%s", ok ? "ok" : "NOT hooked", g_vtSwitch ? "" : ", its switch isn't the expected one");
}
