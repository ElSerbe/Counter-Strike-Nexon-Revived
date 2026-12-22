// Desert Hammer, knife index 84. Native animation/stance/enhancement code
// survives, but the normal swing omits its .9s hit callback and both hit
// bodies omit TraceAttack/ApplyMultiDamage. Keep the native visual/timer code.
static bool g_dehInstalled=false;
static void* g_dehTable[37];
static TmHelperFn g_dehPrimary=nullptr,g_dehDelayed=nullptr;
struct DehSwing {FvIdentity owner,weapon;void* helper;float at;};
static std::vector<DehSwing> g_dehSwings;
static float DehProp(void* helper,int offset,float fallback,int level=0)
{
    unsigned char* prop=F<unsigned char*>((unsigned char*)helper,4);
    unsigned char* value=prop?prop+offset:nullptr;
    if(!value || !Readable(value,0x24) || F<DWORD>(value,0x1c)==F<DWORD>(value,0x20))return fallback;
    float result=((SfPropGetFn)(SF_PROP_GET+g_mpDelta))(value,nullptr,level);
    return result==result?result:fallback;
}
static bool DehActive(const DehSwing& a)
{
    if(!FvValid(a.owner) || !FvValid(a.weapon) || !Alive(a.owner.edict))return false;
    unsigned char* player=(unsigned char*)PrivateOf(a.owner.edict);
    return player && CustomActiveItem(player)==a.weapon.priv && DhIndex(a.weapon.priv)==84;
}
static float DehDamage(void* helper,void* weapon,bool special)
{
    int level=(F<unsigned int>((unsigned char*)weapon,0x128)>>4)&15;
    float damage=DehProp(helper,special?224:56,special?200:250)+DehProp(helper,special?1120:1064,0,level);
    if(CoopMode())damage*=DehProp(helper,special?336:168,special?1.5f:1.4f);
    else if(ZombieMode(GameMode()) || GameMode()==MODE_TRAINING)damage*=DehProp(helper,special?280:112,2.5f);
    return damage;
}
static float DehRange(void* helper,void* weapon,bool special)
{
    int level=F<unsigned int>((unsigned char*)weapon,0x128)&15;
    float range=DehProp(helper,special?840:560,special?80:75)+DehProp(helper,special?1232:1176,0,level);
    // Original melee range modifiers, including equipped parts/class effects.
    ((void(__fastcall*)(void*,void*,float*))((special?0x110a7020:0x110a6f50)+g_mpDelta))(weapon,nullptr,&range);
    return range;
}
static void DehTraceDamage(void* enemy,void* owner,float damage,V3 direction,TraceResult& tr,bool special,void* weapon=nullptr)
{
    if(SfObstacle(enemy,owner)){SfHurt(enemy,owner,damage,2);return;}
    void* victim=PrivateOf(enemy);if(!victim)return;
    int back=special?((int(__cdecl*)(void*,void*))(0x11096ee0+g_mpDelta))(victim,PrivateOf(owner)):0;
    if(back)damage*=3;
    ((void(__cdecl*)())(0x11523bc0+g_mpDelta))();
    // Native wrapper builds the required 32-byte TraceAttack options block.
    // V3 is passed by value: the original caller reserves 12 stack bytes.
    typedef int(__fastcall* NativeTraceFn)(void*,void*,void*,float,V3,TraceResult*,int,int);
    auto previousSource=g_partDamageSource;
    if(!weapon) weapon=CustomActiveItem((unsigned char*)PrivateOf(owner));
    if(weapon && Readable((unsigned char*)weapon+WPN_PLAYER,4) &&
       F<void*>((unsigned char*)weapon,WPN_PLAYER)==PrivateOf(owner))
        g_partDamageSource={PrivateOf(owner),weapon};
    __try {
        ((NativeTraceFn)(0x10c25980+g_mpDelta))(victim,nullptr,Vars(owner),damage,direction,&tr,
            special?(0x14001002|(back?1:0)):0x20001002,0);
        ((int(__cdecl*)(void*,void*))(0x11522ae0+g_mpDelta))(Vars(owner),Vars(owner));
    } __finally { g_partDamageSource=previousSource; }
}
static void DehHit(void* helper,void* weapon,bool special)
{
    void* owner=TmOwner(weapon);if(!owner || !Alive(owner))return;
    V3 eye=Eye(owner),aim=J1Aim(owner),end=eye+aim*DehRange(helper,weapon,special);
    TraceResult tr={};Trace(eye,end,owner,0,tr);
    if(tr.flFraction>=1 && g_TraceHull){
        float a[3]={eye.x,eye.y,eye.z},b[3]={end.x,end.y,end.z};
        g_TraceHull(a,b,0,HULL_DUCK,owner,&tr);
    }
    if(tr.flFraction>=1)return;
    if(!tr.pHit || !SfDamageTarget(tr.pHit,owner)){
        // Knife 84's wall table (0x11c845dc) points to Hammer_Swing.wav,
        // so the generic wall selector only replays the swing. Emit the
        // already-precached stance-specific impact sample explicitly.
        if(!tr.pHit || !(F<int>(Vars(tr.pHit),EV_FLAGS)&(FL_CLIENT|FL_MONSTER)))
            SfSound(owner,special?"weapons/Hammer_Hit_stab.wav":"weapons/Hammer_Hit_slash.wav");
        return;
    }
    DehTraceDamage(tr.pHit,owner,DehDamage(helper,weapon,special),aim,tr,special);
    SfSound(owner,special?"weapons/Hammer_Hit_stab.wav":"weapons/Hammer_Hit_slash.wav");
}
static void __fastcall DehPrimary(void* helper,void* edx,void* weapon)
{
    bool special=(F<int>((unsigned char*)weapon,0x1c0)&0x40)!=0;
    g_dehPrimary(helper,edx,weapon); // original swing, mode-B animation and all enhancement cooldowns
    void* owner=TmOwner(weapon);if(!owner || !Alive(owner))return;
    if(special){DehHit(helper,weapon,true);return;}
    g_dehSwings.erase(std::remove_if(g_dehSwings.begin(),g_dehSwings.end(),[&](const DehSwing& a){return a.weapon.priv==weapon;}),g_dehSwings.end());
    g_dehSwings.push_back({FvId(owner),TmWeaponId(weapon),helper,Now()+DehProp(helper,616,0.9f)});
}
static void DehFrame()
{
    for(size_t i=0;i<g_dehSwings.size();){
        DehSwing a=g_dehSwings[i];
        if(!DehActive(a) || (F<int>((unsigned char*)a.weapon.priv,0x1c0)&0x40)){
            g_dehSwings.erase(g_dehSwings.begin()+i);continue;
        }
        if(Now()<a.at){++i;continue;}
        g_dehSwings.erase(g_dehSwings.begin()+i);
        g_dehDelayed(a.helper,nullptr,a.weapon.priv); // original trace/miss feedback and melee context
        DehHit(a.helper,a.weapon.priv,false);
    }
}
static void FixDesertHammer(DWORD delta)
{
    if(g_dehInstalled)return;
    DWORD* object=(DWORD*)(0x11c0bb98+delta);DWORD* vt=(DWORD*)(0x118612a0+delta);
    if(!Readable(object,8) || object[0]!=0x118612a0+delta || !Readable(vt,sizeof(g_dehTable)) ||
       vt[7]!=0x10d732e0+delta || vt[8]!=0x10d73430+delta || vt[9]!=0x10d735d0+delta){
        Log("Desert Hammer: unexpected helper; repair skipped");return;
    }
    memcpy(g_dehTable,vt,sizeof(g_dehTable));g_dehPrimary=(TmHelperFn)vt[7];g_dehDelayed=(TmHelperFn)vt[9];
    g_dehTable[7]=(void*)DehPrimary;
    InterlockedExchangePointer((PVOID volatile*)object,g_dehTable);g_dehInstalled=true;
    Log("Desert Hammer: delayed primary and stance-B native melee damage restored; original models, stance and enhancements preserved");
}
