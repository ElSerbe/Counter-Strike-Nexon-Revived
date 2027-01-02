// ---------------------------------------------------------------- what this PC's player sees besides: tracers, their own feet, combos
// Asked for with four plugins for Counter-Strike 1.6 (Jazz Ranka and Yuri, 2026-12-26). None of them works in this game (its messages
// have another shape, and there's no csx), so this is written for it, in the client: it works in anybody's match, only for whoever
// turns it on, and the host does nothing. The ideas are theirs: Advanced Tracers by Ivan, from OLO's; Showing feet by Fai; ComboSprites
// by Chrescoe1. In the launcher (More > Crosshair and camera > Effects: Bin\botassist_view.txt), or in the console:
//   cl_tracers 0    0: the game's own (few weapons have them); 1: a tracer for every bullet; 3: one of every three...
//   cl_feet 1       0: without one's own legs when looking down
//   cl_combos 0     1: "3 COMBO!" over whoever one kills, for kills with less than five seconds between them; 2: everybody's
//
// Tracers. Nearly every weapon's shot is the client's EV_HLDM_FireBullets (0x02569990, called from 303 places), which still draws
// Half-Life's tracers, but the weapons ask it for none (the eleventh number, one of each how many, is 0). A 1 draws it; with any other
// number the shot leaves no mark on the wall, so it's counted here.
// Feet. One more model for each picture (CL_CreateVisibleEntity): the player's own, a bit behind the camera, standing, walking or
// running as they move, with everything from the waist up gathered into the hips when its bones are made.
// Combos. The death message (client.dll 0x02a30bc0) says who killed whom, and a sprite goes over the dead one: sprites/csnzr_combo.spr (one
// picture for each number) and csnzr_kill.spr (head, knife, grenade). A mod can bring its own, with "replace" in its mod.json.
static const DWORD OE_FIRE = 0x02569990, OE_DEATH = 0x02a30bc0, OE_LOCAL = 0x03a83a68, OE_ENTITY = 0x03a83a70, OE_TIME = 0x03a83a74,
                   OE_LOAD_MODEL = 0x03a83a8c, OE_SHOW = 0x03a83a90, OE_STUDIO = 0x03e3109c; // (the engine's functions for models: 3 its header, 6 the one being drawn, 31 a player's)
static const int OE_ENT_SIZE = 0x1028, OE_ENT_ANGLES = 0x2f0, OE_ENT_SEQUENCE = 0x300, OE_ENT_FRAME = 0x304, OE_ENT_SCALE = 0x318, OE_ENT_MODE = 0x328,
                 OE_ENT_AMOUNT = 0x32c, OE_ENT_COLOUR = 0x330, OE_ENT_PREV = 0xb5c, OE_ENT_ORIGIN = 0xc7c, OE_ENT_TURN = 0xc88, OE_ENT_MODEL = 0xf9c;
typedef void(__cdecl* OeFireFn)(int who, float* forward, float* right, float* up, int shots, float* from, float* dir, float* spread, float reach, int bullet, int every, int* count, float through, int smoke);
typedef void(__cdecl* OeDeathFn)(const char* name, int size, const unsigned char* data);
static OeFireFn g_oeFire = nullptr;
static OeDeathFn g_oeDeath = nullptr;

// ---- tracers
static bool DebugSpreadOverrideEvent(int who);
static void __cdecl HookedOeFire(int who, float* forward, float* right, float* up, int shots, float* from, float* dir, float* spread, float reach, int bullet, int every, int* count, float through, int smoke)
{
    static int fired[65], counts[65];
    int each = (int)Vc().tracers, i = who > 0 && who < 65 ? who : 0;
    if (each > 0 && !every && ++fired[i] % each == 0)
    {
        every = 1;
        count = &counts[i];
    }
    float straight[3]{};
    if (DebugSpreadOverrideEvent(who))
        spread = straight;
    g_bhBullet = bullet; // (bullet_holes.inl)
    g_oeFire(who, forward, right, up, shots, from, dir, spread, reach, bullet, every, count, through, smoke);
    g_bhBullet = 0;
}

