// ---------------------------------------------------------------- the weapon in hand: where it is, how big and how it moves
// As CS:GO's and CS2's viewmodel_ settings, for whoever plays on this PC. Set in the launcher (More > Crosshair and camera > Weapon in
// hand), which writes Bin\botassist_view.txt (view_options.inl), or in the console: viewmodel_offset_x, _y, _z, viewmodel_fov,
// viewmodel_bob, viewmodel_bob_style, viewmodel_lag, viewmodel_camera, camera_bob and viewmodel_presetpos.
//   gun_right=0, gun_forward=0, gun_up=0   tenths of a unit from where the game has it
//   gun_fov=90      the field of view it's drawn with: less, bigger; more, smaller and further
//   gun_walk=100    how much it moves when walking, %; gun_walk_style=side: from side to side instead of the game's own
//   camera_walk=100 how much the camera goes up and down when walking, %
//   gun_lag=0       how much it stays behind when the view turns, %
//   gun_camera=100  how much a weapon's own animation moves the camera, % (mods: a bone called "camera", below)
//
// client.dll's V_CalcNormalRefdef (0x02afb1d0) puts it at the eye every picture: the bob b (0x03e38d40, by cl_bob, cl_bobcycle and
// cl_bobup) raises the camera and the weapon by b, takes the weapon 0.4 b forward and turns it: pitch 0.3 b, yaw 0.5 b, roll b.
// The place and the walk are changed right after it, in the entity. The size can't be: the matrix the model is drawn with is, once
// made (accessory_places.inl's hook of StudioSetUpTransform). What's drawn with a field of view of F is what's drawn with 90 with
// everything 1/tan(F/2) times as far from the middle of the view and as far ahead: nothing gets nearer than the camera draws, and
// the flash, which leaves from a bone, goes with the barrel.
// The bone called "camera" of a model for the hands: what it's turned from its rest pose turns the view, the weapon with it (as MMod's
// and MetaHook's). It's read when the bones are made (StudioSetupBones), so the camera follows a picture later.
static const DWORD VW_BOB = 0x03e38d40, VW_IS_PART = 0x03a83ca8 /* another model drawn with the one in hand */, VW_BONES_SLOT = 0x03162464, VW_BONES = 0x02a3e5d0;
// ready-made ones: the game's, near, far, to the side, in the middle
static const float VW_READY[][4] = { { 0, 0, 0, 90 }, { 0, 0, -0.5f, 78 }, { 0, 0, 0, 104 }, { 2.5f, 0, -1, 84 }, { -5.5f, -1, -1, 90 } }; // right, forward, up, field of view
static const int VW_PRESETS = sizeof(VW_READY) / sizeof(*VW_READY);
static void VwPreset(VcSettings& s, int n)
{
    s.gunRight = VW_READY[n][0];
    s.gunForward = VW_READY[n][1];
    s.gunUp = VW_READY[n][2];
    s.gunFov = VW_READY[n][3];
}
static float g_vwEye[3], g_vwAxes[3][3]; // the camera of this picture: where, and its forward, right and up
static float g_vwCamera[3];              // pitch, yaw and roll of the weapon's own camera
static DWORD g_vwCameraAt = 0;
typedef void(__fastcall* VwBonesFn)(unsigned char* self);
static VwBonesFn g_vwBones = nullptr;

static void VwAxes(const float* angles, float out[3][3]) // pitch, yaw, roll (AngleVectors)
{
    float p = angles[0] / RAD, y = angles[1] / RAD, r = angles[2] / RAD, sp = sinf(p), cp = cosf(p), sy = sinf(y), cy = cosf(y), sr = sinf(r), cr = cosf(r);
    float f[3][3] = { { cp * cy, cp * sy, -sp }, { -sr * sp * cy + cr * sy, -sr * sp * sy - cr * cy, -sr * cp }, { cr * sp * cy + sr * sy, cr * sp * sy - sr * cy, cr * cp } };
    memcpy(out, f, sizeof(f));
}

static float VwTurn(float a) { return a - 360 * floorf((a + 180) / 360); }

