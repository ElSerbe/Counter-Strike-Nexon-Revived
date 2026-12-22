// AUG Guardians: native secondary 0x112c9ec0 spends 40 special rounds but
// never creates y23s2buffaug_soldier. The original model contains all three
// guards, with idle/appear/attack sequences. Do not allocate player bots.
// Values recovered from Y23S2BUFFAUG_prop ctor 0x112ca2f0 (including its
// out-of-line property-name helpers at 0x112cd1b0..0x112cda10).
static ThisFn g_agSecondary;
static std::string g_agMap;
struct AgGuard
{
    FvIdentity owner, weapon, effect;
    V3 at, forward, right;
    float until, appearUntil, nextSummon, nextAttack, animUntil;
    float summonTime, attackTime, summonDamage, attackDamage;
    float summonSide, summonUp, attackSide, attackUp;
    float width, height, thick, attackX, attackY, attackZ;
    int sequence = 1;
    std::vector<FvIdentity> summonedHits;
};
static std::vector<AgGuard> g_agGuards;

static bool AgWeapon(void* weapon)
{
    unsigned char* w = (unsigned char*)weapon;
    unsigned char* v = w && Readable(w,12) ? *(unsigned char**)(w+8) : nullptr;
    return v && Readable(v,4) && !strcmp(String(*(int*)v), "weapon_y23s2buffaug");
}

// These attack/knockback properties only exist for zombie/scenario modes.
static float AgSpecial(void* weapon, int zombie, int scenario, float z, float s)
{
    return CoopMode() ? SfProp(weapon,scenario,s)
         : (ZombieMode(GameMode()) || GameMode() == MODE_TRAINING) ? SfProp(weapon,zombie,z) : 0;
}

static void AgPrecache(PrecacheFn model, PrecacheFn sound)
{
    if (!g_agSecondary)
        return;
    model("models/y23s2buffaug_soldier.mdl");
    model("sprites/ef_y23s2buffaug_a.spr");
    model("sprites/ef_y23s2buffaug_b.spr");
    sound("weapons/y23s2buffaug-2_1.wav");
    sound("weapons/y23s2buffaug-2_2.wav");
    g_agMap = String(*(int*)((DWORD)*g_pGlobals+GV_MAPNAME));
}

static void AgSequence(AgGuard& guard, int sequence)
{
    guard.sequence = sequence;
    if (!FvValid(guard.effect))
        return;
    unsigned char* v = Vars(guard.effect.edict);
    F<int>(v,SF_EV_SEQUENCE) = sequence;
    F<float>(v,SF_EV_FRAME) = 0;
    F<float>(v,SF_EV_ANIMTIME) = Now();
    F<float>(v,SF_EV_FRAMERATE) = 1;
}

static bool AgInside(const AgGuard& guard, V3 point, bool summon)
{
    V3 d = point-guard.at;
    float x = d.x*guard.forward.x + d.y*guard.forward.y;
    float y = d.x*guard.right.x + d.y*guard.right.y;
    float halfWidth = (summon ? guard.width : guard.attackY)*0.5f;
    float front = summon ? guard.thick*0.5f : guard.attackX;
    return x >= -guard.thick*0.5f && x <= front && fabsf(y) <= halfWidth &&
           d.z >= 0 && d.z <= (summon ? guard.height : guard.attackZ);
}

static bool AgPulse(AgGuard& guard, bool summon)
{
    if ((summon ? guard.summonDamage : guard.attackDamage) <= 0)
        return false;
    bool hit = false;
    V3 middle = guard.at + V3{0,0,guard.height*0.5f};
    float radius = (std::max)(guard.width,(std::max)(guard.height,
                        (std::max)(guard.attackX,guard.attackY)));
    ForEntitiesNear(middle, radius, [&](void* enemy) {
        if (!SfDamageTarget(enemy,guard.owner.edict) || !AgInside(guard,Center(enemy),summon) ||
            !FvSight(guard.at+V3{0,0,36},enemy,guard.owner.edict))
            return;
        if (summon)
        {
            for (const FvIdentity& id : guard.summonedHits)
                if (FvValid(id) && id.edict == enemy)
                    return;
            guard.summonedHits.push_back(FvId(enemy));
        }
        FvDeal(enemy,guard.owner.edict,summon ? guard.summonDamage : guard.attackDamage,false,FvValid(guard.weapon)?guard.weapon.priv:nullptr);
        float side = summon ? guard.summonSide : guard.attackSide;
        float up = summon ? guard.summonUp : guard.attackUp;
        if (side > 0 || up > 0)
            SfKnock(enemy,guard.at-guard.forward,side,up);
        hit = true;
    });
    return hit;
}