// ---- the sprites: the ones of the example mod "Kill Combos" (tools/gen_kill_combos.py draws them), which the launcher puts in the mods'
// archive for everybody (launcher/ModPack.cs OwnFiles)
static const char* const OE_SPRITES[2] = { "sprites/csnzr_combo.spr", "sprites/csnzr_kill.spr" };
static const int OE_FRAMES[2] = { 20, 3 };
static bool g_oeSprites = false; // they're loaded
static bool GameFileExists(const char* name); // model_aliases.inl

// ---- combos
struct OeSign
{
    DWORD born = 0;
    int killer = 0, file = 0, frame = 0;
    float at[3] = {};
    unsigned char colour[3] = {};
    unsigned char entity[OE_ENT_SIZE + 64];
};
static OeSign g_oeSigns[12];
static struct
{
    DWORD last;
    int count;
} g_oeChain[65];

static void OeSay(int killer, const float* at, float up, int file, int frame, float hue)
{
    OeSign* s = &g_oeSigns[0];
    for (auto& o : g_oeSigns)
        if (!o.born || (s->born && (int)(o.born - s->born) < 0))
            s = &o;
    s->born = GetTickCount() | 1;
    s->killer = killer;
    s->file = file;
    s->frame = (std::min)(frame, OE_FRAMES[file] - 1);
    for (int k = 0; k < 3; k++)
    {
        s->at[k] = at[k] + (k == 2 ? up : 0);
        float c = fabsf(fmodf(hue * 6 + (k == 0 ? 0 : k == 1 ? 4 : 2), 6.0f) - 3) - 1; // red, green and blue of that hue
        s->colour[k] = (unsigned char)(255 * (0.25f + 0.75f * (std::max)(0.0f, (std::min)(1.0f, c))));
    }
}

// what a weapon is, by hw.dll's general table of them (zombie_weapons.inl knows it as HW_ZW_WHO: +0 the weapon, +0x14 the place it's
// carried in): 1 a blade, 2 a grenade, 0 the rest
static int OeWeaponKind(int weapon)
{
    if (weapon == 4 || weapon == 29) // the usual grenade and knife, which aren't bought
        return weapon == 4 ? 2 : 1;
    static const DWORD* rows = nullptr;
    if (!rows)
    {
        unsigned char* hw = (unsigned char*)GetModuleHandleA("hw.dll");
        const DWORD* r = hw && Readable(hw + (0x03f23fc8 - 0x01d00000), 4) ? *(const DWORD**)(hw + (0x03f23fc8 - 0x01d00000)) : nullptr;
        if (!r || !Readable(r, 0x387 * 48))
            return 0;
        rows = r;
    }
    for (int i = 0; i < 0x387; i++)
        if ((int)rows[i * 12] == weapon)
            return rows[i * 12 + 5] == 11 ? 1 : rows[i * 12 + 5] == 4 ? 2 : 0;
    return 0;
}

static void OeKilled(const unsigned char* d, int size)
{
    if (!d || size < 6 || Vc().combos < 1 || !g_oeSprites)
        return;
    int killer = d[0], victim = d[1];
    unsigned char* me = ((unsigned char* (*)())VcC<void*>(OE_LOCAL))();
    if (!killer || killer > 64 || !victim || victim > 64 || killer == victim || !me || (Vc().combos < 2 && *(int*)me != killer))
        return;
    unsigned char* dead = ((unsigned char* (*)(int))VcC<void*>(OE_ENTITY))(victim);
    if (!dead)
        return;
    int weapon = size >= 7 ? *(short*)(d + 5) : 0;
    DWORD now = GetTickCount() | 1;
    auto& c = g_oeChain[killer];
    c.count = c.last && (int)(now - c.last) < 5000 ? c.count + 1 : 1;
    c.last = now;
    for (auto& s : g_oeSigns)
        if (s.killer == killer)
            s.born = 0;
    const float* at = (float*)(dead + OE_ENT_ORIGIN);
    OeSay(killer, at, 74, 0, c.count - 1, (rand() % 1000) / 1000.0f);
    int kind = OeWeaponKind(weapon), how = kind ? kind : d[3] ? 0 : -1;
    if (how >= 0)
        OeSay(killer, at, 50, 1, how, 0);
}

