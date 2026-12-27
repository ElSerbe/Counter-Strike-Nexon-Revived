// M249 Ra is y23s3buffm249 (the list/wiki's S17 version). The native RMB
// plays sound/animation and spends SP, but never creates its surviving pair
// of CY23S3BuffM249_Fireball / _BlockBox entities.
static WeaponFn g_raSecondary=nullptr;
struct RaPlayer { FvIdentity owner,weapon;float next=0;int lastAmmo=0; };
static RaPlayer g_ra[33];
static bool RaWeapon(void* weapon)
{
    if(!weapon || !Readable(weapon,12))return false;
    DWORD vt=*(DWORD*)weapon;
    return vt==0x1192dcec+g_mpDelta || vt==0x1192e034+g_mpDelta;
}
static float RaChargeTime(void* weapon)
{
    int off=CoopMode()?1176:(ZombieMode(GameMode()) || GameMode()==MODE_TRAINING)?1120:1064;
    return (std::max)(.01f,SfProp(weapon,off,off==1064?30:3));
}
static bool RaLaunch(void* weapon,void* owner)
{
    V3 aim=J1Aim(owner),eye=Eye(owner),at=eye+aim*SfProp(weapon,1344,20);
    TraceResult tr={};Trace(eye,at,owner,1,tr);at=Vec(tr.vecEndPos);
    float horizontal=sqrtf(aim.x*aim.x+aim.y*aim.y);
    V3 angles={atan2f(-aim.z,horizontal)*RAD,atan2f(aim.y,aim.x)*RAD,0};
    typedef void*(__cdecl* CreateFn)(const char*,const V3*,const V3*,void*,unsigned char);
    unsigned char* box=(unsigned char*)((CreateFn)(0x113e6940+g_mpDelta))(
        "y23s3buffm249_fireball_blockbox",&at,&angles,owner,0);
    if(!box)return false;
    // Its native Spawn creates/owns the visible fireball in the handle at
    // +180/+184. Native touch damages each enemy once, and the block box
    // detonates/removes both on a wall or SPLifeTime expiry.
    unsigned char* child=F<unsigned char*>(box,184);
    if(!child || !Readable(child,12)){
        ((void(__cdecl*)(void*))(0x115192a0+g_mpDelta))(box);return false;
    }
    unsigned char* pev=F<unsigned char*>(box,8);
    F<int>(box,108)=F<int>((unsigned char*)PrivateOf(owner),108);
    F<int>(child,108)=F<int>(box,108);
    F<V3>(pev,EV_VELOCITY)=aim*SfProp(weapon,1400,1000);
    ((void(__cdecl*)(void*,const V3*))(0x11519ec0+g_mpDelta))(pev,&at);
    return true;
}
static void __fastcall RaSecondary(void* weapon,void* edx)
{
    if(!RaWeapon(weapon))return;
    void* owner=TmOwner(weapon);if(!owner || !Alive(owner))return;
    unsigned char* w=(unsigned char*)weapon;
    float timebase=((float(__cdecl*)())(0x10657cf0+g_mpDelta))();
    if(F<int>(w,0x168)<=0 || F<int>(w,0x174) || F<float>(w,0x134)>timebase || F<float>(w,0x13c)>timebase)return;
    // Failed creation leaves ammo/timers alone. The original owns the one
    // SP deduction, original firing sound/animation, and 0.6-second cooldown.
    if(RaLaunch(weapon,owner))g_raSecondary(weapon,edx);
}
static void RaFrame()
{
    if(!g_raSecondary)return;
    for(int i=1;i<=32;++i){
        void* owner=SfPlayerAt(i);void* weapon=nullptr;
        if(owner && !*(int*)owner && PrivateOf(owner) && Alive(owner))weapon=SfOwnedWeapon(owner,RaWeapon);
        if(!RaWeapon(weapon)){g_ra[i]=RaPlayer();continue;}
        RaPlayer& s=g_ra[i];unsigned char* w=(unsigned char*)weapon;
        int& ammo=F<int>(w,0x168);int cap=(std::max)(0,(int)SfProp(weapon,1008,5));
        ammo=(std::max)(0,(std::min)(ammo,cap));float interval=RaChargeTime(weapon);
        if(!FvValid(s.owner) || !FvValid(s.weapon) || s.owner.edict!=owner || s.weapon.priv!=weapon){
            s=RaPlayer();s.owner=FvId(owner);s.weapon=TmWeaponId(weapon);s.next=Now()+interval;s.lastAmmo=ammo;
        }
        if(ammo>=cap || ammo>s.lastAmmo)s.next=Now()+interval;
        else if(Now()>=s.next){
            int ticks=(int)((Now()-s.next)/interval)+1;
            ammo=(std::min)(cap,ammo+ticks);s.next+=ticks*interval;
            if(ammo>=cap)s.next=Now()+interval;
        }
        s.lastAmmo=ammo;
    }
}
static void FixM249Ra(DWORD delta)
{
    if(g_raSecondary)return;int installed=0;
    for(DWORD address:{0x1192dcecUL,0x1192e034UL}){
        void** vt=(void**)(address+delta);
        if(!Readable(vt,0x2a4) || vt[0x2a0/4]!=(void*)(0x112ce9a0+delta))continue;
        DWORD old;if(!VirtualProtect(vt+0x2a0/4,4,PAGE_READWRITE,&old))continue;
        g_raSecondary=(WeaponFn)vt[0x2a0/4];vt[0x2a0/4]=(void*)RaSecondary;
        VirtualProtect(vt+0x2a0/4,4,old,&old);++installed;
    }
    Log("M249 Ra: native fireball/block-box launch, wall/lifetime explosion and mode-specific SP recharge restored on %d tables",installed);
}