static void AgSummonSpark(V3 at, const char* sprite, float scale)
{
    size_t before = g_sfFx.size();
    SfFxSpawn(at,sprite,nullptr,1.5f);
    if (g_sfFx.size() == before)
        return;
    SfFx& fx = g_sfFx.back();
    unsigned char* v = Vars(fx.edict);
    F<int>(v,SF_EV_RENDERMODE) = 5;
    F<float>(v,SF_EV_RENDERAMT) = 255;
    F<float>(v,SF_EV_SCALE) = scale;
    F<float>(v,SF_EV_FRAMERATE) = 0;
    fx.start = Now(); fx.fps = 30; fx.frames = 45;
}

static void AgSummon(void* weapon)
{
    if (g_agMap.empty() || g_agMap != String(*(int*)((DWORD)*g_pGlobals+GV_MAPNAME)))
        return;
    unsigned char* player = *(unsigned char**)((unsigned char*)weapon+WPN_PLAYER);
    unsigned char* pev = player ? *(unsigned char**)(player+8) : nullptr;
    void* owner = pev ? *(void**)(pev+EV_CONTAINING_ENTITY) : nullptr;
    if (!owner || !Alive(owner))
        return;
    float yaw = F<float>(Vars(owner),EV_VANGLE+4)/RAD;
    V3 forward = {cosf(yaw),sinf(yaw),0}, right = {-sinf(yaw),cosf(yaw),0};
    V3 eye = Eye(owner);
    V3 desired = eye + forward*(SfProp(weapon,1792,3)*SF_METER);
    TraceResult path, floor;
    Trace(eye,desired,owner,1,path);
    if (path.fStartSolid || path.fAllSolid)
        return;
    if (path.flFraction < 1)
        desired = Vec(path.vecEndPos)-forward*16;
    Trace(desired+V3{0,0,SfProp(weapon,1848,16)},desired-V3{0,0,1024},owner,1,floor);
    if (floor.fStartSolid || floor.fAllSolid || floor.flFraction >= 1 || floor.vecPlaneNormal[2] < 0.5f)
        return;
    AgGuard guard;
    guard.owner = FvId(owner);
    guard.weapon = TmWeaponId(weapon);
    guard.at = Vec(floor.vecEndPos)+V3{0,0,1};
    guard.forward = forward; guard.right = right;
    guard.until = Now()+SfProp(weapon,1960,5);
    guard.appearUntil = Now()+31.0f/30.0f; // original appear animation
    guard.nextSummon = Now(); guard.nextAttack = guard.appearUntil; guard.animUntil = guard.appearUntil;
    guard.summonTime = (std::max)(0.01f,SfProp(weapon,2408,0.1f));
    guard.attackTime = (std::max)(0.01f,SfProp(weapon,2912,0.2f));
    guard.summonDamage = J1Mode(weapon,2464,2520,2576,50,7000,5000);
    guard.attackDamage = AgSpecial(weapon,3136,3192,450,250);
    guard.summonSide = AgSpecial(weapon,2632,2744,800,800);
    guard.summonUp = AgSpecial(weapon,2688,2800,100,100);
    guard.attackSide = AgSpecial(weapon,3248,3360,800,100);
    guard.attackUp = AgSpecial(weapon,3304,3416,220,200);
    guard.width = SfProp(weapon,2072,3.5f)*SF_METER;
    guard.height = SfProp(weapon,2128,4)*SF_METER;
    guard.thick = SfProp(weapon,2184,0.5f)*SF_METER;
    guard.attackX = SfProp(weapon,2968,2)*SF_METER;
    guard.attackY = SfProp(weapon,3024,4)*SF_METER;
    guard.attackZ = SfProp(weapon,3080,4)*SF_METER;
    size_t before = g_sfFx.size();
    SfFxSpawn(guard.at,"models/y23s2buffaug_soldier.mdl",nullptr,guard.until-Now());
    if (g_sfFx.size() == before)
        return;
    guard.effect = FvId(g_sfFx.back().edict);
    unsigned char* v = Vars(guard.effect.edict);
    F<float>(v,EV_ANGLES+4) = yaw*RAD;
    F<int>(v,SF_EV_RENDERMODE) = 2; // translucent original textured soldiers
    F<float>(v,SF_EV_RENDERAMT) = SfProp(weapon,2016,150);
    AgSequence(guard,1);
    float side = SfProp(weapon,2240,32), height = SfProp(weapon,2296,45);
    float scale = SfProp(weapon,2352,0.5f);
    AgSummonSpark(guard.at+right*side+V3{0,0,height},"sprites/ef_y23s2buffaug_a.spr",scale);
    AgSummonSpark(guard.at-right*side+V3{0,0,height},"sprites/ef_y23s2buffaug_b.spr",scale);
    SfSound(owner,"weapons/y23s2buffaug-2_1.wav");
    g_agGuards.push_back(guard);
}