static bool MpHosted();                                  // mod_pictures.inl
static void BcKilled(int killer, int victim, bool head); // bot_chat.inl
static void __cdecl HookedOeDeath(const char* name, int size, const unsigned char* data)
{
    g_oeDeath(name, size, data);
    __try
    {
        OeKilled(data, size);
        if (data && size >= 4 && MpHosted()) // (the host's own game hears of every death)
            BcKilled(data[0], data[1], data[3] != 0);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

static void OeSigns(const float* ref)
{
    static void* models[2] = {};
    static float last = -1;
    float now = ((float (*)())VcC<void*>(OE_TIME))();
    if (last < 0 || now < last - 1) // the first one, or another match
    {
        for (auto& s : g_oeSigns)
            s.born = 0;
        memset(g_oeChain, 0, sizeof(g_oeChain));
        g_oeSprites = true;
        for (int k = 0; k < 2; k++)
        {
            int index = 0;
            models[k] = GameFileExists(OE_SPRITES[k]) ? ((void* (*)(const char*, int*))VcC<void*>(OE_LOAD_MODEL))(OE_SPRITES[k], &index) : nullptr;
            g_oeSprites = g_oeSprites && models[k];
        }
        Log("effects: the combos' sprites %s", g_oeSprites ? "loaded" : "NOT loaded");
    }
    last = now;
    for (auto& s : g_oeSigns)
    {
        if (!s.born)
            continue;
        float age = (int)(GetTickCount() - s.born) / 1000.0f;
        if (age > 2.4f)
        {
            s.born = 0;
            continue;
        }
        unsigned char* e = s.entity;
        memset(e, 0, OE_ENT_SIZE);
        float to[3] = { s.at[0] - ref[0], s.at[1] - ref[1], s.at[2] - ref[2] }, way = sqrtf(to[0] * to[0] + to[1] * to[1] + to[2] * to[2]);
        float size = 0.36f * (std::max)(0.6f, (std::min)(3.0f, way / 450)) * (age < 0.1f ? 0.5f + 7 * age : age < 0.2f ? 1.2f - 2 * (age - 0.1f) : 1);
        float* o = (float*)(e + OE_ENT_ORIGIN);
        for (int k = 0; k < 3; k++)
        {
            o[k] = s.at[k] + (k == 2 ? 14 * age : 0);
            ((float*)(e + OE_ENT_SCALE))[k] = size;
        }
        *(float*)(e + OE_ENT_FRAME) = (float)s.frame;
        *(int*)(e + OE_ENT_MODE) = 5; // as light
        *(int*)(e + OE_ENT_AMOUNT) = (int)(255 * (std::min)(1.0f, (2.4f - (std::max)(0.0f, age)) / 0.5f));
        memcpy(e + OE_ENT_COLOUR, s.colour, 3);
        *(void**)(e + OE_ENT_MODEL) = models[s.file];
        ((int (*)(int, void*))VcC<void*>(OE_SHOW))(0, e);
    }
}

// ---- one's own feet
static unsigned char g_oeLegs[OE_ENT_SIZE + 64];
enum { OE_IDLE, OE_WALK, OE_RUN, OE_DUCK, OE_DUCK_WALK, OE_JUMP, OE_WAYS };
struct OeBody // of a model
{
    const char* header = nullptr;
    int waist = -1, hips = -1, bones = 0, sequence[OE_WAYS];
    bool good = false;
    bool above[128];
};
static OeBody g_oeBody;

static void OeReadBody(const char* h)
{
    OeBody b;
    b.header = h;
    b.bones = *(int*)(h + 0x8c);
    const char *bones = h + *(int*)(h + 0x90), *sequences = h + *(int*)(h + 0xa8);
    if (b.bones > 0 && b.bones <= 128)
        for (int i = 0; i < b.bones; i++)
        {
            const char* n = bones + i * 0x70;
            int parent = *(int*)(n + 0x20);
            if (b.waist < 0 && parent >= 0 && (strstr(n, "Spine") || strstr(n, "spine")))
                b.waist = i, b.hips = parent;
            b.above[i] = i == b.waist || (parent >= 0 && parent < i && b.above[parent]);
        }
    static const char* const names[OE_WAYS] = { "idle1", "walk", "run", "crouch_idle", "crouchrun", "jump" };
    b.good = b.waist >= 0;
    for (int k = 0; k < OE_WAYS; k++)
    {
        b.sequence[k] = -1;
        for (int i = 0; i < *(int*)(h + 0xa4) && b.sequence[k] < 0; i++)
            if (!_strnicmp(sequences + i * 176, names[k], 32))
                b.sequence[k] = i;
    }
    if (b.sequence[OE_IDLE] < 0) // (the newest characters give it other names: it's the one before crouch_idle)
        for (int i = 0; i < *(int*)(h + 0xa4) && b.sequence[OE_IDLE] < 0; i++)
            if (!_strnicmp(sequences + i * 176, "idle", 4) || i == b.sequence[OE_DUCK] - 1)
                b.sequence[OE_IDLE] = i;
    for (int k = 0; k < OE_JUMP; k++)
        b.good = b.good && b.sequence[k] >= 0;
    static int told = 0;
    if (told++ < 8)
        Log("effects: legs of '%.40s': waist %d of %d bones, sequences %d %d %d %d %d %d%s", h + 8, b.waist, b.bones, b.sequence[0], b.sequence[1], b.sequence[2], b.sequence[3], b.sequence[4], b.sequence[5],
            b.good ? "" : " (they can't be shown)");
    g_oeBody = b;
}

static float OeTurn(float a)
{
    a = fmodf(a, 360.0f);
    return a > 180 ? a - 360 : a < -180 ? a + 360 : a;
}

static void OeFeet(const float* ref)
{
    const int* n = (const int*)ref; // (ref_params_t: view_options.inl)
    if (n[35] <= 0 || n[19] || (g_vcThirdPerson && g_vcThirdPerson()) || ref[3] < 12)
        return;
    unsigned char* me = ((unsigned char* (*)())VcC<void*>(OE_LOCAL))();
    if (!me || *(int*)me != n[44])
        return;
    void** studio = &VcC<void*>(OE_STUDIO);
    // (a player's model is looked for through the entity being drawn, and nothing is yet: 6 = what says which one it is)
    const unsigned char* current = (const unsigned char*)studio[6];
    if (current[0] != 0xa1 || current[5] != 0xc3)
        return;
    void **drawn = *(void***)(current + 1), *before = *drawn;
    *drawn = me;
    void* model = ((void* (*)(int))studio[31])(*(int*)me - 1);
    *drawn = before;
    const char* h = model ? ((const char* (*)(void*))studio[3])(model) : nullptr;
    if (!h || memcmp(h, "IDST", 4))
        return;
    if (h != g_oeBody.header)
        OeReadBody(h);
    const OeBody& b = g_oeBody;
    if (!b.good)
        return;
    static float cycle = 0, turned = 0;
    static int was = -1;
    float speed = sqrtf(ref[22] * ref[22] + ref[23] * ref[23]), dt = (std::max)(0.0f, (std::min)(0.1f, ref[15])), yaw = ref[4], off = 0, forward = 1;
    bool low = ref[30] < 14.5f, ground = n[20] != 0;
    int way = !ground && !low && b.sequence[OE_JUMP] >= 0 ? OE_JUMP : low ? (speed > 10 ? OE_DUCK_WALK : OE_DUCK) : speed > 135 ? OE_RUN : speed > 10 ? OE_WALK : OE_IDLE;
    if (speed > 10)
    {
        off = OeTurn(atan2f(ref[23], ref[22]) * RAD - yaw);
        if (fabsf(off) > 100) // backwards
            off = OeTurn(off + 180), forward = -1;
        off = (std::max)(-70.0f, (std::min)(70.0f, off));
    }
    turned += OeTurn(off - turned) * (1 - expf(-dt * 12));
    if (way != was)
        cycle = 0, was = way;
    const char* q = h + *(int*)(h + 0xa8) + b.sequence[way] * 176;
    int frames = *(int*)(q + 56);
    float step = fabsf(*(float*)(q + 76)), rate = *(float*)(q + 32); // how far a turn of it takes; pictures a second
    if (frames > 1)
        cycle += forward * (step > 1 && speed > 10 ? speed * dt / step : rate * dt / (frames - 1));
    if (way == OE_JUMP)
        cycle = (std::min)(cycle, 0.99f);
    cycle -= floorf(cycle);
    unsigned char* e = g_oeLegs;
    memset(e, 0, OE_ENT_SIZE);
    float a = (yaw + turned) / RAD, v = yaw / RAD, *o = (float*)(e + OE_ENT_ORIGIN);
    (void)a;
    o[0] = ref[25] - cosf(v) * 13;
    o[1] = ref[26] - sinf(v) * 13;
    o[2] = ref[27];
    for (int at : { OE_ENT_TURN, OE_ENT_ANGLES, OE_ENT_PREV })
        ((float*)(e + at))[1] = yaw + turned;
    for (int k = 0; k < 3; k++)
        ((float*)(e + OE_ENT_SCALE))[k] = 1;
    *(int*)(e + OE_ENT_SEQUENCE) = b.sequence[way];
    *(float*)(e + OE_ENT_FRAME) = cycle * 255;
    *(int*)(e + OE_ENT_AMOUNT) = 255;
    *(void**)(e + OE_ENT_MODEL) = model;
    ((int (*)(int, void*))VcC<void*>(OE_SHOW))(0, e);
}

// its bones have just been made (view_weapon.inl's hook)
static void OeBones(unsigned char* self)
{
    const OeBody& b = g_oeBody;
    if (!b.good || *(const char**)(self + 0x44) != b.header)
        return;
    for (int at : { 0x40a8, 0x40ac })
    {
        float(*m)[4] = *(float(**)[4])(self + at);
        if (!m)
            continue;
        for (int i = 0; i < b.bones; i++)
            if (b.above[i])
                for (int r = 0; r < 3; r++)
                {
                    float to = m[b.hips * 3 + r][3];
                    m[i * 3 + r][0] = m[i * 3 + r][1] = m[i * 3 + r][2] = 0;
                    m[i * 3 + r][3] = to;
                }
    }
}

static void SafeOeBones(unsigned char* self)
{
    __try
    {
        if (*(unsigned char**)(self + 0x30) == g_oeLegs)
            OeBones(self);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

static const char* g_oeDoing = "";

// at each picture (HookedVcCalcView)
static void SafeOwnEffects(const float* ref)
{
    static int faults = 0;
    if (faults > 3)
        return;
    __try
    {
        g_oeDoing = "the combos";
        if (Vc().combos >= 1)
            OeSigns(ref);
        g_oeDoing = "the legs";
        if (Vc().feet >= 1)
            OeFeet(ref);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        if (faults++ < 3)
            Log("effects: exception 0x%08lX (at %s)", GetExceptionCode(), g_oeDoing);
    }
}

static void InstallOwnEffects()
{
    static const unsigned char fire[] = { 0x55, 0x8b, 0xec, 0x6a, 0xff, 0x68 }, death[] = { 0x55, 0x8b, 0xec, 0xff, 0x75, 0x10, 0xb9 };
    if (!g_oeFire && g_vsEvent) // (the crosshair's spread looks at the same shots: after it, in the same chain)
    {
        g_oeFire = (OeFireFn)g_vsEvent;
        g_vsEvent = (decltype(g_vsEvent))HookedOeFire;
    }
    if (!g_oeFire)
        VcHook(OE_FIRE + g_vcClient, fire, sizeof(fire), 5, (void*)HookedOeFire, (void**)&g_oeFire);
    if (!g_oeDeath)
        VcHook(OE_DEATH + g_vcClient, death, sizeof(death), 6, (void*)HookedOeDeath, (void**)&g_oeDeath);
    Log("effects: tracers %s, combos %s", g_oeFire ? "ok" : "NOT hooked", g_oeDeath ? "ok" : "NOT hooked");
}
