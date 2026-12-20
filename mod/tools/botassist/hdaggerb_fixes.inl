// Hunting Dagger Refined, knife 88. Native attacks retain the trace, models,
// animations and timers, but omit their server damage/impact bodies.
static bool g_hdbInstalled=false;
static void* g_hdbTable[37];
static TmHelperFn g_hdbPrimary=nullptr,g_hdbSecondary=nullptr;

// Native boundaries kept separate from attack selection for verification.
static void HdbEnhance(void* helper,void* weapon,bool begin)
{
    ((TmHelperFn)((begin?0x10d781f0:0x10d78570)+g_mpDelta))(helper,nullptr,weapon);
}
static void HdbRangeBonus(void* weapon,bool secondary,float* range)
{
    ((void(__fastcall*)(void*,void*,float*))((secondary?0x110a7020:0x110a6f50)+g_mpDelta))(weapon,nullptr,range);
}
static void HdbDamageBonus(void* weapon,float* damage)
{
    ((void(__stdcall*)(void*,float*))(0x110b0f40+g_mpDelta))(weapon,damage);
}
static void HdbTraceDamage(void* target,void* owner,float damage,V3 aim,TraceResult& tr,bool secondary)
{
    void* victim=PrivateOf(target);
    unsigned int back=secondary?((unsigned int(__cdecl*)(void*,void*))(0x11096ee0+g_mpDelta))(victim,PrivateOf(owner)):0;
    if(back)damage*=3;
    ((void(__cdecl*)())(0x11523bc0+g_mpDelta))();
    typedef int(__fastcall* NativeTraceFn)(void*,void*,void*,float,V3,TraceResult*,int,int);
    ((NativeTraceFn)(0x10c25980+g_mpDelta))(victim,nullptr,Vars(owner),damage,aim,&tr,
        (secondary?0x14001002:0x20001002)|back,0);
    ((int(__cdecl*)(void*,void*))(0x11522ae0+g_mpDelta))(Vars(owner),Vars(owner));
}
static void HdbImpact(void* weapon,void* owner,bool secondary,bool flesh)
{
    if(!flesh){DhWallSound(weapon);return;}
    int n=secondary?0:((int(__cdecl*)(int,int))(*(DWORD*)(0x121d3bd4+g_mpDelta)))(0,3);
    const char* sample=((const char**)(0x11c82a30+88*84+g_mpDelta))[secondary?12:17+n];
    if(sample && *sample)SfSound(owner,sample);
}

// Gameplay: use the helper's own enhancement scope rather than estimating
// enhancement multipliers. It temporarily modifies damage AND range values.
struct HdbScope
{
    void* helper;void* weapon;int previous;
    HdbScope(void* h,void* w,bool secondary):helper(h),weapon(w),previous(F<int>((unsigned char*)w,0x220))
    {HdbEnhance(h,w,true);F<int>((unsigned char*)w,0x220)=secondary?2:1;}
    ~HdbScope(){F<int>((unsigned char*)weapon,0x220)=previous;HdbEnhance(helper,weapon,false);}
};
static float HdbDamage(void* helper,bool secondary)
{
    int mode=CoopMode()?2:(ZombieMode(GameMode()) || GameMode()==MODE_TRAINING)?1:0;
    const float base[2][3]={{20,400,1450},{65,1050,3950}};
    return DehProp(helper,(secondary?504:56)+56*mode,base[secondary?1:0][mode]);
}
static void HdbHit(void* helper,void* weapon,bool secondary)
{
    void* owner=TmOwner(weapon);
    if(!owner || !Alive(owner))return;
    HdbScope scope(helper,weapon,secondary);
    float range=DehProp(helper,secondary?672:224,secondary?32:48);
    HdbRangeBonus(weapon,secondary,&range);
    V3 eye=Eye(owner),aim=J1Aim(owner);
    TraceResult tr={};KdTrace(eye,eye+aim*range,owner,tr);
    if(tr.flFraction>=1)return;
    bool flesh=tr.pHit && (F<int>(Vars(tr.pHit),EV_FLAGS)&(FL_CLIENT|FL_MONSTER));
    // Let TraceAttack/TakeDamage enforce team and mode rules. Breakable
    // entities also receive knife damage; a wall never exposes targets behind it.
    if(tr.pHit && tr.pHit!=owner && PrivateOf(tr.pHit) && F<float>(Vars(tr.pHit),EV_TAKEDAMAGE)!=0){
        float damage=HdbDamage(helper,secondary);
        HdbDamageBonus(weapon,&damage);
        HdbTraceDamage(tr.pHit,owner,damage,aim,tr,secondary);
    }
    HdbImpact(weapon,owner,secondary,flesh);
}
static void __fastcall HdbPrimary(void* helper,void* edx,void* weapon)
{
    g_hdbPrimary(helper,edx,weapon);
    auto owner=TmOwner(weapon);auto player=owner?PrivateOf(owner):nullptr;
    if(player&&Alive(owner))((void(__fastcall*)(void*,void*,int))(*(void***)player)[139])(player,nullptr,5);
    HdbHit(helper,weapon,false);
}
static void __fastcall HdbSecondary(void* helper,void* edx,void* weapon)
{
    g_hdbSecondary(helper,edx,weapon);
    auto owner=TmOwner(weapon);auto player=owner?PrivateOf(owner):nullptr;
    if(player&&Alive(owner))((void(__fastcall*)(void*,void*,int))(*(void***)player)[139])(player,nullptr,5);
    HdbHit(helper,weapon,true);
}

// Installation: replace only this variant's helper dispatch.
static void FixHuntingDaggerRefined(DWORD delta)
{
    if(g_hdbInstalled)return;
    DWORD* object=(DWORD*)(0x11c0c960+delta);DWORD* vt=(DWORD*)(0x1186167c+delta);
    if(!Readable(object,8) || object[0]!=0x1186167c+delta || !Readable(vt,sizeof(g_hdbTable)) ||
       vt[7]!=0x10d77720+delta || vt[8]!=0x10d77bd0+delta ||
       vt[32]!=0x10d781f0+delta || vt[33]!=0x10d78570+delta){
        Log("Hunting Dagger Refined: unexpected helper; repair skipped");return;
    }
    memcpy(g_hdbTable,vt,sizeof(g_hdbTable));
    g_hdbPrimary=(TmHelperFn)vt[7];g_hdbSecondary=(TmHelperFn)vt[8];
    g_hdbTable[7]=(void*)HdbPrimary;g_hdbTable[8]=(void*)HdbSecondary;
    InterlockedExchangePointer((PVOID volatile*)object,g_hdbTable);g_hdbInstalled=true;
    Log("Hunting Dagger Refined (hdaggerb): slash/stab damage restored with native enhancement scope, hitgroups and backstabs");
}
