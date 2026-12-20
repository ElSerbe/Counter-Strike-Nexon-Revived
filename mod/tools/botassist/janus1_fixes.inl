// JANUS-1 / [ZHC] JANUS-1: the shared fire routine 0x11074540 consumes
// ammunition and sends the original event, but never creates a rocket.
// Reconnect it to the surviving CJanus1Rocket, retaining its physics,
// explosion, hit counter and native normal/signal/JANUS state machine.
static const DWORD J1_FIRE = 0x11074540, J1_ROCKET_VT = 0x118ccf34;
static ThisFn g_j1Fire;
static const float J1_DAMAGE_SCALE = 1.5f; // user requested stronger explosive rounds
static const float J1_ROCKET_GRAVITY = 0.3f; // user requested gravity tuning
static const float J1_ROCKET_SPEED_SCALE = 1.5f; // faster projectile travel requested by user
struct J1Rocket { FvIdentity entity; float until; };
static std::vector<J1Rocket> g_j1Rockets;

static V3 J1Aim(void* owner)
{
    // AimVectors adds punch angles; use the camera's crosshair direction
    // for this separate projectile, including after the native firing event.
    unsigned char* v = Vars(owner);
    float pitch = F<float>(v, EV_VANGLE) / RAD;
    float yaw = F<float>(v, EV_VANGLE + 4) / RAD;
    return {cosf(pitch) * cosf(yaw), cosf(pitch) * sinf(yaw), -sinf(pitch)};
}

static const char* J1ShotSound(int state)
{
    return state == 7 ? "weapons/janus1-2.wav" : "weapons/janus1-1.wav";
}

static bool J1Weapon(void* weapon)
{
    if (!weapon || !Readable(weapon, 12))
        return false;
    unsigned char* pev = *(unsigned char**)((unsigned char*)weapon + 8);
    if (!pev || !Readable(pev, EV_CONTAINING_ENTITY + 4))
        return false;
    const char* cls = String(*(int*)pev);
    return !strcmp(cls, "weapon_janus1") || !strcmp(cls, "weapon_janus1zhc");
}

static float J1Mode(void* weapon, int normal, int zombie, int scenario, float p, float z, float s)
{
    return CoopMode() ? SfProp(weapon, scenario, s)
         : (ZombieMode(GameMode()) || GameMode() == MODE_TRAINING) ? SfProp(weapon, zombie, z)
         : SfProp(weapon, normal, p);
}

static void J1Frame()
{
    for (size_t k = 0; k < g_j1Rockets.size();)
    {
        J1Rocket& rocket = g_j1Rockets[k];
        if (!FvValid(rocket.entity))
        {
            g_j1Rockets.erase(g_j1Rockets.begin() + k);
            continue;
        }
        if (Now() >= rocket.until || (F<int>(Vars(rocket.entity.edict), EV_FLAGS) & SF_FL_KILLME))
        {
            F<int>(Vars(rocket.entity.edict), EV_FLAGS) |= SF_FL_KILLME;
            g_j1Rockets.erase(g_j1Rockets.begin() + k);
            continue;
        }
        ++k;
    }
}

static void J1InitRocket(void* rocket, void* weapon, void* owner, int state)
{
    unsigned char* r = (unsigned char*)rocket;
    unsigned char* w = (unsigned char*)weapon;
    unsigned char* v = *(unsigned char**)(r + 8);
    unsigned char* weaponPev = *(unsigned char**)(w + 8);
    void* weaponEdict = *(void**)(weaponPev + EV_CONTAINING_ENTITY);
    bool crazy = state == 7;
    float damage = crazy ? J1Mode(weapon, 112, 560, 336, 80, 400, 160)
                         : J1Mode(weapon, 56, 504, 280, 60, 200, 120);
    damage *= J1_DAMAGE_SCALE;
    float radius = crazy ? J1Mode(weapon, 224, 672, 448, 4, 5, 3)
                         : J1Mode(weapon, 168, 616, 392, 2, 3, 2);
    F<void*>(v, EV_OWNER) = owner;
    F<int>(r, 108) = F<int>((unsigned char*)PrivateOf(owner), 108);
    // CJanus1Rocket fields recovered from constructor / RocketTouch:
    F<int>(r, 3296) = F<int>(w, 0xe4); // weapon id (default 228)
    F<int>(r, 3300) = state;           // count hits only in normal mode (1)
    F<float>(r, 3308) = damage;
    F<float>(r, 3312) = radius;        // native RocketTouch converts meters
    F<void*>(r, 3316) = weaponEdict;   // EHANDLE to the firing weapon
    F<int>(r, 3320) = *(int*)((unsigned char*)weaponEdict + 4);
    F<void*>(r, 3324) = F<void*>(w, SF_WPN_PROP); // self-blast modifier
    F<float>(v, 0x210) = damage;      // pev->dmg used by native explosion
    // Spawn inherits the generic grenade's 0.5 gravity. At ShootPower 500
    // that drops onto the floor early; the reference travels with a much
    // shallower arc. Keep native bounce/touch physics and launch speed.
    F<float>(v, SF_EV_GRAVITY) = J1_ROCKET_GRAVITY;
    F<void*>(r, 80) = (void*)(0x11074970 + g_mpDelta); // RocketTouch, not generic HE touch
}