// after the game's camera and the kick's part (VcTurnCamera)
static void VwView(float* ref)
{
    const VcSettings& s = Vc();
    int* n = (int*)ref;
    char* gun = ((char* (*)())VcC<void*>(VC_GET_VIEW_MODEL))();
    if (!gun || n[17] /* the end of a map */ || n[44] > n[43])
        return;
    float* at = (float*)(gun + 0xc7c);
    auto turn = [&](float pitch, float yaw, float roll) { // its pitch is kept the other way round
        for (int o : { 0xc88, 0x2f0, 0xb5c })
        {
            float* v = (float*)(gun + o);
            v[0] += pitch;
            v[1] += yaw;
            v[2] += roll;
        }
    };
    float dt = (std::max)(0.0f, (std::min)(0.1f, ref[15])), axes[3][3];
    VwAxes(ref + 3, axes);
    float right = s.gunRight, ahead = s.gunForward, up = s.gunUp;
    float b = VcC<float>(VW_BOB), walk = s.gunWalk;
    if (fabsf(b) < 8)
    {
        float less = b * (1 - s.cameraWalk);
        ref[2] -= less;
        at[2] -= less;
        float off = b * (s.gunSide ? 1 : 1 - walk);
        ahead -= 0.4f * off;
        turn(0.3f * off, 0.5f * off, off);
    }
    // from side to side: once to each side every two steps, lowest as it passes the middle
    static float phase = 0, strength = 0, last[2] = {}, behind[2] = {};
    if (s.gunSide)
    {
        float speed = sqrtf(ref[22] * ref[22] + ref[23] * ref[23]) / 250, to = n[20] ? (std::min)(1.2f, speed) : 0;
        strength = to + (strength - to) * expf(-dt / 0.1f);
        phase = fmodf(phase + dt / 0.75f * (0.45f + 0.55f * (std::min)(1.2f, speed)), 1.0f);
        float side = sinf(phase * 6.2831853f) * strength * walk;
        right += 0.7f * side;
        up -= 0.3f * cosf(phase * 12.566371f) * strength * walk;
        turn(0, -0.6f * side, 1.2f * side);
    }
    // behind the view as it turns
    float pitch = ref[3], yaw = ref[4];
    if (s.gunLag > 0)
    {
        float went[2] = { VwTurn(pitch - last[0]), VwTurn(yaw - last[1]) }, keep = expf(-dt / 0.07f);
        bool jumped = fabsf(went[0]) > 60 || fabsf(went[1]) > 60; // a new life, or somebody else's eyes
        for (int k = 0; k < 2; k++)
            behind[k] = jumped ? 0 : (std::max)(-6.0f, (std::min)(6.0f, (behind[k] + went[k]) * keep));
        turn(behind[0] * s.gunLag * 0.6f, -behind[1] * s.gunLag * 0.6f, -behind[1] * s.gunLag * 0.3f);
        right += behind[1] * s.gunLag * 0.12f;
        up += behind[0] * s.gunLag * 0.12f;
    }
    else
        behind[0] = behind[1] = 0;
    last[0] = pitch;
    last[1] = yaw;
    for (int k = 0; k < 3; k++)
        at[k] += axes[0][k] * ahead + axes[1][k] * right + axes[2][k] * up;
    if (g_vwCameraAt && (int)(GetTickCount() - g_vwCameraAt) < 200 && s.gunCamera > 0)
    {
        // about the eye, so the weapon stays where it was on the screen
        float turned[3] = { ref[3] + g_vwCamera[0] * s.gunCamera, ref[4] + g_vwCamera[1] * s.gunCamera, ref[5] + g_vwCamera[2] * s.gunCamera }, now[3][3], off[3];
        VwAxes(turned, now);
        for (int k = 0; k < 3; k++)
            off[k] = at[k] - ref[k];
        for (int k = 0; k < 3; k++)
        {
            at[k] = ref[k];
            for (int a = 0; a < 3; a++)
                at[k] += now[a][k] * (off[0] * axes[a][0] + off[1] * axes[a][1] + off[2] * axes[a][2]);
        }
        turn(-(turned[0] - ref[3]), turned[1] - ref[4], turned[2] - ref[5]);
        float punch[3] = { turned[0] - ref[3], turned[1] - ref[4], turned[2] - ref[5] };
        memcpy(ref + 3, turned, sizeof(turned));
        memcpy(axes, now, sizeof(axes));
        VcCameraTurned(ref, punch);
    }
    memcpy(g_vwEye, ref, sizeof(g_vwEye));
    memcpy(g_vwAxes, axes, sizeof(g_vwAxes));
}

