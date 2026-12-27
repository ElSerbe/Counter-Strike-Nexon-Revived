// Drakar I/II/III are CTransformGun/Ex/Adv (weapon IDs 557/559/556).
// Native primary/reload/level animations survive. Secondary only spends SP and
// sets timers: reconnect its client effect manager and server Tempest Slash.
static WeaponFn g_dkPrimary=nullptr,g_dkSecondary=nullptr,g_dkPostFrame=nullptr;
typedef int(__fastcall* DkReloadDoneFn)(void*,void*,int);
typedef int(__fastcall* DkInitFn)(void*,void*);
static DkReloadDoneFn g_dkReloadDone=nullptr;
static DkInitFn g_dkInit=nullptr;
struct DkPlayer {
    FvIdentity owner,weapon;
    float next=0,finish=0,stop=0,interval=0,oldSpeed=0,addSpeed=0;
    int stage=0,bonus=0,pulses=0,count=0;
    bool active=false,finished=false,immune=false,held=false,captured=false;
};
static DkPlayer g_dk[33];
static int DkKind(void* weapon)
{
    if(!weapon || !Readable(weapon,12))return 0;
    DWORD vt=*(DWORD*)weapon;
    if(vt==0x1190ac3c+g_mpDelta || vt==0x11909a78+g_mpDelta)return 1;
    if(vt==0x1190a8ec+g_mpDelta || vt==0x11909dc8+g_mpDelta)return 2;
    if(vt==0x1190a59c+g_mpDelta || vt==0x1190a118+g_mpDelta)return 3;
    return 0;
}
static int DkStage(void* weapon)
{
    return (std::min)(DkKind(weapon)==3?2:1,(int)((F<unsigned int>((unsigned char*)weapon,0x1c0)>>6)&3));
}
static float DkMode(void* weapon,int offset,float p,float z,float s,int stride=56)
{
    return CoopMode()?SfProp(weapon,offset+2*stride,s):
        (ZombieMode(GameMode()) || GameMode()==MODE_TRAINING)?SfProp(weapon,offset+stride,z):SfProp(weapon,offset,p);
}
static int DkCapacity(void* weapon)
{
    return (std::max)(0,(int)SfProp(weapon,3472+56*DkStage(weapon),(float)DkKind(weapon)));
}
static void DkSyncSkin(void* weapon)
{
    unsigned char* w=(unsigned char*)weapon;
    unsigned char* pev=F<unsigned char*>(w,8);
    if(!pev || !Readable(pev,0x124))return;
    int need=(std::max)(1,(int)SfProp(weapon,(TmVariant(weapon)==2?10472:3304)+56*DkStage(weapon),10));
    int hits=(std::min)(need,F<int>(w,0x1c0)&63);
    // Restriction Pistol uses weapon pev->skin, not cl_entity.curstate.
    F<int>(pev,0x120)=hits*5/need;
}
static void DkEvent(DkPlayer& s,int command)
{
    if(!FvValid(s.owner) || !FvValid(s.weapon))return;
    void* weapon=s.weapon.priv;
    PlaybackEventFn fn=*(PlaybackEventFn*)(MP_PLAYBACK_EVENT+g_mpDelta);
    unsigned short event=F<unsigned short>((unsigned char*)weapon,0x21a);
    if(!fn || !event)return;
    const float* zero=(const float*)(MP_VEC3_ORIGIN+g_mpDelta);
    int id=((int(__fastcall*)(void*,void*))(*(void***)weapon)[0x138/4])(weapon,nullptr);
    // client 0x25bcbc0: iparam2 0=start, 1=finisher, 2=cancel.
    // iparam1=weapon ID, bparam1=zero-based stage, bparam2=class bonus.
    fn(0,s.owner.edict,event,0,zero,zero,0,0,id,command,s.stage,s.bonus);
}
static void DkStop(DkPlayer& s)
{
    if(s.active){
        DkEvent(s,2);
        if(FvValid(s.owner)){
            float& speed=F<float>(Vars(s.owner.edict),EV_MAXSPEED);
            if(fabsf(speed-(s.oldSpeed+s.addSpeed))<.1f)speed=s.oldSpeed;
        }
    }
    s.active=false;s.immune=false;s.finished=false;
}
static DkPlayer* DkState(void* weapon)
{
    void* owner=TmOwner(weapon);int i=SfIndex(owner);if(!i || !Alive(owner))return nullptr;
    DkPlayer& s=g_dk[i];
    if(!FvValid(s.owner) || !FvValid(s.weapon) || s.owner.edict!=owner || s.weapon.priv!=weapon){
        DkStop(s);s=DkPlayer();s.owner=FvId(owner);s.weapon=TmWeaponId(weapon);
    }
    return &s;
}
static int __fastcall DkInit(void* weapon,void* edx)
{
    int result=g_dkInit(weapon,edx);
    F<int>((unsigned char*)weapon,0x168)=DkCapacity(weapon);
    DkSyncSkin(weapon);
    return result;
}
static int __fastcall DkReloadDone(void* weapon,void* edx,int amount)
{
    // This original callback selects the next level and clears the gauge.
    int result=g_dkReloadDone(weapon,edx,amount);
    F<int>((unsigned char*)weapon,0x168)=DkCapacity(weapon);
    DkSyncSkin(weapon);
    return result;
}
static void __fastcall DkPrimary(void* weapon,void* edx)
{
    DkPlayer* s=DkState(weapon);if(!s || s->active)return;
    unsigned char* w=(unsigned char*)weapon;unsigned char* player=(unsigned char*)PrivateOf(s->owner.edict);
    // Clear the native per-shot hit records; otherwise a previous hit charges
    // subsequent misses. The native Drakar primary does not clear them itself.
    F<DWORD>(player,124)=F<DWORD>(player,120);F<DWORD>(player,136)=F<DWORD>(player,132);
    int clip=F<int>(w,0x160),before=F<int>(w,0x1c0)&63;
    g_dkPrimary(weapon,edx);
    if(F<int>(w,0x160)>=clip || !MdNativeHit(s->owner.edict) || (F<int>(w,0x1c0)&63)!=before)return;
    int need=(std::max)(1,(int)SfProp(weapon,(TmVariant(weapon)==2?10472:3304)+56*DkStage(weapon),10));
    F<int>(w,0x1c0)=(F<int>(w,0x1c0)&~63)|(std::min)(63,(std::min)(need,before+1));
    DkSyncSkin(weapon);
}
static bool DkInside(V3 relative,V3 aim,float range,float angle)
{
    float distance=Len(relative);
    return distance<=range && (angle>=359.9f || distance<1 ||
        (relative.x*aim.x+relative.y*aim.y+relative.z*aim.z)>=distance*cosf(angle*.5f/RAD));
}
static void DkPulse(DkPlayer& s,bool final)
{
    void* owner=s.owner.edict;void* weapon=s.weapon.priv;
    int damageBase=s.bonus==1?8288:s.bonus==2?9464:3640;
    int finishBase=s.bonus==1?8792:s.bonus==2?9968:4144;
    int radiusBase=s.bonus==1?9296:5320;
    float radius=SfProp(weapon,radiusBase+56*s.stage,10)*SF_METER;
    float angle=SfProp(weapon,5488+56*s.stage,s.stage==0?120:s.stage==1?210:360);
    float damage=DkMode(weapon,(final?finishBase:damageBase)+168*s.stage,final?10:4,final?2040:1420,final?2830:1610);
    V3 eye=Eye(owner),aim=J1Aim(owner);
    ForEntitiesNear(eye,radius,[&](void* enemy){
        if(!SfDamageTarget(enemy,owner) || !DkInside(Center(enemy)-eye,aim,radius,angle) || !FvSight(eye,enemy,owner))return;
        FvDeal(enemy,owner,damage,false,weapon);DhBlood(enemy,owner,damage);
        if(!Alive(enemy))return;
        if(final){
            int at=5936+672*s.stage;
            float xy=DkMode(weapon,at,0,900,600,112);
            float z=DkMode(weapon,at+56,0,150,200,112);
            if(xy>0 || z>0)SfKnock(enemy,Origin(owner),xy,z);
            FvSlowEnemy(enemy,DkMode(weapon,6272+672*s.stage,0,1,1,112),DkMode(weapon,6328+672*s.stage,0,180,180,112));
        }else{
            unsigned char* v=Vars(enemy);int flags=F<int>(v,EV_FLAGS);
            float force=SfProp(weapon,flags&0x4000?5824:flags&SF_FL_ONGROUND?5656:5712,250);
            if(force>0)SfKnock(enemy,Origin(owner),force,0);
            float baseline=F<float>(v,EV_MAXSPEED);
            for(const FvSlow& slow:g_fvSlows)
                if(FvValid(slow.target) && slow.target.edict==enemy){baseline=slow.oldSpeed;break;}
            float speed=baseline*SfProp(weapon,5880,.3f);
            FvSlowEnemy(enemy,s.interval+.05f,(std::max)(1.0f,speed));
        }
    });
}
static void __fastcall DkSecondary(void* weapon,void* edx)
{
    DkPlayer* s=DkState(weapon);if(!s || s->active)return;
    unsigned char* w=(unsigned char*)weapon;
    float timebase=((float(__cdecl*)())(0x10657cf0+g_mpDelta))();
    if(F<int>(w,0x168)<=0 || F<int>(w,0x174) || F<float>(w,0x134)>timebase || F<float>(w,0x13c)>timebase)return;
    int ammo=F<int>(w,0x168);g_dkSecondary(weapon,edx);
    if(F<int>(w,0x168)>=ammo)return;
    s->active=true;s->finished=false;s->stage=DkStage(weapon);s->bonus=TmVariant(weapon);s->pulses=0;
    s->interval=(std::max)(.01f,SfProp(weapon,4648+112*s->stage,.22f));
    s->count=(std::max)(1,(int)SfProp(weapon,4704+112*s->stage,10));
    s->next=Now()+s->interval;s->finish=Now()+s->interval*s->count;
    s->stop=s->finish+SfProp(weapon,4984+112*s->stage,.4f);
    s->immune=SfProp(weapon,7952+112*s->stage,0)>0;
    s->oldSpeed=F<float>(Vars(s->owner.edict),EV_MAXSPEED);
    s->addSpeed=SfProp(weapon,8008+112*s->stage,5);
    DkEvent(*s,0);
    ImTimer(weapon,0x144,1);
}
static void __fastcall DkPostFrame(void* weapon,void* edx)
{
    DkPlayer* s=DkState(weapon);
    if(s){s->captured=true;s->held=(F<int>(Vars(s->owner.edict),SF_EV_BUTTON)&SF_IN_ATTACK2)!=0;}
    g_dkPostFrame(weapon,edx);
}
static void DkFrame()
{
    if(!g_dkSecondary)return;
    for(int i=1;i<=32;++i){
        void* owner=SfPlayerAt(i);void* weapon=nullptr;
        if(owner && !*(int*)owner && PrivateOf(owner) && Alive(owner))SfActiveClass(owner,&weapon);
        if(!DkKind(weapon)){DkStop(g_dk[i]);g_dk[i]=DkPlayer();continue;}
        DkPlayer* state=DkState(weapon);if(!state)continue;DkPlayer& s=*state;
        DkSyncSkin(weapon);
        bool pressed=s.captured?s.held:(F<int>(Vars(owner),SF_EV_BUTTON)&SF_IN_ATTACK2)!=0;
        s.captured=false;
        if(!s.active){if(pressed)DkSecondary(weapon,nullptr);continue;}
        if(F<int>((unsigned char*)weapon,0x174)){DkStop(s);continue;}
        ImTimer(weapon,0x144,.1f);
        F<float>(Vars(owner),EV_MAXSPEED)=s.oldSpeed+s.addSpeed;
        // Schedule against the original deadline, avoiding drift or extra hits.
        while(s.pulses<s.count && Now()+.0001f>=s.next){
            DkPulse(s,false);++s.pulses;s.next+=s.interval;
        }
        if(!s.finished && Now()+.0001f>=s.finish){DkPulse(s,true);DkEvent(s,1);s.finished=true;s.immune=false;}
        if(Now()+.0001f>=s.stop)DkStop(s);
    }
}
static float DkOnDamage(void* victimPriv,float damage)
{
    for(auto& s:g_dk)if(s.active && s.immune && Now()<s.finish && FvValid(s.owner) && FvValid(s.weapon) && s.owner.priv==victimPriv){
        void* active=nullptr;SfActiveClass(s.owner.edict,&active);
        if(active==s.weapon.priv)return 0;
    }
    return damage;
}
static void FixDrakars(DWORD delta)
{
    if(g_dkPrimary)return;int installed=0;
    for(DWORD address:{0x1190ac3cUL,0x1190a8ecUL,0x1190a59cUL,0x11909a78UL,0x11909dc8UL,0x1190a118UL}){
        void** vt=(void**)(address+delta);
        if(!Readable(vt,0x34c) || vt[0x29c/4]!=(void*)(0x11207450+delta) || vt[0x2a0/4]!=(void*)(0x11207940+delta) ||
            vt[0x1e0/4]!=(void*)(0x11207b60+delta) || vt[0x314/4]!=(void*)(0x10c1b890+delta))continue;
        DWORD old;if(!VirtualProtect(vt+0x1bc/4,0x15c,PAGE_READWRITE,&old))continue;
        g_dkPrimary=(WeaponFn)vt[0x29c/4];g_dkSecondary=(WeaponFn)vt[0x2a0/4];g_dkPostFrame=(WeaponFn)vt[0x1bc/4];
        g_dkReloadDone=(DkReloadDoneFn)vt[0x1e0/4];g_dkInit=(DkInitFn)vt[0x314/4];
        vt[0x29c/4]=(void*)DkPrimary;vt[0x2a0/4]=(void*)DkSecondary;vt[0x1bc/4]=(void*)DkPostFrame;
        vt[0x1e0/4]=(void*)DkReloadDone;vt[0x314/4]=(void*)DkInit;
        VirtualProtect(vt+0x1bc/4,0x15c,old,&old);++installed;
    }
    Log("Drakar I/II/III: native Tempest Slash events, staged damage/finisher and reload SP restored on %d tables",installed);
}
