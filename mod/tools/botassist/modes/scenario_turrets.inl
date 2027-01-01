// ---------------------------------------------------------------- the turrets people place in the scenario modes (#381)
// "scenario_turret" (mp.dll CScenarioTurret, models/sentry.mdl): Human Scenario's and Zombie Scenario's.
//   - They were slow to begin: looking for a target (0x1137d3f0, its vtable's +0x200) tries ONE enemy of the map each time, every 0.05 s, and
//     only after going through the whole list (0x12184288 of them) it chooses the nearest it saw. With 40 soldiers about, two seconds
//     after each one it killed. Now it goes through up to ST_LOOKS of them each time.
//   - Their own side broke them: what a player does to one counts a fifth (0x1137f430, TakeDamage), and a fifth of a strong
//     weapon is more than the 3100 they have. People's and AI players' shots don't hurt them now.
static const DWORD MP_TURRET_LOOK = 0x1137d3f0, MP_TURRET_HURT = 0x1137f430, MP_MONSTER_COUNT = 0x12184288;
static const int ST_NEXT = 0xc88; // the enemy it tries next
static const int ST_LOOKS = 16;
typedef int(__fastcall* TurretLookFn)(unsigned char* turret, void* edx);
typedef int(__fastcall* TurretHurtFn)(unsigned char* turret, void* edx, void* inflictor, unsigned char* attacker, float damage, int bits, void* hit);
static TurretLookFn g_turretLook = nullptr;
static TurretHurtFn g_turretHurt = nullptr;

static int __fastcall HookedTurretLook(unsigned char* turret, void* edx)
{
    int found = 0, count = *(int*)(MP_MONSTER_COUNT + g_mpDelta);
    if (F<int>(turret, ST_NEXT) > count)
        F<int>(turret, ST_NEXT) = count; // (the list got shorter: it read past its end and never chose)
    for (int k = 0; k < ST_LOOKS && !found; k++)
    {
        bool last = F<int>(turret, ST_NEXT) == count; // (this time it chooses)
        found = g_turretLook(turret, edx);
        if (last)
            break;
    }
    return found;
}

static int __fastcall HookedTurretHurt(unsigned char* turret, void* edx, void* inflictor, unsigned char* attacker, float damage, int bits, void* hit)
{
    if (attacker && CoopMode() && (F<int>(attacker, EV_FLAGS) & FL_CLIENT))
        return 0;
    return g_turretHurt(turret, edx, inflictor, attacker, damage, bits, hit);
}

static void ScenarioTurretsFrame()
{
    static DWORD doneFor; // (mp.dll's place: once per load)
    if (doneFor == g_mpDelta || !CoopMode())
        return;
    doneFor = g_mpDelta;
    static const unsigned char look[] = { 0x55, 0x8b, 0xec, 0x81, 0xec, 0xac, 0x00, 0x00, 0x00 };
    static const unsigned char hurt[] = { 0x55, 0x8b, 0xec, 0x56, 0x8b, 0x75, 0x0c };
    g_turretLook = (TurretLookFn)DetourChecked(MP_TURRET_LOOK, look, sizeof(look), (void*)HookedTurretLook, "the scenario's turrets, looking");
    g_turretHurt = (TurretHurtFn)DetourChecked(MP_TURRET_HURT, hurt, sizeof(hurt), (void*)HookedTurretHurt, "the scenario's turrets, hurt");
    Log("scenario turrets: %s, %s", g_turretLook ? "quick to find their target" : "slow, as the game's", g_turretHurt ? "not hurt by their own side" : "hurt by their own side");
}