static bool VwInHand(unsigned char* e)
{
    unsigned char* gun = ((unsigned char* (*)())VcC<void*>(VC_GET_VIEW_MODEL))();
    return e && gun && (e == gun || ((int (*)(void*))VcC<void*>(VW_IS_PART))(e));
}

// the matrix a model is about to be drawn with (StudioSetUpTransform): the size of the one in hand
static void VwPlace(unsigned char* self)
{
    float fov = Vc().gunFov;
    if (fabsf(fov - 90) < 0.5f || !VwInHand(*(unsigned char**)(self + 0x30)))
        return;
    float(*m)[4] = *(float(**)[4])(self + 0x40a0);
    float k = 1 / tanf(fov / 2 / RAD);
    const float* f = g_vwAxes[0];
    for (int c = 0; m && c < 4; c++)
    {
        float v[3] = { m[0][c], m[1][c], m[2][c] };
        for (int i = 0; c == 3 && i < 3; i++)
            v[i] -= g_vwEye[i];
        float ahead = (v[0] * f[0] + v[1] * f[1] + v[2] * f[2]) * (1 - k);
        for (int i = 0; i < 3; i++)
            m[i][c] = v[i] * k + f[i] * ahead + (c == 3 ? g_vwEye[i] : 0);
    }
}

// what the bone "camera" is turned from its rest pose, in the model's own axes (forward, left, up)
static void VwReadCamera(unsigned char* self)
{
    static const char* of = nullptr;
    static int bone = -1;
    static float rest[3][3];
    const char* h = *(const char**)(self + 0x44);
    if (h != of)
    {
        of = h;
        bone = -1;
        int count = h ? *(const int*)(h + 0x8c) : 0;
        const char* bones = h ? h + *(const int*)(h + 0x90) : nullptr;
        for (int i = 0; i < count && i < 128 && bone < 0; i++)
            if (!_stricmp(bones + i * 0x70, "camera"))
                bone = i;
        float r[3][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
        for (int i = bone; i >= 0; i = *(const int*)(bones + i * 0x70 + 0x20)) // each one's rest turn, up to the first
        {
            const float* v = (const float*)(bones + i * 0x70 + 0x40 + 12); // about x, y and z
            float sx = sinf(v[0]), cx = cosf(v[0]), sy = sinf(v[1]), cy = cosf(v[1]), sz = sinf(v[2]), cz = cosf(v[2]), a[3][3], t[3][3];
            float q[3][3] = { { cz * cy, cz * sy * sx - sz * cx, cz * sy * cx + sz * sx }, { sz * cy, sz * sy * sx + cz * cx, sz * sy * cx - cz * sx }, { -sy, cy * sx, cy * cx } };
            memcpy(a, q, sizeof(a));
            for (int x = 0; x < 3; x++)
                for (int y = 0; y < 3; y++)
                    t[x][y] = a[x][0] * r[0][y] + a[x][1] * r[1][y] + a[x][2] * r[2][y];
            memcpy(r, t, sizeof(r));
        }
        memcpy(rest, r, sizeof(rest));
        if (bone >= 0)
            Log("weapon in hand: '%s' moves the camera with its bone %d", h + 8, bone);
    }
    if (bone < 0)
        return;
    const float(*m)[4] = *(float(**)[4])(self + 0x40a0), (*b)[4] = *(float(**)[4])(self + 0x40a8) + bone * 3;
    float d = m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) + m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
    if (fabsf(d) < 1e-6f)
        return;
    float inv[3][3] = { { m[1][1] * m[2][2] - m[1][2] * m[2][1], m[0][2] * m[2][1] - m[0][1] * m[2][2], m[0][1] * m[1][2] - m[0][2] * m[1][1] },
                        { m[1][2] * m[2][0] - m[1][0] * m[2][2], m[0][0] * m[2][2] - m[0][2] * m[2][0], m[0][2] * m[1][0] - m[0][0] * m[1][2] },
                        { m[1][0] * m[2][1] - m[1][1] * m[2][0], m[0][1] * m[2][0] - m[0][0] * m[2][1], m[0][0] * m[1][1] - m[0][1] * m[1][0] } },
          in[3][3], t[3][3];
    for (int x = 0; x < 3; x++)
        for (int y = 0; y < 3; y++)
            in[x][y] = (inv[x][0] * b[0][y] + inv[x][1] * b[1][y] + inv[x][2] * b[2][y]) / d;
    for (int x = 0; x < 3; x++)
        for (int y = 0; y < 3; y++)
            t[x][y] = in[x][0] * rest[y][0] + in[x][1] * rest[y][1] + in[x][2] * rest[y][2];
    float side = d < 0 ? -1.0f : 1.0f; // (held in the left hand, everything is seen in a mirror)
    float turned[3] = { asinf((std::max)(-1.0f, (std::min)(1.0f, -t[2][0]))) * RAD, side * atan2f(t[1][0], t[0][0]) * RAD, side * atan2f(t[2][1], t[2][2]) * RAD };
    for (int k = 0; k < 3; k++)
        if (!(fabsf(turned[k]) < 60))
            return;
    memcpy(g_vwCamera, turned, sizeof(turned));
    g_vwCameraAt = GetTickCount() | 1;
}

