// Ink-and-Wash Dragon Conqueror: native timing/reload survives; attack state,
// ammo, recharge and damage are absent. Reuse native MPToCL2 effects92/93.
static const DWORD INK_TABLES[]={0x11937614,0x119379b4};
static WeaponFn g_inkPrimary=nullptr,g_inkReload=nullptr;
struct InkUser {FvIdentity owner,weapon;float next=0,charge=0,animUntil=0,soundUntil=0,chargeBlockedUntil=0;int state=0,sequence=0;unsigned animSerial=0,equipSerial=1;float equipAt=0;bool wasActive=false;int reportedReady=-1;float secondSoundUntil=0;bool firingSound=false;};
static std::vector<InkUser> g_inkUsers;
static bool InkWeapon(void* w)
{return w&&Readable(w,0x220)&&(*(DWORD*)w==INK_TABLES[0]+g_mpDelta||*(DWORD*)w==INK_TABLES[1]+g_mpDelta);}
static bool InkOwns(const InkUser& s)
{return FvValid(s.owner)&&FvValid(s.weapon)&&Alive(s.owner.edict)&&InkWeapon(s.weapon.priv)&&TmOwner(s.weapon.priv)==s.owner.edict;}
static bool InkActive(const InkUser& s)
{void* w=nullptr;if(!InkOwns(s))return false;SfActiveClass(s.owner.edict,&w);return w==s.weapon.priv;}
static InkUser* InkState(void* w)
{
    if(!InkWeapon(w))return nullptr;void* owner=TmOwner(w);if(!owner||!Alive(owner))return nullptr;
    for(auto& s:g_inkUsers)if(s.weapon.priv==w&&InkOwns(s))return &s;
    InkUser s;s.owner=FvId(owner);s.weapon=TmWeaponId(w);s.charge=Now()+SfProp(w,1792,.7f);s.equipAt=Now();s.wasActive=InkActive(s);g_inkUsers.push_back(s);return &g_inkUsers.back();
}
static float InkMode(void* w,int off,float p,float z,float c)
{return CoopMode()?SfProp(w,off+112,c):(ZombieMode(GameMode())||GameMode()==MODE_TRAINING)?SfProp(w,off+56,z):SfProp(w,off,p);}
static void InkAnim(InkUser& s,int sequence,float life)
{
    s.sequence=sequence;++s.animSerial;s.animUntil=Now()+(std::max)(.01f,life);
    if(InkActive(s)){F<int>(Vars(s.owner.edict),EV_WEAPONANIM)=sequence;if(g_sendWeaponAnim)g_sendWeaponAnim(s.weapon.priv,nullptr,sequence,0);}
    ImTimer(s.weapon.priv,0x144,life);
}
static void InkTail(InkUser& s,const char* sample,float life)
{if(g_sfFx.size()<384&&FvValid(s.owner))SfFxSpawn(Origin(s.owner.edict),nullptr,sample,life);}
static void InkEmit(InkUser& s,const char* sample,bool stop=false)
{
    if(!FvValid(s.owner))return;
    ((EmitSoundFn)(MP_EMIT_SOUND+g_mpDelta))(s.owner.edict,0,sample,stop?0.f:1.f,stop?0.f:.8f,stop?32:0,100);
}
static void InkFireSound(InkUser& s,bool stop)
{
    if(stop){
        if(!s.firingSound)return;
        InkEmit(s,"weapons/y25s3sflaser-1.wav",true);
        InkEmit(s,"weapons/y25s3sflaser-2.wav",true);
        InkEmit(s,"weapons/y25s3sflaser-2_start2.wav",true);
        InkEmit(s,"weapons/y25s3sflaser-2_end.wav");
        s.firingSound=false;s.soundUntil=s.secondSoundUntil=0;return;
    }
    if(!s.firingSound){
        InkEmit(s,"weapons/y25s3sflaser-2_end.wav",true);
        InkEmit(s,"weapons/y25s3sflaser-2_start2.wav");
        s.firingSound=true;s.soundUntil=s.secondSoundUntil=0;
    }
    // Both continuous layers belong to LMB, including during a shockwave.
    if(Now()>=s.soundUntil){InkEmit(s,"weapons/y25s3sflaser-1.wav");s.soundUntil=Now()+4.87991f;}
    if(Now()>=s.secondSoundUntil){InkEmit(s,"weapons/y25s3sflaser-2.wav");s.secondSoundUntil=Now()+7.0984f;}
}
static void InkStop(InkUser& s,bool visible=true)
{
    InkFireSound(s,true);
    if(s.state==0||s.state==4){if(!visible){s.state=0;s.sequence=0;F<int>((unsigned char*)s.weapon.priv,0x1c0)=0;}return;}
    s.state=visible?4:0;F<int>((unsigned char*)s.weapon.priv,0x1c0)=s.state;s.soundUntil=0;
    if(!visible){s.sequence=0;++s.animSerial;}
    if(visible)InkAnim(s,5,SfProp(s.weapon.priv,952,.433f));
}
static void InkReady(InkUser& s)
{
    int cost=(std::max)(1,(int)SfProp(s.weapon.priv,1680,5));
    int ready=F<int>((unsigned char*)s.weapon.priv,0x168)>=cost;
    if(ready==s.reportedReady)return;s.reportedReady=ready;
    if(!ready||!InkActive(s)||!g_MessageBegin||!g_WriteByte||!g_MessageEnd)return;
    int message=*(int*)(0x121d2988+g_mpDelta);if(message<=0)return;
    // Native MPToCL sound dispatcher: BYTE15,BYTE73 selects the original
    // weapons/y25s3sflaser_fx.wav. No extra player/weapon/coordinate fields.
    g_MessageBegin(1,message,nullptr,s.owner.edict);g_WriteByte(15);g_WriteByte(73);g_MessageEnd();
}
static int InkIndex(void* e){return g_IndexOfEdict?g_IndexOfEdict(e):0;}
static void InkFloat(float value)
{unsigned bits=0;memcpy(&bits,&value,4);for(int i=0;i<4;++i)g_WriteByte((bits>>(8*i))&255);}
static void InkMessage(InkUser& s,const std::vector<FvIdentity>& targets,const std::vector<float>& heights,bool branch)
{
    if(!g_MessageBegin||!g_WriteByte||!g_WriteShort||!g_MessageEnd||!InkOwns(s))return;
    int owner=InkIndex(s.owner.edict),id=*(int*)(0x121d298c+g_mpDelta);if(owner<1||owner>32||id<=0)return;
    // Exact native layouts:92=9bytes,93=33bytes. FLOAT is raw IEEE754,
    // not GoldSrc WriteCoord. The native reader consumes all5 branch pairs.
    g_MessageBegin(2,id,nullptr,nullptr);g_WriteByte(branch?93:92);g_WriteShort(owner);
    int count=branch?5:1;
    for(int i=0;i<count;++i){int target=i<(int)targets.size()&&FvValid(targets[i])?InkIndex(targets[i].edict):0;
        if(target<0||target>32767)target=0;g_WriteShort(target);InkFloat(target&&i<(int)heights.size()?heights[i]:0);}
    g_MessageEnd();
}
static void* InkTarget(InkUser& s,bool special,TraceResult& aimed)
{
    void* w=s.weapon.priv;float radius=SfProp(w,special?728:616,special?20:14)*SF_METER;
    float angle=SfProp(w,special?784:672,special?75:45);V3 eye=Eye(s.owner.edict),aim=J1Aim(s.owner.edict);
    Trace(eye,eye+aim*radius,s.owner.edict,0,aimed);
    if(aimed.pHit&&SfDamageTarget(aimed.pHit,s.owner.edict))return aimed.pHit;
    void* best=nullptr;float score=-2;ForEntitiesNear(eye,radius+128,[&](void* e){
        if(!SfEnemy(e,s.owner.edict)||!RvInRadius(e,eye,radius)||!FvSight(eye,e,s.owner.edict))return;
        V3 d=Center(e)-eye;float n=Len(d);if(n<.001f)return;float dot=(d.x*aim.x+d.y*aim.y+d.z*aim.z)/n;
        if(dot<cosf(angle*.5f/RAD)||dot<=score)return;score=dot;best=e;
    });return best;
}
static void InkDamage(InkUser& s,void* enemy,float damage,TraceResult* trace=nullptr)
{
    if(!SfDamageTarget(enemy,s.owner.edict)||damage<=0)return;if(SfObstacle(enemy,s.owner.edict)){SfHurt(enemy,s.owner.edict,damage,2);return;}float hp=F<float>(Vars(enemy),EV_HEALTH);
    if(trace&&trace->pHit==enemy)DehTraceDamage(enemy,s.owner.edict,damage,J1Aim(s.owner.edict),*trace,false);
    else{DhBlood(enemy,s.owner.edict,damage);FvDeal(enemy,s.owner.edict,damage,false,s.weapon.priv);}
    if(F<float>(Vars(enemy),EV_HEALTH)<hp)SboNativeHit(s.owner.edict);
}
static void __fastcall InkPrimary(void* w,void* edx)
{
    auto s=InkState(w);if(!s||!InkActive(*s)||F<int>((unsigned char*)w,0x174)||Now()<s->next)return;
    if(F<int>((unsigned char*)w,0x160)<=0){InkStop(*s);return;}
    if(s->state==3){s->state=2;InkAnim(*s,1,SfProp(w,896,1.033f));}
    if(s->state==0||s->state==4){s->state=1;InkAnim(*s,7,SfProp(w,840,.27f));}
    F<int>((unsigned char*)w,0x1c0)=s->state;
    g_inkPrimary(w,edx);--F<int>((unsigned char*)w,0x160);
    s->next=Now()+(std::max)(.01f,SfProp(w,504,.25f));
    InkFireSound(*s,false);
    TraceResult tr={};void* enemy=InkTarget(*s,false,tr);if(!enemy)return;
    float height=tr.pHit==enemy?Vec(tr.vecEndPos).z-Center(enemy).z:0;
    InkDamage(*s,enemy,InkMode(w,56,20,289,1013),&tr);
    InkMessage(*s,{FvId(enemy)},{height},false);
    if(Alive(enemy)){
        int flags=F<int>(Vars(enemy),EV_FLAGS);int off=flags&SF_FL_ONGROUND?(flags&0x4000?1232:1064):1120;
        if(!(flags&SF_FL_ONGROUND)){auto v=F<V3>(Vars(enemy),EV_VELOCITY);if(v.x*v.x+v.y*v.y>.01f)off=1176;}
        SfKnock(enemy,Eye(s->owner.edict),SfProp(w,off,off==1232?300:off==1064?550:500),0);
        float maxSpeed=F<float>(Vars(enemy),EV_MAXSPEED);if(maxSpeed>0)FvSlowEnemy(enemy,.3f,maxSpeed*SfProp(w,1288,.6f));
    }
}
static void __fastcall InkSecondary(void* w,void* edx)
{
    auto s=InkState(w);if(!s||!InkActive(*s)||F<int>((unsigned char*)w,0x174))return;
    if(!(F<int>(Vars(s->owner.edict),SF_EV_BUTTON)&1))return;
    if(Now()<s->next)return;
    bool first=s->state!=3;int cost=(std::max)(1,(int)SfProp(w,first?1680:1736,first?5:1));
    if(F<int>((unsigned char*)w,0x160)<=0||F<int>((unsigned char*)w,0x168)<cost){InkPrimary(w,edx);return;}
    InkFireSound(*s,false);
    F<int>((unsigned char*)w,0x168)-=cost;InkReady(*s);s->state=3;F<int>((unsigned char*)w,0x1c0)=3;
    float delay=first?SfProp(w,2016,.6f):SfProp(w,1904,.25f);s->next=Now()+(std::max)(.01f,delay);
    s->chargeBlockedUntil=s->next;s->charge=s->next+(std::max)(.01f,SfProp(w,1792,.7f));
    for(int off:{0x134,0x13c})ImTimer(w,off,delay);
    if(first){InkAnim(*s,3,SfProp(w,2016,.6f));InkEmit(*s,"weapons/y25s3sflaser-2_start1.wav");}
    else if(Now()>=s->animUntil){InkAnim(*s,2,SfProp(w,2072,1.1f));}
    TraceResult tr={};void* target=InkTarget(*s,true,tr);std::vector<FvIdentity> targets;std::vector<float> heights;
    if(target){targets.push_back(FvId(target));heights.push_back(tr.pHit==target?Vec(tr.vecEndPos).z-Center(target).z:0);
        float radius=SfProp(w,1960,5)*SF_METER;std::vector<void*> nearby;
        ForEntitiesNear(Center(target),radius+128,[&](void* e){if(e!=target&&SfDamageTarget(e,s->owner.edict)&&RvInRadius(e,Center(target),radius)&&FvSight(Center(target),e,s->owner.edict))nearby.push_back(e);});
        std::sort(nearby.begin(),nearby.end(),[&](void* a,void* b){return Len(Center(a)-Center(target))<Len(Center(b)-Center(target));});
        for(void* e:nearby){if(targets.size()>=5)break;targets.push_back(FvId(e));heights.push_back(0);}
    }
    InkMessage(*s,targets,heights,true);
    for(auto& id:targets){if(!FvValid(id))continue;InkDamage(*s,id.edict,InkMode(w,first?1344:1512,20,1043,2365));
        if(Alive(id.edict))FvSlowEnemy(id.edict,InkMode(w,2128,0,.75f,.75f),InkMode(w,2296,0,130,130));}
}
static void __fastcall InkReload(void* w,void* edx)
{
    auto s=InkState(w);if(!s||!InkActive(*s)||F<int>((unsigned char*)w,0x174))return;
    // Generic prediction may request reload while settling a newly picked-up
    // weapon. A nonempty magazine requires an actual R press.
    if(F<int>((unsigned char*)w,0x160)>0&&!(F<int>(Vars(s->owner.edict),SF_EV_BUTTON)&0x2000))return;
    g_inkReload(w,edx);
    if(F<int>((unsigned char*)w,0x174)){InkStop(*s,false);InkAnim(*s,6,SfProp(w,448,2.8f));}
}
static void __fastcall InkIdle(void* w,void*)
{auto s=InkState(w);if(!s)return;int buttons=F<int>(Vars(s->owner.edict),SF_EV_BUTTON);if(!(buttons&1))InkStop(*s);}
static void InkFrame()
{
    if(!g_inkPrimary)return;float now=Now();
    for(int i=1;i<=32;++i){void* e=SfPlayerAt(i),*w=nullptr;if(e&&!*(int*)e&&PrivateOf(e)&&Alive(e))SfActiveClass(e,&w);if(InkWeapon(w))InkState(w);}
    for(size_t i=0;i<g_inkUsers.size();){auto& s=g_inkUsers[i];if(!InkOwns(s)){InkFireSound(s,true);g_inkUsers.erase(g_inkUsers.begin()+i);continue;}
        auto w=(unsigned char*)s.weapon.priv;float interval=(std::max)(.01f,SfProp(w,1792,.7f));int cap=(std::max)(0,(int)SfProp(w,1848,30));
        int& gauge=F<int>(w,0x168);gauge=(std::max)(0,(std::min)(cap,gauge));
        bool active=InkActive(s);
        if(!active){InkStop(s,false);s.wasActive=false;}
        else if(!s.wasActive){s.wasActive=true;++s.equipSerial;s.equipAt=now;s.state=0;s.sequence=0;F<int>(w,0x1c0)=0;}
        // Reference30->25->20->15: B casts pause recharge until the
        // cast/hold ends, then the original.7s charge interval resumes.
        if(s.state==3||now<s.chargeBlockedUntil)s.charge=(std::max)(now,s.chargeBlockedUntil)+interval;
        else if(gauge>=cap)s.charge=now+interval;
        else if(now>=s.charge){int n=1+(int)((now-s.charge)/interval);gauge=(std::min)(cap,gauge+n);s.charge+=n*interval;}
        if(!active){++i;continue;}
        InkReady(s);
        int buttons=F<int>(Vars(s.owner.edict),SF_EV_BUTTON);
        if(F<int>(w,0x174)){InkStop(s,false);++i;continue;}
        if(s.sequence==6){s.state=0;F<int>(w,0x1c0)=0;InkAnim(s,0,20.33f);}
        if(s.state==0&&now>=s.equipAt+37/30.f&&F<int>(Vars(s.owner.edict),EV_WEAPONANIM)!=0)InkAnim(s,0,20.33f);
        if(!(buttons&1))InkFireSound(s,true);
        else if(s.state>=1&&s.state<=3)InkFireSound(s,false);
        // A short RMB click must finish its18-frame shockwave before returning
        // to A/idle. Previously this frame path canceled sequence3 immediately.
        if(s.state==3&&s.sequence==3&&now<s.animUntil){++i;continue;}
        if(!(buttons&1)){InkStop(s);if(s.state==4&&now>=s.animUntil){s.state=0;F<int>(w,0x1c0)=0;InkAnim(s,0,20.33f);}}
        else if(s.state==3&&!(buttons&SF_IN_ATTACK2)){s.state=2;F<int>(w,0x1c0)=2;InkAnim(s,1,SfProp(w,896,1.033f));}
        else if((s.state==1||s.state==2)&&now>=s.animUntil){s.state=2;F<int>(w,0x1c0)=2;InkAnim(s,1,SfProp(w,896,1.033f));}
        ++i;
    }
}
static void InkPrecache(PrecacheFn model,PrecacheFn sound)
{
    if(!g_inkPrimary)return;
    for(const char* s:{"sprites/ef_y25s3sflaser_hit01.spr","sprites/ef_y25s3sflaser_hit02.spr","sprites/ef_y25s3sflaser_Line1.spr","sprites/ef_y25s3sflaser_Line2.spr","sprites/ef_y25s3sflaser_Line3.spr"})model(s);
    for(const char* s:{"weapons/y25s3sflaser_fx.wav","weapons/y25s3sflaser-1.wav","weapons/y25s3sflaser-1_end.wav","weapons/y25s3sflaser-2_start1.wav","weapons/y25s3sflaser-2_start2.wav","weapons/y25s3sflaser-2.wav","weapons/y25s3sflaser-2_end.wav","weapons/y25s3sflaser_idle.wav"})sound(s);
    g_inkUsers.clear();
}
static void FixInkDragon(DWORD delta)
{
    if(g_inkPrimary)return;int count=0;
    for(DWORD a:INK_TABLES){auto vt=(void**)(a+delta);if(!Readable(vt,209*4)||vt[167]!=(void*)(0x112e5e20+delta)||vt[168]!=(void*)(0x112e5f90+delta)||vt[169]!=(void*)(0x112e5d80+delta))continue;
        DWORD old;if(!VirtualProtect(vt+167,16,PAGE_READWRITE,&old))continue;g_inkPrimary=(WeaponFn)vt[167];g_inkReload=(WeaponFn)vt[169];
        vt[167]=(void*)InkPrimary;vt[168]=(void*)InkSecondary;vt[169]=(void*)InkReload;vt[170]=(void*)InkIdle;VirtualProtect(vt+167,16,old,&old);++count;}
    Log("Ink Dragon revision10: A damage/ammo, both-button shockwave/chains, original effects92/93 and recharge restored on %d tables",count);
}
static DWORD g_inkcDelta=0;static WeaponFn g_inkcPost=nullptr,g_inkcReload=nullptr,g_inkcDeploy=nullptr,g_inkcIdle=nullptr;
static void* g_inkcVisualWeapon=nullptr;static void* g_inkcObject=nullptr;
static int g_inkcVisualIdentity=0,g_inkcSoundState=-1;static unsigned g_inkcSerial=~0u;
static ULONGLONG g_inkcAudioNext=0;
static float g_inkcDrawUntil=0;static unsigned g_inkcEquip=0;
static InkUser* InkLocal()
{
    auto get=*(CqcEntityFn*)(0x3a83a68+g_inkcDelta);auto local=get?get():nullptr;int index=local&&Readable(local,4)?F<int>(local,0):0;
    if(index<1||index>32)return nullptr;void* owner=SfPlayerAt(index),*server=nullptr;
    if(!owner||*(int*)owner||!PrivateOf(owner)||!Alive(owner))return nullptr;
    SfActiveClass(owner,&server);if(!InkWeapon(server))return nullptr;return InkState(server);
}
static void InkClientSync(void* w,InkUser* s)
{
    if(!s)return;for(int off:{0x160,0x168,0x174,0x1c0})F<int>((unsigned char*)w,off)=F<int>((unsigned char*)s->weapon.priv,off);
}
static void __fastcall InkClientReload(void* w,void* edx)
{
    auto s=InkLocal();if(!s)return;auto server=(unsigned char*)s->weapon.priv;
    if(!F<int>(server,0x174)&&F<int>(server,0x160)>0&&!(F<int>(Vars(s->owner.edict),SF_EV_BUTTON)&0x2000))return;
    if(!F<int>((unsigned char*)w,0x174))g_inkcReload(w,edx);
}
static void __fastcall InkClientIdle(void* w,void* edx)
{if(!InkLocal())g_inkcIdle(w,edx);}
static void __fastcall InkClientDeploy(void* w,void* edx)
{
    // A replayed deploy must not stop the current attack loop and restart idle.
    auto s=InkLocal();
    if(s&&g_inkcVisualWeapon==s->weapon.priv&&g_inkcEquip==s->equipSerial&&s->state>=1&&s->state<=3)return;
    // The server equip generation, rather than repeated prediction callbacks,
    // owns the draw timer.
    g_inkcDeploy(w,edx);
}
static void InkClientVisual(void* w,InkUser& s)
{
    // Only the first prediction pass may emit native animation/audio effects.
    if(!*(int*)(0x3b636f4+g_inkcDelta))return;
    bool fresh=g_inkcVisualWeapon!=s.weapon.priv||g_inkcVisualIdentity!=s.weapon.serial||g_inkcEquip!=s.equipSerial;
    if(fresh){g_inkcVisualWeapon=s.weapon.priv;g_inkcVisualIdentity=s.weapon.serial;g_inkcObject=w;
        g_inkcEquip=s.equipSerial;g_inkcSerial=~0u;g_inkcSoundState=-1;g_inkcDrawUntil=s.equipAt+37/30.f;}
    bool reload=F<int>((unsigned char*)s.weapon.priv,0x174)!=0;
    int desired=reload?6:s.sequence;
    if(s.state==0&&!reload)desired=Now()<g_inkcDrawUntil?8:0;
    // Use the actual client SendWeaponAnim slot withforce=1. Its native body
    // does nothing atforce=0. Correct only transitions or prediction mismatch;
    // holding a loop never restarts it every frame.
    int current=*(int*)(0x3b6371c+g_inkcDelta);
    if(current!=desired){
        using ClientAnim=void(__fastcall*)(void*,void*,int,int);
        auto vt=*(void***)w;if(Readable(vt+165,4)&&vt[165])((ClientAnim)vt[165])(w,nullptr,desired,1);
        g_inkcSerial=s.animSerial;
    }
    int soundState=(s.state==1||s.state==2)?1:s.state==3?3:0;
    ULONGLONG tick=GetTickCount64();
    bool soundChanged=soundState!=g_inkcSoundState;
    if(soundChanged){
        // Stop the registered deploy loop before switching samples. Merely
        // clearing its string leaves the already-playing idle sample alive.
        ((WeaponFn)(0x25cca20+g_inkcDelta))(w,nullptr);
        ((WeaponFn)(0x25cc910+g_inkcDelta))(w,nullptr);
        g_inkcSoundState=soundState;g_inkcAudioNext=0;
    }
    // Play immediately on a transition. Do not depend on the weapon's f0
    // deadline or an event_args context: both can be absent during prediction.
    if(soundState==0&&(soundChanged||tick>=g_inkcAudioNext)){
        auto api=*(unsigned char**)(0x3a83aec+g_inkcDelta);
        if(api&&Readable(api,8)){
            using PlayFn=void(__cdecl*)(int,float*,int,const char*,float,float,int,int);
            auto play=*(PlayFn*)(api+4);V3 at=Origin(s.owner.edict);float pos[3]={at.x,at.y,at.z};
            const char* sample="weapons/y25s3sflaser_idle.wav";
            ULONGLONG life=6326;
            if(play){play(SfIndex(s.owner.edict),pos,0,sample,1,.8f,0,100);g_inkcAudioNext=tick+life;}
        }
    }
}
static void InkSelectSkin(unsigned char* header,unsigned char* entity)
{
    if(!g_inkcPost||!header||!entity||!Readable(header,244)||memcmp(header,"IDST",4)||
       !strstr((const char*)header+8,"v_y25s3sflaser")||F<int>(header,196)!=2||!Readable(entity,0x348))return;
    auto get=*(CqcEntityFn*)(0x3a83a6c+g_inkcDelta);auto s=InkLocal();if(!s||!get||get()!=entity)return;
    int cost=(std::max)(1,(int)SfProp(s->weapon.priv,1680,5));
    F<unsigned short>(entity,0x310)=F<int>((unsigned char*)s->weapon.priv,0x168)>=cost?1:0;
}
static void __fastcall InkClientPost(void* w,void* edx)
{
    auto s=InkLocal();InkClientSync(w,s);g_inkcPost(w,edx);InkClientSync(w,s);if(s)InkClientVisual(w,*s);
}
using InkBranchFn=void(__fastcall*)(void*,void*,int,int*,float*);
static InkBranchFn g_inkBranch=nullptr;
static bool InkMissEndpoint(int attacker,V3& end)
{
    if(attacker<1||attacker>32)return false;void* owner=SfPlayerAt(attacker),*w=nullptr;
    if(!owner||!Alive(owner))return false;SfActiveClass(owner,&w);if(!InkWeapon(w))return false;
    TraceResult tr={};V3 eye=Eye(owner);
    Trace(eye,eye+J1Aim(owner)*(SfProp(w,728,20)*SF_METER),owner,0,tr);
    end=Vec(tr.vecEndPos);return true;
}
static void __fastcall InkBranch(void* self,void* edx,int attacker,int* targets,float* heights)
{
    if(!targets||targets[0]){if(g_inkBranch)g_inkBranch(self,edx,attacker,targets,heights);return;}
    // Entity zero is the world, not an aim endpoint. Preserve native targeted
    // chains, but draw a miss from the real muzzle to the crosshair trace.
    V3 end;if(!InkMissEndpoint(attacker,end))return;
    auto events=*(unsigned char**)(0x3a83aec+g_inkcDelta);
    auto effects=*(unsigned char**)(0x3a83ae8+g_inkcDelta);
    if(!events||!effects||!Readable(events,16)||!Readable(effects,0x118))return;
    using ModelFn=int(__cdecl*)(const char*);
    using MuzzleFn=void(__cdecl*)(int,int,float*);
    using BeamFn=void*(__cdecl*)(float*,float*,int,float,float,float,float,float,int,float,float,float,float);
    auto model=*(ModelFn*)(events+12);auto beam=*(BeamFn*)(effects+0x114);if(!model||!beam)return;
    V3 start={};((MuzzleFn)(0x256d1d0+g_inkcDelta))(attacker,0,&start.x);
    float life=Readable(self,12)?F<float>((unsigned char*)self,8):.7f;
    auto result=(unsigned char*)beam(&start.x,&end.x,model("sprites/ef_y25s3sflaser_Line2.spr"),life,10,0,1,0,0,60,1,1,1);
    if(result&&Readable(result,12))F<int>(result,8)|=0x28000;
}
static void InkInstallBranch(DWORD delta)
{
    if(g_inkBranch)return;auto fn=(unsigned char*)(0x2c6a630+delta);
    const unsigned char expected[]={0x55,0x8b,0xec,0x83,0xec,0x20};
    if(Readable(fn,6)&&!memcmp(fn,expected,6))g_inkBranch=(InkBranchFn)DetourCdecl(fn,6,(void*)InkBranch);
    Log("Ink no-target aim beam hook: %s",g_inkBranch?"installed":"failed");
}
static void FixInkDragonClient(HMODULE client)
{
    DWORD delta=(DWORD)client-0x1900000;if(g_inkcPost&&delta==g_inkcDelta)return;g_inkcDelta=delta;InkInstallBranch(delta);FixConquerorStudio();int count=0;
    for(DWORD a:{0x30a38f0UL,0x30a358cUL}){auto vt=(void**)(a+delta);if(!Readable(vt,209*4)||vt[111]!=(void*)(0x25cfe00+delta)||vt[167]!=(void*)(0x2504ac0+delta)||
           vt[145]!=(void*)(0x2504e30+delta)||vt[169]!=(void*)(0x2504a10+delta)||vt[165]!=(void*)(0x25cfd50+delta)||vt[170]!=(void*)(0x2504980+delta))continue;
        DWORD old;if(!VirtualProtect(vt,209*4,PAGE_READWRITE,&old))continue;
        g_inkcDelta=delta;g_inkcPost=(WeaponFn)vt[111];g_inkcDeploy=(WeaponFn)vt[145];g_inkcReload=(WeaponFn)vt[169];g_inkcIdle=(WeaponFn)vt[170];
        vt[111]=(void*)InkClientPost;vt[145]=(void*)InkClientDeploy;vt[169]=(void*)InkClientReload;vt[170]=(void*)InkClientIdle;
        VirtualProtect(vt,209*4,old,&old);++count;}
    Log("Ink Dragon revision10: charged black skin, native client animation/sound transitions, pickup draw and reload guards on %d tables",count);
}
