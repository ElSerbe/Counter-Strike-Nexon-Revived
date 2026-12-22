// Dual Katana (KATANAD) and Anubis (Y23S3KATANAD). Their shared helper
// retains animation/cooldowns but has no hit processing in either attack.
static bool g_kdInstalled=false;
static void* g_kdTables[2][37];
static TmHelperFn g_kdPrimary=nullptr,g_kdSecondary=nullptr;
static float KdDamage(void* helper,bool secondary,bool full)
{
    float damage=DehProp(helper,secondary?448:full?56:112,secondary?100:full?43:41);
    if(CoopMode())damage*=DehProp(helper,secondary?1960:1904,secondary?5.6f:4);
    else if(ZombieMode(GameMode()) || GameMode()==MODE_TRAINING)
        damage*=DehProp(helper,secondary?1848:1792,2);
    return damage;
}
static float KdRange(void* helper,void* weapon,bool secondary)
{
    float range=DehProp(helper,secondary?504:168,secondary?55:51);
    ((void(__fastcall*)(void*,void*,float*))((secondary?0x110a7020:0x110a6f50)+g_mpDelta))(weapon,nullptr,&range);
    return range;
}
static void KdTrace(V3 eye,V3 end,void* owner,TraceResult& tr)
{
    Trace(eye,end,owner,0,tr);
    if(tr.flFraction>=1 && g_TraceHull){
        float a[3]={eye.x,eye.y,eye.z},b[3]={end.x,end.y,end.z};
        g_TraceHull(a,b,0,HULL_DUCK,owner,&tr);
    }
}
static bool KdHit(void* helper,void* weapon,bool secondary,bool full)
{
    void* owner=TmOwner(weapon);if(!owner || !Alive(owner))return false;
    V3 eye=Eye(owner),aim=J1Aim(owner);float range=KdRange(helper,weapon,secondary);
    float damage=KdDamage(helper,secondary,full);
    // Apply the surviving generic melee bonuses before native TraceAttack.
    ((void(__stdcall*)(void*,float*))(0x110b0f40+g_mpDelta))(weapon,&damage);
    TraceResult forward={};KdTrace(eye,eye+aim*range,owner,forward);
    bool hit=false;void* first=nullptr;
    if(forward.flFraction<1 && forward.pHit && SfDamageTarget(forward.pHit,owner)){
        first=forward.pHit;DehTraceDamage(first,owner,damage,aim,forward,secondary);hit=true;
    }
    // Two-Handed Slash is single-target. Only the ordinary slashes sweep.
    if(!secondary)ForEntitiesNear(eye,range+32,[&](void* enemy){
        if(enemy==first || !SfDamageTarget(enemy,owner) ||
           !TmInSwing(eye,aim,SfDamagePoint(enemy,eye,owner),range,DehProp(helper,1736,120)))return;
        V3 direction=Center(enemy)-eye;float length=Len(direction);if(length<0.001f)return;
        direction=direction*(1.0f/length);
        TraceResult tr={};KdTrace(eye,eye+direction*range,owner,tr);
        if(tr.flFraction>=1 || tr.pHit!=enemy)return; // solids and intervening entities block the sweep
        DehTraceDamage(enemy,owner,damage,direction,tr,false);hit=true;
    });
    if(hit){
        SfSound(owner,secondary?"weapons/katanad_stab.wav":
            ((F<int>((unsigned char*)weapon,0x64)&1)?"weapons/katanad_hit1.wav":"weapons/katanad_hit2.wav"));
        ImTimer(weapon,0x134,DehProp(helper,secondary?672:336,secondary?1.5f:1));
        ImTimer(weapon,0x13c,DehProp(helper,secondary?728:392,secondary?1.5f:1));
    }else{
        if(secondary && g_sendWeaponAnim)g_sendWeaponAnim(weapon,nullptr,5,0);
        if(forward.flFraction<1 && (!forward.pHit ||
           !(F<int>(Vars(forward.pHit),EV_FLAGS)&(FL_CLIENT|FL_MONSTER))))DhWallSound(weapon);
    }
    return hit;
}
static void __fastcall KdPrimary(void* helper,void* edx,void* weapon)
{
    // Native weapon timers count down to zero; an idle gap restores full slash damage.
    bool full=F<int>((unsigned char*)weapon,0x64)==0 || F<float>((unsigned char*)weapon,0x134)<-0.4f;
    g_kdPrimary(helper,edx,weapon);
    void* owner=TmOwner(weapon);if(!owner || !Alive(owner))return;
    int animation=F<int>((unsigned char*)helper,12);
    SfSound(owner,animation==6?"weapons/katanad_slash1.wav":animation==7?
        "weapons/katanad_slash2.wav":"weapons/katanad_slash3.wav");
    KdHit(helper,weapon,false,full);
}
static void __fastcall KdSecondary(void* helper,void* edx,void* weapon)
{
    g_kdSecondary(helper,edx,weapon);
    void* owner=TmOwner(weapon);if(!owner || !Alive(owner))return;
    SfSound(owner,"weapons/katanad_stab_miss.wav");
    KdHit(helper,weapon,true,true);
}
static void FixDualKatana(DWORD delta)
{
    if(g_kdInstalled)return;
    const DWORD objects[]={0x11c8a4d0,0x11c1ded0},tables[]={0x1186c1dc,0x1186c274};
    // Validate both before changing either variant.
    for(int i=0;i<2;++i){
        DWORD* object=(DWORD*)(objects[i]+delta);DWORD* vt=(DWORD*)(tables[i]+delta);
        if(!Readable(object,8) || object[0]!=tables[i]+delta || !Readable(vt,sizeof(g_kdTables[i])) ||
           vt[7]!=0x110a6420+delta || vt[8]!=0x110a6580+delta){
            Log("Dual Katana: unexpected helper; repairs skipped");return;
        }
    }
    g_kdPrimary=(TmHelperFn)(0x110a6420+delta);g_kdSecondary=(TmHelperFn)(0x110a6580+delta);
    for(int i=0;i<2;++i){
        memcpy(g_kdTables[i],(void*)(tables[i]+delta),sizeof(g_kdTables[i]));
        g_kdTables[i][7]=(void*)KdPrimary;g_kdTables[i][8]=(void*)KdSecondary;
        InterlockedExchangePointer((PVOID volatile*)(objects[i]+delta),g_kdTables[i]);
    }
    g_kdInstalled=true;
    Log("Dual Katana/Anubis: primary sweep and single-target secondary damage restored with variant properties and native melee impacts");
}