static void CfLightView(unsigned char* e, const unsigned char* h); // custom_effects.inl
static void SafeVwLight(unsigned char* self)
{
    __try
    {
        unsigned char* e = *(unsigned char**)(self + 0x30);
        if (e && e == ((unsigned char* (*)())VcC<void*>(VC_GET_VIEW_MODEL))())
            CfLightView(e, *(const unsigned char**)(self + 0x44));
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

static void SafeVw(unsigned char* self, bool bones)
{
    __try
    {
        if (!bones)
            VwPlace(self);
        else if (*(unsigned char**)(self + 0x30) == ((unsigned char* (*)())VcC<void*>(VC_GET_VIEW_MODEL))())
            VwReadCamera(self);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        static int faults = 0;
        if (faults++ < 3)
            Log("weapon in hand: exception 0x%08lX", GetExceptionCode());
    }
}

static void __fastcall HookedVwBones(unsigned char* self)
{
    g_vwBones(self);
    if (Vc().feet >= 1)
        SafeOeBones(self); // own_effects.inl
    if (Vc().gunCamera > 0)
        SafeVw(self, true);
    SafeVwLight(self);
}

static void InstallViewWeaponCommands();
static void InstallViewWeapon()
{
    DWORD *slot = (DWORD*)(VW_BONES_SLOT + g_vcClient), old;
    if (g_vwBones || !Readable(slot, 4) || *slot != VW_BONES + g_vcClient || !VirtualProtect(slot, 4, PAGE_READWRITE, &old))
        return;
    g_vwBones = (VwBonesFn)*slot;
    *slot = (DWORD)(void*)HookedVwBones;
    VirtualProtect(slot, 4, old, &old);
    InstallViewWeaponCommands();
}

// ---- the console: client.dll's own list of the engine's functions, so they work in anybody's match
static const DWORD VW_ADD_COMMAND = 0x03a839e0, VW_ARGC = 0x03a83a34, VW_ARGV = 0x03a83a38, VW_PRINT = 0x03a83a3c;
struct VwNumber
{
    const char* name;
    float VcSettings::*at;
    float by, least, most; // what's typed is `by` times what's kept
};
static const VwNumber VW_NUMBERS[] = {
    { "viewmodel_offset_x", &VcSettings::gunRight, 1, -10, 10 }, { "viewmodel_offset_y", &VcSettings::gunForward, 1, -10, 10 }, { "viewmodel_offset_z", &VcSettings::gunUp, 1, -10, 10 },
    { "viewmodel_fov", &VcSettings::gunFov, 1, 54, 150 },        { "viewmodel_bob", &VcSettings::gunWalk, 100, 0, 300 },        { "viewmodel_lag", &VcSettings::gunLag, 100, 0, 300 },
    { "viewmodel_camera", &VcSettings::gunCamera, 100, 0, 200 }, { "camera_bob", &VcSettings::cameraWalk, 100, 0, 100 },
    { "cl_tracers", &VcSettings::tracers, 1, 0, 10 },            { "cl_feet", &VcSettings::feet, 1, 0, 1 },                     { "cl_combos", &VcSettings::combos, 1, 0, 2 },
    { "cl_holes", &VcSettings::holes, 1, 0, 1 },
    { "cl_hud_style", &VcSettings::hud, 1, 0, 2 },
    { "cl_mvp_music", &VcSettings::mvpMusic, 1, 0, 1 },
    { "cl_anisotropic", &VcSettings::filter, 1, 0, 16 },
    { "cl_shoulder", &VcSettings::shoulder, 1, 0, 2 },           { "cl_thirdperson", &VcSettings::third, 1, 0, 1 },             { "cl_thirdperson_distance", &VcSettings::thirdBack, 1, 50, 250 },
};
static void HmCommand(); // hud_marks.inl
static void FmCommand(); // weapon_filter_menu.inl
static void HcCommand(); // hud_custom.inl
static void MpCommand(); // mission_panel.inl
static void VwCommand()
{
    auto argv = (const char* (*)(int))VcC<void*>(VW_ARGV);
    auto print = (void (*)(const char*, ...))VcC<void*>(VW_PRINT);
    int count = ((int (*)())VcC<void*>(VW_ARGC))();
    const char *name = argv(0), *value = count > 1 ? argv(1) : "";
    VcSettings s = Vc();
    if (!_strnicmp(name, "fov_", 4)) // view_fov.inl
    {
        VfCommand(name, value, s, print);
        if (count < 2)
            return;
    }
    else if (!_stricmp(name, "viewmodel_bob_style"))
    {
        if (count < 2)
            return print("\"%s\" is \"%s\" (0: the game's, 1: from side to side)\n", name, s.gunSide ? "1" : "0");
        s.gunSide = atoi(value) != 0;
    }
    else if (!_stricmp(name, "viewmodel_presetpos"))
    {
        int n = atoi(value);
        if (count < 2 || n < 0 || n >= VW_PRESETS)
            return print("%s 0 to %d: the game's, near, far, to the side, in the middle\n", name, VW_PRESETS - 1);
        VwPreset(s, n);
    }
    else
        for (auto& v : VW_NUMBERS)
            if (!_stricmp(name, v.name))
            {
                if (count < 2)
                    return print("\"%s\" is \"%g\" (from %g to %g)\n", name, s.*v.at * v.by, v.least, v.most);
                float to = !_stricmp(value, "toggle") ? s.*v.at * v.by >= v.most ? v.least : v.most : (float)atof(value); // (for a key)
                s.*v.at = (std::max)(v.least, (std::min)(v.most, to)) / v.by;
            }
    if (VcWriteFile(s, s.on))
        VcTake(s);
    else
        print("Bin\\botassist_view.txt couldn't be written.\n");
}

static void InstallViewWeaponCommands()
{
    auto add = (int (*)(const char*, void (*)()))VcC<void*>(VW_ADD_COMMAND);
    if (!add)
        return;
    for (auto& v : VW_NUMBERS)
        add(v.name, VwCommand);
    add("viewmodel_bob_style", VwCommand);
    add("viewmodel_presetpos", VwCommand);
    add("csnz_mark", HmCommand); // hud_marks.inl
    add("cl_hud_custom", HcCommand); // hud_custom.inl
    add("missions", MpCommand); // mission_panel.inl
    add("csnz_arms", FmCommand); // weapon_filter_menu.inl
    for (const char* n : { "fov_angle", "fov_horplus", "fov_lerp" })
        add(n, VwCommand);
}