static void AgFrame()
{
    for (size_t k=0;k<g_agGuards.size();)
    {
        AgGuard& guard = g_agGuards[k];
        float now = Now();
        if (!FvValid(guard.owner) || !Alive(guard.owner.edict) || now >= guard.until)
        {
            FvKillFx(guard.effect);
            g_agGuards.erase(g_agGuards.begin()+k);
            continue;
        }
        if (now < guard.appearUntil)
        {
            if (now >= guard.nextSummon)
            {
                guard.nextSummon = now+guard.summonTime;
                AgPulse(guard,true);
            }
        }
        else
        {
            if (guard.sequence != 0 && now >= guard.animUntil)
                AgSequence(guard,0);
            if (now >= guard.nextAttack)
            {
                guard.nextAttack = now+guard.attackTime;
                if (AgPulse(guard,false) && guard.sequence != 2)
                {
                    AgSequence(guard,2);
                    guard.animUntil = now+41.0f/30.0f;
                    if (FvValid(guard.effect))
                        SfSound(guard.effect.edict,"weapons/y23s2buffaug-2_2.wav");
                }
            }
        }
        ++k;
    }
}

static void __fastcall HookedAgSecondary(void* weapon, void* edx)
{
    int before = F<int>((unsigned char*)weapon,0x168);
    g_agSecondary(weapon,edx);
    __try
    {
        // Native code retains charge generation, cost, cooldown, HUD and
        // weapon animations. Only summon after it actually spends rounds.
        if (AgWeapon(weapon) && F<int>((unsigned char*)weapon,0x168) < before)
            AgSummon(weapon);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        Log("AUG Guardians: exception 0x%08lX summoning wardens",GetExceptionCode());
    }
}

static void FixAugGuardians(DWORD delta)
{
    if (g_agSecondary)
        return;
    char ini[MAX_PATH];
    snprintf(ini,sizeof(ini),"%sbotassist.ini",g_dir);
    if (!GetPrivateProfileIntA("BotAssist","SciFiGunFixes",1,ini))
        return;
    const unsigned char expected[] = {0x55,0x8b,0xec,0x51,0x56};
    unsigned char* fn = (unsigned char*)(0x112c9ec0+delta);
    if (!Readable(fn,sizeof(expected)) || memcmp(fn,expected,sizeof(expected)) ||
        *(DWORD*)(0x1192c740+0x2a0+delta) != 0x112c9ec0+delta ||
        *(DWORD*)(0x1192c3f8+0x2a0+delta) != 0x112c9ec0+delta)
    {
        Log("AUG Guardians: unexpected binary; summon hook skipped");
        return;
    }
    g_agSecondary = (ThisFn)DetourCdecl(fn,sizeof(expected),(void*)HookedAgSecondary);
    Log("AUG Guardians: three-warden formation, summon damage and proximity attacks restored");
}