static void J1Launch(void* weapon, int state)
{
    unsigned char* w = (unsigned char*)weapon;
    void* player = F<void*>(w, WPN_PLAYER);
    if (!player || !Readable(player, 12))
        return;
    unsigned char* playerPev = *(unsigned char**)((unsigned char*)player + 8);
    void* owner = *(void**)(playerPev + EV_CONTAINING_ENTITY);
    if (!owner || !Alive(owner))
        return;
    // Both samples are precached by the original JANUS-1 Precache.
    // Its predicted firing event is silent on this client; emit from server.
    SfSound(owner, J1ShotSound(state));
    J1Frame();
    int live = 0;
    for (const J1Rocket& rocket : g_j1Rockets)
        if (F<void*>(Vars(rocket.entity.edict), EV_OWNER) == owner)
            ++live;
    if (live >= (int)SfProp(weapon, 1064, 20))
        return;
    static const char cls[] = "janus1_rocket";
    const char* strings = *(const char**)((DWORD)*g_pGlobals + GV_STRINGBASE);
    void* edict = ((CreateNamedFn)(MP_CREATE_NAMED + g_mpDelta))((int)(cls - strings), 0);
    unsigned char* rocket = edict ? (unsigned char*)PrivateOf(edict) : nullptr;
    if (!rocket || *(DWORD*)rocket != J1_ROCKET_VT + g_mpDelta)
        return;
    ((ThisFn)(*(void***)rocket)[3])(rocket, nullptr); // original Spawn / Precache
    J1InitRocket(rocket, weapon, owner, state);
    V3 aim = J1Aim(owner);
    V3 from = Eye(owner) + aim * 16.0f;
    TraceResult tr;
    if (!Trace(Eye(owner), from, owner, 0, tr))
        from = Vec(tr.vecEndPos) - aim;
    typedef void(__cdecl* SetOriginFn)(void*, const V3*);
    ((SetOriginFn)(0x11519ec0 + g_mpDelta))(*(void**)(rocket + 8), &from);
    V3 velocity = aim * (SfProp(weapon, 840, 500) * J1_ROCKET_SPEED_SCALE);
    unsigned char* v = Vars(edict);
    F<V3>(v, EV_VELOCITY) = velocity;
    F<float>(v, EV_ANGLES) = -asinf(aim.z) * RAD;
    F<float>(v, EV_ANGLES + 4) = atan2f(aim.y, aim.x) * RAD;
    g_j1Rockets.push_back({FvId(edict), Now() + 30.0f});
}

static void __fastcall HookedJ1Fire(void* weapon, void* edx)
{
    int state = F<int>((unsigned char*)weapon, 0x1c0);
    int clip = F<int>((unsigned char*)weapon, WPN_CLIP);
    g_j1Fire(weapon, edx);
    __try
    {
        // The helper is reached only after native readiness checks. Normal
        // and signal shots consume a round; JANUS shots are ammo-free.
        if (J1Weapon(weapon) && (state == 7 || ((state == 1 || state == 12) &&
            F<int>((unsigned char*)weapon, WPN_CLIP) < clip)))
            J1Launch(weapon, state);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        static int faults = 0;
        if (faults++ < 4)
            Log("JANUS-1: exception 0x%08lX launching rocket", GetExceptionCode());
    }
}

static void FixJanus1(DWORD delta)
{
    if (g_j1Fire)
        return;
    char ini[MAX_PATH];
    snprintf(ini, sizeof(ini), "%sbotassist.ini", g_dir);
    if (!GetPrivateProfileIntA("BotAssist", "SciFiGunFixes", 1, ini))
        return;
    const unsigned char expected[] = {0x55, 0x8b, 0xec, 0x83, 0xec, 0x08};
    unsigned char* fire = (unsigned char*)(J1_FIRE + delta);
    if (!Readable(fire, sizeof(expected)) || memcmp(fire, expected, sizeof(expected)) ||
        *(DWORD*)(0x118cc8a4 + 0x29c + delta) != 0x110714f0 + delta ||
        *(DWORD*)(0x118cc4ac + 0x29c + delta) != 0x110714f0 + delta ||
        *(DWORD*)(J1_ROCKET_VT + 0xc + delta) != 0x11074dd0 + delta)
    {
        Log("JANUS-1: unexpected binary; rocket hook skipped");
        return;
    }
    g_j1Fire = (ThisFn)DetourCdecl(fire, sizeof(expected), (void*)HookedJ1Fire);
    Log("JANUS-1 / [ZHC] JANUS-1: native rockets restored (normal, signal and JANUS mode)");
}
